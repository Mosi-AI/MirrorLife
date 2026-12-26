#pragma once
// In-world services, SI at the boundary. An intentionally lumped simulation:
// no external I/O, no building protection/sizing or drinking-water guarantees.
// Avoid engine dependencies so the same model can be exercised with a virtual clock.
#include <cmath>
#include <cstdint>
#include "QilanEngagement.h"
namespace QSupply
{
enum EPort
{
    POven,PCombi,PHood,PCold,PWine,PRice,PAir,PDish,PPlate,PGrate,PHob,
    PEspresso,PGrinder,PWasher,PDryer,PDesk,PPure,POskar,PDock,PNural,
    PVent,PRack,PClimate,PMedia0,PMedia1,PMedia2,PMedia3,PMedia4,
    PStride,PRally,PJade,PBoost,PPurifier,PHeater,PBasin,PRead,PPleat,PNook,PKtvLamp,Ports
};
enum EValve
{
    VInlet,VFilter,VRO,VHot,VKitchen,VLinen,VGround,VUpper,VLower,VRoof,VGarden,VGas,VCook,VDrink,Valves
};
enum EFeed { FKitchen,FLinen,FGround,FUpper,FLower,FRoof,FGarden,FRO,FHot,FGas,Feeds };
inline constexpr int Branches=13;
inline constexpr const char* PortName[]={
    "oven","combi","hood","cold","wine","rice","air","dish0","plate","grate","hob",
    "espresso","grinder","washer","dryer","desk","pure","oskar","dock","nural",
    "vent","rack","climate","media0","media1","media2","media3","media4",
    "stride","rally","jade","boost","purifier","heater","basin","read","pleat","nook","ktv"
};
inline constexpr const char* ValveName[]={
    "inlet","filter","ro","hot","kitchen","linen","ground","upper","lower","roof","garden","gas","cook","drink"
};
inline constexpr int Branch[]={
    2,2,2,0,0,1,1,3,10,10,2,1,1,4,4,6,5,5,5,5,8,6,8,7,7,7,7,7,9,9,9,11,11,12,-1,5,5,5,5
};
inline constexpr int Zone[]={
    1,1,1,1,0,1,1,1,7,7,1,1,1,1,1,4,0,3,1,3,6,6,0,12,12,12,12,12,9,9,8,6,6,6,13,0,0,1,10
};
inline constexpr int Rated[]={
    2200,3680,6900,3680,5500,3680,3680,4400,5500,4400,5500,2200,4400
};
static_assert(sizeof(Branch)/sizeof(int)==Ports && sizeof(Zone)/sizeof(int)==Ports &&
    sizeof(PortName)/sizeof(PortName[0])==Ports && sizeof(ValveName)/sizeof(ValveName[0])==Valves &&
    sizeof(Rated)/sizeof(int)==Branches);
inline constexpr int TapZone(int I)
{
    constexpr int Area[]={FKitchen,FUpper,FUpper,FUpper,FUpper,FGround,FGround,FLinen,FLower,FLower,FRoof,FUpper};
    return I>=0&&I<12?Area[I]:-1;
}
inline constexpr int RainZone(int I){return I<0||I>=5?-1:I<2?FUpper:I<4?FGround:FLower;}
inline constexpr int GalleyPort(int I){return I>=0&&I<=10?I-(I>=8):-1;}
inline constexpr int HomePort(int I){return I<0||I>9?-1:PDesk+(I>7?7:I);}
inline constexpr int SupplyMissing=-1, BranchOpen=-2, ZoneOpen=-3, MainOpen=-4, Tripped=-5;
inline constexpr double Limit(double X,double Lo,double Hi){return X>Lo?(X<Hi?X:Hi):Lo;}
inline constexpr double Unit(double X){return Limit(X,0.,1.);}
inline constexpr std::uint64_t Pin(int N){return std::uint64_t(1)<<N;}
inline constexpr unsigned Bit(int N){return 1u<<N;}
inline void Set(unsigned& Mask,int N,bool B){if(B)Mask|=Bit(N);else Mask&=~Bit(N);}
using Lead=QPin::Lead;
struct Tally
{
    double Watts[Ports]={};
    double DirectMl=0.,HeatedMl=0.,ProductMl=0.,GardenMl=0.,DrainMl=0.,GasW=0.;
    // Accelerated appliances retain the instantaneous rating. Their totals
    // follow the appliance clocks, including short pulses between frames.
    double GasWh=-1.,CookingWh=-1.,ShadeW=0.,LightW=0.,MusicW=0.;
    void Load(int I,double W){if(I>=0&&I<Ports)Watts[I]+=Limit(W,0.,30000.);}
    void Use(double Ml,double HotMl=0.){DirectMl+=Limit(Ml,0.,1.e6);HeatedMl+=Limit(HotMl,0.,Ml);}
    void Drink(double Ml){ProductMl+=Limit(Ml,0.,1.e6);}
    void Drain(double Ml){DrainMl+=Limit(Ml,0.,1.e6);}
};
struct Model
{
    // A finite air cushion in the delivery line, a drinking-water accumulator
    // downstream of a non-return valve and a separate mixed service cylinder.
    static constexpr double Capacity=8.,Life=4200.,Cylinder=180.,Cold=16.,Target=55.;
    bool Main=true,Heating=false,Drawn=false;
    unsigned Isolated=0,Trip=0,Valving=Bit(VDrink)-1,Lines=0x7fff;
    std::uint64_t Connected=Pin(Ports)-1,Interrupted=0;
    bool FlameCut=false;
    double Stress[Branches]={},Demand[Branches]={},Watts[Ports]={};
    double Pressure=355.,Raw=224.,Product=Capacity,Used=0.,HotC=Target;
    double Flow=0.,Meter=0.,Gas=0.,GasMeter=0.,Power=0.,Energy=0.,Production=0.,Waste=0.;
    double Buffered=0.,Cushion=0.,Discarded=0.,Consumed=0.,Served=0.,Reject=0.,GardenMeter=0.;
    double HeadLoss=0.,StreetLoss=0.,TotalMade=0.;
    int Changes=0;
    double Lighting=0.,Drapery=0.;
    // Battery in the autonomous cleaner. The wall charger and the mobile
    // load are separate. A full pack draws standby, not charging power.
    static constexpr double Pack=74.;
    double Charge=Pack;
    void Dock(double T,bool Away,bool Standby)
    {
        T=Limit(T,0.,.5);
        if(!(T>0.))return;
        const bool Source=Live(PDock)&&!Away;
        const double Wattage=Source?Limit((Pack-Charge)*3600./(.872*T),0.,39.):0.;
        const double Use=Away?(Standby?2.3:47.):0.;
        Charge=Limit(Charge+(Wattage*.872-Use)*T/3600.,0.,Pack);
        Frame.Load(PDock,Wattage+(Away?1.5:2.1));
    }
    Tally Frame;
    bool Open(int V)const{return V>=0&&V<Valves&&(Valving&Bit(V))!=0;}
    bool In(int I)const{return I>=0&&I<Ports&&(Connected&Pin(I))!=0;}
    bool Closed(int B)const{return B>=0&&B<Branches&& !((Isolated|Trip)&Bit(B));}
    bool ZoneOn(int L)const{return Main&&L>=0&&L<15&&(Lines&Bit(L))!=0;}
    int Upstream(int I)const
    {
        if(I<0||I>=Ports)return SupplyMissing;
        const int B=Branch[I];
        if(B>=0)
        {
            if(Trip&Bit(B))return Tripped;
            if(Isolated&Bit(B))return BranchOpen;
        }
        if(!Main)return MainOpen;
        return ZoneOn(Zone[I])?0:ZoneOpen;
    }
    int Fault(int I)const{return In(I)?Upstream(I):SupplyMissing;}
    bool Live(int I)const{return !Fault(I)&&!(Interrupted&Pin(I));}
    // Two amplifier floor boxes share the dedicated audiovisual breaker.
    bool RecitalLive()const{return Closed(7)&&ZoneOn(12);}
    bool GasPath()const{return Open(VGas)&&Open(VCook)&&!FlameCut;}
    // Latched falling edges are consumed only after each device has stepped.
    // Even two opposite clicks in one low-FPS streaming frame interrupt a cook.
    void Latch()
    {
        for(int I=0;I<Ports;++I)if(Fault(I))Interrupted|=Pin(I);
        if(!Open(VGas)||!Open(VCook)||!Live(PHob))FlameCut=true;
    }
    void SetZone(unsigned Z){Lines=Z&0x7fffu;Latch();}
    void SetMain(bool B){Main=B;Latch();}
    void Plug(int I,bool B)
    {
        if(I<0||I>=Ports||(Drawn&&I==PPurifier&&B))return;
        if(B)Connected|=Pin(I);else Connected&=~Pin(I);
        Latch();
    }
    void Breaker(int B,bool On)
    {
        if(B<0||B>=Branches)return;
        Set(Isolated,B,!On);
        if(On&&(Trip&Bit(B))){Trip&=~Bit(B);Stress[B]=.31;}
        Latch();
    }
    void Valve(int I,bool B){if(I>=0&&I<Valves&&!(Drawn&&I==VRO&&B)){Set(Valving,I,B);Latch();}}
    double LifeLeft()const{return 100.*Unit(1.-Used/Life);}
    bool Withdraw()
    {
        if(Open(VRO)||In(PPurifier)||Drawn||Used<=0.)return false;
        Drawn=true;return true;
    }
    bool Replace()
    {
        if(!Drawn&&!Withdraw())return false;
        Drawn=false;Used=0.;++Changes;return true; // cartridge change leaves the isolated storage vessel intact
    }
    double Feed(int I)const
    {
        if(I==FGas)return GasPath()?1.:0.;
        if(I==FRO)return Open(VRO)&&Product>.001?Unit(.14+.86*std::sqrt(Unit(Product/Capacity))):0.;
        if(I==FHot)return Open(VHot)?Unit(Pressure/287.):0.;
        // CWgardenIso sits on the same boosted manifold as the house.
        // The check on the buried lateral has its own opening pressure.
        if(I==FGarden)return Open(VGarden)?Unit((Pressure-44.)/253.):0.;
        if(I<0||I>FRoof||!Open(VKitchen+I))return 0.;
        constexpr double StaticHead[]={33.,34.,36.,72.,-24.,108.};
        if(Pressure<1.)return 0.;
        return Unit((Pressure-StaticHead[I])/268.)*Unit(Pressure/32.);
    }
    double Drinking()const{return Open(VKitchen)?Feed(FRO):0.;}
    double Tap(int I)const
    {
        // The small RO spout shares the island lever. Restrict a drinking fill
        // to a fraction of the sink's rated discharge, including tank rundown.
        if(I==0&&Open(VDrink))return .39*Drinking();
        return Feed(TapZone(I));
    }
    // Leave sufficient water for the trapezoidal shutoff tail of the tap.
    // This also bounds a mid-frame switch from full mains to a depleted tank.
    double TapLimit(double Rate)const
    {
        const double Left=1000.*Product-Frame.ProductMl;
        return Rate>0.?Unit(Left/(Rate*.338)):0.;
    }
    double Rain(int I)const{return Feed(RainZone(I));}
    double Warm()const{return Cold+(HotC-Cold)*Unit(Feed(FHot)*2.);}
    void Hydraulics(double T);
    bool Advance(double Seconds);
};

inline void Model::Hydraulics(double T)
{
    const auto Ease=[T](double A,double B,double Tau){return B+(A-B)*std::exp(-T/Tau);};
    const bool Inlet=Open(VInlet),Trunk=Inlet&&Open(VFilter);
    const bool Boost=Live(PBoost)&&Trunk;
    const double Direct=Limit(.001*Frame.DirectMl,0.,1.e4),Outside=Limit(.001*Frame.GardenMl,0.,1.e4);
    const double ServedRO=Limit(.001*Frame.ProductMl,0.,Product);
    Served+=ServedRO;
    Product-=ServedRO;
    // Feed water separates into permeate and reject. No debit to the street
    // meter when someone draws solely from storage. The membrane shuts at full.
    const bool Make=Live(PPurifier)&&Open(VRO)&&Trunk&&Pressure>99.&&Used<Life;
    const double ProductionLimit=(.016+.009*Unit(Pressure/350.))*(1.-.48*Unit(Used/Life));
    const double Recovery=.555+.082*Unit(Pressure/350.);
    const double Made=Make?Limit(T*ProductionLimit,0.,Limit(Capacity-Product,0.,Life-Used)):0.;
    const double Brine=Made*(1./Recovery-1.);
    Used+=Made;Product+=Made;TotalMade+=Made;Reject+=Brine;
    Production=60.*Made/T;
    Frame.Load(PPurifier,Made>0.?53.+14.*Unit(Pressure/350.):1.2);
    // Line volume is finite. Closing a stop leaves a brief pressure tail.
    // Meter its refill once at the upstream tee, not again at the tap.
    if(!Trunk)Buffered+=Direct;
    if(!Trunk)Cushion+=Outside;
    const double Refill=Trunk?Limit(Buffered,0.,.283*T):0.;
    const double GardenFill=Trunk?Limit(Cushion,0.,.175*T):0.;
    Buffered-=Refill;Cushion-=GardenFill;
    const double Intake=(Trunk?Direct:0.)+Refill+Made+Brine;
    const double GardenIn=(Trunk?Outside:0.)+GardenFill;
    Meter+=Intake+GardenIn;GardenMeter+=GardenIn;Consumed+=Direct+Outside;
    Flow=60.*(Intake+GardenIn)/T;
    const double WasteL=Brine+.001*Limit(Frame.DrainMl,0.,1.e7);
    Waste=60.*WasteL/T;Discarded+=WasteL;
    const double Rate=Flow;
    HeadLoss=Ease(HeadLoss,Limit(.037*Rate*Rate,0.,168.),.383);
    StreetLoss=Ease(StreetLoss,Limit(.013*Flow*Flow,0.,133.),.467);
    Raw=Ease(Raw,Inlet?224.-StreetLoss:0.,Inlet?.219:.24);
    const double Goal=Trunk?Limit(Boost?355.-HeadLoss-.18*StreetLoss:Raw-22.-.48*HeadLoss,0.,370.):0.;
    Pressure=Ease(Pressure,Goal,Trunk?.37:.241);
    if(!Trunk&&Pressure<.93)Pressure=0.;
    if(!Inlet&&Raw<.93)Raw=0.;
    Frame.Load(PBoost,Boost&&(Rate>.1||Pressure<329.)?114.+486.*Unit(Rate/43.):2.3);
    const double Draw=Limit(.001*Frame.HeatedMl,0.,Direct);
    HotC=Cold+(HotC-Cold)*std::exp(-Draw/Cylinder);
    HotC=Ease(HotC,21.,282000.);
    // Storage provides heat after electric isolation, with thermostatic restart.
    if(HotC<=Target-3.)Heating=true;
    if(HotC>=Target)Heating=false;
    const double HeatW=Heating&&Live(PHeater)?Limit((Target-HotC)*Cylinder*4186./(.965*T),0.,3150.):0.;
    Frame.Load(PHeater,HeatW+1.6);
    HotC+=HeatW*.965*T/(4186.*Cylinder);
    Gas=GasPath()&&Live(PHob)?Limit(Frame.GasW,0.,35000.)/10250.:0.;
    const double Applied=GasPath()&&Live(PHob)?Frame.GasWh:-1.;
    GasMeter+=Applied<0.?Gas*T/3600.:Applied/10250.;
}
inline bool Model::Advance(double Seconds)
{
    if(!(Seconds>0.)){Frame=Tally{};return false;}
    const double T=Limit(Seconds,1.e-6,.5);
    Hydraulics(T);
    Power=0.;
    for(double& B:Demand)B=0.;
    for(int I=0;I<Ports;++I)
    {
        Watts[I]=Live(I)?Frame.Watts[I]:0.;
        Power+=Watts[I];
        if(Branch[I]>=0)Demand[Branch[I]]+=Watts[I];
    }
    Lighting=ZoneOn(14)?Limit(Frame.LightW,0.,20000.):0.;
    Drapery=Main?Limit(Frame.ShadeW,0.,2000.):0.;
    const double Amp=RecitalLive()?Limit(Frame.MusicW,0.,196.):0.;
    Demand[7]+=Amp;
    Power+=Lighting+Drapery+Amp;
    double CookingW=0.;
    if(Frame.CookingWh>=0.)for(int P=POven;P<=PGrate;++P)CookingW+=Watts[P];
    Energy+=Limit(Power-CookingW,0.,1.e8)*T/3600000.+(Frame.CookingWh>0.?Frame.CookingWh*.001:0.);
    Frame=Tally{};
    const auto WasOut=Interrupted;
    Interrupted=0;FlameCut=false;
    const unsigned Before=Trip;
    for(int B=0;B<Branches;++B)
    {
        // Time-compressed thermal memory. A brief surge does not trip a feeder.
        const double Ratio=Demand[B]/Rated[B];
        Stress[B]=Ratio>1.025?Stress[B]+(Ratio*Ratio-1.)*T/2.5:Stress[B]*std::exp(-T/6.4);
        if(Stress[B]<1.)continue;
        Trip|=Bit(B);Stress[B]=.96;
        Power-=Demand[B];Demand[B]=0.;
        for(int I=0;I<Ports;++I)if(Branch[I]==B)Watts[I]=0.;
    }
    if(Before!=Trip)Latch();
    return Before!=Trip||WasOut!=0;
}
}
