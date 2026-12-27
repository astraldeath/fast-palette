#include "window.hpp"
#include "catalog.hpp"
#include "app_cache.hpp"
#include <QDateTime>
#include "providers.hpp"
#include "modules.hpp"
#include "conversions.hpp"
#include "number_format.hpp"
#include "currency.hpp"
#include "timestamps.hpp"
#include "updater.hpp"
#include "ui_theme.hpp"
#include "win_util.hpp"
#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QScreen>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <shlobj.h>
#include <wtsapi32.h>
#include <algorithm>
#include <filesystem>
#include <array>
#include <chrono>

namespace palette {
namespace {
constexpr int hotkey_id=1000;
constexpr int row_height=58;
QString qs(const std::wstring& value){return QString::fromStdWString(value);}

// Only for an explicit Win shortcut that left the original app in front.
// Do not join an unresponsive, busy or unrelated foreground input queue.
void activate_from_shortcut(HWND palette, HWND origin) {
    if(!origin || GetForegroundWindow()!=origin)return;
    const auto thread=GetWindowThreadProcessId(origin,nullptr);
    const auto self=GetCurrentThreadId();
    GUITHREADINFO info{sizeof(info)};
    if(!thread || thread==self || !GetGUIThreadInfo(thread,&info) ||
       (info.flags & (GUI_INMENUMODE|GUI_INMOVESIZE|GUI_POPUPMENUMODE|GUI_SYSTEMMENUMODE)) ||
       !SendMessageTimeoutW(origin,WM_NULL,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,8,nullptr))return;
    if(GetForegroundWindow()!=origin || !IsWindowVisible(palette))return;
    if(AttachThreadInput(self,thread,TRUE)){
        if(GetForegroundWindow()==origin)SetActiveWindow(palette);
        AttachThreadInput(self,thread,FALSE);
    }
}
}
PaletteWindow::PaletteWindow(Settings settings):QWidget(nullptr,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint),settings_(std::move(settings)) {
    aliases_=alias_entries(settings_);
    settings_pages_=windows_settings();
    load_usage(aliases_);
    load_usage(settings_pages_);
    setObjectName("paletteRoot");setWindowTitle("Fast Palette");
    // Qt commits this translucent backing store as a complete frame. There is
    // no unpainted white Win32 client surface between show and first WM_PAINT.
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_QuitOnClose,false);
    setFixedWidth(640);
    auto* outer=new QVBoxLayout(this);outer->setContentsMargins(0,0,0,0);
    outer->setSizeConstraints(QLayout::SetNoConstraint,QLayout::SetFixedSize);
    auto* surface=new QFrame(this);surface->setObjectName("paletteSurface");outer->addWidget(surface);
    auto* contents=new QVBoxLayout(surface);contents->setContentsMargins(12,12,12,9);contents->setSpacing(7);
    auto* header=new QHBoxLayout;header->setContentsMargins(9,5,2,5);header->setSpacing(13);
    search_icon_=new QLabel(surface);search_icon_->setPixmap(ui_icon(UiIcon::search).pixmap(22,22));header->addWidget(search_icon_);
    edit_=new QLineEdit(surface);edit_->setObjectName("queryInput");edit_->setAccessibleName("Search or calculate");
    edit_->setPlaceholderText("Search or calculate");edit_->setMaxLength(4096);header->addWidget(edit_,1);
    settings_button_=new QToolButton(surface);settings_button_->setObjectName("settingsButton");
    settings_button_->setIcon(ui_icon(UiIcon::settings));settings_button_->setIconSize(QSize(21,21));
    settings_button_->setToolTip("Settings");settings_button_->setAccessibleName("Settings");header->addWidget(settings_button_);
    contents->addLayout(header);
    list_=new QListWidget(surface);list_->setObjectName("results");list_->setAccessibleName("Search results");
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);list_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);list_->setFocusPolicy(Qt::StrongFocus);contents->addWidget(list_);
    footer_=new QLabel(surface);footer_->setObjectName("paletteFooter");footer_->setProperty("muted",true);
    QFont small_font=footer_->font();small_font.setPixelSize(11);footer_->setFont(small_font);footer_->setContentsMargins(10,3,10,2);contents->addWidget(footer_);
    setTabOrder(edit_,list_);setTabOrder(list_,settings_button_);
    edit_->installEventFilter(this);list_->installEventFilter(this);settings_button_->installEventFilter(this);
    source_timer_=new QTimer(this);source_timer_->setSingleShot(true);source_timer_->setInterval(70);
    currency_timer_=new QTimer(this);currency_timer_->setSingleShot(true);currency_timer_->setInterval(200);
    focus_timer_=new QTimer(this);
    focus_timer_->setTimerType(Qt::PreciseTimer);
    focus_timer_->setSingleShot(true);
    connect(focus_timer_,&QTimer::timeout,this,&PaletteWindow::check_shortcut_focus);
    connect(currency_timer_,&QTimer::timeout,this,[this]{request_currency();});
    connect(source_timer_,&QTimer::timeout,this,[this]{request_sources();});
    connect(edit_,&QLineEdit::textChanged,this,[this](const QString& value){query_=value.toStdWString();set_notice({});schedule_sources();update_results();});
    connect(edit_,&QLineEdit::returnPressed,this,[this]{activate_default();});
    connect(list_,&QListWidget::itemPressed,this,[this]{select_manually();});
    connect(list_,&QListWidget::itemActivated,this,[this]{activate_default();});
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_,&QListWidget::customContextMenuRequested,this,[this](const QPoint& point){
        auto* item=list_->itemAt(point);
        if(!item)return;
        list_->setCurrentItem(item);
        show_actions(point);
        if(isVisible())edit_->setFocus(Qt::MouseFocusReason);
    });
    connect(settings_button_,&QToolButton::clicked,this,[this]{edit_settings();});
    refresh_timer_=new QTimer(this);refresh_timer_->setSingleShot(true);refresh_timer_->setInterval(500);
    connect(refresh_timer_,&QTimer::timeout,this,[this]{request_catalog();});
    set_notice({});
}
PaletteWindow::~PaletteWindow() {
    restore_taskbar();
    currency_.reset();
    updater_.reset();
    if(keyboard_)keyboard_->stop();
    ++source_generation_;source_worker_.stop();
    ++icon_generation_;icon_worker_.stop();catalog_worker_.stop();worker_.stop();
    for(auto registration:shell_notifications_)SHChangeNotifyDeregister(registration);
    if(host_){WTSUnRegisterSessionNotification(host_);unregister_bindings();DestroyWindow(host_);}

}
bool PaletteWindow::create(HINSTANCE instance,bool background) {
    registered_invoke_=RegisterWindowMessageW(invoke_message);
    WNDCLASSEXW wc{sizeof(wc)};wc.hInstance=instance;wc.lpfnWndProc=window_proc;wc.lpszClassName=window_class;
    if(!RegisterClassExW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    host_=CreateWindowExW(WS_EX_TOOLWINDOW,window_class,L"Fast Palette message host",WS_POPUP,0,0,0,0,nullptr,nullptr,instance,this);
    if(!host_)return false;
    static_cast<void>(winId());
    hotkey_registered_=register_bindings(settings_);
    if(!hotkey_registered_)set_notice("A shortcut is in use. Change it in Settings.");
    keyboard_=std::make_unique<KeyboardHook>(host_,msg_invoke);
    if(!keyboard_->start(settings_.left_win,settings_.right_win,all_hotkeys(settings_)))set_notice("Windows-key hook unavailable. Use the tray or another shortcut.");
    WTSRegisterSessionNotification(host_,NOTIFY_FOR_THIS_SESSION);
    tray_=new QSystemTrayIcon(ui_icon(UiIcon::logo),this);tray_->setToolTip("Fast Palette");
    auto* menu=new QMenu(this);
    menu->addAction("Open Fast Palette",this,[this]{show();});
    menu->addAction("Settings",this,[this]{show();edit_settings();});
    menu->addAction("Refresh applications",this,[this]{request_catalog();});
    updater_=std::make_unique<Updater>(this,[this]{return !isVisible() && !settings_open_ && !QApplication::activeModalWidget();});
    menu->addAction("Check for updates",this,[this]{updater_->check();});
    updater_->set_automatic(settings_.automatic_updates);
    menu->addAction("About and licenses",this,[this]{
        if(settings_open_)return;
        settings_open_=true;
        QDialog dialog(this);dialog.setWindowTitle("About Fast Palette");dialog.resize(680,500);
        auto* layout=new QVBoxLayout(&dialog);
        auto* title=new QLabel("Fast Palette " FAST_PALETTE_VERSION,&dialog);title->setProperty("role","title");layout->addWidget(title);
        auto* text=new QTextEdit(&dialog);text->setReadOnly(true);
        QString notices;
        for(const auto& name:QDir(":/licenses").entryList(QDir::Files,QDir::Name)) {
            QFile file(":/licenses/"+name);
            if(file.open(QIODevice::ReadOnly))notices+=name+"\n\n"+QString::fromUtf8(file.readAll())+"\n\n";
        }
        text->setPlainText(notices);layout->addWidget(text);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Close,&dialog);layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        dialog.exec();settings_open_=false;
    });
    menu->addSeparator();menu->addAction("Exit",qApp,&QApplication::quit);
    tray_->setContextMenu(menu);
    connect(tray_,&QSystemTrayIcon::activated,this,[this](QSystemTrayIcon::ActivationReason reason){if(reason==QSystemTrayIcon::Trigger)show();});
    tray_->show();
    std::array<PIDLIST_ABSOLUTE,3> pidls{};
    SHGetKnownFolderIDList(FOLDERID_Programs,0,nullptr,&pidls[0]);SHGetKnownFolderIDList(FOLDERID_CommonPrograms,0,nullptr,&pidls[1]);
    SHGetKnownFolderIDList(FOLDERID_AppsFolder,0,nullptr,&pidls[2]);
    for(size_t i=0;i<pidls.size();++i)if(pidls[i]){
        const SHChangeNotifyEntry watch{pidls[i],TRUE};
        const int sources=SHCNRF_ShellLevel|SHCNRF_NewDelivery|
            (i<2?SHCNRF_InterruptLevel|SHCNRF_RecursiveInterrupt:0);
        const auto registration=SHChangeNotifyRegister(host_,sources,
            SHCNE_CREATE|SHCNE_DELETE|SHCNE_RENAMEITEM|SHCNE_MKDIR|SHCNE_RMDIR|SHCNE_RENAMEFOLDER|
            SHCNE_UPDATEDIR|SHCNE_UPDATEITEM|SHCNE_ASSOCCHANGED,msg_shell,1,&watch);
        if(registration)shell_notifications_.push_back(registration);
    }
    for(auto pidl:pidls)CoTaskMemFree(pidl);
    request_catalog();update_results();
    // Pay style/layout/font initialization once while hidden. Reopening reuses it.
    ensurePolished();layout()->activate();static_cast<void>(grab());
    if(!background)show();return true;
}
void PaletteWindow::show() {
    if(settings_open_)return;
    const auto foreground=GetForegroundWindow();if(foreground!=handle() && foreground!=host_)previous_=foreground;
    if(!query_.empty())edit_->clear();
    // Use Qt's logical coordinates for both cursor and work area on mixed-DPI desktops.
    QScreen* target=QGuiApplication::screenAt(QCursor::pos());
    if(!target)target=QGuiApplication::primaryScreen();
    if(!target)return;
    if(windowHandle())windowHandle()->setScreen(target);
    const auto work=target->availableGeometry();
    move(work.left()+std::max(0,(work.width()-width())/2),std::clamp(work.top()+work.height()/5,work.top(),std::max(work.top(),work.bottom()-height()-12)));
    // Choose the edit before showing so the first key cannot go to a button
    // or the list that had focus when the previous session ended.
    edit_->setFocus(Qt::ShortcutFocusReason);
    QWidget::show();raise();activateWindow();
    if(GetForegroundWindow()!=handle())SetForegroundWindow(handle());
    // Recover missed installer notifications without blocking palette opening.
    if(!loading_ && (!catalog_age_.isValid() || catalog_age_.hasExpired(30000)))request_catalog();
}
void PaletteWindow::finish_shortcut_focus() {
    focus_timer_->stop();
    focus_age_.invalidate();
    if(keyboard_)keyboard_->finish_activation();
}
void PaletteWindow::check_shortcut_focus() {
    if(!focus_age_.isValid())return;
    const auto foreground=GetForegroundWindow();
    const auto palette=handle();
    // A topmost window can be visible without owning keyboard input. Only
    // retry against the original foreground, never after the user moves on.
    if(!isVisible() || settings_open_ || actions_open_ || focus_age_.hasExpired(150) ||
       (keyboard_ && keyboard_->activation_cancelled()) ||
       (foreground && foreground!=palette && foreground!=shortcut_foreground_)){
        finish_shortcut_focus();
        return;
    }
    if(foreground!=palette)SetForegroundWindow(palette);
    if(GetForegroundWindow()==palette){
        if(GetFocus()!=palette)SetFocus(palette);
        edit_->setFocus(Qt::ShortcutFocusReason);
        if(GetFocus()==palette && focusWidget()==edit_){
            finish_shortcut_focus();
            return;
        }
    }
    focus_timer_->start(focus_age_.elapsed()<32?8:24);
}
void PaletteWindow::reveal_taskbar() {
    if(!raised_taskbars_.empty())return;
    const auto monitor=MonitorFromWindow(handle(),MONITOR_DEFAULTTONEAREST);
    const auto raise=[&](HWND taskbar){
        if(!taskbar || MonitorFromWindow(taskbar,MONITOR_DEFAULTTONEAREST)!=monitor)return;
        DWORD process=0;GetWindowThreadProcessId(taskbar,&process);
        const bool topmost=(GetWindowLongPtrW(taskbar,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
        // Preserve Explorer's geometry and focus; only raise its existing taskbar.
        if(SetWindowPos(taskbar,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS))
            raised_taskbars_.push_back({taskbar,process,topmost});
    };
    raise(FindWindowW(L"Shell_TrayWnd",nullptr));
    HWND secondary=nullptr;
    while((secondary=FindWindowExW(nullptr,secondary,L"Shell_SecondaryTrayWnd",nullptr)))raise(secondary);
}
void PaletteWindow::restore_taskbar() {
    for(const auto& taskbar:raised_taskbars_){
        DWORD process=0;GetWindowThreadProcessId(taskbar.window,&process);
        if(process!=taskbar.process || !IsWindow(taskbar.window))continue;
        if(!taskbar.topmost)SetWindowPos(taskbar.window,HWND_NOTOPMOST,0,0,0,0,
            SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS);
    }
    raised_taskbars_.clear();
}
void PaletteWindow::dismiss(bool restore) {
    hide();if(restore && previous_ && IsWindow(previous_))SetForegroundWindow(previous_);
}
void PaletteWindow::closeEvent(QCloseEvent* event){event->ignore();dismiss(true);}
bool PaletteWindow::event(QEvent* event) {
    if(event->type()==QEvent::Hide){finish_shortcut_focus();pending_activation_.reset();restore_taskbar();}
    // Qt can deliver a queued deactivation after Windows has already focused
    // a reopened palette. Hiding here would hand the first key back to the app.
    if(event->type()==QEvent::WindowDeactivate && !settings_open_ && !actions_open_ &&
       isVisible() && GetForegroundWindow()!=handle())dismiss();
    return QWidget::event(event);
}
bool PaletteWindow::eventFilter(QObject* object,QEvent* event) {
    if(event->type()==QEvent::KeyPress) {
        auto* key=static_cast<QKeyEvent*>(event);
        if(object!=settings_button_ && object!=copy_button_){
            const auto modifiers=key->modifiers();
            if((key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) && modifiers.testFlag(Qt::ControlModifier)){
                activate_default(modifiers.testFlag(Qt::ShiftModifier)?ResultAction::run_as_admin:ResultAction::open_folder);return true;
            }
            if(key->key()==Qt::Key_C && modifiers==(Qt::ControlModifier|Qt::ShiftModifier)){copy_result_path();return true;}
            if(key->key()==Qt::Key_Menu || (key->key()==Qt::Key_F10 && modifiers==Qt::ShiftModifier)){
                show_actions(list_->visualItemRect(list_->currentItem()).center());return true;
            }
        }
        if(key->key()==Qt::Key_Escape){dismiss(true);return true;}
        if((object==settings_button_ || object==copy_button_) && (key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter)) {
            static_cast<QToolButton*>(object)->click();return true;
        }
        if((key->key()==Qt::Key_Up || key->key()==Qt::Key_Down) && object!=settings_button_) {
            select_manually();
            const int count=list_->count();if(count)list_->setCurrentRow((std::max(0,list_->currentRow())+(key->key()==Qt::Key_Up?count-1:1))%count);
            return true;
        }
        if(object==list_ && (key->key()==Qt::Key_Home || key->key()==Qt::Key_End ||
            key->key()==Qt::Key_PageUp || key->key()==Qt::Key_PageDown))select_manually();
    }
    return QWidget::eventFilter(object,event);
}
void PaletteWindow::set_notice(const QString& text) {
    footer_->setText(text);footer_->setVisible(!text.isEmpty());
}
void PaletteWindow::update_results(bool preserve) {
    std::wstring old;
    const int current=list_->currentRow();
    if(preserve && (manual_selection_ || current>0) && current>=0 && static_cast<size_t>(current)<rows_.size())
        old=rows_[current].identity;
    rows_.clear();
    const auto route=route_query(query_,settings_);
    const bool files_only=route.exclusive==Module::everything;
    const auto timestamp=route.allows(Module::timestamps)?convert_timestamp(qs(route.exclusive==Module::timestamps?L"unix "+route.text:route.text)):TimestampResult{};
    const auto conversion=timestamp.status==CalcStatus::none && route.allows(Module::conversions)?convert_units(normalize_number_input(qs(route.text)).toStdWString()):CalcResult{};
    const auto money=timestamp.status==CalcStatus::none && route.allows(Module::currency) && conversion.status==CalcStatus::none?parse_currency_query(qs(route.text)):std::optional<CurrencyQuery>{};
    const auto money_result=money?(currency_?currency_->convert(*money):CalcResult{CalcStatus::incomplete,0,L"Fetching currency rates..."}):CalcResult{};
    const auto math=timestamp.status==CalcStatus::none && route.allows(Module::calculator) && conversion.status==CalcStatus::none && !money?
        calculate(normalize_number_input(qs(route.exclusive==Module::calculator?L"="+route.text:route.text)).toStdWString(),settings_.calculator_degrees):CalcResult{};
    const auto calc=money?money_result:conversion.status!=CalcStatus::none?conversion:math;
    const bool forced=route.exclusive==Module::calculator || route.exclusive==Module::conversions || route.exclusive==Module::currency || route.exclusive==Module::timestamps;
    const auto first=route.text.find_first_not_of(L" \t\r\n");
    std::vector<AppEntry> candidates;
    candidates.reserve(21);
    const auto collect=[&](const std::vector<AppEntry>& entries){for(const auto& hit:search(entries,route.text,7))candidates.push_back(entries[hit.index]);};
    if(route.allows(Module::apps))collect(apps_);
    if(route.allows(Module::settings) && first!=std::wstring::npos)collect(settings_pages_);
    if(route.allows(Module::aliases))collect(aliases_);
    const auto hits=search(candidates,route.text,7);
    if(timestamp.status!=CalcStatus::none)rows_.push_back({timestamp.text.toStdWString(),timestamp.detail.toStdWString(),{},timestamp.status==CalcStatus::value,L"timestamp",timestamp.text.toStdWString()});
    else if(calc.status==CalcStatus::value){
        auto detail=money && currency_ ? currency_->detail().toStdWString() :
            calc.detail.empty() ? L"Enter to copy" : calc.detail;
        if(!money && calc.text.size()>10){
            const auto compact=scientific_preview(qs(calc.text));
            if(!compact.isEmpty())detail=compact.toStdWString()+L" · "+detail;
        }
        rows_.push_back({localized_number_result(qs(calc.text)).toStdWString(),detail,{},true,
                         L"calculation",copy_number_result(qs(calc.text)).toStdWString()});
    }else if(calc.status==CalcStatus::error && hits.empty()){
        rows_.push_back({calc.text,!calc.detail.empty() ? calc.detail : money ? L"" :
                         conversion.status==CalcStatus::error ? L"Check the number and units" : L"Check the expression",{},false,L"error"});
    }else if(calc.status==CalcStatus::incomplete && hits.empty()){
        rows_.push_back({calc.text.empty()?L"Keep typing":calc.text,calc.text.empty()?L"Incomplete expression":calc.detail,{},false,L"incomplete"});
    }else if(route.exclusive==Module::conversions && calc.status==CalcStatus::none){
        rows_.push_back({L"Enter a measurement",L"Try 60 mph to km/h or 1h 30m to minutes",{},false,L"conversion-help"});
    }
    if(!forced){
        std::vector<const AppEntry*> matches;
        matches.reserve(7);
        for(const auto& entry:source_results_)if(entry.source==SearchSource::path)matches.push_back(&entry);
        const auto file_count=std::count_if(source_results_.begin(),source_results_.end(),[](const auto& e){return e.source==SearchSource::file;});
        const size_t local_limit=file_count?5:7;
        for(const auto& hit:hits){
            if(rows_.size()+matches.size()>=local_limit)break;
            matches.push_back(&candidates[hit.index]);
        }
        for(const auto& entry:source_results_){
            if(rows_.size()+matches.size()>=7)break;
            if(entry.source!=SearchSource::file)continue;
            if(std::none_of(matches.begin(),matches.end(),[&](const auto* other){return other->id==entry.id;}))
                matches.push_back(&entry);
        }
        rank_run_result(matches,route.text);
        for(const auto* entry:matches)rows_.push_back({entry->name,entry->detail,*entry,false,entry->id});
    }
    if(rows_.empty()){
        const bool waiting=sources_pending_ || (loading_ && route.allows(Module::apps));
        const bool missing=files_only && !everything_available_ && !waiting;
        const bool empty_files=files_only && first==std::wstring::npos;
        rows_.push_back({empty_files?L"Type a filename":missing?L"Open Everything to search files":waiting?L"Searching...":L"No results",{}, {},false,L"empty"});
    }
    list_->setUpdatesEnabled(false);int selected=0;
    while(list_->count()>static_cast<int>(rows_.size()))delete list_->takeItem(list_->count()-1);
    for(size_t i=0;i<rows_.size();++i) {
        const auto& row=rows_[i];auto* item=list_->item(static_cast<int>(i));
        if(!item){
            item=new QListWidgetItem(list_);item->setSizeHint(QSize(0,row_height));
            auto* content=new QWidget(list_);content->setObjectName("resultRow");content->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto* horizontal=new QHBoxLayout(content);horizontal->setContentsMargins(12,7,12,7);horizontal->setSpacing(13);
            auto* icon=new QLabel(content);icon->setObjectName("resultIcon");icon->setFixedSize(32,32);icon->setAlignment(Qt::AlignCenter);horizontal->addWidget(icon);
            auto* labels=new QVBoxLayout;labels->setContentsMargins(0,0,0,0);labels->setSpacing(2);
            auto* title=new QLabel(content);title->setObjectName("resultTitle");title->setTextFormat(Qt::PlainText);title->setMinimumWidth(0);labels->addWidget(title);
            auto* detail=new QLabel(content);detail->setObjectName("resultDetail");detail->setTextFormat(Qt::PlainText);detail->setProperty("muted",true);
            QFont small_font=detail->font();small_font.setPixelSize(12);detail->setFont(small_font);detail->setMinimumWidth(0);labels->addWidget(detail);
            horizontal->addLayout(labels,1);
            // Computed results always occupy the first, reusable row.
            if(i==0){
                copy_button_=new QToolButton(content);
                copy_button_->setObjectName("copyResult");
                copy_button_->setText("Copy");
                copy_button_->setAccessibleName("Copy result");
                copy_button_->setToolTip("Copy full result (Enter)");
                copy_button_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
                copy_button_->setCursor(Qt::PointingHandCursor);
                copy_button_->setFocusPolicy(Qt::TabFocus);
                copy_button_->installEventFilter(this);
                horizontal->addWidget(copy_button_);
                connect(copy_button_,&QToolButton::clicked,this,[this]{
                    if(rows_.empty() || !rows_.front().copy)return;
                    list_->setCurrentRow(0);
                    activate();
                });
            }
            list_->setItemWidget(item,content);
            if(i==0){setTabOrder(list_,copy_button_);setTabOrder(copy_button_,settings_button_);}
        }
        item->setData(Qt::UserRole,qs(row.title));item->setToolTip(qs(row.title)+"\n"+qs(row.detail));
        item->setData(Qt::AccessibleTextRole,qs(row.title)+" "+qs(row.detail));
        auto* content=list_->itemWidget(item);auto* title=content->findChild<QLabel*>("resultTitle");auto* detail=content->findChild<QLabel*>("resultDetail");
        int text_width=width()-104;
        if(i==0){
            content->setAttribute(Qt::WA_TransparentForMouseEvents,!row.copy);
            copy_button_->setVisible(row.copy);
            if(row.copy){
                copy_button_->setIcon(ui_icon(UiIcon::copy));
                text_width-=copy_button_->sizeHint().width()+content->layout()->spacing();
            }
        }
        QFont font=title->font();font.setPixelSize(row.copy?21:15);title->setFont(font);
        title->setText(title->fontMetrics().elidedText(qs(row.title),row.copy ? Qt::ElideMiddle : Qt::ElideRight,text_width));
        const bool hover_only=i==0 && timestamp.detail_on_hover;
        detail->setVisible(!hover_only && !row.detail.empty() && row.detail!=L"Application" && row.detail!=L"Enter to copy");
        detail->setText(detail->fontMetrics().elidedText(qs(row.detail),Qt::ElideMiddle,text_width));
        if(row.identity==old)selected=static_cast<int>(i);
    }
    list_->setFixedHeight(static_cast<int>(rows_.size())*row_height);list_->setCurrentRow(selected);list_->setUpdatesEnabled(true);
    update_icons();
    // A nested layout's cached size hint otherwise lags behind asynchronous
    // result changes until the next LayoutRequest, clipping new rows.
    list_->parentWidget()->layout()->invalidate();layout()->invalidate();
    list_->parentWidget()->updateGeometry();layout()->activate();adjustSize();request_icons();
}
void PaletteWindow::update_icons(const std::wstring* changed) {
    if(!changed){search_icon_->setPixmap(ui_icon(UiIcon::search).pixmap(22,22));settings_button_->setIcon(ui_icon(UiIcon::settings));}
    for(int i=0;i<list_->count();++i) {
        auto* widget=list_->itemWidget(list_->item(i));auto* label=widget?widget->findChild<QLabel*>("resultIcon"):nullptr;if(!label)continue;
        const auto& row=rows_[static_cast<size_t>(i)];if(changed && (!row.app || row.app->id!=*changed))continue;QIcon icon;
        if(row.app)icon=icons_.value(qs(row.app->id));
        if(row.app && row.app->source==SearchSource::windows_settings)icon=ui_icon(UiIcon::settings);
        if(row.app && (row.app->source==SearchSource::path || row.app->source==SearchSource::file))icon=ui_icon(row.app->is_folder?UiIcon::folder:UiIcon::file);
        if(icon.isNull())icon=ui_icon(row.copy?UiIcon::calculator:UiIcon::application);
        const auto pixmap=icon.pixmap(label->size(),devicePixelRatioF());
        if(label->pixmap().cacheKey()!=pixmap.cacheKey())label->setPixmap(pixmap);
    }
}
bool PaletteWindow::clipboard(const std::wstring& value) {
    const SIZE_T bytes=(value.size()+1)*sizeof(wchar_t);HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,bytes);if(!memory)return false;
    void* clipboard_data=GlobalLock(memory);if(!clipboard_data){GlobalFree(memory);return false;}memcpy(clipboard_data,value.c_str(),bytes);GlobalUnlock(memory);
    if(!OpenClipboard(handle())){GlobalFree(memory);return false;}const bool ok=EmptyClipboard()!=FALSE && SetClipboardData(CF_UNICODETEXT,memory)!=nullptr;
    CloseClipboard();if(!ok)GlobalFree(memory);return ok;
}
void PaletteWindow::select_manually() {
    pending_activation_.reset();
    const int i=list_->currentRow();
    manual_selection_=i>=0 && static_cast<size_t>(i)<rows_.size() && (rows_[i].app || rows_[i].copy);
}
void PaletteWindow::activate_default(ResultAction action) {
    // A local match can be provisional until the command lookup completes.
    // Enter skips the typing delay but never blocks the UI thread.
    if(!manual_selection_ && list_->currentRow()==0 && sources_pending_ && host_ &&
       !rows_.empty() && (rows_.front().app || rows_.front().identity==L"empty") &&
       route_query(query_,settings_).allows(Module::paths)){
        pending_activation_=action;
        if(source_timer_->isActive()){
            source_timer_->stop();
            request_sources();
        }
        return;
    }
    activate(action);
}
void PaletteWindow::activate(ResultAction action) {
    pending_activation_.reset();
    const int selected=list_->currentRow();if(selected<0 || static_cast<size_t>(selected)>=rows_.size() || launching_)return;
    const auto row=rows_[selected];
    if(row.copy && action==ResultAction::open){
        if(clipboard(row.copy_text))dismiss(true);
        else {
            edit_->setFocus();
            set_notice("Clipboard is busy. Press Enter to try again.");
        }
    }
    else if(row.app){if(!supports_action(*row.app,action)){set_notice("This action is unavailable for this result.");return;}launching_=true;set_notice("Opening "+qs(row.title)+"...");const auto app=*row.app;
        worker_.enqueue([this,app,action](std::stop_token stop){
            if(stop.stop_requested())return;
            LaunchReply reply;
            reply.ok=launch_app(app,reply.error,action);
            if(reply.ok && action!=ResultAction::open_folder){
                reply.launched=app;
                reply.launched->use_count=std::min(app.use_count+1,1000000u);
                reply.launched->last_used=static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
                save_usage(*reply.launched);
            }
            {std::lock_guard lock(inbox_mutex_);pending_launch_=std::move(reply);}PostMessageW(host_,msg_launch,0,0);},true);
    }
}
void PaletteWindow::copy_result_path() {
    const int selected=list_->currentRow();if(selected<0 || static_cast<size_t>(selected)>=rows_.size() || !rows_[selected].app)return;
    const auto path=resolved_app_path(*rows_[selected].app);
    if(path.empty()){set_notice("This result has no file path.");return;}
    if(clipboard(path))dismiss(true);else set_notice("Clipboard is busy. Try again.");
}
void PaletteWindow::show_actions(const QPoint& point) {
    select_manually();
    const int selected=list_->currentRow();if(selected<0 || static_cast<size_t>(selected)>=rows_.size())return;
    const auto row=rows_[selected];if(!row.app && !row.copy)return;
    const auto select_result=[this,identity=row.identity]{for(size_t i=0;i<rows_.size();++i)if(rows_[i].identity==identity){list_->setCurrentRow(static_cast<int>(i));return true;}return false;};
    QMenu menu(this);auto* open=menu.addAction(row.copy?"Copy result\tEnter":"Open\tEnter");
    connect(open,&QAction::triggered,this,[this,select_result]{if(select_result())activate();});
    if(row.app){
        auto* admin=menu.addAction("Run as administrator\tCtrl+Shift+Enter");admin->setEnabled(supports_action(*row.app,ResultAction::run_as_admin));
        connect(admin,&QAction::triggered,this,[this,select_result]{if(select_result())activate(ResultAction::run_as_admin);});
        auto* folder=menu.addAction("Open containing folder\tCtrl+Enter");folder->setEnabled(supports_action(*row.app,ResultAction::open_folder));
        connect(folder,&QAction::triggered,this,[this,select_result]{if(select_result())activate(ResultAction::open_folder);});
        auto* copy=menu.addAction("Copy path\tCtrl+Shift+C");copy->setEnabled(!resolved_app_path(*row.app).empty());
        connect(copy,&QAction::triggered,this,[this,select_result]{if(select_result())copy_result_path();});
    }
    actions_open_=true;menu.exec(list_->viewport()->mapToGlobal(point));actions_open_=false;
}
void PaletteWindow::request_catalog() {
    if(!settings_.search_apps){apps_.clear();warm_apps_.clear();update_results(true);return;}
    if(loading_){refresh_again_=true;return;}loading_=true;
    if(cache_directory_.isEmpty())cache_directory_=app_cache_directory();
    const bool cached=!catalog_cache_loaded_;catalog_cache_loaded_=true;
    const auto directory=cache_directory_;const auto portable=settings_.portable_apps;
    catalog_worker_.enqueue([this,cached,directory,portable](std::stop_token stop){
        if(cached){auto apps=read_app_cache(directory);
            for(const auto& path:portable){AppEntry app;app.name=std::filesystem::path(path).stem().native();app.target=path;
                app.id=L"portable:"+fold(path);app.folded=fold(app.name);app.kind=LaunchKind::executable;app.detail=L"Portable application";apps.push_back(std::move(app));}
            load_usage(apps);
            if(!apps.empty() && !stop.stop_requested()){
                {std::lock_guard lock(inbox_mutex_);pending_cached_apps_=std::move(apps);}PostMessageW(host_,msg_cached_catalog,0,0);
            }
        }
        auto apps=discover_apps(stop);if(stop.stop_requested())return;
        {std::lock_guard lock(inbox_mutex_);pending_apps_=apps;}PostMessageW(host_,msg_catalog,0,0);
        write_app_cache(directory,apps);
    });
}
void PaletteWindow::request_icons() {
    std::vector<AppEntry> wanted;std::unordered_set<std::wstring> seen;
    const auto now=QDateTime::currentMSecsSinceEpoch();
    const auto add=[&](const AppEntry& app){
        if((app.source!=SearchSource::application && app.source!=SearchSource::alias) || !seen.insert(app.id).second)return;
        const auto id=qs(app.id);
        if(icons_.contains(id) && !validate_icons_.contains(app.id))return;
        if(icon_retry_after_.value(id)>now)return;
        wanted.push_back(app);
    };
    for(const auto& row:rows_)if(row.app)add(*row.app);
    if(settings_.search_apps)for(const auto& app:warm_apps_)add(app);
    std::vector<std::wstring> plan;for(const auto& app:wanted)plan.push_back(app.id);
    if(plan==icon_plan_)return;
    icon_plan_=std::move(plan);const auto generation=++icon_generation_;const auto catalog=catalog_generation_;
    if(cache_directory_.isEmpty())cache_directory_=app_cache_directory();
    const auto directory=cache_directory_;
    icon_worker_.replace_pending([this,wanted=std::move(wanted),directory,generation,catalog](std::stop_token stop){
        ComApartment apartment;
        for(const auto& app:wanted){
            if(stop.stop_requested() || generation!=icon_generation_.load())return;
            auto image=cached_app_icon(directory,app);
            if(stop.stop_requested())return;
            {std::lock_guard lock(inbox_mutex_);pending_icons_.push_back({app.id,std::move(image),catalog});}
            PostMessageW(host_,msg_icons,0,0);
        }
    });
}
void PaletteWindow::schedule_sources() {
    manual_selection_=false;
    pending_activation_.reset();
    currency_timer_->stop();
    ++source_generation_;source_timer_->stop();source_results_.clear();everything_available_=true;
    const auto route=route_query(query_,settings_);
    if(route.allows(Module::currency) && (!route.allows(Module::conversions) || convert_units(normalize_number_input(qs(route.text)).toStdWString()).status==CalcStatus::none) && parse_currency_query(qs(route.text)))currency_timer_->start();
    const auto trimmed=QString::fromStdWString(route.text).trimmed();
    sources_pending_=!trimmed.isEmpty() &&
        (route.allows(Module::paths) || route.allows(Module::everything));
    if(sources_pending_)source_timer_->start();
}
void PaletteWindow::request_currency() {
    const auto route=route_query(query_,settings_);
    if(!route.allows(Module::currency) || !parse_currency_query(qs(route.text)))return;
    if(!currency_)currency_=std::make_unique<CurrencyService>(this,[this]{update_results(true);});
    currency_->request();
}
void PaletteWindow::request_sources() {
    const auto generation=source_generation_.load();const auto query=query_;const auto settings=settings_;
    source_worker_.replace_pending([this,generation,query,settings](std::stop_token stop){
        const auto cancelled=[&]{return stop.stop_requested() || generation!=source_generation_.load();};
        if(cancelled())return;SourceReply reply{generation,{}};
        const auto route=route_query(query,settings);
        const auto everything=route_everything(query,settings);
        if(route.allows(Module::paths)){
            reply.entries=path_results(route.text);
            if(!reply.entries.empty())load_usage(reply.entries);
        }
        if(cancelled())return;
        const auto publish=[this](SourceReply ready){
            {std::lock_guard lock(inbox_mutex_);pending_sources_=std::move(ready);}PostMessageW(host_,msg_sources,0,0);
        };
        if(everything.enabled){
            if(!reply.entries.empty()){reply.pending=true;publish(reply);reply.pending=false;}
            auto files=query_everything(everything_window(),everything.text,cancelled);reply.everything_available=files.available;
            if(!files.entries.empty())load_usage(files.entries);
            for(auto& entry:files.entries)reply.entries.push_back(std::move(entry));}
        if(cancelled())return;
        publish(std::move(reply));
    });
}
void PaletteWindow::edit_settings() {
    pending_activation_.reset();
    settings_open_=true;unregister_bindings();
    if(!keyboard_->suspend()){hotkey_registered_=register_bindings(settings_);settings_open_=false;set_notice("Could not pause keyboard shortcuts. Try Settings again.");return;}
    Settings draft=settings_;
    if(show_settings_dialog(handle(),draft,[this](std::function<void()> completed){updater_->check(true,std::move(completed));})) {
        std::wstring error;const bool registered=register_bindings(draft);if(!registered)error=L"That shortcut is already in use. Choose another.";
        bool hook=false;if(registered){hook=keyboard_->start(draft.left_win,draft.right_win,all_hotkeys(draft));if(!hook)error=L"Could not install the Windows-key hook.";}
        const bool login=registered && hook && set_start_at_login(draft.start_at_login,error);
        if(login && save_settings(draft,error)){settings_=std::move(draft);aliases_=alias_entries(settings_);load_usage(aliases_);updater_->set_automatic(settings_.automatic_updates);hotkey_registered_=true;set_notice({});schedule_sources();update_results();request_catalog();}
        else {unregister_bindings();hotkey_registered_=register_bindings(settings_);keyboard_->start(settings_.left_win,settings_.right_win,all_hotkeys(settings_));
            if(login && draft.start_at_login!=settings_.start_at_login){std::wstring ignored;set_start_at_login(settings_.start_at_login,ignored);}
            QMessageBox::warning(this,"Settings could not be saved",qs(error));}
    } else {hotkey_registered_=register_bindings(settings_);if(!keyboard_->start(settings_.left_win,settings_.right_win,all_hotkeys(settings_)))set_notice("Windows-key hook unavailable. Use the tray or another shortcut.");}
    if(!hotkey_registered_)set_notice("A shortcut is now in use by another app. Open Settings to change it.");
    settings_open_=false;show();
}
bool PaletteWindow::register_bindings(const Settings& settings) {
    for(const auto& binding:all_hotkeys(settings)){if(binding.modifiers&MOD_WIN)continue;
        if(!RegisterHotKey(host_,hotkey_id+static_cast<int>(registered_bindings_),binding.modifiers|MOD_NOREPEAT,binding.key)){unregister_bindings();return false;}++registered_bindings_;}
    return true;
}
void PaletteWindow::unregister_bindings(){for(size_t i=0;i<registered_bindings_;++i)UnregisterHotKey(host_,hotkey_id+static_cast<int>(i));registered_bindings_=0;}
LRESULT CALLBACK PaletteWindow::window_proc(HWND window,UINT message,WPARAM w,LPARAM l) {
    auto* self=reinterpret_cast<PaletteWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE){self=static_cast<PaletteWindow*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->host_=window;SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
    return self?self->message(message,w,l):DefWindowProcW(window,message,w,l);
}
LRESULT PaletteWindow::message(UINT message,WPARAM w,LPARAM l) {
    if(registered_invoke_ && message==registered_invoke_){show();return 0;}
    switch(message){
    case msg_sources:{
        std::optional<SourceReply> reply;{std::lock_guard lock(inbox_mutex_);reply=std::move(pending_sources_);pending_sources_.reset();}
        if(reply && reply->generation==source_generation_.load()){
            source_results_=std::move(reply->entries);everything_available_=reply->everything_available;sources_pending_=reply->pending;
            update_results(true);
            if(pending_activation_ && !sources_pending_){
                const auto action=*pending_activation_;
                pending_activation_.reset();
                if(isVisible() && !rows_.empty() && rows_.front().app && rows_.front().app->source!=SearchSource::file)
                    activate(action);
            }
        }return 0;}
    case msg_invoke:case WM_HOTKEY:{
        const bool chord=message==msg_invoke && w==0;
        const auto foreground=GetForegroundWindow();
        if(chord && l && ((foreground && foreground!=reinterpret_cast<HWND>(l)) ||
                          (keyboard_ && keyboard_->activation_cancelled()))){
            finish_shortcut_focus();
            return 0;
        }
        if(isVisible() && !settings_open_ && (!chord || !l || foreground==handle())){
            dismiss(true);
            return 0;
        }
        if(chord){
            shortcut_foreground_=l?reinterpret_cast<HWND>(l):foreground;
            focus_age_.start();
        }
        show();
        if(chord){
            if(l && focus_age_.isValid() && !focus_age_.hasExpired(100) &&
               (!keyboard_ || !keyboard_->activation_cancelled()))
                activate_from_shortcut(handle(),shortcut_foreground_);
            check_shortcut_focus();
        }
        if(message==msg_invoke && (w==VK_LWIN || w==VK_RWIN) && isVisible())reveal_taskbar();
        return 0;}
    case msg_exit:qApp->quit();return 0;
    case WM_SETTINGCHANGE:apply_ui_theme();update_results(true);return 0;
    case WM_WTSSESSION_CHANGE:
        if(keyboard_ && w==WTS_SESSION_LOCK){dismiss();keyboard_->stop();}
        else if(keyboard_ && !settings_open_ && (w==WTS_SESSION_UNLOCK || w==WTS_CONSOLE_CONNECT || w==WTS_REMOTE_CONNECT)){keyboard_->stop();keyboard_->start(settings_.left_win,settings_.right_win,all_hotkeys(settings_));}return 0;
    case WM_POWERBROADCAST:if(keyboard_ && w==PBT_APMRESUMEAUTOMATIC && !settings_open_){keyboard_->stop();keyboard_->start(settings_.left_win,settings_.right_win,all_hotkeys(settings_));}return TRUE;
    case msg_cached_catalog:{
        std::optional<std::vector<AppEntry>> cached;{std::lock_guard lock(inbox_mutex_);cached=std::move(pending_cached_apps_);pending_cached_apps_.reset();}
        if(cached && loading_ && apps_.empty() && settings_.search_apps){apps_=std::move(*cached);
            warm_apps_.clear();for(const auto& hit:search(apps_,L"",24))warm_apps_.push_back(apps_[hit.index]);update_results(true);}
        return 0;}
    case msg_catalog:{
        {std::lock_guard lock(inbox_mutex_);if(pending_apps_){if(settings_.search_apps)apps_=std::move(*pending_apps_);pending_apps_.reset();}}
        ++catalog_generation_;++icon_generation_;icon_plan_.clear();validate_icons_.clear();warm_apps_.clear();
        std::unordered_set<std::wstring> present;for(const auto& app:apps_){present.insert(app.id);validate_icons_.insert(app.id);}
        for(const auto& app:aliases_){present.insert(app.id);validate_icons_.insert(app.id);}
        for(auto it=icons_.begin();it!=icons_.end();)if(!present.contains(it.key().toStdWString()))it=icons_.erase(it);else ++it;
        for(const auto& hit:search(apps_,L"",24))warm_apps_.push_back(apps_[hit.index]);
        loading_=false;catalog_age_.start();update_results(true);if(refresh_again_){refresh_again_=false;request_catalog();}return 0;}
    case msg_icons:{
        std::vector<IconReply> incoming;{std::lock_guard lock(inbox_mutex_);incoming.swap(pending_icons_);}
        for(auto& reply:incoming){if(reply.catalog!=catalog_generation_)continue;
            const auto id=qs(reply.id);
            if(!reply.image.isNull()){validate_icons_.erase(reply.id);icons_.insert(id,QIcon(QPixmap::fromImage(reply.image)));icon_retry_after_.remove(id);update_icons(&reply.id);}
            else {icon_retry_after_.insert(id,QDateTime::currentMSecsSinceEpoch()+60000);
                QTimer::singleShot(60100,this,[this]{icon_plan_.clear();request_icons();});}
        }
        if(icons_.size()>256){
            std::unordered_set<std::wstring> keep;for(const auto& app:warm_apps_)keep.insert(app.id);for(const auto& row:rows_)if(row.app)keep.insert(row.app->id);
            for(auto it=icons_.begin();it!=icons_.end() && icons_.size()>256;)if(!keep.contains(it.key().toStdWString()))it=icons_.erase(it);else ++it;
        }
        return 0;}
    case msg_launch:{
        std::optional<LaunchReply> reply;{std::lock_guard lock(inbox_mutex_);reply=std::move(pending_launch_);pending_launch_.reset();}launching_=false;
        if(reply && reply->ok){
            if(reply->launched){
                const auto& launched=*reply->launched;
                for(auto* entries:{&apps_,&aliases_,&settings_pages_,&source_results_}){
                    for(auto& entry:*entries)if(entry.id==launched.id){
                        entry.use_count=launched.use_count;
                        entry.last_used=launched.last_used;
                    }
                }
            }
            set_notice({});dismiss();
        }
        else if(reply){show();set_notice("Could not open: "+qs(reply->error));}return 0;}
    case msg_shell:{PIDLIST_ABSOLUTE* changed=nullptr;LONG event=0;const auto lock=SHChangeNotification_Lock(reinterpret_cast<HANDLE>(w),static_cast<DWORD>(l),&changed,&event);if(lock)SHChangeNotification_Unlock(lock);if(!refresh_timer_->isActive())refresh_timer_->start();return 0;}
    }
    return DefWindowProcW(host_,message,w,l);
}
}
