#include "number_format.hpp"
#include <QRegularExpression>
namespace palette {
namespace {
QString expand(QString number) {
    QString sign;
    if(number.startsWith('-')){sign="-";number.remove(0,1);}
    const auto exponent_at=number.indexOf('e',0,Qt::CaseInsensitive);
    int exponent=0;
    if(exponent_at>=0){bool valid=false;exponent=number.mid(exponent_at+1).toInt(&valid);
        if(!valid || exponent < -400 || exponent > 400)return sign+number;
        number.truncate(exponent_at);
    }
    const auto dot=number.indexOf('.');
    const auto decimal=(dot<0?number.size():dot)+exponent;
    number.remove('.');
    if(decimal<=0)number="0."+QString(-decimal,'0')+number;
    else if(decimal>=number.size())number+=QString(decimal-number.size(),'0');
    else number.insert(decimal,'.');
    return sign+number;
}
template<class Format> QString map_numbers(const QString& result,Format format) {
    static const QRegularExpression number("-?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?");
    QString output;qsizetype position=0;
    auto matches=number.globalMatch(result);
    while(matches.hasNext()){const auto match=matches.next();output+=result.mid(position,match.capturedStart()-position);
        output+=format(expand(match.captured()));position=match.capturedEnd();}
    return output+result.mid(position);
}
QString localize(QString number,const QLocale& locale) {
    QString sign;if(number.startsWith('-')){sign=locale.negativeSign();number.remove(0,1);}
    const auto decimal=number.indexOf('.');
    auto whole=decimal<0?number:number.left(decimal);
    const auto fraction=decimal<0?QString{}:number.mid(decimal+1);
    const auto separator=locale.groupSeparator();
    if(!separator.isEmpty()){
        const auto groups=locale.toString(123456789LL).split(separator);
        if(groups.size()>1){
            const auto primary=groups.back().toUcs4().size();
            const auto secondary=groups.size()>2?groups[groups.size()-2].toUcs4().size():primary;
            int minimum=4;
            for(qlonglong probe=1000;minimum<9 && !locale.toString(probe).contains(separator);probe*=10)++minimum;
            if(primary>0 && secondary>0 && whole.size()>=minimum)
                for(auto at=whole.size()-primary;at>0;at-=secondary)whole.insert(at,separator);
        }
    }
    auto output=whole+(decimal<0?QString{}:locale.decimalPoint()+fraction);
    const auto zero=locale.zeroDigit().toUcs4();
    if(zero.size()==1 && zero[0]!=U'0'){
        QString digits;for(const auto character:output){if(character>='0' && character<='9'){
            const char32_t localized=zero[0]+character.unicode()-'0';digits+=QString::fromUcs4(&localized,1);
        }else digits+=character;}output=digits;
    }
    return sign+output;
}
}
QString normalize_number_input(const QString& input,const QLocale& locale){
    QString normalized=input;
    normalized.replace(QChar(0x2212),'-');
    if(locale.negativeSign()!="-")normalized.replace(locale.negativeSign(),"-");
    if(locale.zeroDigit()!="0"){
        for(auto& character:normalized){
            if(character.isDigit())character=QChar('0'+character.digitValue());
        }
    }
    // Keep the locale separators for validation, even after transliterating digits.
    if(locale.decimalPoint()!="." && locale.decimalPoint()!=","){
        normalized.replace(locale.groupSeparator(),",");
        normalized.replace(locale.decimalPoint(),".");
    }
    static const QRegularExpression token("[0-9]+(?:[.,\\x{00a0}\\x{202f} ][0-9]+)*(?:[eE][+-]?[0-9]+)?");
    const QLocale english(QLocale::English,QLocale::UnitedStates);
    // A compact call can have grouping on either side of its argument comma.
    static const QRegularExpression functions(R"(\b(round|min|max|mod)\s*\(([^();]*)$)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression spacedSeparator(R"(,\s+)");
    QString output;qsizetype position=0;auto matches=token.globalMatch(normalized);
    while(matches.hasNext()){
        const auto match=matches.next();auto number=match.captured();
        if(locale.groupSeparator()=="," && number.contains(',') &&
           QStringView(normalized).mid(match.capturedEnd()).trimmed().startsWith(')')){
            const auto call=functions.match(normalized.left(match.capturedStart()));
            if(call.hasMatch() && !call.captured(2).contains(spacedSeparator)){
                bool grouped=false;
                locale.toDouble(number,&grouped);
                // Keep round(1,000) as one argument. For min/max/mod a
                // separator is required, including cases such as max(10,100).
                const auto name=call.captured(1).toLower();
                if(!grouped || name!="round"){
                    // In compact variadic calls, three values such as 1,200,3
                    // are separate arguments. Preserve grouped pairs written
                    // as 1,000,2,000 and explicit semicolon-separated inputs.
                    const bool list=(name=="min" || name=="max") &&
                        ((number.count(',')==2 && !number.contains('.')) || grouped || call.captured(2).contains(','));
                    for(auto comma=number.lastIndexOf(',');!list && comma>0;comma=number.lastIndexOf(',',comma-1)){
                        auto left=number.left(comma),right=number.mid(comma+1);
                        bool valid_left=false,valid_right=false;
                        locale.toDouble(left,&valid_left);
                        locale.toDouble(right,&valid_right);
                        if(!valid_left || !valid_right)continue;
                        number=left.remove(',')+","+right.remove(',');
                        break;
                    }
                    output+=normalized.mid(position,match.capturedStart()-position)+number;
                    position=match.capturedEnd();
                    continue;
                }
            }
        }
        if(number.contains(',') || number.contains(locale.groupSeparator())){
            bool valid=false;locale.toDouble(number,&valid);
            const auto& selected=valid?locale:english;
            if(!valid)english.toDouble(number,&valid);
            if(valid){number.remove(selected.groupSeparator());number.replace(selected.decimalPoint(),".");}
            else if(number.size()>300){
                // QLocale::toDouble rejects an otherwise valid grouped number
                // outside the double range. Validate via our own display format.
                auto plain=number;
                plain.remove(locale.groupSeparator());
                plain.replace(locale.decimalPoint(),".");
                if(plain.count('.')<=1 && localized_number_result(plain,locale)==number)
                    number=plain;
            }
        }
        output+=normalized.mid(position,match.capturedStart()-position)+number;position=match.capturedEnd();
    }
    return output+normalized.mid(position);
}
QString plain_number_result(const QString& result){return map_numbers(result,[](const QString& number){return number;});}

QString scientific_preview(const QString& result,const QLocale& locale){
    // Read digits directly. The full value may exceed the range of a double.
    const auto plain=plain_number_result(result);
    auto digits=plain.section(' ',0,0);
    if(digits.contains(':'))return {};
    const bool negative=digits.startsWith('-');
    if(negative)digits.remove(0,1);
    auto point=digits.indexOf('.');
    if(point<0)point=digits.size();
    digits.remove('.');
    const auto first=digits.indexOf(QRegularExpression("[1-9]"));
    if(first<0)return {};
    const auto exponent=point-first-1;
    if(exponent<24 && exponent>-10)return {};
    auto sig=digits.mid(first);
    while(sig.endsWith('0'))sig.chop(1);
    const bool shortened=sig.size()>9;
    sig.truncate(9);
    if(sig.size()>1)sig.insert(1,'.');
    if(negative)sig.prepend('-');
    return (shortened ? QStringLiteral("≈ ") : QString{})+localize(sig,locale)
        +(exponent>=0 ? "e+" : "e")+QString::number(exponent)+plain.mid(plain.section(' ',0,0).size());
}
QString copy_number_result(const QString& result,const QLocale& locale){
    return map_numbers(result,[&](QString number){return number.replace(".",locale.decimalPoint());});
}
QString localized_number_result(const QString& result,const QLocale& locale){return map_numbers(result,[&](const QString& number){return localize(number,locale);});}
}
