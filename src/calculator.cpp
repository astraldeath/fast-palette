#include "core.hpp"
#include "fractions.hpp"
#include "decimal.hpp"
#include "exact_decimal.hpp"

#include <charconv>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>

namespace palette {

namespace {

constexpr std::size_t kMaximumExpressionLength = 4096;
constexpr unsigned kMaximumNesting = 64;

enum class ParseIssue { none, incomplete, invalid, mathematical, range, precision, tangent, places };

// Keep a recurring quotient as a ratio until the last arithmetic operation.
struct Number {
    double value;
    std::optional<ExactDecimal> exact;
    std::optional<DecimalRatio> ratio;
    Number(double n):value(n) {
        if(std::isfinite(n) && std::abs(n)<=0x1p53 && std::trunc(n)==n)
            exact=ExactDecimal::from_double(n);
    }
    Number(ExactDecimal n):value(n.approximate()),exact(std::move(n)) {}
    bool integer() const {return !ratio && exact && exact->integer();}
    DecimalRatio fraction() const {
        if(ratio)return *ratio;
        return {*exact};
    }
    operator double() const {return value;}
};

bool known_function(std::wstring_view name) {
    return name == L"sqrt" || name == L"abs" || name == L"sin" || name == L"cos" ||
           name == L"tan" || name == L"asin" || name == L"acos" || name == L"atan" ||
           name == L"log" || name == L"log10" || name == L"ln" || name == L"round" ||
           name == L"floor" || name == L"ceil" || name == L"trunc" ||
           name == L"log2" || name == L"min" || name == L"max" || name == L"mod";
}

class Parser {
public:
    explicit Parser(std::wstring_view input, bool degrees) : input_(input), degrees_(degrees) {}

    Number parse() {
        const auto result = additive();
        skip_space();
        if (issue_ == ParseIssue::none && position_ != input_.size()) {
            issue_ = ParseIssue::invalid;
        }
        return result;
    }

    ParseIssue issue() const { return issue_; }
    std::wstring detail() const {
        if(approximate_)return L"Approximate result";
        if(used_degrees_ && used_radians_)return L"Degrees and radians";
        if(used_degrees_)return L"Degrees";
        return used_radians_ ? L"Radians" : L"";
    }

private:
    void skip_space() {
        while (position_ < input_.size() && iswspace(input_[position_])) {
            ++position_;
        }
    }

    bool consume(wchar_t character) {
        skip_space();
        if (position_ < input_.size() && input_[position_] == character) {
            ++position_;
            return true;
        }
        return false;
    }

    void finite_or_error(const Number& result) {
        if (issue_ == ParseIssue::none && !result.exact && !std::isfinite(result.value))
            issue_ = ParseIssue::mathematical;
    }

    Number quotient(const DecimalRatio& fraction) {
        if(fraction.denominator.zero()){issue_=ParseIssue::mathematical;return 0.0;}
        bool recurring=false;
        Number result(*fraction.numerator.divide(fraction.denominator,false,&recurring));
        if(recurring)result.ratio=fraction;
        return result;
    }

    Number combine(const Number& a, const Number& b, wchar_t op) {
        if(issue_!=ParseIssue::none)return 0.0;
        if((op==L'/' || op==L'%') && (b.exact ? b.exact->zero() : b.value==0)){
            issue_=ParseIssue::mathematical;
            return 0.0;
        }
        if(a.exact && b.exact){
            if(a.ratio || b.ratio){
                const auto x=a.fraction(), y=b.fraction();
                if(op==L'+')return quotient(x+y);
                if(op==L'-')return quotient(x+(-y));
                if(op==L'*')return quotient({x.numerator*y.numerator,x.denominator*y.denominator});
                if(op==L'/')return quotient({x.numerator*y.denominator,x.denominator*y.numerator});
                const auto left=x.numerator*y.denominator, right=y.numerator*x.denominator;
                return quotient({*left.divide(right,true),x.denominator*y.denominator});
            }
            const auto& x=*a.exact;
            const auto& y=*b.exact;
            if(op==L'+')return x+y;
            if(op==L'-')return x+(-y);
            if(op==L'*')return x*y;
            if(op==L'%')return *x.divide(y,true);
            return quotient({x,y});
        }
        // Never narrow a long decimal to the precision of a scientific function.
        if((a.exact || b.exact) && (std::abs(a.value)>=0x1p53 || std::abs(b.value)>=0x1p53 ||
            (a.exact && a.value==0 && !a.exact->zero()) || (b.exact && b.value==0 && !b.exact->zero()))){
            if((!a.exact && !std::isfinite(a.value)) || (!b.exact && !std::isfinite(b.value))){
                issue_=ParseIssue::precision;
                return 0.0;
            }
            approximate_=true;
            return combine(a.exact ? a : Number(ExactDecimal::from_double(a.value)),
                           b.exact ? b : Number(ExactDecimal::from_double(b.value)),op);
        }
        if(op==L'+')return a.value+b.value;
        if(op==L'-')return a.value-b.value;
        if(op==L'%'){
            const double r=std::fmod(a.value,b.value);
            return r && (r<0)!=(b.value<0) ? r+b.value : r;
        }
        const double result=decimal_product(a,b,op==L'/');
        if(result==0 && a.value!=0 && b.value!=0)issue_=ParseIssue::range;
        return result;
    }

    Number additive() {
        auto left = multiplicative();
        while (issue_ == ParseIssue::none) {
            if (consume(L'+')) {
                left = combine(left, multiplicative(),L'+');
            } else if (consume(L'-')) {
                left = combine(left, multiplicative(),L'-');
            } else {
                break;
            }
            finite_or_error(left);
        }
        return left;
    }

    Number modulo(const Number& x,const Number& y){
        return combine(x,y,L'%');
    }

    bool consume_mod(){
        skip_space();
        if(position_+3>input_.size() || towlower(input_[position_])!=L'm' ||
           towlower(input_[position_+1])!=L'o' || towlower(input_[position_+2])!=L'd' ||
           (position_+3<input_.size() && iswalpha(input_[position_+3])))return false;
        position_+=3;
        return true;
    }

    Number multiplicative() {
        auto left = unary();
        while (issue_ == ParseIssue::none) {
            if (consume(L'*')) {
                left = combine(left,unary(),L'*');
                finite_or_error(left);
            } else if (consume(L'/')) {
                left = combine(left,unary(),L'/');
                finite_or_error(left);
            } else if (consume_mod()) {
                left=modulo(left,unary());
            } else if (position_ < input_.size() &&
                       (input_[position_] == L'(' || iswalpha(input_[position_]))) {
                // Implicit multiplication has the same precedence as * and /.
                left = combine(left,unary(),L'*');
                finite_or_error(left);
            } else {
                break;
            }
        }
        return left;
    }

    Number square_root(const Number& operand) {
        if(issue_!=ParseIssue::none)return 0.0;
        if(operand.exact){
            if(operand.exact->negative()){issue_=ParseIssue::mathematical;return 0.0;}
            if(operand.ratio)approximate_=true;
            return operand.exact->square_root(approximate_);
        }
        const double value=std::sqrt(operand.value);
        finite_or_error(value);
        return value;
    }

    Number unary() {
        if(consume(L'√'))return square_root(unary());
        if (consume(L'+')) {
            return unary();
        }
        if (consume(L'-')) {
            return combine(0.0,unary(),L'-');
        }
        return power();
    }

    Number power() {
        auto base = postfix();
        if (issue_ == ParseIssue::none && consume(L'^')) {
            const auto exponent = unary();
            if (issue_ == ParseIssue::none) {
                if(exponent.integer() && exponent.value==0)return 1.0;
                if(exponent.integer() && exponent.value==1)return base;
                if(exponent.value==0.5 && (!exponent.exact || exponent.exact->text()==L"0.5"))
                    return square_root(base);
                if(base.ratio && exponent.integer()){
                    if(std::abs(exponent.value)>16384){issue_=ParseIssue::range;return 0.0;}
                    Number result(1.0);
                    for(auto n=static_cast<unsigned>(std::abs(exponent.value));n;n>>=1){
                        if(n&1)result=combine(result,base,L'*');
                        if(n>1)base=combine(base,base,L'*');
                    }
                    return exponent.value<0 ? combine(1.0,result,L'/') : result;
                }
                if(base.exact && exponent.integer()){
                    if(base.exact->zero() && exponent.value>0)return 0.0;
                    if(std::abs(base.value)==1 && base.integer())
                        return base.value<0 && exponent.exact->odd() ? -1.0 : 1.0;
                    if(std::abs(exponent.value)>16384){issue_=ParseIssue::range;return 0.0;}
                    auto factor=*base.exact;
                    auto product=ExactDecimal::one();
                    bool reciprocal=exponent.value<0;
                    if(reciprocal){
                        if(auto inverse=product.divide(factor)){
                            factor=std::move(*inverse);
                            reciprocal=false;
                        }
                    }
                    for(auto n=static_cast<unsigned>(std::abs(exponent.value));n;n>>=1){
                        if(n&1)product=product*factor;
                        if(n>1)factor=factor*factor;
                    }
                    return reciprocal ? combine(1.0,product,L'/') : Number(std::move(product));
                }
                if((base.exact && !base.exact->zero() && (base.value==0 || !std::isfinite(base.value))) ||
                   (exponent.exact && !exponent.exact->zero() && exponent.value==0)){
                    issue_=ParseIssue::precision;
                    return 0.0;
                }
                const auto result=std::pow(base.value,exponent.value);
                if(result==0 && base.value!=0)issue_=ParseIssue::range;
                base=result;
                finite_or_error(base);
            }
        }
        return base;
    }

    Number postfix() {
        auto value = primary();
        while (issue_ == ParseIssue::none) {
            if (consume(L'%')) {
                value=combine(value,100.0,L'/');
                skip_space();
                if(position_+2<=input_.size() && towlower(input_[position_])==L'o' &&
                   towlower(input_[position_+1])==L'f' &&
                   (position_+2==input_.size() || !iswalpha(input_[position_+2]))){
                    position_+=2;
                    value=combine(value,unary(),L'*');
                }
            } else if (consume(L'!')) {
                // Repeated bangs are ambiguous with double-factorial notation.
                if (consume(L'!')) {
                    issue_ = ParseIssue::invalid;
                    break;
                }
                if (!value.integer() || value.value<0 || value.value>1000) {
                    issue_ = ParseIssue::mathematical;
                    break;
                }
                auto product=ExactDecimal::one();
                for(unsigned factor=2;factor<=static_cast<unsigned>(value.value);++factor)
                    product=product*ExactDecimal::from_double(factor);
                value=Number(std::move(product));
            } else {
                break;
            }
        }
        return value;
    }

    Number primary() {
        skip_space();
        if (position_ == input_.size()) {
            issue_ = ParseIssue::incomplete;
            return 0.0;
        }

        if (consume(L'(')) {
            if (++nesting_ > kMaximumNesting) {
                issue_ = ParseIssue::invalid;
                return 0.0;
            }
            const auto value = additive();
            if (issue_ == ParseIssue::none && !consume(L')')) {
                issue_ = position_ == input_.size() ? ParseIssue::incomplete : ParseIssue::invalid;
            }
            --nesting_;
            return value;
        }

        const bool numeric=iswdigit(input_[position_]) || input_[position_]==L'.';
        if(numeric || !vulgar_fraction(input_[position_]).empty()){
            Number whole=numeric ? number() : Number(0.0);
            skip_space();
            if(position_<input_.size()){
                const auto fraction=vulgar_fraction(input_[position_]);
                if(!fraction.empty()){
                    ++position_;
                    const double denominator=fraction.size()==4 ? 10 : fraction.back()-L'0';
                    return combine(whole,combine(fraction.front()-L'0',denominator,L'/'),L'+');
                }
            }
            return whole;
        }
        if (iswalpha(input_[position_])) {
            return identifier();
        }

        issue_ = ParseIssue::invalid;
        return 0.0;
    }

    Number number() {
        const std::size_t start = position_;
        bool digits = false;
        while (position_ < input_.size() && iswdigit(input_[position_])) {
            digits = true;
            ++position_;
        }
        if (position_ < input_.size() && input_[position_] == L'.') {
            ++position_;
            while (position_ < input_.size() && iswdigit(input_[position_])) {
                digits = true;
                ++position_;
            }
        }
        if (!digits) {
            issue_ = ParseIssue::invalid;
            return 0.0;
        }
        if (position_ < input_.size() && (input_[position_] == L'e' || input_[position_] == L'E')) {
            ++position_;
            if (position_ < input_.size() && (input_[position_] == L'+' || input_[position_] == L'-')) {
                ++position_;
            }
            const std::size_t exponent_start = position_;
            while (position_ < input_.size() && iswdigit(input_[position_])) {
                ++position_;
            }
            if (position_ == exponent_start) {
                issue_ = position_ == input_.size() ? ParseIssue::incomplete : ParseIssue::invalid;
                return 0.0;
            }
        }

        return ExactDecimal::parse(input_.substr(start,position_-start));
    }

    Number identifier() {
        const std::size_t start = position_;
        while (position_ < input_.size() && iswalnum(input_[position_])) {
            ++position_;
        }
        std::wstring name(input_.substr(start, position_ - start));
        for (wchar_t& character : name) {
            character = static_cast<wchar_t>(towlower(character));
        }
        if (name == L"pi") {
            return std::numbers::pi_v<double>;
        }
        if (name == L"e") {
            return std::numbers::e_v<double>;
        }

        if (!known_function(name)) {
            issue_ = ParseIssue::invalid;
            return 0.0;
        }
        if (!consume(L'(')) {
            issue_ = position_ == input_.size() ? ParseIssue::incomplete : ParseIssue::invalid;
            return 0.0;
        }
        if (++nesting_ > kMaximumNesting) {
            issue_ = ParseIssue::invalid;
            return 0.0;
        }
        auto operand=additive();
        const bool aggregate=name==L"min" || name==L"max";
        if(aggregate || name==L"mod"){
            bool multiple=false;
            while(issue_==ParseIssue::none && (consume(L',') || consume(L';'))){
                multiple=true;
                const auto other=additive();
                if(name==L"mod"){
                    operand=modulo(operand,other);
                    break;
                }
                const bool less=operand.exact && other.exact ?
                    *other.exact<*operand.exact : other.value<operand.value;
                if(less==(name==L"min"))operand=other;
            }
            if(!multiple && issue_==ParseIssue::none)
                issue_=position_==input_.size()?ParseIssue::incomplete:ParseIssue::invalid;
        }
        const double argument=operand.value;
        const bool direct=name==L"sin" || name==L"cos" || name==L"tan";
        const bool degree_sign=direct && consume(L'°');
        int places=0;
        if(name==L"round" && (consume(L',') || consume(L';'))){
            const auto precision=additive();
            if(issue_==ParseIssue::none){
                if(!precision.integer() || std::abs(precision.value)>15)issue_=ParseIssue::places;
                else places=static_cast<int>(precision.value);
            }
        }
        if (issue_ == ParseIssue::none && !consume(L')')) {
            issue_ = position_ == input_.size() ? ParseIssue::incomplete : ParseIssue::invalid;
        }
        --nesting_;
        if (issue_ != ParseIssue::none) {
            return 0.0;
        }

        if(aggregate || name==L"mod")return operand;
        if(name==L"sqrt")return square_root(operand);
        if(operand.exact && !operand.exact->negative() && !operand.exact->zero() &&
           (name==L"log" || name==L"log10" || name==L"ln" || name==L"log2") &&
           (std::abs(operand.exact->exponent())>=300 || !std::isfinite(argument))){
            const auto e=operand.exact->exponent();
            const double m=operand.exact->mantissa();
            if(name==L"ln")return std::log(m)+e*std::log(10.0);
            if(name==L"log2")return std::log2(m)+e*std::log2(10.0);
            return std::log10(m)+e;
        }
        if(operand.exact){
            if(name==L"floor" || name==L"ceil" || name==L"trunc" || name==L"round")
                return operand.exact->rounded(places,name);
            if(name==L"abs")return operand.exact->negative() ? combine(0.0,operand,L'-') : operand;
            if(!std::isfinite(argument) || (argument==0 && !operand.exact->zero())){
                issue_=ParseIssue::precision;
                return 0.0;
            }
        }
        double value = 0.0;
        const bool degrees=degree_sign || degrees_;
        if(direct || name==L"asin" || name==L"acos" || name==L"atan"){
            if(degrees)used_degrees_=true;
            else used_radians_=true;
        }
        if (name == L"abs") value = std::abs(argument);
        else if (direct) {
            const double half=degrees ? 180.0 : std::numbers::pi;
            const double reduced=std::remainder(argument,2*half);
            const double magnitude=std::abs(reduced);
            const double angle=degrees ? reduced*(std::numbers::pi/180.0) : argument;
            // Compare exact special angles only. A nearby tangent is still finite.
            if(name==L"tan"){
                // Reducing 11*pi/2 modulo 2*pi loses a few bits. Reconstruct
                // the pole instead of using a tolerance that hides neighbors.
                const double turns=std::round(argument/(half/2));
                if(magnitude==half/2 || (std::fmod(std::abs(turns),2)==1 && argument==turns*(half/2))){
                    issue_=ParseIssue::tangent;
                    return 0.0;
                }
                if(magnitude==0 || magnitude==half)return 0.0;
                if(magnitude==half/4 || magnitude==3*half/4)
                    return std::copysign(1.0,reduced)*(magnitude<half/2 ? 1 : -1);
                value=std::tan(angle);
            }else if(name==L"sin"){
                if(magnitude==0 || magnitude==half)return 0.0;
                if(magnitude==half/6 || magnitude==5*half/6)return std::copysign(0.5,reduced);
                value=std::sin(angle);
            }else{
                if(magnitude==half/2)return 0.0;
                if(magnitude==half/3)return 0.5;
                if(magnitude==2*half/3)return -0.5;
                value=std::cos(angle);
            }
        }
        else if (name == L"asin") value = std::asin(argument);
        else if (name == L"acos") value = std::acos(argument);
        else if (name == L"atan") value = std::atan(argument);
        else if (name == L"round") {
            const double scale=std::pow(10.0,std::abs(places));
            const double scaled=decimal_product(argument,scale,places<0);
            if(std::abs(scaled)>=0x1p53)return argument;
            value=decimal_product(std::round(scaled),scale,places>=0);
        }
        else if (name == L"floor") value = std::floor(argument);
        else if (name == L"ceil") value = std::ceil(argument);
        else if (name == L"trunc") value = std::trunc(argument);
        else if (name == L"log10" || name == L"log") value = std::log10(argument);
        else if (name == L"log2") value = std::log2(argument);
        else value = std::log(argument);
        if (degrees_ && (name == L"asin" || name == L"acos" || name == L"atan")) {
            value *= 180.0 / std::numbers::pi_v<double>;
        }
        finite_or_error(value);
        return value;
    }

    std::wstring_view input_;
    bool approximate_=false;
    bool used_degrees_=false;
    bool used_radians_=false;
    bool degrees_;
    std::size_t position_ = 0;
    unsigned nesting_ = 0;
    ParseIssue issue_ = ParseIssue::none;
};

bool starts_as_calculation(std::wstring_view input) {
    std::size_t position = 0;
    while (position < input.size() && iswspace(input[position])) ++position;
    if (position == input.size()) return false;
    const wchar_t first = input[position];
    if (iswdigit(first) || first == L'.' || first == L'+' || first == L'-' || first == L'(' || first==L'√') {
        return true;
    }
    if(!vulgar_fraction(first).empty())return true;
    if (!iswalpha(first)) return false;

    const std::size_t start = position;
    while (position < input.size() && iswalnum(input[position])) ++position;
    std::wstring name(input.substr(start, position - start));
    for (wchar_t& character : name) character = static_cast<wchar_t>(towlower(character));
    if (name == L"pi" || name == L"e") return true;
    while (position < input.size() && iswspace(input[position])) ++position;
    return known_function(name) && (position == input.size() || input[position] == L'(');
}

std::wstring format_value(double value) {
    if (value == 0.0) value = 0.0;
    char buffer[128]{};
    const auto result = std::to_chars(std::begin(buffer), std::end(buffer), value);
    if (result.ec != std::errc{}) return {};
    std::string text(buffer, result.ptr);
    if (text.starts_with("0.")) text.erase(0, 1);
    else if (text.starts_with("-0.")) text.erase(1, 1);
    return std::wstring(text.begin(), text.end());
}

} // namespace

CalcResult calculate(std::wstring_view expression, bool degrees) {
    bool forced = false;
    std::size_t first = 0;
    while (first < expression.size() && iswspace(expression[first])) ++first;
    if (first < expression.size() && expression[first] == L'=') {
        forced = true;
        expression.remove_prefix(first + 1);
    }

    // Allow long pasted numbers while still bounding recursive operators.
    if (expression.size() > kMaximumExpressionLength ||
        std::count_if(expression.begin(),expression.end(),[](wchar_t c){return !iswdigit(c);})>512) {
        return {CalcStatus::error, 0.0, L"Expression is too long"};
    }
    std::wstring normalized;
    if(expression.find_first_of(L"π×÷−⁄")!=expression.npos){
        for(const auto c:expression){
            if(c==L'π')normalized+=L"pi";
            else normalized+=c==L'×'?L'*':(c==L'÷' || c==L'⁄')?L'/':c==L'−'?L'-':c;
        }
        expression=normalized;
    }
    if(!forced && !starts_as_calculation(expression))return {};
    Parser parser(expression, degrees);
    Number value(0.0);
    try {
        value=parser.parse();
    } catch(const std::length_error&) {
        return {CalcStatus::error,0,L"Result exceeds the 4,096-digit limit"};
    }
    switch (parser.issue()) {
    case ParseIssue::none: {
        auto detail=parser.detail();
        if(value.ratio)detail=L"Approximate result";
        if(value.exact){
            auto text=value.exact->text();
            if(text.starts_with(L"0."))text.erase(0,1);
            if(text.starts_with(L"-0."))text.erase(1,1);
            if(detail.empty() && value.integer() && text.size()>24)
                detail=std::to_wstring(text.size()-value.exact->negative())+L" digits · Enter to copy";
            return {CalcStatus::value,value.value,std::move(text),detail};
        }
        if(std::abs(value.value)>0x1p53)detail=L"Approximate result";
        return {CalcStatus::value,value.value,format_value(value),detail};
    }
    case ParseIssue::range:
        return {CalcStatus::error,0,L"Number is out of range"};
    case ParseIssue::precision:
        return {CalcStatus::error,0,L"Number exceeds this operation’s precision"};
    case ParseIssue::tangent:
        return {CalcStatus::error,0,L"Undefined tangent",parser.detail()};
    case ParseIssue::places:
        return {CalcStatus::error,0,L"Use a whole number of places from -15 to 15"};
    case ParseIssue::incomplete:
        return {CalcStatus::incomplete, 0.0, {}};
    case ParseIssue::mathematical:
        return {CalcStatus::error, 0.0, L"Mathematical error"};
    case ParseIssue::invalid:
        return {CalcStatus::error, 0.0, L"Invalid expression"};
    }
    return {CalcStatus::error, 0.0, L"Invalid expression"};
}

} // namespace palette
