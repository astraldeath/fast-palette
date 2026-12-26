#pragma once

#include <algorithm>
#include <charconv>
#include <cwchar>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace palette {

// A bounded, finite base-10 value for the interactive calculator. Keeping the
// scale separate lets us align quantities such as years and nanoseconds exactly.
class ExactDecimal {
    static constexpr int limit = 4096;
    std::string digits_ = "0";
    int scale_ = 0;
    bool negative_ = false;

    static void strip(std::string& n) {
        const auto first = n.find_first_not_of('0');
        if (first == n.npos) n = "0";
        else if (first) n.erase(0, first);
    }

    ExactDecimal(std::string digits, int scale, bool negative)
        : digits_(std::move(digits)), scale_(scale), negative_(negative) {
        strip(digits_);
        if (digits_ == "0") {
            scale_ = 0;
            negative_ = false;
            return;
        }
        while (scale_ > 0 && digits_.back() == '0') {
            digits_.pop_back();
            --scale_;
        }
        if (scale_ < -limit || scale_ > limit) throw std::length_error("decimal scale");
        if (scale_ < 0) {
            digits_.append(-scale_, '0');
            scale_ = 0;
        }
        if (digits_.size() > limit) throw std::length_error("decimal digits");
    }

    static int compare(const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
        return a.compare(b);
    }

    // Unsigned subtraction with a >= b, also used by long division.
    static void subtract(std::string& a, const std::string& b) {
        int borrow = 0;
        for (size_t i = 0; i < a.size() && (borrow || i < b.size()); ++i) {
            auto& digit = a[a.size() - 1 - i];
            int d = digit - '0' - borrow;
            if (i < b.size()) d -= b[b.size() - 1 - i] - '0';
            borrow = d < 0;
            digit = static_cast<char>('0' + d + borrow * 10);
        }
        strip(a);
    }

    std::string aligned(int scale) const {
        if (zero()) return "0";
        return digits_ + std::string(scale - scale_, '0');
    }

public:
    ExactDecimal() = default;
    static ExactDecimal one() { return ExactDecimal("1", 0, false); }

    // Callers validate the numeric grammar before passing a token here.
    static ExactDecimal parse(std::wstring_view input) {
        const bool sign = input.starts_with(L'-');
        if (sign || input.starts_with(L'+')) input.remove_prefix(1);
        const auto e = input.find_first_of(L"eE");
        int exponent = 0;
        if (e != input.npos) {
            auto exp = input.substr(e + 1);
            const bool neg = exp.starts_with(L'-');
            if (neg || exp.starts_with(L'+')) exp.remove_prefix(1);
            for (auto c : exp) {
                exponent = exponent * 10 + (c - L'0');
                if (exponent > limit * 2) throw std::length_error("decimal exponent");
            }
            if (neg) exponent = -exponent;
            input = input.substr(0, e);
        }
        std::string digits;
        int scale = 0;
        bool fraction = false;
        for (auto c : input) {
            if (c == L'.') fraction = true;
            else {
                digits.push_back(static_cast<char>(c));
                if (fraction) ++scale;
            }
        }
        return ExactDecimal(std::move(digits), scale - exponent, sign);
    }

    static ExactDecimal from_double(double n) {
        char buf[64];
        const auto end = std::to_chars(buf, buf + sizeof(buf), n).ptr;
        return parse(std::wstring(buf, end));
    }

    bool zero() const { return digits_ == "0"; }
    bool integer() const { return scale_ == 0; }
    bool negative() const { return negative_; }
    bool odd() const { return integer() && (digits_.back() - '0') % 2; }
    int exponent() const { return static_cast<int>(digits_.size()) - 1 - scale_; }
    double mantissa() const {
        return ExactDecimal(digits_, static_cast<int>(digits_.size()) - 1, false).approximate();
    }

    // Bring down two decimal digits at a time. The next digit d adds
    // (20 * root + d) * d to the square, so successive trials differ by 2.
    ExactDecimal square_root(bool& approximate) const {
        if (zero()) return {};
        auto pairs = digits_;
        if (scale_ % 2) pairs += '0';
        if (pairs.size() % 2) pairs.insert(0, 1, '0');
        std::string root, remainder = "0", twice = "0";
        auto add = [](std::string& s, int carry) {
            for (auto i = s.size(); i && carry; ) {
                auto& c = s[--i];
                carry += c - '0';
                c = static_cast<char>('0' + carry % 10);
                carry /= 10;
            }
            if (carry) s.insert(0, std::to_string(carry));
        };
        int scale = (scale_ + 1) / 2;
        for (size_t i = 0; i < pairs.size() || remainder != "0"; i += 2) {
            if (i < pairs.size()) remainder.append(pairs, i, 2);
            else {
                if (i >= pairs.size() + 64) { approximate = true; break; }
                remainder += "00";
                ++scale;
            }
            strip(remainder);
            if (twice != "0") twice += '0';
            auto trial = twice;
            add(trial, 1);
            int digit = 0;
            while (compare(remainder, trial) >= 0) {
                subtract(remainder, trial);
                add(trial, 2);
                ++digit;
            }
            add(twice, 2 * digit);
            root += static_cast<char>('0' + digit);
        }
        return ExactDecimal(std::move(root), scale, false);
    }
    std::wstring text() const {
        std::wstring out(digits_.begin(), digits_.end());
        if (scale_) {
            if (out.size() <= static_cast<size_t>(scale_)) out.insert(0, scale_ + 1 - out.size(), L'0');
            out.insert(out.size() - scale_, 1, L'.');
        }
        if (negative_) out.insert(0, 1, L'-');
        return out;
    }
    double approximate() const { return std::wcstod(text().c_str(), nullptr); }

    ExactDecimal operator-() const {
        auto copy = *this;
        if (!zero()) copy.negative_ = !negative_;
        return copy;
    }

    bool operator<(const ExactDecimal& b) const {
        if (negative_ != b.negative_) return negative_;
        const int scale = std::max(scale_, b.scale_);
        const int order = compare(aligned(scale), b.aligned(scale));
        return negative_ ? order > 0 : order < 0;
    }

    ExactDecimal operator+(const ExactDecimal& other) const {
        const int scale = std::max(scale_, other.scale_);
        auto a = aligned(scale), b = other.aligned(scale);
        const bool swap = compare(a, b) < 0;
        if (swap) a.swap(b);
        if (negative_ != other.negative_) {
            subtract(a, b);
        } else {
            int carry = 0;
            for (size_t i = 0; i < b.size() || carry; ++i) {
                if (i == a.size()) { a.insert(0, 1, '1'); break; }
                auto& digit = a[a.size() - 1 - i];
                int d = digit - '0' + carry;
                if (i < b.size()) d += b[b.size() - 1 - i] - '0';
                digit = static_cast<char>('0' + d % 10);
                carry = d / 10;
            }
        }
        return ExactDecimal(std::move(a), scale, swap ? other.negative_ : negative_);
    }

    ExactDecimal operator*(const ExactDecimal& other) const {
        if (zero() || other.zero()) return {};
        const auto size = digits_.size() + other.digits_.size();
        if (size > limit + 1 && integer() && other.integer()) throw std::length_error("product");
        std::vector<int> product(size);
        for (size_t i = 0; i < digits_.size(); ++i) {
            if (digits_[i] == '0') continue;
            for (size_t j = 0; j < other.digits_.size(); ++j)
                product[i + j + 1] += (digits_[i] - '0') * (other.digits_[j] - '0');
        }
        std::string digits(size, '0');
        for (size_t i = size; i-- > 0;) {
            if (i) product[i - 1] += product[i] / 10;
            digits[i] = static_cast<char>('0' + product[i] % 10);
        }
        return ExactDecimal(std::move(digits), scale_ + other.scale_, negative_ != other.negative_);
    }

    // Keep the integer part even for recurring quotients too large for a
    // double. Signal truncation so the caller can label the approximation.
    std::optional<ExactDecimal> divide(const ExactDecimal& by, bool modulo = false,
                                       bool* approximate = nullptr) const {
        if (by.zero()) return std::nullopt;
        if (!modulo && by.digits_.find_last_not_of('0') == 0 && by.digits_.front() == '1') {
            const int shift = static_cast<int>(by.digits_.size()) - 1 - by.scale_;
            return ExactDecimal(digits_, scale_ + shift, negative_ != by.negative_);
        }
        const int scale = std::max(scale_, by.scale_);
        const auto numerator = aligned(scale), denominator = by.aligned(scale);
        std::string quotient, remainder = "0";
        auto step = [&](char digit) {
            if (remainder == "0") remainder[0] = digit;
            else remainder += digit;
            char q = '0';
            while (compare(remainder, denominator) >= 0) {
                subtract(remainder, denominator);
                ++q;
            }
            quotient += q;
        };
        for (auto digit : numerator) step(digit);
        if (modulo) {
            ExactDecimal r(std::move(remainder), scale, negative_);
            return !r.zero() && negative_ != by.negative_ ? r + by : r;
        }
        int places = 0;
        const int leading = std::max(0, by.exponent() - exponent());
        const int available = std::min(limit, limit - std::max(0, exponent() - by.exponent() + 1));
        const int max_places = std::min(available, leading + 64);
        while (remainder != "0") {
            if (places >= max_places) {
                if (!approximate) return std::nullopt;
                if (quotient.find_first_not_of('0') == quotient.npos) throw std::length_error("quotient");
                *approximate = true;
                break;
            }
            ++places;
            step('0');
        }
        return ExactDecimal(std::move(quotient), places, negative_ != by.negative_);
    }

    ExactDecimal rounded(int places, std::wstring_view mode) const {
        const int drop = scale_ - places;
        if (drop <= 0) return *this;
        const int keep = static_cast<int>(digits_.size()) - drop;
        const bool up = mode == L"round" ? keep >= 0 && digits_[keep] >= '5' :
                        mode == L"floor" ? negative_ : mode == L"ceil" && !negative_;
        ExactDecimal whole(keep > 0 ? digits_.substr(0, keep) : "0", 0, false);
        if (up) whole = whole + one();
        return ExactDecimal(whole.digits_, places, negative_);
    }
};

// Keep the original ratio when a decimal expansion would have to be rounded.
struct DecimalRatio {
    ExactDecimal numerator;
    ExactDecimal denominator = ExactDecimal::one();

    DecimalRatio operator+(const DecimalRatio& b) const {
        return {numerator*b.denominator + b.numerator*denominator, denominator*b.denominator};
    }
    DecimalRatio operator-() const { return {-numerator, denominator}; }
    DecimalRatio scaled(const ExactDecimal& factor) const { return {numerator*factor, denominator}; }
};
} // namespace palette
