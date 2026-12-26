#include "number_format.hpp"
#include "core.hpp"
#include <iostream>
int main(){int failed=0;const auto check=[&](bool ok,const char* name){if(!ok){++failed;std::cerr<<"FAIL: "<<name<<'\n';}};
    using namespace palette;const QLocale en("en_US"),de("de_DE"),fr("fr_FR"),hi("hi_IN");
    check(localized_number_result("1234567.89",en)=="1,234,567.89","US grouping");
    check(localized_number_result("1234567.89",de)=="1.234.567,89","German grouping and decimal");
    check(localized_number_result("1234567.89",fr)=="1"+fr.groupSeparator()+"234"+fr.groupSeparator()+"567,89","French spacing");
    check(localized_number_result("1234567.89",hi)=="12,34,567.89","Indian grouping");
    check(localized_number_result("1e20",en)=="100,000,000,000,000,000,000","large exponent avoids integer overflow");
    check(localized_number_result("-1.25e-6",de)=="-0,00000125","small negative exponent");
    check(plain_number_result("1e6")=="1000000","copy expands without grouping");
    check(plain_number_result(".25")=="0.25","plain decimal has leading zero");
    check(scientific_preview("1"+QString(500,'0'),en)=="1e+500","very large preview");
    check(scientific_preview("-."+QString(199,'0')+"125 s",de)=="-1,25e-200 s","tiny localized preview");
    check(copy_number_result(".125",de)=="0,125","copy uses local decimal punctuation without grouping");
    const auto big=QString::fromStdWString(calculate(L"1000!").text);
    for(const auto& locale:{en,de,fr,hi}){
        check(normalize_number_input(localized_number_result(big,locale),locale)==big,"grouped large value paste");
        check(copy_number_result(big,locale)==big,"large integer copy keeps every digit");
    }
    check(copy_number_result("1.099511627776e12 B",en)=="1099511627776 B","byte copy retains full integer");
    for(const auto& locale:{de,fr,en,hi,QLocale("ar_EG")}){
        for(const QString decimal:{"0.125","1.234","12.345","-0.25","1234567.89"}){
            check(normalize_number_input(copy_number_result(decimal,locale),locale)==decimal,"copied number round trip");
            check(normalize_number_input(localized_number_result(decimal,locale),locale)==decimal,"displayed number round trip");
        }
    }
    check(normalize_number_input("round(12,345; 2)",de)=="round(12.345; 2)","locale-aware rounding arguments");
    check(normalize_number_input("round(1,234.567,2)",en)=="round(1234.567,2)","compact grouped rounding");
    check(normalize_number_input("round(1,000,2)",en)=="round(1000,2)","compact grouped integer");
    check(normalize_number_input("round(-1,234.555,2)",en)=="round(-1234.555,2)","negative grouped rounding");
    check(normalize_number_input("min(1,000,2,000)",en)=="min(1000,2000)","two grouped arguments");
    check(normalize_number_input("min(1,000, 2,000)",en)=="min(1000, 2000)","explicitly spaced groups");
    check(normalize_number_input("max(1,234.56,1000)",en)=="max(1234.56,1000)","grouped decimal first argument");
    check(normalize_number_input("max(100,200)",en)=="max(100,200)","three digit argument");
    check(normalize_number_input("min(100,200,300)",en)=="min(100,200,300)","three digit list");
    check(normalize_number_input("mod(-1,000,300)",en)=="mod(-1000,300)","signed grouped modulo");
    check(normalize_number_input("min(3,2,1)",en)=="min(3,2,1)","multiple arguments");
    for(const QString q:{"max(1,200,3)","min(2+3,100)","mod(10^500+7,100)","max(1,2,300)","min(2,300,4)"})
        check(normalize_number_input(q,en)==q,"argument commas retained in expressions");
    check(localized_number_result("2000 MB",de)=="2.000 MB","conversion units retained");
    check(localized_number_result("5 ft 10.87 in",de)=="5 ft 10,87 in","mixed measurement values formatted independently");
    check(plain_number_result("5e-324")=="0."+QString(323,'0')+"5","smallest subnormal expands exactly");
    check(plain_number_result("1.234e2")=="123.4","decimal moves within mantissa");
    check(localized_number_result("1000",QLocale("es_ES"))==QLocale("es_ES").toString(1000),"locale minimum grouping respected");
    for(auto input:{L"100!",L"1e308",L"1e-300",L"1/3"}){
        const auto value=calculate(input);const auto plain=plain_number_result(QString::fromStdWString(value.text));bool ok=false;
        check(plain.toDouble(&ok)==value.value && ok && !plain.contains('e',Qt::CaseInsensitive),"expanded decimal round trips without changing value");
    }
    check(normalize_number_input("100,000.25 usd to yen",en)=="100000.25 usd to yen","grouped currency input");
    check(normalize_number_input("100.000,25 + 1",de)=="100000.25 + 1","localized input");
    check(normalize_number_input("100,00",en)=="100,00","malformed grouping remains invalid");
    check(normalize_number_input("1,000,000 + 2,000",en)=="1000000 + 2000","multiple grouped numbers");
    check(normalize_number_input("1.25e-6",en)=="1.25e-6","scientific input preserved");
    return failed?1:0;
}
