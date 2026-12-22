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
