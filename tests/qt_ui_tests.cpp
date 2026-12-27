#include "window.hpp"
#include "ui_theme.hpp"
#include "providers.hpp"
#include "number_format.hpp"
#include <QApplication>
#include <QCursor>
#include <QScreen>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <shlobj.h>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QContextMenuEvent>
#include <QTest>
#include <QImage>
#include <QElapsedTimer>
#include <QDialog>
#include <QTimer>
#include <QToolButton>
#include <QLabel>
#include <QLocale>
#include <algorithm>
#include <vector>
#include <iostream>

int main(int argc,char** argv) {
    QApplication application(argc,argv);
    application.setQuitOnLastWindowClosed(false);
    QApplication::setStyle("Fusion");palette::apply_ui_theme();
    int failed=0;
    const auto check=[&](bool value,const char* name){if(!value){++failed;std::cerr<<"FAIL: "<<name<<'\n';}};
    palette::Settings test_settings;test_settings.search_everything=true;test_settings.automatic_updates=false;
    // Use a fresh target so real launch history cannot change ranking assertions.
    QTemporaryDir commands;
    if(!commands.isValid())return 1;
    QFile probe(commands.filePath("PaletteRankProbe.exe"));
    if(!probe.open(QIODevice::WriteOnly))return 1;
    probe.close();
    const auto previous_path=qEnvironmentVariable("PATH");
    const auto test_path=QDir::toNativeSeparators(commands.path())+";"+previous_path;
    if(!SetEnvironmentVariableW(L"PATH",test_path.toStdWString().c_str()))return 1;
    test_settings.aliases={{L"worktest",L"%appdata%",L""},{L"PaletteRankProbe Prompt",L"%appdata%",L""},
                           {L"PaletteRankProbe.exe tool",L"%FAST_PALETTE_MISSING_VARIABLE%",L""},
                           {L"PaletteRankProbe.exe helper",L"%FAST_PALETTE_MISSING_VARIABLE%",L""}};
    palette::PaletteWindow window(test_settings);
    check(window.create(GetModuleHandleW(nullptr),true),"framework window created");
    auto* input=window.findChild<QLineEdit*>("queryInput");
    auto* results=window.findChild<QListWidget*>("results");
    if(!input || !results)return 1;
    input->setText("2+3*4");
    check(results->count()>0 && results->item(0)->data(Qt::UserRole).toString()=="14","calculator result in framework list");
    check(results->item(0)->toolTip()=="14\nEnter to copy","full result tooltip belongs to hit-tested list item");
    const auto check_result=[&](const QString& query,const QString& expected){
        input->setText(query);
        check(results->item(0)->data(Qt::UserRole).toString()==expected,qPrintable(query));
    };
    check_result("15% of 80","12");
    check_result("4pm EST to PST","1:00 PM PST");
    check_result("16:00 UTC to PST","08:00 PST");
    input->setText("4pm to pst");
    const auto pacificTime=results->item(0)->data(Qt::UserRole).toString();
    check(pacificTime.contains(" PST") && results->item(0)->toolTip().contains("to PST"),"explicit destination");
    input->setText("4pm PST to local");
    const auto localTime=results->item(0)->data(Qt::UserRole).toString();
    check_result("4pm pst",localTime);
    auto* timeDetail=results->itemWidget(results->item(0))->findChild<QLabel*>("resultDetail");
    const auto timeTip=results->item(0)->toolTip();
    check(timeDetail && timeDetail->isHidden() && timeTip.contains("PST (UTC-08:00) to ") &&
          !timeTip.contains("→"),"zone offsets only appear on hover without an arrow");
    input->setText("2026-03-08 2:30am ET");
    check(timeDetail && !timeDetail->isHidden(),"daylight saving errors still show guidance");
    input->setText("16:00 to PST");
    const auto pacific24=results->item(0)->data(Qt::UserRole).toString();
    check(pacific24.contains(" PST") && !pacific24.contains("PM") && !pacific24.contains("AM"),"24-hour time zone result");
    check_result("16 to pst",pacific24);
    input->setText("16:00 PST to local");
    const auto local24=results->item(0)->data(Qt::UserRole).toString();
    check_result("16 pst",local24);
    check_result("16 -2","14");
    check_result("unix 16 to utc","1970-01-01T00:00:16Z");
    check_result("unix -1ms to unix","-1");
    check_result("1969-12-31T23:59:58.999Z to unix","-2");
    check_result("3661 seconds to hms","01:01:01");
    check_result("01:30:45",palette::localized_number_result("5445 s"));
    check_result("1½ decades 1 ns to ns",palette::localized_number_result("473354280000000001 ns"));
    check_result("log10(10^500)","500");
    check_result("10^500+7",palette::localized_number_result("1"+QString(499,'0')+"7"));
    auto* bigRow=results->itemWidget(results->item(0));
    check(bigRow->findChild<QLabel*>("resultTitle")->text().endsWith("7"),"last digit stays visible");
    check(bigRow->findChild<QLabel*>("resultDetail")->text().contains("e+500"),"scientific magnitude visible");
    check_result("2^128",palette::localized_number_result("340282366920938463463374607431768211456"));
    check_result("1 decade 1 ns to ns",palette::localized_number_result("315569520000000001 ns"));
    check_result("1 year to days",palette::localized_number_result("365.2425 d"));
    check(results->item(0)->toolTip().contains("Gregorian average"),"year basis visible");
    check_result("1ms 2µs 3ns to ns",palette::localized_number_result("1002003 ns"));
    check_result("log2(8)","3");
    check_result("max(2; min(3; 5))","3");
    check_result("17 mod 5","2");
    check_result("1 Gib to MiB","128 MiB");
    check_result("1 TiB 1 bit to B",palette::localized_number_result("1099511627776.125 B"));
    check_result("1m30s to s","90 s");
    check_result("5′11½″ to cm",palette::localized_number_result("181.61 cm"));
    check_result("tan(11*pi/2)","Undefined tangent");
    check_result("=round("+palette::copy_number_result("12.345")+"; 2)",palette::localized_number_result("12.35"));
    check_result("1h30m to min","90 min");
    check_result("kg to lbs",palette::localized_number_result("2.20462262185 lb"));
    check_result("1 TiB to B",palette::localized_number_result("1099511627776 B"));
    check_result("1 cup to ml",palette::localized_number_result("236.5882365 mL"));
    check(results->item(0)->toolTip().contains("US cup"),"volume convention shown");
    check_result("conv 1 kg to","Choose a destination unit");
    check(results->item(0)->toolTip().contains("Try kg to lb"),"conversion help reaches result row");
    check_result("tan(pi/2)","Undefined tangent");
    check(results->item(0)->toolTip().contains("Radians"),"trigonometry reports angle unit");
    auto* first_row=results->itemWidget(results->item(0));
    input->setText("180cm to ftin");
    check(results->itemWidget(results->item(0))==first_row,"result widget reused while typing");
    check(results->item(0)->data(Qt::UserRole).toString()==palette::localized_number_result("5 ft 10.87 in"),"conversion appears in palette");
    input->setText("conv 2MBps to Mbps");
    check(results->count()==1 && results->item(0)->data(Qt::UserRole).toString()=="16 Mbps","conversion prefix isolates rate conversion");
    input->setText("usd to won");
    check(results->item(0)->data(Qt::UserRole).toString()=="Fetching currency rates...","fiat query works without prefix");
    input->setText("fx usd to yen");
    check(results->count()==1 && results->item(0)->data(Qt::UserRole).toString()=="Fetching currency rates...","currency query shows pending result without blocking");
    input->setText("@ worktest");
    check(results->count()==1 && results->item(0)->data(Qt::UserRole).toString()=="worktest","alias prefix resolves alias");
    input->setText("win bluetooth");
    check(results->item(0)->toolTip().contains("Windows Settings"),"Windows Settings prefix routes stripped query");
    input->setText("=2pi");
    check(results->count()==1 && results->item(0)->data(Qt::UserRole).toString().startsWith("6"+QLocale::system().decimalPoint()+"283"),"implicit multiplication reaches palette");
    input->setText("100,000 + 2");
    check(results->item(0)->data(Qt::UserRole).toString()==palette::localized_number_result("100002"),"calculator accepts grouped input");
    input->setText("conv 100,000cm to m");
    check(results->item(0)->data(Qt::UserRole).toString()==palette::localized_number_result("1000 m"),"unit conversion accepts grouped input");
    input->setText("unix 0");
    check(results->count()==1 && results->item(0)->data(Qt::UserRole).toString()=="1970-01-01T00:00:00Z","timestamp result avoids locale number formatting");
    input->setText("1970-01-01 to unix");
    check(results->item(0)->data(Qt::UserRole).toString()=="0","date converts to epoch in palette");
    input->setText("1e6");
    check(results->item(0)->data(Qt::UserRole).toString()==QLocale::system().toString(1000000),"scientific input displays expanded localized integer");
    input->setText("1e-6");
    check(results->item(0)->data(Qt::UserRole).toString()=="0"+QLocale::system().decimalPoint()+"000001","negative exponent displays plain decimal");
    input->setText("hello world");input->setCursorPosition(11);
    QTest::keyClick(input,Qt::Key_Backspace,Qt::ControlModifier);
    check(input->text()=="hello ","framework Ctrl+Backspace deletes word");
    QTest::keyClick(input,Qt::Key_Z,Qt::ControlModifier);
    check(input->text()=="hello world","framework word-delete Undo");
    input->setText("=sqrt(-1)");
    check(results->count()==1 && !results->item(0)->data(Qt::UserRole).toString().isEmpty(),"calculation domain error displayed");
    check(window.testAttribute(Qt::WA_TranslucentBackground),"atomic translucent backing store enabled");
    window.show();application.processEvents();
    check(input->text().isEmpty(),"opening clears previous query");
    const auto first=window.grab().toImage();
    input->setText("=170!");
    application.processEvents();
    auto* copy=window.findChild<QToolButton*>("copyResult");
    if(!copy)return 1;
    check(copy->isVisible() && copy->text()=="Copy" && copy->accessibleName()=="Copy result",
          "calculator has a labeled Copy button");
    check(window.childAt(copy->mapTo(&window,copy->rect().center()))==copy,"Copy receives mouse clicks");
    auto* result_title=results->itemWidget(results->item(0))->findChild<QLabel*>("resultTitle");
    check(result_title && result_title->text().contains(QChar(0x2026)) &&
          result_title->fontMetrics().horizontalAdvance(result_title->text())<=result_title->width() &&
          results->item(0)->data(Qt::UserRole).toString().size()>300,"long result fits beside Copy and retains full value");
    QTest::keyClick(input,Qt::Key_Tab);
    QTest::keyClick(results,Qt::Key_Tab);
    check(window.focusWidget()==copy,"Tab reaches Copy from results");
    input->setFocus();
    input->setText("=1/0");
    check(!copy->isVisible(),"no Copy button for errors");
    input->setText("conv 2gb to mb");
    check(copy->isVisible(),"Copy returns for valid conversions");
    input->setText("win bluetooth");
    application.processEvents();
    check(!copy->isVisible(),"no Copy button for launchable rows");
    bool menu_opened=false;
    QTimer inspect_menu;
    inspect_menu.setSingleShot(true);
    QObject::connect(&inspect_menu,&QTimer::timeout,[&]{
        auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if(!menu){
            for(auto* popup:window.findChildren<QMenu*>())if(popup->isVisible())popup->close();
            return;
        }
        menu_opened=true;
        const auto actions=menu->actions();
        check(actions.size()==4 && actions.first()->isEnabled(),"Settings menu offers Open");
        if(actions.size()==4){
            check(!actions[1]->isEnabled() && !actions[2]->isEnabled() && !actions[3]->isEnabled(),
                  "Settings URI disables file actions");
            const auto disabled=menu->grab().toImage();
            actions[3]->setEnabled(true);
            check(disabled!=menu->grab().toImage(),"disabled Copy path has a distinct appearance");
        }
        menu->close();
    });
    inspect_menu.start(50);
    auto* viewport=results->viewport();
    const auto point=results->visualItemRect(results->currentItem()).center();
    QContextMenuEvent context(QContextMenuEvent::Mouse,point,viewport->mapToGlobal(point));
    QApplication::sendEvent(viewport,&context);
    inspect_menu.stop();
    check(menu_opened && window.isVisible(),"result context menu opens and closes without dismissing search");
    input->clear();
    application.processEvents();
    const auto expected=application.palette().color(QPalette::Window);
    const auto actual=first.pixelColor(80,20);
    check(actual.alpha()==255 && std::abs(actual.red()-expected.red())<3 &&
        std::abs(actual.green()-expected.green())<3,"first rendered surface uses theme background");
    QTest::keyClick(input,Qt::Key_Escape);
    check(!window.isVisible(),"Escape hides framework window");
    window.show();application.processEvents();
    const auto reopened=window.grab().toImage();
    check(reopened.pixelColor(80,20)==actual,"reopening retains themed surface");
    input->setText("notepad");
    QElapsedTimer indexing;indexing.start();
    while(indexing.elapsed()<10000 && results->count() &&
        results->item(0)->data(Qt::UserRole).toString()=="Finding applications...")QTest::qWait(30);
    application.processEvents();
    auto* footer=window.findChild<QLabel*>("paletteFooter");
    check(footer && !footer->isVisible(),"routine keyboard hints are hidden");
    check(results->mapTo(&window,results->rect().bottomRight()).y()<window.height(),"expanded results fit inside palette");
    QTest::qWait(250);
    window.grab().save(QCoreApplication::applicationDirPath()+"/../palette-preview.png");
    std::vector<double> samples;
    for(int i=0;i<40;++i) {
        QElapsedTimer typing;typing.start();
        input->setText(i%2?"notepad":"voicemeeter potato x64");
        application.processEvents();
        if(i>=10)samples.push_back(typing.nsecsElapsed()/1000000.0);
    }
    std::sort(samples.begin(),samples.end());
    std::cout<<"Query + widget update milliseconds: p50="<<samples[14]<<" p95="<<samples[28]<<'\n';
    if(application.arguments().contains("--currency-live")){
        for(const auto* query:{"100,000 usd to yen","100 usd to won","fx 5 btc to xmr"}){
            input->setText(query);QElapsedTimer wait;wait.start();
            while(wait.elapsed()<18000 && !results->item(0)->toolTip().contains("rates ·"))QTest::qWait(20);
            check(results->item(0)->toolTip().contains("rates ·"),"live currency result includes rate date");
        }
        window.grab().save(QCoreApplication::applicationDirPath()+"/../currency-preview.png");
    }
    if(application.arguments().contains("--catalog-live")){
        PWSTR programs=nullptr;
        check(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Programs,0,nullptr,&programs)),"Start menu path available");
        if(programs){
            QTemporaryDir folder(QString::fromWCharArray(programs)+"/FastPalette-test-XXXXXX");CoTaskMemFree(programs);
            check(folder.isValid(),"isolated Start menu fixture created");
            if(folder.isValid()){
                const QString name="FastPaletteCatalogProbe";
                const auto path=folder.filePath(name+".url");QFile shortcut(path);
                check(shortcut.open(QIODevice::WriteOnly),"new application shortcut created");
                shortcut.write("[InternetShortcut]\r\nURL=https://example.invalid/\r\n");shortcut.close();
                input->setText(name);QElapsedTimer wait;wait.start();
                auto found=[&]{for(int i=0;i<results->count();++i)if(results->item(i)->data(Qt::UserRole).toString()==name)return true;return false;};
                while(wait.elapsed()<20000 && !found())QTest::qWait(50);
                check(found(),"new nested Start menu app discovered without manual refresh");
                check(QFile::remove(path),"fixture shortcut removed");wait.restart();
                while(wait.elapsed()<20000 && found())QTest::qWait(50);
                check(!found(),"removed app disappears without manual refresh");
            }
        }
    }
    bool settings_opened=false;
    auto* settings=window.findChild<QToolButton*>("settingsButton");
    input->setText("bluetooth");
    check(results->count()>0 && results->item(0)->toolTip().contains("Windows Settings"),"Windows settings appear in live search");
    input->setText("%FAST_PALETTE_MISSING_VARIABLE%");QTest::qWait(80);
    input->setText("%appdata%");
    QElapsedTimer path_wait;path_wait.start();
    const auto appdata=QString::fromStdWString(palette::expand_path_query(L"%appdata%"));
    while(path_wait.elapsed()<2000 && !results->item(0)->toolTip().contains(appdata))QTest::qWait(20);
    check(results->item(0)->toolTip().contains(appdata),"current environment path wins over superseded query");
    input->setText("PaletteRankProbe");
    QElapsedTimer bare_wait;bare_wait.start();
    while(bare_wait.elapsed()<2500 && (results->count()<2 ||
        results->item(1)->data(Qt::UserRole).toString()!="PaletteRankProbe.exe"))QTest::qWait(20);
    check(results->count()>=2 && results->currentRow()==0 &&
        results->item(1)->data(Qt::UserRole).toString()=="PaletteRankProbe.exe",
        "an inferred executable follows the best ordinary match");
    input->setText("PaletteRankProbe.exe");
    const auto initial_alias=results->currentItem()->data(Qt::UserRole).toString();
    QTest::keyClick(input,Qt::Key_Down);
    QTest::keyClick(input,Qt::Key_Up);
    check(QTest::qWaitFor([&]{return results->item(0)->data(Qt::UserRole).toString()=="PaletteRankProbe.exe";},2500)
          && results->currentRow()==1 && results->currentItem()->data(Qt::UserRole).toString()==initial_alias,
          "reselecting the first suggestion preserves its identity when the executable arrives");
    // The prior searches pump desktop events and can lose foreground. Start
    // this Enter sequence in a fresh palette, just as a shortcut would.
    window.hide();
    window.show();
    check(window.isVisible() && input->text().isEmpty(),"deferred Enter starts in a fresh palette");
    input->setText("PaletteRankProbe.exe");
    QTest::keyClick(input,Qt::Key_Return);
    check(footer && !footer->isVisible(),"early Enter does not launch a provisional alias");
    input->setText("win bluetooth");
    QTest::qWait(150);
    check(window.isVisible() && input->text()=="win bluetooth" && !footer->isVisible(),
          "editing the query cancels deferred Enter");
    for(const auto& [query,title]:{std::pair{"PaletteRankProbe.exe","PaletteRankProbe.exe"},{"winver.exe","winver.exe"},{"services.msc","services.msc"},{"path cmd /k ver","cmd.exe /k ver"}}){
        input->setText(query);QElapsedTimer wait;wait.start();
        while(wait.elapsed()<2500 && results->item(0)->data(Qt::UserRole).toString().compare(title,Qt::CaseInsensitive)!=0)QTest::qWait(20);
        check(results->item(0)->data(Qt::UserRole).toString().compare(title,Qt::CaseInsensitive)==0 && results->currentRow()==0,"direct Run result is selected");
    }
    input->setText("PaletteRankProbe Prompt");QElapsedTimer command_wait;command_wait.start();
    while(command_wait.elapsed()<2500 && (results->count()<2 ||
        results->item(1)->data(Qt::UserRole).toString()!="PaletteRankProbe.exe Prompt"))QTest::qWait(20);
    check(results->count()>=2 && results->item(0)->data(Qt::UserRole).toString()=="PaletteRankProbe Prompt" &&
        results->item(1)->data(Qt::UserRole).toString()=="PaletteRankProbe.exe Prompt",
        "exact alias remains above an inferred command with arguments");
    SetEnvironmentVariableW(L"PATH",previous_path.toStdWString().c_str());
    if(argc>1 && !application.arguments().contains("--currency-live") && !application.arguments().contains("--catalog-live") && !application.arguments().contains("--taskbar-live")){input->setText("? Everything.exe");QElapsedTimer files_wait;files_wait.start();
        while(files_wait.elapsed()<2000 && !results->item(0)->toolTip().contains("Everything.exe",Qt::CaseInsensitive))QTest::qWait(20);
        check(results->item(0)->toolTip().contains("Everything.exe",Qt::CaseInsensitive),"Everything results reach the palette");
        window.grab().save(QCoreApplication::applicationDirPath()+"/../everything-preview.png");}
    QTimer::singleShot(50,[&]{
        if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            settings_opened=true;dialog->reject();
        }
    });
    QTest::keyClick(settings,Qt::Key_Return);
    check(settings_opened,"Enter activates focused Settings button");
    // Start on a different display when available, without moving the user's pointer.
    QWidget other;
    for(auto* screen:QGuiApplication::screens()){
        if(screen==QGuiApplication::screenAt(QCursor::pos()))continue;
        other.resize(48,48);
        other.move(screen->availableGeometry().center());
        other.show();
        other.activateWindow();
        SetForegroundWindow(reinterpret_cast<HWND>(other.winId()));
        application.processEvents();
        window.hide();
        window.move(screen->availableGeometry().center());
        std::cout<<"Testing palette placement from a second screen, foreground active: "
                 <<(GetForegroundWindow()==reinterpret_cast<HWND>(other.winId()))<<'\n';
        break;
    }
    window.show();application.processEvents();
    if(auto* cursorScreen=QGuiApplication::screenAt(QCursor::pos()))
        check(window.screen()==cursorScreen && cursorScreen->geometry().contains(window.frameGeometry().center()),
              "palette opens on the cursor screen");
    other.hide();
    window.hide();
    HWND host=nullptr;
    EnumThreadWindows(GetCurrentThreadId(),[](HWND candidate,LPARAM context)->BOOL{
        wchar_t name[128]{};GetClassNameW(candidate,name,128);
        if(std::wstring_view(name)==palette::window_class){*reinterpret_cast<HWND*>(context)=candidate;return FALSE;}return TRUE;
    },reinterpret_cast<LPARAM>(&host));
    check(host!=nullptr,"own message host found");
    // Dispatch the same message as a Win chord. Type directly into the widget
    // selected on return, without giving a timer or a second click time to help.
    results->setFocus();
    SendMessageW(host,palette::msg_invoke,0,0);
    check(window.isVisible() && window.focusWidget()==input,"Win shortcut starts in search even after list focus");
    if(GetForegroundWindow()==window.handle()){
        QEvent stale(QEvent::WindowDeactivate);
        QApplication::sendEvent(&window,&stale);
        check(window.isVisible(),"late deactivation cannot dismiss the current foreground palette");
    }
    if(window.focusWidget()==input)QTest::keyClicks(window.focusWidget(),"edge");
    check(input->text()=="edge","immediate search retains the first letter");
    SendMessageW(host,palette::msg_invoke,0,0);
    QTest::qWait(175);
    check(!window.isVisible(),"pending activation cannot reopen a dismissed palette");
    if(GetForegroundWindow() && GetForegroundWindow()!=window.handle()){
        SendMessageW(host,palette::msg_invoke,0,reinterpret_cast<LPARAM>(window.handle()));
        check(!window.isVisible(),"a shortcut queued before a foreground change is ignored");
    }
    if(application.arguments().contains("--taskbar-live")){
        QWidget fullscreen(nullptr,Qt::Window|Qt::FramelessWindowHint);fullscreen.showFullScreen();
        fullscreen.activateWindow();SetForegroundWindow(reinterpret_cast<HWND>(fullscreen.winId()));QTest::qWait(500);
        const auto taskbar=FindWindowW(L"Shell_TrayWnd",nullptr);
        const auto initial=GetWindowLongPtrW(taskbar,GWL_EXSTYLE)&WS_EX_TOPMOST;
        for(auto key:{VK_LWIN,VK_RWIN}){
            SendMessageW(host,palette::msg_invoke,key,0);QTest::qWait(300);
            check(window.isVisible() && input->hasFocus(),"bare Win keeps palette typing focus");
            check((GetWindowLongPtrW(taskbar,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0,"bare Win raises taskbar over fullscreen window");
            QTest::keyClick(input,Qt::Key_Escape);QTest::qWait(300);
            check((GetWindowLongPtrW(taskbar,GWL_EXSTYLE)&WS_EX_TOPMOST)==initial,"dismiss restores taskbar topmost state");
        }
        fullscreen.close();
    }
    palette::Settings disabled;disabled.search_apps=false;disabled.search_calculator=false;
    disabled.search_settings=false;disabled.search_paths=false;disabled.search_everything=false;disabled.search_conversions=false;disabled.search_aliases=false;disabled.search_currency=false;disabled.search_timestamps=false;disabled.automatic_updates=false;
    palette::PaletteWindow disabled_window(disabled);
    auto* disabled_input=disabled_window.findChild<QLineEdit*>("queryInput");
    auto* disabled_results=disabled_window.findChild<QListWidget*>("results");
    for(const auto* query:{"2+2","bluetooth","%appdata%","? Everything.exe","conv 180cm to ftin","@ worktest","fx usd to yen","unix 0","winver.exe"}){
        disabled_input->setText(query);QTest::qWait(90);
        check(disabled_results->count()==1 && disabled_results->item(0)->data(Qt::UserRole).toString()=="No results","disabled sources produce no results");}
    std::cout<<"Qt palette checks: "<<(failed?"FAILED":"passed")<<'\n';
    return failed?1:0;
}
