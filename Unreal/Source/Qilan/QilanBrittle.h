#pragma once
// SI units at this boundary. Impact response is an interactive approximation,
// not material testing data. Normal impulse provides a contact witness even
// when several Chaos substeps fit into one streamed frame.
#include <algorithm>
#include <cmath>

namespace QBrittle
{
enum class Stock : int { Glass,Porcelain,Stoneware };
struct Strike
{
    int Family=0;       // as Stock
    int Floor=0;        // QilanContact surface family
    double Kg=.22,Other=0.;    // other==0 for an immovable body
    double Normal=0.;   // closing speed at the patch, including spin
    double Impulse=0.;  // received N s
    double Rim=0.;      // 0 at the foot, 1 at an exposed lip
    double Condition=1.;
    double Wet=0.;
    bool Held=false;
};
struct Outcome
{
    double Speed=0.,Joules=0.,Ratio=0.,Loudness=0.;
    bool Failed=false;
    int Grade=0;
};
inline double Clamp(double X,double A=0.,double B=1.){return std::max(A,std::min(B,X));}
inline Outcome Evaluate(const Strike& S)
{
    Outcome R;
    if(S.Family<0||S.Family>2 || !(S.Kg>0.)||!(S.Impulse>0.) ||
       !std::isfinite(S.Normal+S.Impulse+S.Kg+S.Other+S.Condition+S.Rim+S.Wet))return R;
    const double M=Clamp(S.Kg,.015,8.);
    const double Mu=S.Other>0.?M*Clamp(S.Other,.003,100.)/(M+Clamp(S.Other,.003,100.)):M;
    // Resting constraint normals can be large at low FPS. Require prior
    // closing motion and a real collision impulse. Limit a glancing blow
    // by the impulse along the contact normal, never by total hand speed.
    const double DV=Clamp(S.Impulse/Mu,0.,20.);
    const double Speed=Clamp(S.Normal,0.,15.);
    if(Speed<.20||DV<.055)return R;
    R.Speed=std::min(Speed+.085,std::min(.78*Speed+.22*DV,2.80*DV+.16));
    constexpr double Bearing[]={1.,.63,1.06,.90,.27,.094,.97,.047,1.03,.99,.081,.39,.12,.14,.19,.27};
    constexpr double Work[]={.716,.972,1.133};
    const double Hardness=S.Floor>=0&&S.Floor<16?Bearing[S.Floor]:.88;
    const double F=Clamp(S.Condition,.82,1.21);
    const double RimFactor=1.055-.32*Clamp(S.Rim);
    const double Strength=Work[S.Family]*std::pow(M/.229,.74)*RimFactor*F;
    R.Joules=.5*Mu*R.Speed*R.Speed;
    R.Ratio=R.Joules*Hardness*(1.-.85*Clamp(S.Wet))/Strength;
    R.Failed=!S.Held && R.Ratio>=1. && R.Speed>1.92;
    R.Grade=R.Ratio>=2.03?1:0;
    R.Loudness=Clamp(std::sqrt(R.Joules*Hardness)*.61,.0,1.);
    return R;
}
}
