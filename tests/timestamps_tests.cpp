#include "timestamps.hpp"
#include <QCoreApplication>
#include <QTimeZone>
#include <iostream>
using namespace palette;
int main(int argc,char** argv){QCoreApplication application(argc,argv);int failed=0;
    const auto check=[&](bool ok,const char* name){if(!ok){++failed;std::cerr<<"FAIL: "<<name<<'\n';}};
    const auto value=[&](QString query,QString expected){const auto result=convert_timestamp(query);check(result.status==CalcStatus::value && result.text==expected,qPrintable(query));};
    value("unix 0","1970-01-01T00:00:00Z");
    const auto winter=QDateTime(QDate(2026,1,15),QTime(12,0),QTimeZone::UTC);
    const auto summer=QDateTime(QDate(2026,7,15),QTime(12,0),QTimeZone::UTC);
    const auto localFour=QDateTime(winter.toLocalTime().date(),QTime(16,0),QTimeZone::LocalTime);
    const auto pacific=localFour.toUTC().addSecs(-8*3600);
    for(const auto* query:{"4pm to pst","4 PM in PST","unix 4pm to pst"}){
        const auto result=convert_timestamp(query,winter);
        check(result.status==CalcStatus::value && result.text.startsWith(pacific.time().toString("h:mm AP")+" PST")
              && result.detail_on_hover && result.detail.contains("UTC-08:00"),query);
    }
    for(const auto& date:{winter,summer}){
        // 4 PM at fixed UTC-08:00 is midnight UTC the following day.
        const auto local=QDateTime(date.date().addDays(1),QTime(0,0),QTimeZone::UTC).toLocalTime();
        for(auto q:{"4pm pst","4 PM PST","unix 4pm PST","4pm PST to local","16:00 pst","16 PST"}){
            const auto result=convert_timestamp(q,date);
            const auto format=QString(q).startsWith("16")?"HH:mm":"h:mm AP";
            check(result.status==CalcStatus::value && result.text.startsWith(local.time().toString(format)+" ")
                  && !result.text.contains("Local") && result.detail.startsWith("PST (UTC-08:00) to "),q);
        }
    }
    if(QTimeZone::systemTimeZoneId()=="America/New_York"){
        check(convert_timestamp("4pm pst",winter).text=="7:00 PM EST","local winter abbreviation");
        check(convert_timestamp("4pm pst",summer).text=="8:00 PM EDT","local summer abbreviation");
        value("2026-11-01 05:30 UTC","01:30 EDT");
        value("2026-11-01 06:30 UTC","01:30 EST");
    }
    for(auto q:{"16 to pst","16 in PST","unix 16 to PST"}){
        for(const auto& date:{winter,summer}){
            const auto result=convert_timestamp(q,date);
            const auto explicitTime=convert_timestamp("16:00 to PST",date);
            check(result.status==CalcStatus::value && result.text==explicitTime.text && result.detail==explicitTime.detail,q);
        }
    }
    value("16 UTC to PST","08:00 PST");
    value("00 UTC to PST","16:00 PST (previous day)");
    value("9 PST to EST","12:00 EST");
    value("23 PST to UTC","07:00 UTC (next day)");
    value("unix 16 to utc","1970-01-01T00:00:16Z");
    check(convert_timestamp("24 to PST").status==CalcStatus::error,"bare hours limited to 0–23");
    for(auto q:{"16 EST to PTS","16 PTS to EST","9999-12-31 23:45 UTC-12 to UTC+14","0001-01-01 00:15 UTC+14 to UTC-12"})
        check(convert_timestamp(q,winter).status==CalcStatus::error,q);
    for(auto q:{"16","16 +2","16 -2","16 pt","1 pt to ml","1 l to pt","16 kg to lbs","16 in to cm","16 usd to eur","1 year to days","16 to unknown"})
        check(convert_timestamp(q,winter).status==CalcStatus::none,q);
    value("4pm EST to PST","1:00 PM PST");
    value("16:15 UTC to PST","08:15 PST");
    value("12am UTC to PST","4:00 PM PST (previous day)");
    value("12 pm pst to utc","8:00 PM UTC");
    value("11:45 PM PST to JST","4:45 PM JST (next day)");
    value("22:45:12 UTC to UTC+05:30","04:15:12 UTC+05:30 (next day)");
    value("04:30 UTC+0545 to UTC","22:45 UTC (previous day)");
    check(convert_timestamp("16:00 UTC to PT",winter).text=="08:00 PT","Pacific winter offset");
    check(convert_timestamp("16:00 UTC to PT",summer).text=="09:00 PT","Pacific summer offset");
    check(convert_timestamp("16:00 UTC to PST",summer).text=="08:00 PST","fixed PST in summer");
    check(convert_timestamp("2026-07-15 4pm New York to London",winter).text=="9:00 PM London","date-specific city conversion");
    check(convert_timestamp("16:00 america/new_york to UTC",summer).text=="20:00 UTC","IANA ID");
    check(convert_timestamp("now to PST",winter).text=="04:00 PST","now in a chosen zone");
    check(convert_timestamp("now PST",winter).text=="04:00 PST","now still displays the requested zone");
    check(convert_timestamp("2026-03-08 2:30am ET",winter).status==CalcStatus::error,"shorthand validates source zone daylight saving gap");
    for(auto q:{"13pm to pst","24:00 to est","4pm to UTC+15","4pm unknown to PST","4pm to unknown",
                "2026-03-08 2:30am ET to UTC","2026-11-01 1:30am ET to UTC"})
        check(convert_timestamp(q,winter).status==CalcStatus::error,q);
    for(auto q:{"01:30","01:30:45 to s","01:30 to min","16:00 to hms","1h to ms","4pm meeting notes","4 usd to eur"})
        check(convert_timestamp(q,winter).status==CalcStatus::none,q);
    value("1700000000 to date","2023-11-14T22:13:20Z");
    value("unix 1700000000123","2023-11-14T22:13:20.123Z");
    value("unix 1000ms","1970-01-01T00:00:01Z");
    value("unix -1","1969-12-31T23:59:59Z");
    value("unix -1ms","1969-12-31T23:59:59.999Z");
    value("unix -1ms to unix","-1");
    value("unix -999ms to epoch","-1");
    value("unix -1000ms to timestamp","-1");
    value("unix -1001ms to unix","-2");
    value("unix -1001ms to unix ms","-1001");
    value("unix 999ms to unix","0");
    value("1969-12-31T23:59:59.999Z to unix","-1");
    value("1969-12-31T23:59:59.999Z to unix ms","-1");
    value("1970-01-01T00:59:58.999+01:00 to unix","-2");
    check(convert_timestamp("now to unix",QDateTime::fromMSecsSinceEpoch(-1,QTimeZone::UTC)).text=="-1","negative now floors to seconds");
    value("1970-01-01 to unix","0");
    value("2026-10-06 to local",QDateTime(QDate(2026,10,6),QTime(0,0),QTimeZone::UTC).toLocalTime().toString(Qt::ISODateWithMs));
    value("1970-01-01T01:00:00+01:00 to utc","1970-01-01T00:00:00.000Z");
    check(convert_timestamp("notepad to local").status==CalcStatus::none,"non-date search stays untouched");
    value("1970-01-01T01:00:00+01:00 to unix","0");
    value("1970-01-01T00:00:00.123Z to unix ms","123");
    value("unix 2000-02-29","951782400");
    value("1970-01-01 00:00:01 to unix","1");
    value("unix 253402300799s","9999-12-31T23:59:59Z");
    value("unix -62135596800s","0001-01-01T00:00:00Z");
    const auto now=QDateTime::fromMSecsSinceEpoch(1700000000123LL,QTimeZone::UTC);
    check(convert_timestamp("now to unix",now).text=="1700000000","deterministic now seconds");
    check(convert_timestamp("now to unix ms",now).text=="1700000000123","deterministic now milliseconds");
    const auto local=convert_timestamp("1700000000 to local");
    check(local.status==CalcStatus::value && local.detail=="Local time" && QDateTime::fromString(local.text,Qt::ISODate).toSecsSinceEpoch()==1700000000LL,"local time preserves instant");
    for(auto query:{"unix 2023-02-29","unix 99999999999999999999999","unix 253402300800s","unix 1.5","unix bad"})check(convert_timestamp(query).status==CalcStatus::error,query);
    check(convert_timestamp("unix").status==CalcStatus::incomplete,"prefix prompts for input");
    for(auto query:{"1700000000","2+2","2gb to mb","5 btc to usd","notepad"})check(convert_timestamp(query).status==CalcStatus::none,"ordinary queries untouched");
    return failed?1:0;
}
