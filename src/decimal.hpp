#pragma once

#include <cmath>

namespace palette {
// Divide integer coefficients once, instead of multiplying two rounded binary
// fractions. Only use a scale when it represents the operand without loss.
inline double decimal_product(double a, double b, bool divide=false) {
    constexpr double limit=0x1p53;
    auto scale=[](double x){
        double s=1;
        while(s<1e12 && std::round(x*s)/s!=x)s*=10;
        return s;
    };
    const double sa=scale(a), sb=scale(b);
    const double x=std::round(a*sa), y=std::round(b*sb);
    if(x/sa==a && y/sb==b && std::abs(x)<limit && std::abs(y)<limit){
        // Cancel powers of ten before scaling TB to bytes, for example.
        if(!divide && sb==1 && std::fmod(y,sa)==0)return x*(y/sa);
        if(!divide && sa==1 && std::fmod(x,sb)==0)return y*(x/sb);
        const double numerator=divide ? x*sb : x*y;
        const double denominator=divide ? sa*y : sa*sb;
        if(std::abs(numerator)<=limit && std::abs(denominator)<=limit)
            return numerator/denominator;
    }
    return divide ? a/b : a*b;
}
}
