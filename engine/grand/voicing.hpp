#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace grand {
// The first 42 slots are six curves with seven movable ordinates each.
// Indices are serialized in host sessions and .rgp files. Append only.
enum Curve { Velocity, Pedal, Felt, Tuning, RingTime, Spread, Curves };
enum Adjustment { Cushion=Curves*7, Mass, Memory, Crown, Strike, Shank,
    Duplex, RearLength, WireLoss, PadDrag, ReturnSpeed, Alignment, AdjustmentCount };
struct Range {float lo,hi,neutral;};
inline constexpr Range profileRanges[]={
    {1,127,0},{0,127,0},{60,140,100},{-35,35,0},{60,150,100},{0,200,100}
};
inline constexpr Range parts[]={
    {80,125,100},{70,130,100},{35,190,100},{70,155,100},{80,120,100},{65,150,100},
    {0,175,100},{80,125,100},{35,200,100},{40,180,100},{50,170,100},{0,220,100}
};
static_assert(std::size(parts)==AdjustmentCount-Cushion);
constexpr int nodeX(int curve,int index){
    constexpr int midi[]={1,22,43,64,85,106,127};
    constexpr int notes[]={21,36,48,60,72,88,108};
    return curve==Velocity?midi[index]:curve==Pedal?16*(index+1):notes[index];
}
constexpr Range rangeOf(int index){
    if(index>=Cushion)return parts[index-Cushion];
    auto r=profileRanges[index/7];
    if(index<14)r.neutral=float(nodeX(index/7,index%7));
    return r;
}
struct Voicing {
    std::array<float,AdjustmentCount> values{};
    constexpr Voicing(){
        for(int i=0;i<AdjustmentCount;i++)values[i]=rangeOf(i).neutral;
    }
    bool valid()const noexcept{
        for(int i=0;i<AdjustmentCount;i++){
            auto r=rangeOf(i);
            if(!(values[i]>=r.lo&&values[i]<=r.hi))return false;
        }
        return true;
    }
    double factor(Adjustment id)const noexcept{return values[id]/100.;}
    // Shape-preserving cubic Hermite interpolation with harmonic tangents.
    // CC64 always has fixed stops at 0 and 127, including during automation.
    double value(Curve c,double x)const noexcept{
        const int end=c==Pedal?8:6;
        auto at=[&](int i)->int{
            if(c==Pedal)return i==8?127:16*i;
            return nodeX(c,i);
        };
        auto y=[&](int i)->double{
            if(c==Pedal&&(i==0||i==8))return at(i);
            return values[int(c)*7+i-(c==Pedal)];
        };
        if(x<=at(0))return y(0);
        if(x>=at(end))return y(end);
        int j=0;
        while(x>at(j+1))++j;
        const double a=y(j),b=y(j+1),h=at(j+1)-at(j),t=(x-at(j))/h;
        if(a==b)return a;
        auto slope=[&](int i){return (y(i+1)-y(i))/(at(i+1)-at(i));};
        auto tangent=[&](int i){
            if(i==0)return slope(0);
            if(i==end)return slope(end-1);
            double u=slope(i-1),v=slope(i);
            return u*v<=0?0.:2*u*v/(u+v);
        };
        const double d=(b-a)/h;
        return std::clamp(a+(x-at(j))*d+h*t*(1-t)*((1-t)*(tangent(j)-d)-t*(tangent(j+1)-d)),
                          std::min(a,b),std::max(a,b));
    }
};
}
