#include "timestamps.hpp"

#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QTimeZone>
#include <optional>

namespace palette {
namespace {
struct Zone {
    QTimeZone zone;
    QString label;
};

QString offset_label(int seconds) {
    const int minutes=qAbs(seconds)/60;
    return QString("UTC%1%2:%3").arg(seconds<0 ? "-" : "+")
        .arg(minutes/60,2,10,QChar('0')).arg(minutes%60,2,10,QChar('0'));
}

std::optional<Zone> resolve_zone(QString name) {
    name=name.trimmed().toUpper();
    if(name.isEmpty() || name=="LOCAL")return Zone{QTimeZone::systemTimeZone(),"Local"};

    // Explicit standard/daylight abbreviations always mean a fixed offset.
    // Regional names below use the rules for the requested date.
    static const QHash<QString,int> offsets{
        {"UTC",0},{"GMT",0},{"Z",0},{"PST",-480},{"PDT",-420},
        {"MST",-420},{"MDT",-360},{"CST",-360},{"CDT",-300},
        {"EST",-300},{"EDT",-240},{"AST",-240},{"ADT",-180},
        {"AKST",-540},{"AKDT",-480},{"HST",-600},{"NST",-210},{"NDT",-150},
        {"BST",60},{"WET",0},{"WEST",60},{"CET",60},{"CEST",120},
        {"EET",120},{"EEST",180},{"MSK",180},{"IST",330},{"PKT",300},
        {"JST",540},{"KST",540},{"SGT",480},{"HKT",480},{"AWST",480},
        {"ACST",570},{"ACDT",630},{"AEST",600},{"AEDT",660},{"NZST",720},{"NZDT",780}
    };
    const auto fixed=offsets.constFind(name);
    if(fixed!=offsets.cend())return Zone{QTimeZone::fromSecondsAheadOfUtc(*fixed*60),name};

    static const QRegularExpression offset(R"(^(?:GMT|UTC)?\s*([+-])(\d{1,2})(?::?(\d{2}))?$)");
    const auto match=offset.match(name);
    if(match.hasMatch()){
        const int hours=match.captured(2).toInt(),minutes=match.captured(3).toInt();
        if(minutes>=60 || hours*60+minutes>14*60)return {};
        const int seconds=(match.captured(1)=="-" ? -60 : 60)*(hours*60+minutes);
        return Zone{QTimeZone::fromSecondsAheadOfUtc(seconds),offset_label(seconds)};
    }

    static const QHash<QString,QByteArray> regions{
        {"PT","America/Los_Angeles"},{"PACIFIC","America/Los_Angeles"},
        {"MT","America/Denver"},{"MOUNTAIN","America/Denver"},
        {"CT","America/Chicago"},{"CENTRAL","America/Chicago"},
        {"ET","America/New_York"},{"EASTERN","America/New_York"},
        {"NYC","America/New_York"},{"LA","America/Los_Angeles"},
        {"UK","Europe/London"},{"INDIA","Asia/Kolkata"},{"JAPAN","Asia/Tokyo"}
    };
    if(name.endsWith(" TIME"))name.chop(5);
    auto id=regions.value(name);
    const bool alias=!id.isEmpty();
    if(!alias){
        // Accept IANA identifiers as well as their city names, case-insensitively.
        static const auto ids=[]{
            QHash<QString,QByteArray> map;
            for(const auto& key:QTimeZone::availableTimeZoneIds()){
                const auto path=QString::fromLatin1(key).replace('_',' ').toUpper();
                if(!path.contains('/') || path.startsWith("ETC/"))continue;
                map.insert(path,key);
                const auto city=path.section('/',-1);
                if(!map.contains(city))map.insert(city,key);
            }
            return map;
        }();
        id=ids.value(name.replace('_',' '));
    }
    if(id.isEmpty())return {};
    const QTimeZone zone(id);
    if(!zone.isValid())return {};
    const auto city=QString::fromLatin1(id).section('/',-1).replace('_',' ');
    return Zone{zone,alias && name.size()<=3 ? name : city};
}

QString zone_label(const Zone& zone,const QDateTime& time) {
    if(zone.label!="Local")return zone.label;
    const auto name=zone.zone.displayName(time,QTimeZone::ShortName,QLocale(QLocale::English,QLocale::UnitedStates));
    return name.isEmpty()?offset_label(time.offsetFromUtc()):name;
}

QString describe(const Zone& zone,const QDateTime& time) {
    const auto label=zone_label(zone,time);
    const auto offset=offset_label(time.offsetFromUtc());
    if(label==offset || label.startsWith("GMT+") || label.startsWith("GMT-"))return label;
    return label+" ("+offset+")";
}
} // namespace

TimestampResult convert_zoned_time(const QString& query,const QDateTime& now) {
    // A bare clock, or one followed by a duration unit, belongs to conversions.
    static const QRegularExpression clock(
        R"(^(?:(\d{4}-\d{2}-\d{2}) )?(?:(now)|(\d{1,2})(?::(\d{2})(?::(\d{2})(?:\.(\d{1,3}))?)?)? *(a\.?m\.?|p\.?m\.?)?) (.+)$)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match=clock.match(query.simplified());
    if(!match.hasMatch())return {};
    const bool current=match.hasCaptured(2), twelve=match.hasCaptured(7);
    const bool bareHour=!current && !twelve && !match.hasCaptured(4);
    const auto zones=match.captured(8);
    static const QRegularExpression separator(R"((?:^| )(?:to|in)(?: |$))",QRegularExpression::CaseInsensitiveOption);
    const auto split=separator.match(zones);
    // "4pm PST" gives the source. "4pm to PST" and "now PST" give the destination.
    const bool toLocal=!split.hasMatch() && !current;
    const auto sourceName=split.hasMatch()?zones.left(split.capturedStart()):toLocal?zones:QString{};
    const auto targetName=split.hasMatch()?zones.mid(split.capturedEnd()):toLocal?QStringLiteral("local"):zones;
    const auto targetKey=targetName.toLower();
    // Don't steal arithmetic like "16 -2" or the lowercase pint shorthand.
    if(bareHour && toLocal && (zones.startsWith('+') || zones.startsWith('-') || zones=="pt"))return {};
    if(targetKey=="unix" || targetKey=="unix ms" || targetKey=="epoch" || targetKey=="timestamp" ||
       targetKey=="date" || (current && (targetKey=="local" || targetKey=="utc")))return {};

    const auto source=resolve_zone(sourceName);
    if(toLocal && !source)return {};
    const auto target=targetName.isEmpty()?std::optional<Zone>{}:resolve_zone(targetName);
    if(!target){
        // A recognized zone on either side signals a clock conversion, except
        // for pint conversions such as "1 pt to ml" and "1 l to pt".
        if(bareHour && (sourceName.isEmpty() || sourceName.compare("pt",Qt::CaseInsensitive)==0 ||
                        !source))return {};
        if(!twelve && sourceName.isEmpty() && !targetKey.startsWith("utc") && !targetKey.startsWith("gmt"))return {};
        if(!split.hasMatch())return {};
        if(targetName.isEmpty())return {CalcStatus::incomplete,"Choose a time zone","Try 4pm to PST"};
        return {CalcStatus::error,"Unknown destination time zone","Try PT, London, or UTC+05:30"};
    }
    if(bareHour && !source && targetKey=="pt")return {};
    if(!source || (current && !sourceName.isEmpty()))
        return {CalcStatus::error,"Invalid source time zone","Try 4pm ET to PT"};
    const auto sourceNow=now.toTimeZone(source->zone);
    const auto date=match.hasCaptured(1)?QDate::fromString(match.captured(1),Qt::ISODate):sourceNow.date();
    if(!date.isValid() || (current && match.hasCaptured(1)))return {CalcStatus::error,"Invalid date","Use YYYY-MM-DD"};
    auto start=sourceNow;
    if(!current){
        int hour=match.captured(3).toInt();
        if(twelve){
            if(hour<1 || hour>12)return {CalcStatus::error,"Invalid 12-hour time","Use 1–12 with AM or PM"};
            hour=hour%12+(match.captured(7).startsWith('p',Qt::CaseInsensitive)?12:0);
        }
        const QTime time(hour,match.captured(4).toInt(),match.captured(5).toInt(),
                         match.captured(6).leftJustified(3,'0').toInt());
        if(!time.isValid())return {CalcStatus::error,"Invalid time","Try 4:30 PM or 16:30"};
        start=QDateTime(date,time,source->zone,QDateTime::TransitionResolution::Reject);
        if(!start.isValid()){
            const QDateTime earlier(date,time,source->zone,QDateTime::TransitionResolution::PreferBefore);
            if(earlier.time()==time)
                return {CalcStatus::error,"This time occurs twice","Specify the source UTC offset to choose one"};
            return {CalcStatus::error,"This time is skipped","Choose a time outside the daylight saving gap"};
        }
    }
    const auto end=start.toTimeZone(target->zone);
    if(!end.isValid())return {CalcStatus::error,"Invalid time zone conversion",{}};
    if(end.date().year()<1 || end.date().year()>9999)
        return {CalcStatus::error,"Converted date out of range","Use a date within years 0001–9999"};
    QString format=twelve?"h:mm":"HH:mm";
    if(match.hasCaptured(5))format+=":ss";
    if(match.hasCaptured(6))format+=".zzz";
    if(twelve)format+=" AP";
    auto text=end.time().toString(format)+" "+zone_label(*target,end);
    const auto days=start.date().daysTo(end.date());
    if(days==1)text+=" (next day)";
    else if(days==-1)text+=" (previous day)";
    else if(days!=0)text+=" ("+end.date().toString(Qt::ISODate)+")";
    const auto detail=describe(*source,start)+" to "+describe(*target,end);
    return {CalcStatus::value,text,detail,true};
}
} // namespace palette
