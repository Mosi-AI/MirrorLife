#pragma once
#include "QilanMeniscus.h"
#include <vector>
#include <unordered_map>
#include <utility>

// Finite volumes on the contacted surface, not a circular decal. One bucket
// per x/y tile can contain multiple heights (table, shelf, floor). Distances
// are centimetres, fluxes and stored quantities are mL. Colour denotes the
// original drink, separately conserved through dilution and edge drips.
namespace QFilm
{
    using QPour::Mix;
    using QPour::Bound;
    using QPour::Sat;
    constexpr double Pitch=1.18, Area=Pitch*Pitch;
    constexpr int DX[4]={1,0,-1,0}, DY[4]={0,1,0,-1};
    constexpr int Wall=-1,Edge=-2,Unknown=-3;
    struct Response
    {
        double Pin;      // head at a dry advancing meniscus
        double Drag;     // viscous damping
        double Intake;   // saturated capillary uptake, cm/s
        double Porosity; // local storage depth in cm
        double Drying;   // surface evaporation, cm/s
        double Slip;     // kinetic friction multiplier when wet
    };
    inline Response Material(int I)
    {
        static constexpr Response Table[]={
            {.054, 8., .0014,.019,.00081,.55}, // honed stone
            {.069,12., .0067,.059,.00059,.67}, // oiled timber
            {.052, 6., .0000,.000,.00119,.48}, // metal
            {.091,14., .0081,.079,.00055,.69}, // rough rock
            {.095,18., .028, .14, .00049,.81}, // bark
            {.131,39., .27,  .94, .00036,.74}, // loam
            {.049, 7., .0003,.004,.00103,.49}, // glazed ware
            {.082,29., .127, .38, .00041,.85}, // textiles
            {.108,25., .084, .58, .00073,.79}  // cut turf above the soil
        };
        return Table[I>=0&&I<9?I:0];
    }
    // Relative rate in the room vs outdoors. Use FAO 56 (ch. 3, eq. 11)
    // to convert a temperature and RH to vapour pressure deficit. The free
    // surface transfer coefficients and the time scale are for the demo.
    inline double DryFactor(double T,double RH,double Vent)
    {
        T=Bound(T,-25.,55.);
        const double Es=.6108*std::exp(17.27*T/(T+237.3));
        const double Vpd=Es*Sat(1.-RH*.01);
        return Bound(Vpd*(.88+.24*std::sqrt(Bound(Vent,0.,5.)))/1.82,.03,2.75);
    }
    struct Air
    {
        double Room=1.,Garden=1.,Sun=0.;
        double At(double X,double Y,double Z)const
        {
            if(Z< -61.)return Room*.83;
            const bool Outside=X<1211. || Y<272. || Y>1409. || X>3547. || Z>739. || (Z>357. && X>2885.);
            return Outside?Garden:Room;
        }
    };
    struct Hit
    {
        double Z=-1.e6;
        int Kind=0;
    };
    struct Cell
    {
        int X=0,Y=0,Kind=0,Next=-1;
        int Adj[4]={Unknown,Unknown,Unknown,Unknown};
        double Z=0.,Flux[4]{},Wake=0.,Age=0.;
        int Color=0;
        Mix Free,Held,Pending;
        // Hue is a concentration marker, detached from water mass after
        // evaporation. A dilute re-wetting lifts the easily soluble part.
        double Residue=0.,AgeDry=0.,Window=-1.;
        // Band scales the visible edge only. DryTea stores actual equivalent,
        // so a strong coffee ring cannot create additional tracer on a wipe.
        double DryTea=0.;
        void Fade(double Keep,double& Exit)
        {
            const double Removed=DryTea*(1.-Keep);
            DryTea-=Removed; Exit+=Removed; Residue*=Keep;
        }
        // Composition of the dry marker, independent of film volume and
        // its current dominant flavour. Fade and pad abrasion already reduce
        // Residue, so the remaining fractions stay in the original ratio.
        float DryShare[Mix::Count]{};
        void Precipitate(const Mix& Solute,double Band)
        {
            if(!(Solute.Dye>0. && Band>0.))return;
            const double Amount=Solute.Dye*Band;
            const double Total=Residue+Amount;
            double Remainder=Solute.Dye;
            for(int I=0;I<Mix::Count;++I)
            {
                const double Dose=Bound(Solute.Portion[I],0.,Remainder);
                DryShare[I]=float((DryShare[I]*Residue+Dose*Band)/Total);
                Remainder-=Dose;
            }
            if(Remainder>0. && Color>=1 && Color<=Mix::Count)
                DryShare[Color-1]+=float(Remainder*Band/Total);
            Residue=Total;
        }
        bool Wet()const{return Free.Ml+Held.Ml>.0001;}
        bool Visible()const{return Wet() || Residue>.00015;}
        double Mark()const
        {
            if(Color<=0 || Residue<=.00015)return 0.;
            constexpr double Fixed[]={.245,.593,.125,.42,.38,.22,.13,.98,.075};
            const double VisibleFade=Sat((Residue-.00015)/.0027);
            return Fixed[Kind>=0&&Kind<9?Kind:0]*VisibleFade*Sat(Residue/(Residue+.064));
        }
        double Level()const{return Z+Free.Ml/Area;}
        double Soak()const{return Sat((.63*Held.Ml+Free.Ml)/(.086*Area));}
    };
    struct Grid
    {
        std::vector<Cell> P;
        std::unordered_map<std::uint64_t,int> Buckets;
        Mix Vapour,Runoff;
        double TraceDye=0.,TraceTea=0.;
        Air Ambient;
        int Live=0,Marked=0;
        static constexpr int Budget=21000;
        static int Index(double V){return int(std::floor(V/Pitch+.5));}
        static std::uint64_t Key(int X,int Y){return(std::uint64_t(std::uint32_t(X))<<32)|std::uint32_t(Y);}
        int Find(int X,int Y,double Z,double Range=.43)const
        {
            auto It=Buckets.find(Key(X,Y));
            if(It==Buckets.end())return -1;
            int Best=-1;
            for(int I=It->second;I>=0;I=P[I].Next)
            {
                double D=std::abs(P[I].Z-Z);
                if(D<Range){Best=I;Range=D;}
            }
            return Best;
        }
        int Insert(int X,int Y,Hit H)
        {
            int I=Find(X,Y,H.Z,.217);
            if(I>=0)return I;
            if(P.size()>=Budget)return -1;
            I=int(P.size());
            Cell C;
            C.X=X;C.Y=Y;C.Z=H.Z;C.Kind=H.Kind;
            auto Loc=Buckets.emplace(Key(X,Y),I);
            if(!Loc.second){C.Next=Loc.first->second;Loc.first->second=I;}
            P.push_back(C);return I;
        }
        void Deposit(double X,double Y,Hit H,Mix Q,int Color)
        {
            if(Q.Ml<=0.)return;
            const int Id=Insert(Index(X),Index(Y),H);
            if(Id<0){Runoff.Add(Q);return;}
            Cell& C=P[Id];
            if(Q.Dye>C.Free.Dye || !C.Color)C.Color=Q.Dominant(Color);
            // Drops that land directly on a dry mark get the same gentle
            // solvent action as inflow from a neighbouring cell.
            if(C.Residue>.00015 && Q.Ml>Q.Dye)
                C.Fade(std::exp(-2.46*(Q.Ml-Q.Dye)),TraceTea);
            C.Free.Add(Q);
            C.Wake=Sat(C.Wake+.36*Q.Ml);
            C.Age=0.;
        }
        template<class Query> int Adjacent(int I,int J,Query& Sample)
        {
            if(P[I].Adj[J]!=Unknown)return P[I].Adj[J];
            const int X=P[I].X+DX[J],Y=P[I].Y+DY[J];
            const double Z=P[I].Z;
            int Target=Find(X,Y,Z,.29);
            if(Target<0){
                const Hit H=Sample(X*Pitch,Y*Pitch,Z);
                if(H.Z<Z-.61)Target=Edge;
                else if(H.Z>Z+.43)Target=Wall;
                else Target=Insert(X,Y,H);
            }
            P[I].Adj[J]=Target;
            if(Target>=0)P[Target].Adj[J^2]=I;
            return Target;
        }
        // Update fluxes from one frozen height field, then commit all
        // transfers together. No scan direction can bias a spreading puddle.
        template<class Query,class Fall> void Step(double Dt,Query&& Sample,Fall&& Drip)
        {
            if(P.empty()||Dt<=0.)return;
            const int N=int(P.size());
            for(int I=0;I<N;I++)
            {
                if(P[I].Free.Ml<.002)continue;
                const Response R=Material(P[I].Kind);
                const double Head=P[I].Free.Ml/Area;
                const double A=std::exp(-R.Drag*Dt);
                const double Depth=Bound(Head,.004,1.77);
                double Sum=0.;
                for(int J=0;J<4;J++){
                    if(P[I].Adj[J]==Unknown && Head<R.Pin*.53)continue;
                    const int T=Adjacent(I,J,Sample);
                    Cell& C=P[I]; // sampling may have reallocated the array
                    double& F=C.Flux[J];
                    if(T==Wall){F=0.;continue;}
                    const bool Wet=T>=0 && P[T].Free.Ml>.003;
                    const double Bias=Wet?.0029:R.Pin*(T==Edge?.57:1.);
                    const double Other=T>=0?P[T].Level():C.Z;
                    const double D=C.Level()-Other-Bias;
                    const double Force=Bound(D,-2.7,2.7)*QPour::Gravity*Depth*Dt;
                    F=Bound(A*F+Force,0.,175.);
                    if(D<-.021 || (D<=0.&&!Wet))F*=.18;
                    Sum+=F*Dt;
                }
                if(Sum<1.e-10)continue;
                Cell& C=P[I];
                const double Scale=Dt*(std::min)(1.,C.Free.Ml*.49/Sum);
                for(int J=0;J<4;J++){
                    const int T=C.Adj[J];double& F=C.Flux[J];
                    if((T<0&&T!=Edge)||F<=0.)continue;
                    const Mix Part=C.Free.Sample(Scale*F);
                    F*=Scale/Dt;
                    C.Pending.Accumulate(Part,-1.);
                    if(T==Edge){
                        Drip((C.X+DX[J]*.78)*Pitch,(C.Y+DY[J]*.78)*Pitch,C.Z,DX[J],DY[J],Part,C.Color);
                    }else{
                        auto& To=P[T];
                        if(Part.Dye>To.Free.Dye || !To.Color)To.Color=C.Color;
                        To.Pending.Add(Part);
                    }
                }
            }
            Live=Marked=0;
            for(auto& C:P){
                const double Incoming=C.Pending.Ml;
                C.Free.Add(C.Pending);C.Pending={};
                if(C.Free.Dye>1.e-6)C.Color=C.Free.Dominant(C.Color);
                if(C.Free.Ml+C.Held.Ml<=1.e-10){
                    if(C.Residue>.00015){
                        C.AgeDry+=Dt;
                        if(C.AgeDry>119.)C.Fade(1.-Bound(.012*Dt,0.,1.),TraceTea);
                        if(C.Residue>.00015)++Marked;
                        else C.Fade(0.,TraceTea);
                    }
                    continue;
                }
                C.AgeDry=0.;
                C.Age+=Dt;
                C.Wake=Sat((C.Wake+Bound(Incoming*.57,0.,.62))*std::exp(-4.82*Dt));
                const Response R=Material(C.Kind);
                if(R.Porosity>0.){
                    const double Lack=Sat(1.-C.Held.Ml/(Area*R.Porosity));
                    auto M=C.Free.Take(R.Intake*Area*Dt*std::sqrt(Lack));
                    C.Held.Add(M);
                }
                const double K=Ambient.At(C.X*Pitch,C.Y*Pitch,C.Z)*(1.+Ambient.Sun*Sat(C.Window));
                const double Drying=Area*R.Drying*K*Dt;
                auto Lost=C.Free.Take(Drying);
                if(Lost.Dye>0. || Lost.Infusion>0.){
                    // More solute at a pinned drying front, less in the core.
                    int Open=0;
                    for(int J:C.Adj)if(J<0 || !P[J].Wet())++Open;
                    if(Lost.Infusion>0.){
                        C.DryTea+=Lost.Infusion;
                        if(!C.Color)C.Color=1;
                        C.Precipitate(Lost.Optical(),.58+.35*Open);
                    }else C.Precipitate(Lost,.58+.35*Open);
                }
                Vapour.Add(Lost.Ml,0.);TraceDye+=Lost.Dye;
                if(C.Free.Ml<.001){
                    Lost=C.Held.Take(.57*Drying);
                    if(Lost.Infusion>0.){
                        C.DryTea+=Lost.Infusion;
                        if(!C.Color)C.Color=1;
                        C.Precipitate(Lost.Optical(),1.);
                    }else C.Precipitate(Lost,1.);
                    Vapour.Add(Lost.Ml,0.);TraceDye+=Lost.Dye;
                }
                if(C.Residue>0. && Incoming>0. && C.Free.Ml>.002)
                    C.Fade(std::exp(-2.46*Incoming*(1.-C.Free.Ratio())),TraceTea);
                if(C.Wet())++Live;
                if(C.Residue>.00015)++Marked;
            }
        }
        Mix Total()const
        {
            Mix Q{};
            for(const auto& C:P){
                Q.Add(C.Free);Q.Add(C.Held);
            }
            return Q;
        }
        void Clear()
        {
            // The caller sends residual water to vapour. Keep this scalar dry.
            for(const auto& C:P)TraceTea+=C.DryTea+C.Free.Infusion+C.Held.Infusion;
            P.clear();Buckets.clear();Live=Marked=0;
        }
    };
}
