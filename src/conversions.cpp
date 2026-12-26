#include "conversions.hpp"
#include "exact_decimal.hpp"
#include "fractions.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <vector>

namespace palette {
namespace {
enum class Dimension { length, mass, temperature, time, storage, rate, speed, area, volume };
constexpr double year_seconds=365.2425*86400;
constexpr double month_seconds=year_seconds/12;
struct Unit { std::wstring alias, label; Dimension dimension; double scale, offset = 0; bool mixed = false; };
std::wstring lower(std::wstring_view s) {
    std::wstring r(s);
    for (auto& c : r) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
    return r;
}
std::wstring_view trim(std::wstring_view s) {
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t')) s.remove_suffix(1);
    return s;
}
const std::vector<Unit>& units() {
    static const auto table = [] {
        std::vector<Unit> v;
        auto add = [&](std::wstring_view aliases, const wchar_t* label, Dimension d, double scale, double offset = 0, bool mixed = false) {
            while (!aliases.empty()) {
                auto end = aliases.find(L'|');
                v.push_back({std::wstring(aliases.substr(0, end)), label, d, scale, offset, mixed});
                if (end == aliases.npos) break;
                aliases.remove_prefix(end + 1);
            }
        };
        add(L"mm|millimeter|millimeters|millimetre|millimetres", L"mm", Dimension::length, .001);
        add(L"cm|centimeter|centimeters|centimetre|centimetres", L"cm", Dimension::length, .01);
        add(L"m|meter|meters|metre|metres", L"m", Dimension::length, 1);
        add(L"km|kilometer|kilometers|kilometre|kilometres", L"km", Dimension::length, 1000);
        add(L"in|inch|inches|\"", L"in", Dimension::length, .0254);
        add(L"ft|foot|feet|'", L"ft", Dimension::length, .3048);
        add(L"yd|yard|yards", L"yd", Dimension::length, .9144);
        add(L"mi|mile|miles", L"mi", Dimension::length, 1609.344);
        add(L"ftin|feet and inches|ft+in", L"ftin", Dimension::length, .0254, 0, true);
        add(L"mph|mi/h|miles per hour|mile per hour", L"mph", Dimension::speed, .44704);
        add(L"km/h|kmh|kph|kilometer per hour|kilometre per hour|kilometers per hour|kilometres per hour", L"km/h", Dimension::speed, 1.0/3.6);
        add(L"m/s|mps|meter per second|metre per second|meters per second|metres per second", L"m/s", Dimension::speed, 1);
        add(L"ft/s|fps|foot per second|feet per second", L"ft/s", Dimension::speed, .3048);
        add(L"kn|kt|kts|knot|knots", L"kn", Dimension::speed, 1852.0/3600);
        add(L"mm²|mm2|sqmm|sq mm|square millimeter|square millimetre|square millimeters|square millimetres", L"mm²", Dimension::area, 1e-6);
        add(L"cm²|cm2|sqcm|sq cm|square centimeter|square centimetre|square centimeters|square centimetres", L"cm²", Dimension::area, 1e-4);
        add(L"m²|m2|sqm|sq m|square meter|square meters|square metre|square metres", L"m²", Dimension::area, 1);
        add(L"km²|km2|sqkm|sq km|square kilometer|square kilometre|square kilometers|square kilometres", L"km²", Dimension::area, 1e6);
        add(L"in²|in2|sqin|sq in|square inch|square inches", L"in²", Dimension::area, .00064516);
        add(L"ft²|ft2|sqft|sq ft|square foot|square feet", L"ft²", Dimension::area, .09290304);
        add(L"yd²|yd2|sqyd|sq yd|square yard|square yards", L"yd²", Dimension::area, .83612736);
        add(L"mi²|mi2|sqmi|sq mi|square mile|square miles", L"mi²", Dimension::area, 2589988.110336);
        add(L"acre|acres|ac", L"acres", Dimension::area, 4046.8564224);
        add(L"ha|hectare|hectares", L"ha", Dimension::area, 10000);
        add(L"ml|milliliter|milliliters|millilitre|millilitres|cm³|cm3|cc|cubic centimeter|cubic centimeters|cubic centimetre|cubic centimetres", L"mL", Dimension::volume, .001);
        add(L"l|liter|liters|litre|litres", L"L", Dimension::volume, 1);
        add(L"m³|m3|cubic meter|cubic metre|cubic meters|cubic metres", L"m³", Dimension::volume, 1000);
        add(L"ft³|ft3|cubic feet|cubic foot", L"ft³", Dimension::volume, 28.316846592);
        constexpr double gallon=3.785411784;
        add(L"gal|gallon|gallons|us gal|us gallon|us gallons", L"US gal", Dimension::volume, gallon);
        add(L"imperial gal|uk gal|imp gal|uk gallon|uk gallons|imperial gallon|imperial gallons", L"UK gal", Dimension::volume, 4.54609);
        add(L"qt|quart|quarts|us qt|us quart|us quarts", L"US qt", Dimension::volume, gallon/4);
        add(L"pt|pint|pints|us pt|us pint|us pints", L"US pt", Dimension::volume, gallon/8);
        add(L"cup|cups|us cup|us cups", L"US cup", Dimension::volume, gallon/16);
        add(L"metric cup|metric cups", L"metric cup", Dimension::volume, .25);
        add(L"imperial cup|imperial cups|uk cup|uk cups", L"UK cup", Dimension::volume, 4.54609/16);
        add(L"fl oz|floz|fluid ounce|fluid ounces|us fl oz", L"US fl oz", Dimension::volume, gallon/128);
        add(L"tbsp|tablespoon|tablespoons|us tbsp", L"US tbsp", Dimension::volume, gallon/256);
        add(L"tsp|teaspoon|teaspoons|us tsp", L"US tsp", Dimension::volume, gallon/768);
        add(L"mg|milligram|milligrams", L"mg", Dimension::mass, .000001);
        add(L"mcg|µg|μg|microgram|micrograms", L"µg", Dimension::mass, 1e-9);
        add(L"st|stone|stones", L"st", Dimension::mass, 6.35029318);
        add(L"tonne|tonnes|metric ton|metric tons", L"tonne", Dimension::mass, 1000);
        add(L"ton|tons|short ton|short tons|us ton|us tons", L"US ton", Dimension::mass, 907.18474);
        add(L"g|gram|grams", L"g", Dimension::mass, .001);
        add(L"kg|kilogram|kilograms", L"kg", Dimension::mass, 1);
        add(L"lb|lbs|pound|pounds", L"lb", Dimension::mass, .45359237);
        add(L"oz|ounce|ounces", L"oz", Dimension::mass, .028349523125);
        add(L"c|celsius|°c|deg c", L"C", Dimension::temperature, 1, 273.15);
        add(L"f|fahrenheit|°f|deg f", L"F", Dimension::temperature, 5.0 / 9, 255.37222222222222);
        add(L"k|kelvin", L"K", Dimension::temperature, 1);
        add(L"as|asec|attosecond|attoseconds", L"as", Dimension::time, 1e-18);
        add(L"fs|fsec|femtosecond|femtoseconds", L"fs", Dimension::time, 1e-15);
        add(L"hms|hh:mm:ss|hours minutes seconds", L"hms", Dimension::time, 1);
        add(L"ps|psec|psecs|picosecond|picoseconds", L"ps", Dimension::time, 1e-12);
        add(L"ns|nsec|nsecs|nanosecond|nanoseconds|nanos", L"ns", Dimension::time, 1e-9);
        add(L"us|µs|μs|usec|usecs|µsec|μsec|microsec|microsecs|microsecond|microseconds|micros", L"µs", Dimension::time, 1e-6);
        add(L"ms|msec|msecs|millisec|millisecs|millisecond|milliseconds|millis", L"ms", Dimension::time, .001);
        add(L"s|sec|secs|second|seconds", L"s", Dimension::time, 1);
        add(L"min|mins|minute|minutes", L"min", Dimension::time, 60);
        add(L"h|hr|hrs|hour|hours", L"h", Dimension::time, 3600);
        add(L"d|day|days", L"d", Dimension::time, 86400);
        add(L"w|wk|wks|week|weeks", L"wk", Dimension::time, 604800);
        add(L"fortnight|fortnights", L"fortnights", Dimension::time, 1209600);
        add(L"mo|mos|mth|mths|month|months", L"mo", Dimension::time, month_seconds);
        add(L"qtr|qtrs|quarter|quarters", L"qtr", Dimension::time, year_seconds/4);
        add(L"y|yr|yrs|year|years", L"yr", Dimension::time, year_seconds);
        add(L"common year|common years|365-day year|365-day years|365 day year|365 day years|non-leap year|non-leap years", L"common years", Dimension::time, 365*86400.);
        add(L"leap year|leap years|366-day year|366-day years|366 day year|366 day years", L"leap years", Dimension::time, 366*86400.);
        add(L"decade|decades", L"decades", Dimension::time, year_seconds*10);
        add(L"century|centuries", L"centuries", Dimension::time, year_seconds*100);
        add(L"millennium|millennia|millenniums", L"millennia", Dimension::time, year_seconds*1000);
        add(L"b|byte|bytes", L"B", Dimension::storage, 1);
        add(L"kb|kilobyte|kilobytes", L"KB", Dimension::storage, 1e3);
        add(L"mb|megabyte|megabytes", L"MB", Dimension::storage, 1e6);
        add(L"gb|gigabyte|gigabytes", L"GB", Dimension::storage, 1e9);
        add(L"tb|terabyte|terabytes", L"TB", Dimension::storage, 1e12);
        add(L"bit|bits", L"bits", Dimension::storage, .125);
        add(L"kbit|kilobit|kilobits", L"kbit", Dimension::storage, 125);
        add(L"mbit|megabit|megabits", L"Mbit", Dimension::storage, 125000);
        add(L"gbit|gigabit|gigabits", L"Gbit", Dimension::storage, 125000000);
        add(L"tbit|terabit|terabits", L"Tbit", Dimension::storage, 125000000000.0);
        add(L"kib|kibibyte|kibibytes", L"KiB", Dimension::storage, 1024);
        add(L"mib|mebibyte|mebibytes", L"MiB", Dimension::storage, 1048576);
        add(L"gib|gibibyte|gibibytes", L"GiB", Dimension::storage, 1073741824);
        add(L"tib|tebibyte|tebibytes", L"TiB", Dimension::storage, 1099511627776.0);
        add(L"kibit|kibits|kibibit|kibibits", L"Kibit", Dimension::storage, 128);
        add(L"mibit|mibits|mebibit|mebibits", L"Mibit", Dimension::storage, 131072);
        add(L"gibit|gibits|gibibit|gibibits", L"Gibit", Dimension::storage, 134217728);
        add(L"tibit|tibits|tebibit|tebibits", L"Tibit", Dimension::storage, 137438953472.);
        for (auto [prefix, scale] : {std::pair{L"", 1.0}, {L"k", 1e3}, {L"m", 1e6}, {L"g", 1e9}, {L"t", 1e12},
                                    {L"ki",1024.0},{L"mi",1048576.0},{L"gi",1073741824.0},{L"ti",1099511627776.0}}) {
            std::wstring p(prefix), display = p;
            if (!display.empty()) display[0] -= L'a' - L'A';
            add(p + L"bps|" + p + L"b/s", (display + L"bps").c_str(), Dimension::rate, scale);
        }
        return v;
    }();
    return table;
}
bool lookup(std::wstring_view token, Unit& out) {
    auto folded = lower(trim(token));
    if(folded==L"ft in" || folded==L"ft and in" || folded==L"feet inches")folded=L"ftin";
    if(token==L"Gb" || token==L"Mb" || token==L"Kb" || token==L"Tb" ||
       token==L"Kib" || token==L"Mib" || token==L"Gib" || token==L"Tib")folded+=L"it";
    for (const auto& u : units()) if (folded == u.alias) {
        out = u;
        if (u.dimension == Dimension::rate && token.find(L'B') != token.npos) {
            out.scale *= 8;
            out.label = out.label.substr(0, out.label.size() - 3) + L"B/s";
        }
        return true;
    }
    return false;
}
bool number(std::wstring_view& s, double& value) {
    s = trim(s);
    std::size_t end = 0;
    if (end < s.size() && (s[end] == L'+' || s[end] == L'-')) ++end;
    if(end==s.size() || (s[end]!=L'.' && (s[end]<L'0' || s[end]>L'9')))return false;
    while (end < s.size() && ((s[end] >= L'0' && s[end] <= L'9') || s[end] == L'.')) ++end;
    if (end < s.size() && (s[end] == L'e' || s[end] == L'E')) {
        ++end;
        if (end < s.size() && (s[end] == L'+' || s[end] == L'-')) ++end;
        while (end < s.size() && s[end] >= L'0' && s[end] <= L'9') ++end;
    }
    if (!end) return false;
    std::string ascii;
    for (auto c : s.substr(0, end)) ascii.push_back(static_cast<char>(c));
    auto begin = ascii.data();
    if (*begin == '+') ++begin;
    auto result = std::from_chars(begin, ascii.data() + ascii.size(), value);
    s.remove_prefix(end);
    if (result.ptr != ascii.data() + ascii.size()) { value = NAN; return true; }
    if (result.ec == std::errc::result_out_of_range) {
        // The decimal token can still be used by the time and storage paths.
        value=ascii.front()=='-' ? -INFINITY : INFINITY;
    } else if (result.ec != std::errc{}) value=NAN;
    return true;
}
bool consume_unit(std::wstring_view& s, Unit& unit) {
    s = trim(s);
    const auto folded=lower(s);
    std::size_t best = 0;
    for (const auto& u : units()) {
        const auto n = u.alias.size();
        if (n <= best || !folded.starts_with(u.alias)) continue;
        if(n<s.size() && u.alias.back()>=L'0' && u.alias.back()<=L'9' && s[n]>=L'0' && s[n]<=L'9')continue;
        if (n < s.size() && ((s[n] >= L'a' && s[n] <= L'z') || (s[n] >= L'A' && s[n] <= L'Z') || s[n] == L'/')) continue;
        best = n;
    }
    if (!best || !lookup(s.substr(0, best), unit)) return false;
    s = trim(s.substr(best));
    return true;
}
std::wstring format(double n) {
    if (n == 0) n = 0; // Suppress negative zero without discarding tiny conversions.
    std::wostringstream stream;
    stream.imbue(std::locale::classic());
    if(std::abs(n)>=0x1p53)stream<<std::setprecision(17);
    else if(std::trunc(n)==n)stream<<std::fixed<<std::setprecision(0);
    else stream<<std::setprecision(12);
    stream << n;
    return stream.str();
}
CalcResult fail(CalcStatus status, const wchar_t* message) { return {status, 0, message}; }

// Parse simple and mixed fractions without consuming ordinary calculator input.
bool amount(std::wstring_view& s,double& value){
    if(!number(s,value))return false;
    auto rest=trim(s);
    double numerator=value;
    const bool mixed=rest.size()<s.size() && !rest.empty() && rest.front()>=L'0' && rest.front()<=L'9';
    if(mixed && !number(rest,numerator))return true;
    rest=trim(rest);
    if(!rest.starts_with(L"/"))return true;
    rest.remove_prefix(1);
    double denominator=0;
    if(!number(rest,denominator))return true;
    s=rest;
    if(!(denominator>0) || !std::isfinite(denominator))value=NAN;
    else if(mixed)value=std::copysign(std::abs(value)+numerator/denominator,value);
    else value=numerator/denominator;
    return true;
}

// The amount parser has validated the token. Preserve the denominator until
// after scaling so 1/3 minute can resolve to exactly 20 seconds.
DecimalRatio exact_amount(std::wstring_view token){
    const auto slash=token.find(L'/');
    if(slash==token.npos)return {ExactDecimal::parse(token)};
    auto left=trim(token.substr(0,slash));
    const auto denominator=ExactDecimal::parse(trim(token.substr(slash+1)));
    const auto space=left.find_first_of(L" \t");
    if(space==left.npos)return {ExactDecimal::parse(left),denominator};
    auto whole=ExactDecimal::parse(left.substr(0,space));
    auto part=ExactDecimal::parse(trim(left.substr(space)));
    return {whole*denominator+(left.starts_with(L'-') ? -part : part),denominator};
}

// Interpret HH:MM[:SS.fraction] as elapsed time. Hours can exceed 23.
bool expand_clock(std::wstring& query){
    auto token=trim(query);
    const bool negative=token.starts_with(L'-');
    if(negative || token.starts_with(L'+'))token.remove_prefix(1);
    const auto colon=token.find_first_not_of(L"0123456789");
    if(!colon || colon==token.npos || token[colon]!=L':')return true;
    const auto hours=ExactDecimal::parse(token.substr(0,colon));
    token.remove_prefix(colon+1);
    auto field=[&](int& value){
        if(token.size()<2 || token[0]<L'0' || token[0]>L'5' || token[1]<L'0' || token[1]>L'9')return false;
        value=(token[0]-L'0')*10+token[1]-L'0';
        token.remove_prefix(2);
        return true;
    };
    int minutes=0,seconds=0;
    if(!field(minutes))return false;
    std::wstring fraction;
    if(token.starts_with(L':')){
        token.remove_prefix(1);
        if(!field(seconds))return false;
        if(token.starts_with(L'.')){
            const auto end=token.find_first_not_of(L"0123456789",1);
            fraction=token.substr(0,end);
            if(fraction.size()==1)return false;
            token.remove_prefix(fraction.size());
        }
    }
    if(!token.empty() && token.find_first_of(L" \t=→-")!=0)return false;
    auto total=hours*ExactDecimal::from_double(3600)+ExactDecimal::from_double(minutes*60+seconds);
    query=(negative ? L"-" : L"")+total.text()+fraction+L" s"+(token.empty()?L" to s":std::wstring(token));
    return true;
}

std::wstring clock_text(ExactDecimal seconds){
    const bool negative=seconds.negative();
    if(negative)seconds=-seconds;
    const auto hour=ExactDecimal::from_double(3600), minute=ExactDecimal::from_double(60);
    const auto remainder=*seconds.divide(hour,true);
    const auto tail=*remainder.divide(minute,true);
    const auto hours=*(seconds+(-remainder)).divide(hour);
    const auto minutes=*(remainder+(-tail)).divide(minute);
    auto padded=[](const ExactDecimal& n){
        auto s=n.text();
        if(s.size()==1 || s[1]==L'.')s.insert(0,1,L'0');
        return s;
    };
    return (negative?L"-":L"")+padded(hours)+L":"+padded(minutes)+L":"+padded(tail);
}

bool calendar_average(const Unit& unit){
    return unit.dimension==Dimension::time && unit.scale>=month_seconds &&
           unit.label!=L"common years" && unit.label!=L"leap years";
}

std::wstring default_unit(const Unit& source,double input){
    const auto& label=source.label;
    switch(source.dimension){
    case Dimension::length:
        if(label==L"km")return L"mi";
        if(label==L"mi")return L"km";
        if(label==L"yd")return L"m";
        if(label==L"ft" || label==L"in")return L"cm";
        if(label==L"mm" || std::abs(input*source.scale)<1)return L"in";
        return L"ftin";
    case Dimension::mass:
        if(label==L"mg" || label==L"µg" || label==L"oz")return L"g";
        return label==L"kg" ? L"lb" : L"kg";
    case Dimension::temperature:return label==L"C"?L"F":L"C";
    case Dimension::time:
        if(source.scale>=10*year_seconds)return L"yr";
        if(source.scale>=month_seconds)return L"d";
        return label==L"s"?L"min":L"s";
    case Dimension::storage:
        if(label.ends_with(L"bit") || label==L"bits")return L"B";
        return label==L"GB"?L"MB":label==L"GiB"?L"MiB":L"GB";
    case Dimension::rate:return label.find(L'B')==label.npos?L"MB/s":L"Mbps";
    case Dimension::speed:return label==L"km/h"?L"mph":L"km/h";
    case Dimension::area:return label==L"m²"?L"ft²":L"m²";
    case Dimension::volume:
        if(label==L"L")return L"US gal";
        if(label==L"mL")return L"US fl oz";
        return source.scale<1 ? L"mL" : L"L";
    }
    return {};
}
}

CalcResult convert_units(std::wstring_view query) try {
    if (query.size() > 512) return {};
    std::wstring normalized;
    for(std::size_t i=0;i<query.size();++i){
        const auto c=query[i];
        if(const auto fraction=vulgar_fraction(c);!fraction.empty()){
            if(i && query[i-1]>=L'0' && query[i-1]<=L'9')normalized+=L' ';
            normalized+=fraction;
        }else if(c==L'^' && i+1<query.size() && (query[i+1]==L'2' || query[i+1]==L'3')){
            normalized+=query[++i]==L'2' ? L'²' : L'³';
        }else normalized+=c;
    }
    for(auto& c:normalized){
        if(c==L'′' || c==L'’' || c==L'‘')c=L'\'';
        if(c==L'″' || c==L'”' || c==L'“')c=L'"';
        if(c==L'−')c=L'-';
        if(c==L'⁄')c=L'/';
    }
    if(!expand_clock(normalized))return {CalcStatus::error,0,L"Invalid duration",L"Try 01:30:45 with minutes and seconds below 60"};
    auto remaining = trim(normalized);
    if(remaining.starts_with(L"365-day ") || remaining.starts_with(L"366-day ")){
        normalized=L"1 "+std::wstring(remaining);
        remaining=trim(normalized);
    }
    const auto initial=remaining;
    double input = 1;
    const bool explicit_amount=amount(remaining,input);
    const auto input_token=trim(initial.substr(0,initial.size()-remaining.size()));
    Unit source, target;
    if (!consume_unit(remaining, source)) return {};
    if(!explicit_amount && remaining.empty())return {};
    if(source.label==L"hms")return {CalcStatus::incomplete,0,L"Enter a duration",L"Try 01:30:45 to seconds"};
    if (source.mixed) return fail(CalcStatus::error, L"Use feet and inches, for example 5 ft 11 in");
    const bool scalable=source.dimension==Dimension::time || source.dimension==Dimension::storage || source.dimension==Dimension::rate;
    if (std::isnan(input) || (!std::isfinite(input) && (!scalable || input_token.find(L'/')!=input_token.npos)))
        return fail(CalcStatus::error,L"Invalid number");
    if(source.dimension==Dimension::temperature && input*source.scale+source.offset < -1e-12)
        return fail(CalcStatus::error,L"Temperature is below absolute zero");
    double extra=0;
    DecimalRatio exact_extra;
    bool uses_average=calendar_average(source);
    double previous=source.scale;
    while(explicit_amount && !remaining.empty() && (remaining.front()==L'.' || (remaining.front()>=L'0' && remaining.front()<=L'9'))){
        double part=0;
        Unit next;
        const auto before=remaining;
        if(!amount(remaining,part) || !std::isfinite(part))return fail(CalcStatus::error,L"Invalid number");
        const auto part_token=trim(before.substr(0,before.size()-remaining.size()));
        if(!consume_unit(remaining,next)){
            if(source.label==L"ft" && previous==source.scale)lookup(L"in",next);
            else return fail(CalcStatus::incomplete,L"Add a unit to the next measurement");
        }
        if(source.alias==L"m" && previous==source.scale && next.dimension==Dimension::time && next.scale<60){
            lookup(L"min",source);
            previous=source.scale;
        }
        if(source.dimension==Dimension::time && next.label==L"m")lookup(L"min",next);
        if(next.dimension!=source.dimension || next.scale>=previous || next.mixed ||
           source.dimension==Dimension::temperature)return fail(CalcStatus::error,L"Use smaller units of the same kind");
        extra+=part*next.scale;
        if(source.dimension==Dimension::time || source.dimension==Dimension::storage || source.dimension==Dimension::rate){
            exact_extra=exact_extra+exact_amount(part_token).scaled(ExactDecimal::from_double(next.scale));
            uses_average=uses_average || calendar_average(next);
        }
        previous=next.scale;
    }
    if (remaining.empty()) {
        if(!lookup(default_unit(source,input),target))return {};
    } else {
        bool separator = false;
        for (auto token : {L"->", L"→", L"=", L"to", L"in", L"as"}) {
            const std::wstring_view t(token);
            if (lower(remaining.substr(0, t.size())) == t && (t==L"→" || t==L"=" || t == L"->" || remaining.size() == t.size() || remaining[t.size()] == L' ' || remaining[t.size()] == L'\t')) {
                remaining = trim(remaining.substr(t.size())); separator = true; break;
            }
        }
        const auto example=L"Try "+source.label+L" to "+default_unit(source,input);
        if (!separator) {
            for (auto token : {L"to", L"in", L"as", L"->"})
                if (std::wstring_view(token).starts_with(lower(remaining)))
                    return {CalcStatus::incomplete,0,L"Finish the conversion",example};
            return {};
        }
        if (remaining.empty()) return {CalcStatus::incomplete,0,L"Choose a destination unit",example};
        if (!lookup(remaining, target)) {
            // Pound can also mean GBP. Leave non-unit destinations to Currency.
            if(source.alias==L"pound" || source.alias==L"pounds")return {};
            const auto partial=lower(remaining);
            for (const auto& u : units()) if (u.alias.starts_with(partial))
                return {CalcStatus::incomplete,0,L"Finish the destination unit",example};
            return {CalcStatus::error,0,L"Unknown destination unit",example};
        }
    }
    // A length destination disambiguates compact heights from square/cubic feet.
    if(explicit_amount && target.dimension==Dimension::length &&
       (source.alias==L"ft2" || source.alias==L"ft3") && extra==0){
        extra=(source.alias.back()-L'0')*.0254;
        lookup(L"ft",source);
    }
    if(source.dimension==Dimension::time && target.alias==L"m")lookup(L"min",target);
    if(source.alias==L"m" && target.dimension==Dimension::time && extra==0)lookup(L"min",source);
    if (source.dimension != target.dimension)
        return {CalcStatus::error,0,L"Incompatible units",L"Try "+source.label+L" to "+default_unit(source,input)};
    const bool storage=source.dimension==Dimension::storage || source.dimension==Dimension::rate;
    const bool duration=source.dimension==Dimension::time;
    std::wstring detail;
    if(uses_average || calendar_average(target))
        detail=L"Gregorian average · 365.2425 days per year";
    if(storage || duration){
        const auto amount_value=explicit_amount ? exact_amount(input_token) : DecimalRatio{ExactDecimal::one()};
        const auto total=amount_value.scaled(ExactDecimal::from_double(source.scale))
            + (std::signbit(input) ? -exact_extra : exact_extra);
        bool approximate=false;
        const auto divisor=total.denominator*ExactDecimal::from_double(target.scale);
        const auto converted=total.numerator.divide(divisor,false,&approximate);
        if(!converted)return fail(CalcStatus::error,L"Invalid number");
        if(approximate){
            if(!detail.empty())detail+=L" · ";
            detail+=L"Approximate result";
        }
        if(target.label==L"hms")
            return {CalcStatus::value,converted->approximate(),clock_text(*converted),detail};
        auto label=target.label;
        const auto text=converted->text();
        if(text==L"1" || text==L"-1"){
            if(label==L"centuries")label=L"century";
            else if(label==L"millennia")label=L"millennium";
            else if(label==L"decades" || label==L"fortnights" || label.ends_with(L" years"))label.pop_back();
        }
        return {CalcStatus::value,converted->approximate(),text+L" "+label,detail};
    }
    const double ratio=source.scale/target.scale;
    double result=input*ratio+std::copysign(extra/target.scale,input);
    if(source.dimension==Dimension::temperature && source.label!=target.label){
        result=(input*source.scale+source.offset-target.offset)/target.scale;
        if(std::abs(result)<1e-12)result=0;
    }
    if(!std::isfinite(result) || (source.dimension!=Dimension::temperature && input!=0 && result==0))
        return fail(CalcStatus::error,L"Conversion is out of range");
    if(std::abs(input)>=0x1p53 || std::abs(result)>=0x1p53){
        if(!detail.empty())detail+=L" · ";
        detail+=L"Approximate result";
    }
    if (target.mixed) {
        const double rounded = std::round(std::abs(result) * 100) / 100;
        if(rounded==0 && result!=0)return {CalcStatus::value,result,format(result)+L" in"};
        if (!std::isfinite(rounded)) return fail(CalcStatus::error, L"Conversion is out of range");
        const double feet = std::floor(rounded / 12);
        const double inches = std::round((rounded - feet * 12) * 100) / 100;
        return {CalcStatus::value, result, (result < 0 && rounded != 0 ? L"-" : L"") + format(feet) + L" ft " + format(inches) + L" in",detail};
    }
    if(source.label.starts_with(L"US ") || source.label.starts_with(L"UK ") || source.label==L"metric cup"){
        if(!detail.empty())detail+=L" · ";
        detail+=L"Using "+source.label;
    }
    return {CalcStatus::value, result, format(result) + L" " + target.label,detail};
} catch(const std::length_error&){
    return fail(CalcStatus::error,L"Conversion exceeds the 4,096-digit limit");
}
}
