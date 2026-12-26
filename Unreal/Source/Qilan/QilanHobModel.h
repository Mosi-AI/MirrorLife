#pragma once
#include <cmath>
#include "QilanVapour.h"

// Local demonstration only. SI thermal state, vessel volumes in mL and
// contact dimensions in scene cm. This model has no external device I/O.
namespace QHob
{
constexpr double Ambient=22.,PlateZ=97.954;
constexpr int Count=4,Vessels=2;
inline double X(int I){return 2965.1+(I<2?-20.3:20.3);}
inline double Y(int I){return 892.4+((I&1)?11.5:-11.5);}
inline double Limit(double X0,double A,double B){return X0<A?A:X0>B?B:X0;}
inline double Rating(int I){return I==1?3400.:I==3?1100.:1850.;}
inline int Contact(double Px,double Py,double Pz,double Upright,bool Carried)
{
    if(Carried || Upright<.983 || std::abs(Pz-PlateZ)>1.06)return -1;
    for(int I=0;I<Count;++I)
    {
        const double Dx=Px-X(I),Dy=Py-Y(I);
        if(Dx*Dx+Dy*Dy<=4.1*4.1)return I;
    }
    return -1;
}
enum class EKey {Power,Minus,Plus,Ignite,Temp,Stop,Gas,GasOn,GasOff,Watch,Manual,Boil,Heat1,Heat2,Heat3,Heat4};
enum class EProgram {Manual,Hold,Boil,Sear};
enum class EMessage {Idle,Heating,NoLine,GasClosed,NoPot,Dry,Overheat,Done,Limit,Stopped,Water,Occupied};
struct FPot
{
    double C=Ambient,Dry=.87,Ml=0.,Capacity=0.,LiquidG=0.,HeatCapacity=340.;
    int Zone=-1;
    bool Known=false;
    double TraceG=0.;
    QBoil::FPhase Phase;
    void Sample(int Identity,int On,double Kg,double Fill,double Full,double GrossKg,double ResidueG=0.,double FeedC=Ambient)
    {
        Zone=On>=0 && On<Count?On:-1;
        Dry=Limit(Kg,.1,8.);
        Capacity=Limit(Full,0.,10000.);
        const double Next=Limit(Fill,0.,Capacity);
        // Respect the drink ledger's true current mass, including dissolved
        // ingredients. Its inertia update is quantised during a live pour.
        const double Observed=(GrossKg-Dry)*1000.;
        const double Added=std::abs(Observed-Next)<=Next*.068+.015 && Observed>=0.?Observed:Next;
        TraceG=Limit(ResidueG,0.,1000.*Dry);
        // Keep solids' heat capacity on precipitation. Residue is already
        // included in the current dry mass reported by the drink ledger.
        HeatCapacity=(Dry-.001*TraceG)*(Identity==0?395.:427.)+QBoil::Cp*(TraceG+Added);
        // IceRange accounts for tap water, melting and poured liquids before
        // this sample. Only newly observed mass (such as immersion) is left.
        if(Known && Added>LiquidG)C-=(C-Limit(FeedC,0.,100.))*((Added-LiquidG)*QBoil::Cp/HeatCapacity);
        Ml=Next;LiquidG=Added;
        Known=true;
    }
    double Kg()const{return Dry+LiquidG*.001;}
};
struct FZone
{
    EProgram Mode=EProgram::Manual;
    EMessage Message=EMessage::Idle;
    int Level=2,Set=0,Load=-1;
    bool On=false,Firing=false,Watch=false;
    double Plate=Ambient,Watts=0.,Wh=0.,Free=0.,FreeThermal=0.,Age=0.,Soak=0.;
    double Remain(double Rate)const
    {
        if(!On || Load>=0)return 0.;
        // Explicit free-flame display has no countdown. An ordinary
        // empty preview still obeys both real and simulated limits.
        if(Watch)return -1.;
        const double Speed=Limit(Rate,1.,60.);
        double Left=(7200.-Age)/Speed;
        if(Left>6.-Free)Left=6.-Free;
        if(Left*Speed>90.-FreeThermal)Left=(90.-FreeThermal)/Speed;
        return Left>0.?Left:0.;
    }
    double Preview=0.,Spark=0.,Pulse=0.;
    void Stop(EMessage M)
    {
        On=Firing=Watch=false;
        Message=M;Watts=0.;
        Age=Soak=Free=FreeThermal=Spark=0.;
    }
    void Program(EProgram P)
    {
        Mode=P;
        Set=P==EProgram::Hold?70:P==EProgram::Boil?100:P==EProgram::Sear?180:0;
        Soak=0.;
    }
    void Nudge(int Sign)
    {
        switch(Mode)
        {
        case EProgram::Manual:Level=int(Limit(Level+Sign,1,4));break;
        case EProgram::Hold:Set=int(Limit(Set+Sign*5,45,90));break;
        case EProgram::Boil:Set=int(Limit(Set+Sign,91,100));break;
        case EProgram::Sear:Set=int(Limit(Set+Sign*5,125,220));break;
        }
        Soak=0.;
    }
    bool Warning()const
    {
        return Message==EMessage::NoPot || Message==EMessage::Dry || Message==EMessage::Water ||
               Message==EMessage::Overheat || Message==EMessage::Limit;
    }
};
struct FModel
{
    FZone U[Count];
    FPot P[Vessels];
    bool Electric=false,Gas=true,Header=true;
    int Focus=-1;
    bool Ready()const{return Header && Gas && Electric;}
    double Temperature(int I)const{return U[I].Load<0?U[I].Plate:P[U[I].Load].C;}
    bool Hot(int I)const{return Temperature(I)>52. || U[I].Plate>52.;}
    bool Show(int I)const
    {
        const FZone& Z=U[I];
        return Electric && (Z.On || Z.Preview>0. || Hot(I));
    }
    void Line(bool Available)
    {
        Electric=Available;
        if(!Ready())
            for(FZone& Z:U)
                if(Z.On)Z.Stop(!Electric?EMessage::NoLine:EMessage::GasClosed);
    }
    void Sense(int Which,int Burner,double Dry,double Ml,double Total,double GrossKg=-1.,double ResidueG=0.,double FeedC=Ambient)
    {
        if(Which<0 || Which>=Vessels)return;
        P[Which].Sample(Which,Burner,Dry,Ml,Total,GrossKg,ResidueG,FeedC);
    }
    void Attach()
    {
        for(int I=0;I<Count;++I)
        {
            int K=-1;
            for(int B=0;B<Vessels;++B)
                if(P[B].Zone==I){K=B;break;}
            FZone& Z=U[I];
            if(K!=Z.Load)
            {
                Z.Soak=Z.Free=Z.FreeThermal=0.;
                Z.Load=K;
                // A placed vessel inherits ordinary manual heat, never an
                // endlessly relighting empty zone when it is lifted again.
                if(Z.Watch)Z.Age=0.;
                Z.Watch=false;
            }
        }
    }
    bool Valid(FZone& Z)
    {
        if(Z.Load<0)return true;
        const FPot& Pot=P[Z.Load];
        if(Pot.C>=(Z.Load==0?127.:252.))
        {Z.Stop(EMessage::Overheat);Z.Preview=2.;return false;}
        const bool Automatic=Z.Mode==EProgram::Boil || Z.Mode==EProgram::Hold;
        // Keep the automatic minimum. Manual kettle heat follows the last
        // actual drop, whereas the independent dry pan can sear.
        if((Automatic && Pot.Ml<6.) || (Z.Load==0 && Pot.Ml<=QBoil::EmptyMl))
        {Z.Stop(EMessage::Dry);Z.Preview=2.;return false;}
        if(Z.Mode==EProgram::Sear && Pot.Ml>QBoil::EmptyMl)
        {Z.Stop(EMessage::Water);Z.Preview=2.;return false;}
        return true;
    }
    bool Key(int I,EKey Op)
    {
        if(I<0 || I>=Count)return false;
        Focus=I;
        FZone& Z=U[I];
        if(Op==EKey::Gas || Op==EKey::GasOn || Op==EKey::GasOff)
        {
            Gas=Op==EKey::Gas?!Gas:Op==EKey::GasOn;
            Line(Electric);
            if(Header && Gas && Z.Message==EMessage::GasClosed)Z.Message=EMessage::Idle;
            return true;
        }
        if(Op==EKey::Stop || (Z.On && Op==EKey::Power))
        {Z.Stop(EMessage::Stopped);Z.Preview=0.;return true;}
        if(!Electric){Z.Stop(EMessage::NoLine);return false;}
        const int HeatLevel=int(Op)-int(EKey::Heat1)+1;
        if(Op==EKey::Manual || Op==EKey::Boil || (HeatLevel>=1 && HeatLevel<=4))
        {
            const EProgram Target=Op==EKey::Boil?EProgram::Boil:EProgram::Manual;
            // Explicit selections never ignite. A mode change exits empty
            // display, while selecting manual or a level leaves it running.
            if(Target!=EProgram::Manual && Z.Watch)Z.Stop(EMessage::Stopped);
            if(Target!=Z.Mode || (Target==EProgram::Boil && Z.Set!=100))Z.Program(Target);
            if(HeatLevel>=1 && HeatLevel<=4)Z.Level=HeatLevel;
            Z.Preview=1.9;Z.Message=Z.On?EMessage::Heating:EMessage::Idle;
            if(Z.On)Valid(Z);
            return true;
        }
        if(Op==EKey::Temp || Op==EKey::Minus || Op==EKey::Plus)
        {
            if(Op==EKey::Temp && Z.Watch)Z.Stop(EMessage::Stopped);
            if(Op==EKey::Temp)Z.Program(EProgram((int(Z.Mode)+1)%4));
            else Z.Nudge(Op==EKey::Minus?-1:1);
            Z.Preview=1.9;
            Z.Message=Z.On?EMessage::Heating:EMessage::Idle;
            if(Z.On)Valid(Z);
            return true;
        }
        const bool Watch=Op==EKey::Watch;
        if(Op!=EKey::Power && Op!=EKey::Ignite && !Watch)return false;
        if(!Header || !Gas){Z.Stop(EMessage::GasClosed);return false;}
        if(Z.Plate>=326.){Z.Stop(EMessage::Overheat);Z.Preview=2.;return false;}
        if(Watch && Z.Load>=0)
        {
            if(!Z.On){Z.Message=EMessage::Occupied;Z.Preview=1.9;}
            return false;
        }
        if(Watch && Z.Watch && Z.On)return true;
        if(Watch){Z.Program(EProgram::Manual);Z.Watch=true;}
        if(Z.On)return true;
        if(!Valid(Z))return false;
        Z.On=true;Z.Firing=false;Z.Message=EMessage::Heating;
        Z.Preview=.65;Z.Spark=.22;
        Z.Pulse=.184;Z.Free=Z.FreeThermal=Z.Age=Z.Soak=0.;
        return true;
    }
    void Heat(int I,double Dt)
    {
        FZone& Z=U[I];
        const int K=Z.Load;
        FPot* Pan=K>=0?P+K:nullptr;
        const double Therm=Temperature(I);
        if(Z.On)
        {
            // Deliberate no-vessel display is not cooking time. Never
            // bypass thermal, electrical or fuel checks while displaying.
            if(!Z.Watch)Z.Age+=Dt;
            if(!Z.Watch && Z.Age>=7200.-1.e-8)Z.Stop(EMessage::Limit);
            else if(Z.Plate>=326.)Z.Stop(EMessage::Overheat);
            else if(Pan)Valid(Z);
        }
        if(Z.On && Pan && Z.Mode==EProgram::Boil)
        {
            Z.Soak=Therm>=Z.Set-.42?Z.Soak+Dt:0.;
            if(Z.Soak>2.8){Z.Stop(EMessage::Done);Z.Preview=2.;}
        }
        const bool Manual=Z.Mode==EProgram::Manual;
        const double Demand=Z.Set-Therm;
        if(!Z.On || Z.Spark>0.)Z.Firing=false;
        else if(!Pan || Manual || Demand>1.4)Z.Firing=true;
        else if(Demand<-.38)Z.Firing=false;
        constexpr double Tap[]={0.,.201,.411,.685,1.};
        const double Link=Pan?.86*(Z.Plate-Therm):0.;
        const double Radiate=K==0?1.13:1.83;
        const double Efficiency=K==0?.537:.514;
        // Estimate the gas opening that balances heat loss at this setpoint.
        // This keeps the simmering burner accurate under a heavy pan.
        const double EvapW=Pan?Pan->Phase.SurfaceW(Therm,Pan->Ml):0.;
        const double Balance=(Radiate*(Z.Set-Ambient)-Link+EvapW)/(Efficiency*Rating(I));
        const double Flow=!Pan && !Z.Watch?.31:Manual?Tap[Z.Level]:Limit(Balance+Demand*.068,.187,1.);
        Z.Watts=Z.Firing?Rating(I)*Flow:0.;
        Z.Wh+=Z.Watts*Dt/3600.;
        // The trivet exchanges heat with the vessel even after the valve closes.
        // Without a vessel the plume escapes above the grate. The exposed
        // trivet takes a smaller share, losing heat by convection and radiation.
        const double Rise=Z.Plate-Ambient;
        const double PlateIn=Z.Watts*(Pan?.13:.104);
        const double Loss=Rise*(Pan?1.41:1.51+.0015*Limit(Rise,0.,310.));
        Z.Plate=Limit(Z.Plate+(PlateIn-Loss-Link)*Dt/556.,0.,332.);
        if(Pan)
        {
            const double Source=Z.Watts*Efficiency+Link;
            Pan->Phase.Step(*Pan,Source-Radiate*(Therm-Ambient),Dt,Ambient);
            // Same substep as the final latent-heat debit, even on a 1 Hz client.
            if(Z.On && K==0 && Pan->Ml<=QBoil::EmptyMl){Z.Stop(EMessage::Dry);Z.Preview=2.;}
        }
    }
    void Advance(double Seconds,double Rate)
    {
        const double Real=Limit(Seconds,0.,1.);
        Attach();Line(Electric);
        for(FPot& V:P)V.Phase.Begin();
        const int Steps=1+int(Real*Limit(Rate,1.,60.)/.125);
        const double Frame=Real/Steps;
        const double Dt=Frame*Limit(Rate,1.,60.);
        for(int J=0;J<Steps;++J)
        {
            for(int I=0;I<Count;++I)
            {
                FZone& Z=U[I];
                Z.Preview=Limit(Z.Preview-Frame,0.,3.);
                Z.Spark=Limit(Z.Spark-Frame,0.,.35);
                Z.Pulse=Limit(Z.Pulse-Frame,0.,.35);
                if(Z.On && Z.Load<0 && !Z.Watch)
                {
                    // Placement grace follows wall time so a demo at 60x can
                    // still be manipulated without simulating minutes of dry gas.
                    Z.Free+=Frame;Z.FreeThermal+=Dt;
                    if(Z.Free>=6.-1.e-9 || Z.FreeThermal>=90.-1.e-9){Z.Stop(EMessage::NoPot);Z.Preview=1.65;}
                }
                Heat(I,Dt);
            }
            for(FPot& V:P)if(V.Zone<0)
                V.Phase.Step(V,-(V.C-Ambient)*(V.Phase.Submerged?11.8:1.48),Dt,Ambient);
        }
        for(FPot& V:P)V.Phase.Finish(V,Dt*Steps);
    }
};
} // namespace QHob
