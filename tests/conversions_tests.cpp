#include "conversions.hpp"
#include <cmath>
#include <iostream>
#include <string>

int main() {
    int failures = 0;
    auto check = [&](bool ok, const wchar_t* query) {
        if (!ok) { std::wcerr << L"FAIL: " << query << L'\n'; ++failures; }
    };
    auto value = [&](const wchar_t* query, double expected, const wchar_t* text) {
        auto result = palette::convert_units(query);
        check(result.status == palette::CalcStatus::value && std::abs(result.value - expected) < 1e-7 && result.text == text, query);
    };
    value(L"1 year to days",365.2425,L"365.2425 d");
    for(auto q:{L"1½ decades 1 ns to ns",L"1 1/2 decades 1 ns to ns",L"1.5 decades 1 ns to ns"})
        value(q,473354280000000001.,L"473354280000000001 ns");
    value(L"1/3 min 1 fs to fs",20000000000000001.,L"20000000000000001 fs");
    value(L"1 year 1/2 ns to ns",31556952000000000.,L"31556952000000000.5 ns");
    const auto week=palette::convert_units(L"1 week 1 ns to days");
    check(week.text.starts_with(L"7.00000000000001157") && week.detail.find(L"Approximate")!=week.detail.npos,L"recurring result keeps nanosecond");
    value(L"1 second to attoseconds",1e18,L"1000000000000000000 as");
    value(L"1 as to fs",.001,L"0.001 fs");
    value(L"1 leap year to hours",8784,L"8784 h");
    value(L"1 common year to days",365,L"365 d");
    value(L"1 365-day year to hours",8760,L"8760 h");
    value(L"3661 seconds to hms",3661,L"01:01:01");
    value(L"01:30:45",5445,L"5445 s");
    value(L"01:30 to min",90,L"90 min");
    value(L"-01:30:45.125 to ms",-5445125,L"-5445125 ms");
    value(L"90061.125s to hh:mm:ss",90061.125,L"25:01:01.125");
    value(L"1 ns to hms",1e-9,L"00:00:00.000000001");
    for(auto q:{L"01:60:00",L"1:00:60 to s",L"2 kg to hms"})
        check(palette::convert_units(q).status==palette::CalcStatus::error,q);
    value(L"1 decade to months",120,L"120 mo");
    value(L"1 millennium to centuries",10,L"10 centuries");
    value(L"2 quarters to months",6,L"6 mo");
    value(L"1 fortnight to weeks",2,L"2 wk");
    value(L"1 yr 6 mo to months",18,L"18 mo");
    value(L"1s 2ms 3us 4ns to ns",1002003004,L"1002003004 ns");
    value(L"1 millisecond to microseconds",1000,L"1000 µs");
    value(L"1 μs to ps",1000000,L"1000000 ps");
    value(L"1 picosecond to femtoseconds",1000,L"1000 fs");
    value(L"1 ns to s",1e-9,L"0.000000001 s");
    check(palette::convert_units(L"1e400 s to ms").text==L"1"+std::wstring(403,L'0')+L" ms",L"very large duration");
    check(palette::convert_units(L"1e-400 s to ms").text==L"0."+std::wstring(396,L'0')+L"1 ms",L"very small duration");
    value(L"1 decade 1 ns to ns",315569520000000001.,L"315569520000000001 ns");
    value(L"1 year to fs",3.1556952e22,L"31556952000000000000000 fs");
    value(L"9007199254740993 B to B",9007199254740992.,L"9007199254740993 B");
    value(L"1 Gib to MiB",128,L"128 MiB");
    value(L"1 GiB to Mib",8192,L"8192 Mibit");
    value(L"1 Kib to B",128,L"128 B");
    value(L"1 Tib to GiB",128,L"128 GiB");
    value(L"1 TiB 1 bit to B",1099511627776.125,L"1099511627776.125 B");
    value(L"1099511627776.125 B to B",1099511627776.125,L"1099511627776.125 B");
    value(L"1.000000000001 TB to B",1000000000001.,L"1000000000001 B");
    value(L"1 cubic meter to L",1000,L"1000 L");
    value(L"1 square kilometer to m²",1000000,L"1000000 m²");
    value(L"1 kilometer per hour to mph",.621371192237,L"0.621371192237 mph");
    value(L"1 meter per second to mph",2.23693629205,L"2.23693629205 mph");
    value(L"1m30s to s",90,L"90 s");
    value(L"1m30cm to cm",130,L"130 cm");
    value(L"6ft2 to cm",187.96,L"187.96 cm");
    value(L"6ft2 to in²",864,L"864 in²");
    value(L"5′11½″ to cm",181.61,L"181.61 cm");
    value(L"½ in to mm",12.7,L"12.7 mm");
    value(L"1⁄2 in to mm",12.7,L"12.7 mm");
    value(L"1¼ kg to g",1250,L"1250 g");
    value(L"¾ cup to tbsp",12,L"12 US tbsp");
    value(L"1 m^2 to ft^2",10.7639104167,L"10.7639104167 ft²");
    value(L"1 m^3 to cm^3",1000000,L"1000000 mL");
    value(L"180 cm to ftin", 180 / 2.54, L"5 ft 10.87 in");
    value(L"5'11\" to cm", 180.34, L"180.34 cm");
    value(L"5 ft 11 in to cm", 180.34, L"180.34 cm");
    value(L"72 in to feet and inches", 72, L"6 ft 0 in");
    value(L"2gb to mb", 2000, L"2000 MB");
    value(L"2 GiB to MiB", 2048, L"2048 MiB");
    value(L"2 MB/s", 16, L"16 Mbps");
    value(L"2 mb/s", .25, L"0.25 MB/s");
    value(L"2 mbps", .25, L"0.25 MB/s");
    value(L"2 MBps", 16, L"16 Mbps");
    value(L"2 Mbps to MBps", .25, L"0.25 MB/s");
    value(L"32 F to C", 0, L"0 C");
    value(L"1 hour in min", 60, L"60 min");
    value(L"1 km -> m", 1000, L"1000 m");
    value(L"1 kg as g", 1000, L"1000 g");
    value(L"1e-15 m to cm", 1e-13, L"1e-13 cm");
    value(L"-5 ft 11 in to cm", -180.34, L"-180.34 cm");
    value(L"2 GB/s to Mbps", 16000, L"16000 Mbps");
    value(L"2 GiB to MB", 2147.483648, L"2147.483648 MB");
    value(L"71.99999 in to ftin", 71.99999, L"6 ft 0 in");
    value(L"10 km",6.21371192237,L"6.21371192237 mi");
    value(L"1 mile",1.609344,L"1.609344 km");
    value(L"0.1 mm",0.00393700787402,L"0.00393700787402 in");
    value(L"5′11″ to cm",180.34,L"180.34 cm");
    value(L"5’11” to cm",180.34,L"180.34 cm");
    value(L"1/2 in to mm",12.7,L"12.7 mm");
    value(L"-1 1/2 in to mm",-38.1,L"-38.1 mm");
    value(L"1m→cm",100,L"100 cm");
    value(L"kg to lbs",2.20462262,L"2.20462262185 lb");
    value(L"100 mg to g",0.1,L"0.1 g");
    value(L"2 lbs 4 oz to g",1020.5828325,L"1020.5828325 g");
    value(L"1h30m to min",90,L"90 min");
    value(L"-1h 30m to minutes",-90,L"-90 min");
    value(L"1 hour 30 minutes to seconds",5400,L"5400 s");
    value(L"1 week to hours",168,L"168 h");
    value(L"90 mins to hours",1.5,L"1.5 h");
    value(L"2 hrs to min",120,L"120 min");
    value(L"60 mph to km/h",96.56064,L"96.56064 km/h");
    value(L"1 m/s to km/h",3.6,L"3.6 km/h");
    value(L"100 sqft to m²",9.290304,L"9.290304 m²");
    value(L"1 m² to ft2",10.7639104167,L"10.7639104167 ft²");
    value(L"1 gallon to liters",3.785411784,L"3.785411784 L");
    value(L"1 imperial gallon to L",4.54609,L"4.54609 L");
    value(L"1 cup to ml",236.5882365,L"236.5882365 mL");
    value(L"1 metric cup to ml",250,L"250 mL");
    value(L"1 MiB/s to MB/s",1.048576,L"1.048576 MB/s");
    value(L"1 GiB/s to Mbps",8589.934592,L"8589.934592 Mbps");
    value(L"1 byte to bits",8,L"8 bits");
    value(L"1 TiB to B",1099511627776.,L"1099511627776 B");
    value(L"1000000000001 B to B",1000000000001.,L"1000000000001 B");
    check(palette::convert_units(L"0.00001 in to ftin").text!=L"0 ft 0 in",L"tiny nonzero measurement");
    check(!palette::convert_units(L"1 kg to").detail.empty(),L"missing destination offers a suggestion");
    for(auto q:{L"1/0 in to mm",L"1h 30kg to min",L"1e-320 cm to km",L"-1 K to C"})
        check(palette::convert_units(q).status==palette::CalcStatus::error,q);
    for(auto q:{L"usd to yen",L"100 US dollars to Korean won",L"pounds to USD",L"1/2",L"1+2",L"1e3",L"cm"})
        check(palette::convert_units(q).status==palette::CalcStatus::none,q);
    for (auto query : {L"calculator", L"2+3", L"123", L"7zip"})
        check(palette::convert_units(query).status == palette::CalcStatus::none, query);
    for (auto query : {L"2 cm to", L"2 cm to fti", L"2 cm t"})
        check(palette::convert_units(query).status == palette::CalcStatus::incomplete, query);
    for (auto query : {L"2 cm to kg", L"1e309 cm to m", L"2 cm to nonsense", L"5ftin", L"5 ftin to cm"})
        check(palette::convert_units(query).status == palette::CalcStatus::error, query);
    check(palette::convert_units(std::wstring(513, L'1')).status == palette::CalcStatus::none, L"bounded input");
    return failures ? 1 : 0;
}
