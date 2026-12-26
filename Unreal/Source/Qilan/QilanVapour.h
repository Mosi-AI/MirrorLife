#pragma once
#include <cmath>

// A local energy and volume budget. Units are gram, mL, degree C and joule.
// A thermal substep advances predicted contents only. The drink ledger
// accepts one debit at the end of the frame before the next hand update.
namespace QBoil
{
constexpr double Sat=99.82,Latent=2256.4,Cp=4.18,WaterG=.9982;
constexpr double EmptyMl=1.e-9;
inline double Bound(double V,double A,double B){return V<A?A:V>B?B:V;}
inline double Smooth(double T)
{
    T=Bound(T,0.,1.);
    return T*T*(3.-2.*T);
}
enum class EVent {Pan,Spout,Rim};
struct FPhase
{
    EVent Vent=EVent::Pan;
    bool Submerged=false;
    double Removed=0.,LostG=0.,StepMl=0.,StepG=0.,Rate=0.,Strength=0.;
    double Humidity=.47,Ventilation=.08;
    void Begin(){StepMl=StepG=0.;}
    // Small free-surface loss before bulk boiling. A closed kettle vents
    // through its spout. More heat is available only from the energy budget.
    double SurfaceW(double C,double Ml)const
    {
        if(C<=54. || Ml<=EmptyMl || Submerged)return 0.;
        const double T=Bound((C-54.)/(Sat-54.),0.,1.);
        const double Area=Vent==EVent::Spout?.0117:Vent==EVent::Rim?.0338:.0621;
        const double Dry=Bound(1.17-Humidity*.401,.69,1.28);
        const double Air=1.+.212*Bound(Ventilation,0.,1.8);
        const double Available=Smooth(Ml/14.);
        return Latent*Area*Dry*Air*Available*T*T*T;
    }
    template <class TVessel>
    void Step(TVessel& V,double NetWatts,double Dt,double /*Ambient*/)
    {
        if(Dt<=0.)return;
        const double Capacity=V.HeatCapacity;
        const double Q=Dt*NetWatts;
        if(V.Ml<=EmptyMl || V.LiquidG<=0. || Submerged)
        {
            // Ambient is a heat-exchange boundary, never a floor on a cold refill.
            V.C=Bound(V.C+Q/Capacity,0.,Submerged?Sat:272.);
            return;
        }
        // Superheat is spent once. Latent loss is the larger of normal
        // surface evaporation and the heat exceeding the saturation point.
        const double Peak=V.C+Q/Capacity;
        const double Excess=(Peak-Sat)*Capacity;
        const double Air=SurfaceW(.5*(V.C+Peak),V.Ml)*Dt;
        const double Gmax=Bound(V.Ml*WaterG,0.,V.LiquidG);
        const double Energy=Bound(Excess>Air?Excess:Air,0.,Gmax*Latent);
        double G=Energy/Latent;
        if(G<=0.){V.C=Bound(Peak,0.,Sat);return;}
        if(Gmax-G<EmptyMl*WaterG)G=Gmax;
        const double Ml=G==Gmax?V.Ml:G/WaterG;
        V.Ml-=Ml;
        V.LiquidG-=G;
        V.HeatCapacity=Capacity-Cp*G;
        StepMl+=Ml;StepG+=G;
        Removed+=Ml;LostG+=G;
        // If the last film has vanished, any remaining energy now goes
        // only into the dry metal. A cold pan never emits mist.
        const double Other=Excess-G*Latent;
        V.C=V.Ml<=0. && Other>0.?Bound(Sat+Other/V.HeatCapacity,0.,272.):
            Bound(V.C+(Q-G*Latent)/Capacity,0.,Sat);
    }
    template <class TVessel>
    void Finish(const TVessel& V,double ThermalSeconds)
    {
        if(ThermalSeconds>1.e-9)Rate=StepMl/ThermalSeconds;
        if(Submerged || V.Ml<.002 || V.C<=56.){Strength=0.;return;}
        const double Hot=Smooth((V.C-56.)/40.);
        const bool Copper=Vent!=EVent::Pan;
        // A few mL of boiling water can absorb the full burner output.
        // Thin the last film, without disappearing early at the old 6 mL guard.
        const double Volume=Smooth(V.Ml/(Copper?1.45:18.));
        // 'Strength' drives condensed droplets only. It never affects mass.
        const double Flux=Bound(std::sqrt(Bound(Rate,0.,1.)/.52),0.,1.);
        const double Humid=Bound(.88+.27*Humidity,.84,1.17);
        const double Heat=Smooth((V.C-73.)/26.82);
        const double Plume=Copper?(.108+.161*Heat+(.892-.161*Heat)*Flux):(.182+.818*Flux);
        Strength=Bound(Hot*Volume*Humid*Plume,0.,1.);
    }
};
// 'Dye' measures colour-bearing drink equivalent, not water. Leave it
// in solution until saturation. Excess remains with the dry vessel and
// is cleared by the same reset as the original fill.
struct FRecord
{
    double Ml=0.,Trace=0.,ResidueKg=0.,TeaTrace=0.;
    void Reset(double& DryKg)
    {
        DryKg-=ResidueKg;
        *this=FRecord{};
    }
    template <class TMix>
    double Take(TMix& Liquid,double Request,double DyeKgPerMl,double& DryKg)
    {
        if(!(Request>0.) || !std::isfinite(Request) || !(Liquid.Ml>0.))return 0.;
        // Substeps and the single external debit sum in different orders.
        // Commit their shared terminal state rather than leaving a floating-point film.
        const double Volume=Request>=Liquid.Ml-EmptyMl?Liquid.Ml:Request;
        Liquid.Ml-=Volume;
        const double Precipitate=Bound(Liquid.Dye-Liquid.Ml,0.,Liquid.Dye);
        if constexpr(requires{Liquid.Retain(Liquid.Dye-Precipitate);})
            Liquid.Retain(Liquid.Dye-Precipitate);
        else Liquid.Dye-=Precipitate;
        Trace+=Precipitate;
        if constexpr(requires{Liquid.SaturateTea(TeaTrace);})
            Liquid.SaturateTea(TeaTrace);
        const double Solids=Precipitate*DyeKgPerMl;
        ResidueKg+=Solids;
        DryKg+=Solids;
        Ml+=Volume;
        return Volume;
    }
};
} // namespace QBoil
