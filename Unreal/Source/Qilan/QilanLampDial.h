#pragma once
#include <cmath>

// The electrical request is independent of the transient in the driver.
// This small type is also exercised by the detached, engine-free CPU test.
namespace QLocalLamp
{
    enum class EControl : unsigned char { Toggle, Level, Tone, On, Off, Follow };

    struct FDial
    {
        bool Enabled=true;
        bool Manual=false;
        int Level=100;
        int Tone=0;

        bool Apply(EControl Control,int Value,bool Power,bool Emitting,bool NightOnly)
        {
            if(!Power || Value < -1)return false;
            const bool Live=Enabled && (Manual || !NightOnly || Emitting);
            if(Control==EControl::Follow)
            {
                *this=FDial();
                return true;
            }
            switch(Control)
            {
                case EControl::Toggle: Enabled=!Live;break;
                case EControl::On: Enabled=true;break;
                case EControl::Off: Enabled=false;break;
                case EControl::Level:
                    if(Value>100)return false;
                    Enabled=Value!=0;
                    // Off remembers the last non-zero level for the next tap.
                    if(Value>0)Level=Value;
                    if(Value<0)Level=Level<25?25:Level<50?50:Level<75?75:Level<100?100:25;
                    break;
                case EControl::Tone:
                    if(Value>3)return false;
                    Tone=Value<0?(Tone+1)%4:Value;
                    Enabled=true;
                    break;
                default:return false;
            }
            Manual=true;
            return true;
        }
    };

    struct FBallast
    {
        float Level=1.f;
        float Bias=0.f;

        bool Step(const FDial& Goal,float Native,float Dt,bool Snap)
        {
            const float Set=Goal.Tone==1?2350.f:Goal.Tone==2?3150.f:Goal.Tone==3?4050.f:Native;
            const float Target=Goal.Enabled?.01f*float(Goal.Level):0.f;
            const float Offset=Set-Native;
            if(Target==Level && Bias==Offset)return false;
            if(Snap){Level=Target;Bias=Offset;return true;}
            if(!(Dt>0.f))return false;
            Level+=(Target-Level)*(1.f-std::exp(-19.f*Dt));
            Bias+=(Offset-Bias)*(1.f-std::exp(-13.5f*Dt));
            if(std::abs(Target-Level)<.0003f)Level=Target;
            if(std::abs(Offset-Bias)<.27f)Bias=Offset;
            return true;
        }
        float Kelvin(float Planned) const
        {
            const float Value=Planned+Bias;
            return Value<2050.f?2050.f:Value>4650.f?4650.f:Value;
        }
    };
}
