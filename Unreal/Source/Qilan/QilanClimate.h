#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Real-time fronts, independent of the sun clock. QStorm owns drop/water mass.
// No engine utilities here: reproduce transitions with the headless unit test.
namespace QClimate
{
    enum EPreset : int { Seasonal, Blue, Cumulus, Blanket, Mist, Rime, Gale, Thunder, Passage, Shower, Rainband };
    struct FProfile
    {
        float Cover, Shade, Haze, Wind, Ice;
        int Precip;
    };
    inline constexpr FProfile Profiles[]={
        {.36f,.00f,.00f,.00f,.00f,0},  // preserve the authored seasonal sky
        {.01f,.00f,.00f,.00f,.00f,0},
        {.68f,.15f,.04f,.24f,.00f,0},
        {.96f,.72f,.15f,.31f,.00f,0},
        {.53f,.28f,.93f,.03f,.00f,0},
        {.18f,.00f,.15f,.04f,1.0f,0},
        {.63f,.25f,.08f,.98f,.00f,0},
        {1.0f,.98f,.27f,.90f,.00f,2},
        {.36f,.00f,.00f,.00f,.00f,0}, // driven by the front below
        {.82f,.49f,.12f,.29f,.00f,1},
        {1.0f,.83f,.23f,.53f,.00f,2},
    };
    inline float Soft(float U)
    {
        U=std::clamp(U,0.f,1.f);
        return U*U*(3.f-2.f*U);
    }
    struct FState
    {
        // Key is selected weather, Leg is actual weather along the moving front.
        int Key=Seasonal,Leg=Seasonal,Stroke=0;
        bool Active=false,ShowFlash=true,PulseAllowed=false;
        float Cloud=.36f,Overcast=0.f,Fog=0.f,Gust=0.f,Frost=0.f,ColdAir=0.f;
        float Rain=0.f,Snow=0.f,Flash=0.f,BoltAzimuth=0.f,BoltDistanceM=2200.f;
        float CloudDriftM=0.f,Heading=0.f,Noise=0.f,Energy=.75f;
        double Age=0.,Phase=0.,ToStrike=0.,Since=300.,Integrated=0.;
        std::uint32_t Seed=0x53b8ec47u;
        static constexpr float Turn=6.283185307179586f;
        static constexpr double Span=234.;
        float Random()
        {
            Seed=Seed*1664525u+1013904223u;
            return float(Seed>>8)*(1.f/16777216.f);
        }
        static int Segment(double T)
        {
            // A front passes the ridge in just under four minutes. No surprise
            // flashes: only an explicit thunderstorm produces lightning.
            if(T<32.)return Cumulus;
            if(T<55.)return Blanket;
            if(T<79.)return Shower;
            if(T<116.)return Rainband;
            if(T<139.)return Shower;
            if(T<160.)return Mist;
            if(T<200.)return Cumulus;
            return Blue;
        }
        int Drops()const{return Profiles[Leg].Precip;}
        bool Select(int Preset,float Aim)
        {
            if(Preset<Seasonal||Preset>Rainband||!std::isfinite(Aim))return false;
            if(Preset==Key)return true;
            Key=Preset;Age=0.;
            Leg=Key==Passage?Segment(0.):Key;
            Heading=std::fmod(std::fmod(Aim,Turn)+Turn,Turn);
            ToStrike=Key==Thunder?5.4+2.2*Random():0.;
            // Keep the last wave travelling. A new preset cannot relight it.
            PulseAllowed=false;Flash=0.f;
            Active=Active||Key!=Seasonal;
            return true;
        }
        void EnableBolt(bool Enable)
        {
            ShowFlash=Enable;
            if(!Enable){PulseAllowed=false;Flash=0.f;}
        }
        static float Approach(float A,float B,float Gain)
        {
            const float End=A+(B-A)*Gain;
            return std::abs(End-B)<.00065f?B:End;
        }
        // WindTarget belongs to the resident. A manually stilled garden stays still.
        float Breeze(float Set)const
        {
            if(!Active||Gust<=.001f||Set<=.001f)return Set;
            const float Band=std::clamp(.78f+.27f*Noise,.43f,1.f);
            const float Base=std::clamp(Set,0.f,2.f);
            return Base+(2.f-Base)*std::clamp(1.18f*Base,0.f,1.f)*Gust*Band;
        }
        // Effective air movement above the exposed garden. Animation gain is
        // separately bounded for flexible props. Use a single advective direction.
        float AirFactor()const
        {
            if(!Active)return 1.f;
            const float Jet=Soft((Gust-.24f)/.71f);
            return 1.f+Jet*(4.63f+1.41f*Noise);
        }
        void Advance(double Seconds,bool Winter,float Sun,float ActualPrecip)
        {
            if(!std::isfinite(Seconds)||Seconds<=0.)return;
            const double Dt=std::min(Seconds,.5);
            const float Delta=float(Dt);
            Since=std::min(300.,Since+Seconds);
            if(!Active)return;
            Age=std::min(3600000.,Age+Dt);
            if(Key==Passage)
            {
                if(Age>=Span)Age-=Span;
                Leg=Segment(Age);
            }
            const auto& Goal=Profiles[Leg];
            const float Water=std::clamp(ActualPrecip,0.f,1.f);
            Rain=Winter?0.f:Water;Snow=Winter?Water:0.f;
            // Time constants differ. Moist ground and hoarfrost linger after
            // a cold front; sunlight and liquid rain speed sublimation/melt.
            const float Day=std::clamp(Sun,0.f,1.f);
            const float Chill=Winter?1.f:.79f;
            const auto Gain=[Delta](float Rate){return 1.f-std::exp(-Delta*Rate);};
            // Manual rime calls in a cold air mass first. Residual ice lingers
            // after the air warms. Emit no frost on a still-warm patio.
            ColdAir=Approach(ColdAir,Goal.Ice,Gain(Goal.Ice>0.f?1.8f:.46f));
            const float Deposition=Soft((ColdAir-.938f)/.057f);
            const float TargetIce=Goal.Ice*Chill*(1.f-.22f*Day)*(1.f-Rain)*Deposition;
            const float Melt=.083f+.23f*Day+.67f*Rain;
            Frost=Approach(Frost,TargetIce,Gain(TargetIce>Frost?.52f:Melt));
            Cloud=Approach(Cloud,Goal.Cover,Gain(.93f));
            Overcast=Approach(Overcast,Goal.Shade,Gain(.82f));
            Fog=Approach(Fog,Goal.Haze,Gain(.74f));
            Gust=Approach(Gust,Goal.Wind,Gain(1.23f));
            Phase+=Dt;
            Noise=.63f*float(std::sin(Phase*1.073+.6))+.32f*float(std::sin(Phase*2.1))+
                .19f*float(std::cos(Phase*.353+1.7));
            Integrated+=Dt*(3.8*Gust+1.2*Overcast);
            CloudDriftM=float(Integrated);
            if(Key==Thunder)
            {
                ToStrike-=Dt;
                if(ToStrike<=0.)
                {
                    Stroke=Stroke>=999999?1:Stroke+1;
                    BoltAzimuth=std::fmod(Heading+Turn+(Random()-.5f)*.72f,Turn);
                    BoltDistanceM=Stroke%3==1?3650.f+550.f*Random():1400.f+2800.f*Random();
                    Energy=.65f+.35f*Random();
                    PulseAllowed=ShowFlash;
                    Since=0.;ToStrike=15.+19.*Random();
                }
                // A single soft envelope; never strobe, even when the clock
                // is accelerated. The long decay remains visible at low FPS.
                Flash=PulseAllowed&&ShowFlash?Soft(float(Since/.145))*Soft(float((.67-Since)/.525)):0.f;
            }
            else Flash=0.f;
            if(Key==Seasonal && Cloud==.36f && Overcast==0.f && Fog==0.f && Gust==0.f &&
                ColdAir==0.f && Frost==0.f && Water<=0.f)
            {
                Active=false;Noise=0.f;Phase=0.;
            }
        }
    };
}
