#include "core.hpp"
#include "fractions.hpp"
#include "decimal.hpp"

#include <charconv>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <string>

namespace palette {

namespace {

constexpr std::size_t kMaximumExpressionLength = 512;
constexpr unsigned kMaximumNesting = 64;

enum class ParseIssue { none, incomplete, invalid, mathematical, range, precision, tangent, places };

// Work in integer units only when both operands round-trip at the same scale.
template<class Operation>
double decimal_operation(double a, double b, Operation apply) {
    constexpr double limit = 0x1p52;
    for (double scale = 1; scale <= 1e12; scale *= 10) {
        if (std::abs(a) >= limit / scale || std::abs(b) >= limit / scale) break;
        const double x = std::round(a * scale), y = std::round(b * scale);
        if (x / scale == a && y / scale == b) return apply(x,y) / scale;
    }
    return apply(a,b);
}

double decimal_sum(double a, double b) {
    return decimal_operation(a,b,[](double x,double y){return x+y;});
}

// Keep integer literals and integer arithmetic exact through signed 64 bits.
// Transcendental functions and non-integral operations use floating point.
struct Number {
    double value;
    std::optional<std::int64_t> integer;
    // Retain +2^63 as an intermediate for unary minus and boundary arithmetic.
    bool positive_boundary=false;
    static Number boundary(){
        Number n(0x1p63);
        n.positive_boundary=true;
        return n;
    }
    Number(double n):value(n) {
        if(std::abs(n)<=0x1p53 && std::trunc(n)==n)integer=static_cast<std::int64_t>(n);
    }
    static Number exact(std::int64_t n){
        Number result(static_cast<double>(n));result.integer=n;return result;
    }
    bool large_integer() const {
        constexpr std::int64_t boundary=std::int64_t{1}<<53;
        return integer && (*integer>boundary || *integer< -boundary);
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

    void finite_or_error(double value) {
        if (issue_ == ParseIssue::none && !std::isfinite(value)) {
            issue_ = ParseIssue::mathematical;
        }
    }

    Number combine(Number a, Number b, wchar_t op) {
        if(issue_!=ParseIssue::none)return 0.0;
        if(op==L'/' && b.value==0){issue_=ParseIssue::mathematical;return 0.0;}
        if(a.positive_boundary || b.positive_boundary){
            constexpr auto low=std::numeric_limits<std::int64_t>::min();
            constexpr auto high=std::numeric_limits<std::int64_t>::max();
            if((op==L'+' || op==L'*') && b.positive_boundary)std::swap(a,b);
            if(a.positive_boundary && b.positive_boundary && op==L'-')return 0.0;
            if(a.positive_boundary && b.positive_boundary && op==L'/')return 1.0;
            if(a.positive_boundary && b.integer){
                const auto y=*b.integer;
                if(op==L'-' && y>0)return Number::exact(high-(y-1));
                if(op==L'+' && y<0)return Number::exact(high+(y+1));
                if((op==L'+' || op==L'-') && y==0)return a;
                if(op==L'*' && y==0)return 0.0;
                if((op==L'*' || op==L'/') && y==1)return a;
                if((op==L'*' || op==L'/') && y==-1)return Number::exact(low);
                if(op==L'/' && low%y==0)return Number::exact(-(low/y));
            }
            if(op==L'-' && b.positive_boundary && a.integer && *a.integer>=0)
                return Number::exact(low+*a.integer);
            issue_=ParseIssue::precision;
            return 0.0;
        }
        if(a.integer && b.integer){
            const auto x=*a.integer, y=*b.integer;
            constexpr auto low=std::numeric_limits<std::int64_t>::min();
            constexpr auto high=std::numeric_limits<std::int64_t>::max();
            if(op==L'+' && (y>=0 ? x<=high-y : x>=low-y))return Number::exact(x+y);
            if(op==L'+' && y>0 && x==high-(y-1))return Number::boundary();
            if(op==L'-' && (y>=0 ? x>=low+y : x<=high+y))return Number::exact(x-y);
            if(op==L'/' && !(x==low && y==-1) && x%y==0)return Number::exact(x/y);
            if(op==L'*' && (x==0 || y==0 || (x>0 ? (y>0 ? x<=high/y : y>=low/x)
                                                    : (y>0 ? x>=low/y : x>=high/y))))
                return Number::exact(x*y);
        }
        if(a.large_integer() || b.large_integer()){
            issue_=ParseIssue::precision;return 0.0;
        }
        if(op==L'+' || op==L'-')return decimal_sum(a,op==L'+' ? b.value : -b.value);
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

    Number modulo(Number x,Number y){
        if(issue_!=ParseIssue::none)return 0.0;
        if(y.value==0){issue_=ParseIssue::mathematical;return 0.0;}
        if(x.integer && y.integer){
            if(*y.integer==-1)return 0.0; // INT64_MIN % -1 would overflow.
            auto r=*x.integer % *y.integer;
            if(r && (r<0)!=(*y.integer<0))r+=*y.integer;
            return Number::exact(r);
        }
        if(x.large_integer() || y.large_integer()){issue_=ParseIssue::precision;return 0.0;}
        return decimal_operation(x.value,y.value,[](double a,double b){
            const double r=std::fmod(a,b);
            return r && (r<0)!=(b<0) ? r+b : r;
        });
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

    Number unary() {
        if(consume(L'√')){
            const double value=std::sqrt(unary().value);
            finite_or_error(value);
            return value;
        }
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
                if(base.integer && *base.integer==-1 && exponent.integer)
                    return *exponent.integer%2 ? -1.0 : 1.0;
                if(exponent.integer && *exponent.integer==1)return base;
                if(exponent.integer && *exponent.integer==0)return 1.0;
                if(exponent.large_integer() && base.value<0){issue_=ParseIssue::precision;return 0.0;}
                const auto result=std::pow(base.value,exponent.value);
                if(result==0 && base.value!=0)issue_=ParseIssue::range;
                if(base.integer && exponent.integer && exponent.value>=0 && exponent.value<=63 && std::abs(result)<0x1p63){
                    std::int64_t product=1;
                    for(int i=0;i<*exponent.integer;++i)product*=*base.integer;
                    base=Number::exact(product);
                }else if(base.integer && exponent.integer && exponent.value>0 && exponent.value<=63 &&
                         std::abs(result)==0x1p63){
                    base=result<0 ? Number::exact(std::numeric_limits<std::int64_t>::min()) : Number::boundary();
                }else base=result;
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
                if (!std::isfinite(value) || value < 0.0 || value > 170.0 || std::trunc(value) != value) {
                    issue_ = ParseIssue::mathematical;
                    break;
                }
                const unsigned operand = static_cast<unsigned>(value);
                double product=1;
                for (unsigned factor = 2; factor <= operand; ++factor) product*=factor;
                value=product;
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
                    return combine(whole,(fraction.front()-L'0')/denominator,L'+');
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

        const std::wstring token(input_.substr(start, position_ - start));
        if(token.find_first_of(L".eE")==std::wstring::npos){
            if(token==L"9223372036854775808")return Number::boundary();
            std::int64_t integer=0;
            for(const auto c:token){
                const auto digit=c-L'0';
                if(integer>(std::numeric_limits<std::int64_t>::max()-digit)/10){
                    issue_=ParseIssue::precision;return 0.0;
                }
                integer=integer*10+digit;
            }
            return Number::exact(integer);
        }
        wchar_t* end = nullptr;
        const double value = std::wcstod(token.c_str(), &end);
        if (!end || *end != L'\0' || !std::isfinite(value) ||
            (value==0 && token.substr(0,token.find_first_of(L"eE")).find_first_of(L"123456789")!=token.npos)) {
            issue_ = ParseIssue::range;
        }
        return value;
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
                const bool less=operand.integer && other.integer ?
                    *other.integer<*operand.integer : other.value<operand.value;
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
                if(!precision.integer || std::abs(precision.value)>15)issue_=ParseIssue::places;
                else places=static_cast<int>(*precision.integer);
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
        if(operand.integer){
            if(name==L"floor" || name==L"ceil" || name==L"trunc" || (name==L"round" && places>=0))
                return operand;
            if(name==L"abs")return *operand.integer<0 ? combine(0.0,operand,L'-') : operand;
        }
        if(operand.large_integer()){issue_=ParseIssue::precision;return 0.0;}
        double value = 0.0;
        const bool degrees=degree_sign || degrees_;
        if(direct || name==L"asin" || name==L"acos" || name==L"atan"){
            if(degrees)used_degrees_=true;
            else used_radians_=true;
        }
        if (name == L"sqrt") value = std::sqrt(argument);
        else if (name == L"abs") value = std::abs(argument);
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

    if (expression.size() > kMaximumExpressionLength) {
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
    const auto value = parser.parse();
    switch (parser.issue()) {
    case ParseIssue::none: {
        if(value.positive_boundary)return {CalcStatus::error,0,L"Integer exceeds supported precision"};
        auto detail=parser.detail();
        if(!value.integer && std::abs(value.value)>0x1p53)detail=L"Approximate result";
        return {CalcStatus::value,value.value,value.integer?std::to_wstring(*value.integer):format_value(value),detail};
    }
    case ParseIssue::range:
        return {CalcStatus::error,0,L"Number is out of range"};
    case ParseIssue::precision:
        return {CalcStatus::error,0,L"Integer exceeds supported precision"};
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
