#pragma once
#include <algorithm>
#include <cmath>

// Separate exterior catchments, in metres and real seconds. Retain the
// high-water line as the drops drain, even if the wind dies first.
namespace QPaneRain
{
    struct FSurface
    {
        float Film=0.f,Height=0.f,Ice=0.f;
        float SentFilm=0.f,SentHeight=0.f,SentIce=0.f;

        bool Pending()const{return Film>0.f || Ice>0.f || SentFilm>0.f || SentIce>0.f;}
        void Step(float Dt,float Rain,float Speed,float Frost,float Head,float Lip,float Fall)
        {
            // Back-project the wind-driven path from the pane to the underside
            // of its projecting cap. The shader feathers this impact boundary.
            const float Top=Head-Lip*Fall/std::max(.01f,Speed);
            const float Open=std::clamp(Top/.22f,0.f,1.f);
            const float Catch=std::clamp(Speed*.71f,0.f,1.f);
            const float Goal=Rain*Open*std::sqrt(Catch);
            if(Goal>.001f)
            {
                const float Rate=Top>Height?1.82f:.43f;
                Height=Film==0.f?Top:Height+(Top-Height)*(1.f-std::exp(-Rate*Dt));
            }
            Film+=(Goal-Film)*(1.f-std::exp(-(Goal>Film?1.32f:.34f)*Dt));
            if(Film<.002f && Goal<.002f){Film=0.f;Height=0.f;}
            Ice=Frost;
        }
        bool Changed()
        {
            if(std::abs(SentFilm-Film)<.003f && std::abs(SentHeight-Height)<.008f &&
                std::abs(SentIce-Ice)<.0025f && !(Film==0.f && SentFilm>0.f) &&
                !(Ice==0.f && SentIce>0.f))return false;
            SentFilm=Film;SentHeight=Height;SentIce=Ice;
            return true;
        }
    };

    struct FFilm
    {
        FSurface Roof,West;
        double Meter=0.;
        bool Needed(float Rain,float Ice)const
        {
            return Rain>0.f || Ice>0.f || Roof.Pending() || West.Pending();
        }

        // RGB = incident film, reach above the sill, local edge frost.
        // Never re-submit an idle zero or a constant frost value.
        int Tick(double Seconds,float Rain,float Ice,float East,float North)
        {
            if(!(Seconds>0.) || !Needed(Rain,Ice))return 0;
            const float Dt=float(std::min(Seconds,.5));
            // Positive Y points into the garden. Rain drives into the
            // south-facing roof lite along -Y, into the west panes along +X.
            // Fall accounts for the X drag of the size-dependent drops.
            Roof.Step(Dt,Rain,-North,Ice,10.188f-7.461f,.216f,5.25f);
            West.Step(Dt,Rain,East,Ice*.74f,6.85f-4.325f,1.00f,6.22f);
            Meter+=Dt;
            if(Meter<.1 && (Roof.Film>0.f || West.Film>0.f || Ice>0.f))return 0;
            Meter=0.;
            return (Roof.Changed()?1:0) | (West.Changed()?2:0);
        }
    };
}
