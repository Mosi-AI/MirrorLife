#pragma once
// Air envelope for the planted courtyard. The existing material field still
// handles world-space travel, canopy flutter, roots and the shape of each tip.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace QYardAir
{
    enum class EBand : unsigned char { Unchanged, Grass, Shrubs, Wood, Surface };
    struct FWeights
    {
        float Base, Grass, Shrubs, Wood, Surface;

        float For(EBand Band) const
        {
            switch(Band)
            {
                case EBand::Grass:   return Grass;
                case EBand::Shrubs:  return Shrubs;
                case EBand::Wood:    return Wood;
                case EBand::Surface: return Surface;
                default:             return Base;
            }
        }
    };

    inline float Smooth(float T)
    {
        T=std::clamp(T,0.f,1.f);
        return T*T*(3.f-2.f*T);
    }

    // A phase-local seed leaves the shared weather RNG untouched. Each parcel
    // has its own onset, duration, leading edge and shoulder. Adjacent parcels
    // never overlap, leaving a real, level pause after the last response.
    inline float Parcel(double Seconds)
    {
        if(!(Seconds>0.))return 0.f;
        constexpr double Window=9.65;
        const double Index=std::floor(Seconds/Window);
        std::uint32_t Seed=std::uint32_t(Index)*747796405u+2891336453u;
        auto Fraction=[&Seed]()
        {
            Seed=Seed*1664525u+1013904223u;
            return float(Seed>>8)*(1.f/16777216.f);
        };
        const float Since=float(Seconds-Index*Window)-(.20f+.94f*Fraction());
        const float Duration=4.12f+2.02f*Fraction();
        if(Since<=0.f || Since>=Duration)return 0.f;
        const float U=Since/Duration;
        const float Rise=.292f+.123f*Fraction();
        const float Tail=.408f+.108f*Fraction();
        const float Peak=.727f+.265f*Fraction();
        const float Fold=.89f+.109f*std::cos(9.4f*U+6.28f*Fraction());
        return Peak*Fold*Smooth(U/Rise)*Smooth((1.f-U)/Tail);
    }

    // A strong weather front owns its own gusts. The wind slider remains the
    // resident's base setting; zero never turns back into an automatic puff.
    inline float Release(float Gain,float Storm)
    {
        return std::max(Smooth((Gain-1.04f)/.60f),Smooth((Storm-.075f)/.425f));
    }
    inline FWeights Sample(double Clock,float Gain,float Setting,float Storm,bool Automatic)
    {
        if(!Automatic)return {Gain,Gain,Gain,Gain,Gain};
        if(!(Setting>.001f) || !(Gain>0.f))return {Gain,0.f,0.f,0.f,0.f};
        const float Floor=Release(Gain,Storm);
        if(Floor>=1.f)return {Gain,Gain,Gain,Gain,Gain};
        const auto Channel=[=](double Lag)
        {
            return Gain*(Floor+(1.f-Floor)*Parcel(Clock+1.85-Lag));
        };
        // The crown leads. Keep attached foliage and stems in phase, then
        // propagate through the shrub layer, lawn and finally the water.
        return {Gain,Channel(.31),Channel(.15),Channel(0.),Channel(.57)};
    }

    // Material phase runs at display speed. The low-frequency envelope needs
    // only one pass per simulation frame while a parcel is actually changing.
    inline bool Changing(double Clock,double Delta,float Gain,float Setting,float Storm,bool Automatic)
    {
        if(!Automatic || !(Delta>0.) || Setting<=.001f || !(Gain>0.f) || Release(Gain,Storm)>=1.f)return false;
        const auto Now=Sample(Clock,Gain,Setting,Storm,true);
        const auto Then=Sample(Clock-Delta,Gain,Setting,Storm,true);
        return Now.Grass!=Then.Grass || Now.Shrubs!=Then.Shrubs || Now.Wood!=Then.Wood || Now.Surface!=Then.Surface;
    }
}

#ifndef QILAN_YARD_MATH_ONLY
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
namespace QYardAir
{
    inline bool Automatic()
    {
        // Preserve explicit capture parameters and the authored fixed-step takes.
        static const bool Enabled=[]()
        {
            const TCHAR* Args=FCommandLine::Get();
            return !FParse::Param(Args,TEXT("QGust")) &&
                !FCString::Strifind(Args,TEXT("QWind=")) &&
                !FCString::Strifind(Args,TEXT("QShots=")) &&
                !FCString::Strifind(Args,TEXT("QSequence="));
        }();
        return Enabled;
    }

    // Called only for a wind-enabled MID. Keep indoor cuttings and the bath
    // and natatorium on their original drivers. Family is the authored season
    // tag; untagged hardwood is recognized from the same scene's material set.
    inline EBand Select(const FString& Name,const FString& Family)
    {
        if(Name.StartsWith(TEXT("Flex_")))return EBand::Unchanged;
        if(Family==TEXT("lawn"))return EBand::Grass;
        if(Family==TEXT("shrub"))return EBand::Shrubs;
        if(Family==TEXT("leaf") || Family==TEXT("maple") || Family==TEXT("evergreen"))return EBand::Wood;
        if(Name==TEXT("Pool") || Name==TEXT("Pond") || Name==TEXT("PoolReturn"))return EBand::Surface;
        if(Name==TEXT("QuietWater") || Name.StartsWith(TEXT("Lane")) ||
           Name.StartsWith(TEXT("PH_potted_")))return EBand::Unchanged;
        if(Name==TEXT("Petiole") || Name==TEXT("AcerCanes") || Name.StartsWith(TEXT("Somei")) ||
           Name.StartsWith(TEXT("Niwaki")) || Name.StartsWith(TEXT("Coppice")) || Name.StartsWith(TEXT("Silva")) ||
           Name.StartsWith(TEXT("PH_tree_small_")) || Name.StartsWith(TEXT("PH_island_tree_")) ||
           Name.StartsWith(TEXT("PH_jacaranda_tree_")) || Name.StartsWith(TEXT("PH_fir_sapling_")))return EBand::Wood;
        return EBand::Shrubs;
    }
}
#endif
