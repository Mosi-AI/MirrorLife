#pragma once
#include <cmath>
#include <cstdint>

namespace QScore
{
// Small stereo arrival model for the local instrument bus. Inputs are
// existing samples. No oscillator, resampling of the score or new voices.
// Delays in samples at 44.1 kHz. A 32-frame history holds 0.61 ms + interpolation.
struct FArrivalEar
{
    static constexpr double Rate=44100.;
    static constexpr double MaxTransit=.00061;
    static constexpr double TimeConstant=.011;
    static constexpr double Corner=1650.;
    static_assert(MaxTransit*Rate+2.<32.);
    float Past[32]{};
    unsigned Cursor=0;
    double Low=0.,Gain=1.,Soft=0.,Delay=0.,ToGain=1.,ToSoft=0.,ToDelay=0.;
    int Steps=0;
    bool Ready=false;
    void Aim(double Level,double Dark,double Samples) noexcept
    {
        if(Ready && ToGain==Level && ToSoft==Dark && ToDelay==Samples)return;
        ToGain=Level;ToSoft=Dark;ToDelay=Samples;
        if(!Ready)
        {
            Gain=ToGain;Soft=ToSoft;Delay=ToDelay;
            Ready=true;
        }
        else Steps=6791;
    }
    void Clear() noexcept
    {
        for(float& Sample:Past)Sample=0.f;
        Cursor=0;Low=0.;
        Gain=ToGain;Soft=ToSoft;Delay=ToDelay;Steps=0;
    }
    float Read(float In) noexcept
    {
        if(Steps)
        {
            if(--Steps)
            {
                constexpr double Slew=0.0020593073439869602; // 1-exp(-1/(TimeConstant*Rate))
                Gain+=Slew*(ToGain-Gain);
                Soft+=Slew*(ToSoft-Soft);
                Delay+=Slew*(ToDelay-Delay);
            }
            else {Gain=ToGain;Soft=ToSoft;Delay=ToDelay;}
        }
        Past[Cursor]=In;
        const unsigned At=static_cast<unsigned>(Delay);
        const double Alpha=Delay-At;
        const double X=double(Past[(Cursor-At)&31u])*(1.-Alpha)+double(Past[(Cursor-At-1u)&31u])*Alpha;
        Cursor=(Cursor+1u)&31u;
        constexpr double B=0.2094964761184216; // 1-exp(-2*pi*Corner/Rate)
        Low+=B*(X-Low);
        if(std::abs(Low)<1.e-20)Low=0.;
        return float(Gain*X+Soft*(Low-X));
    }
};
struct FArrivalPair
{
    FArrivalEar L,R;
    static double Bound(double V) noexcept{return V>0.?(V<1.?V:1.):0.;}
    void Aim(double Pan,double Level,double Rear,double Transfer,bool Aperture) noexcept
    {
        // Positive pan is to the right. Hold some energy in the far ear even
        // at ninety degrees. The room's reflections keep their own directions.
        const double Angle=(1.+.74*Pan)*.78539816339744831;
        const double Weight=Bound(Aperture?Transfer:1.-Transfer);
        auto Point=[&](FArrivalEar& Ear,double FarSide,double Pressure)
        {
            const double Side=Bound(FarSide)*Weight;
            const double Shade=.52*Side+(Aperture?0.:.23*Bound(Rear)*Weight);
            const double G=Aperture?1.:Level*Pressure;
            Ear.Aim(G,G*Shade,FArrivalEar::Rate*FArrivalEar::MaxTransit*Side);
        };
        Point(L,Pan,std::cos(Angle));Point(R,-Pan,std::sin(Angle));
    }
    void Clear() noexcept{L.Clear();R.Clear();}
    // A single apparent direction after the physical two-door route.
    // The final mute also clears the two sub-millisecond delay histories.
    void AtDoor(std::int16_t* Samples,int Frames,std::uint64_t Air,int QuietBefore) noexcept
    {
        const double Pan=double((Air>>42)&32767)*.0001-1.;
        const double Focus=double((Air>>28)&16383)*.0001;
        Aim(Pan,1.,0.,Focus,true);
        const bool Shut=(Air&16383)==0;
        auto Clip=[](float V){return std::int16_t(V<=-32768.f?-32768:V>=32767.f?32767:std::lround(V));};
        for(int J=0;J<Frames;++J,Samples+=2)
        {
            if(Shut&&QuietBefore+J+1>=6615)
            {
                Clear();
                for(int N=0;N<(Frames-J)*2;++N)Samples[N]=0;
                break;
            }
            Samples[0]=Clip(L.Read(float(Samples[0])));
            Samples[1]=Clip(R.Read(float(Samples[1])));
        }
    }
};
}
