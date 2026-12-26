#pragma once

// A compact household-appliance model. No engine dependency so the complete
// power, pressure and water interlocks can be exercised on a desktop CPU.
// SI inputs except that reservoir volumes are in millilitres and heat in C.
// These are interactive approximations, not process controls for real devices.
#include <cmath>
#include <cstdint>

namespace QKitchen
{
enum EUnit : int
{
    Oven, Combi, Hood, Cold, Wine, Rice, Air, Wash0, Wash1, Plate, Grate, Count
};
enum class EStage : unsigned char
{
    Idle, Armed, Delay, Preheat, Cook, Rest, Warm, Ready, Paused, Vent,
    Fill, Wash, Drain, Rinse, Dry, Cooling, Extract, Defrost
};
enum class EField : unsigned char { Temperature, Time, Delay, Menu, Auxiliary, Fan };
enum class EKey : unsigned char
{
    Power, Start, Stop, Menu, Back, Next, Minus, Plus, SetTime, SetTemp, SetDelay,
    Steam, Light, Fan, Chill, Freeze, UpperMinus, UpperPlus, LowerMinus, LowerPlus,
    ModeBack, ModeNext, Confirm, Open, Close, View, ToggleDoor, FreezeDoor, NoneKey
};
enum class ENotice : unsigned char { Ok, Circuit, CloseDoor, Pressure, Feed, Armed, Finished, NoAction, Blocked };
constexpr int Circuit(int I){return I==Wine?0:I>=Plate?7:1;}
constexpr bool Dishwasher(int I){return I==Wash0 || I==Wash1;}
constexpr bool Refrigerator(int I){return I==Cold || I==Wine;}
constexpr bool PlateZone(int I){return I==Plate || I==Grate;}
constexpr bool Cooking(int I){return I==Oven || I==Combi || I==Rice || I==Air || PlateZone(I);}
constexpr bool HasLid(int I){return I==Oven || I==Combi || I==Rice || I==Air || Dishwasher(I);}
constexpr int Clamp(int V,int A,int B){return V<A?A:V>B?B:V;}
constexpr double Limit(double V,double A,double B){return V<A?A:V>B?B:V;}
inline double EaseTo(double X,double Goal,double Seconds,double Tau)
{
    return Goal+(X-Goal)*std::exp(-Seconds/Tau);
}
template<typename T> inline T NextValue(T Curr,int Step,T Smallest,T Largest)
{
    const int NewValue=int(Curr)+Step;
    return NewValue>int(Largest)?Smallest:NewValue<int(Smallest)?Largest:T(NewValue);
}

struct FState
{
    bool Power=true,Supply=true,Light=false,Extra=false,Heater=false;
    bool NeedWater=false,ArmedResume=false,CancelDrain=false;
    EStage Phase=EStage::Idle,Saved=EStage::Idle;
    EField Field=EField::Temperature;
    int Program=0,Target=0,AuxTarget=0,Minutes=0,DelayMinutes=0,Speed=0,Servings=0;
    double Temperature=21.,Secondary=21.,Water=0.,Intake=0.,Discharged=0.;
    double Watts=0.,WattHours=0.,Door=0.,OtherDoor=0.,Pin=0.;
    // Actual enabled substeps in this outer Tick, never wall-clock guesses.
    double SprayMain=0.,SprayHeat=0.,SprayClear=0.,FanDry=0.;
    double Remaining=0.,Wait=0.,StepSeconds=0.,VentSeconds=0.,Nominal=0.;
    double Fan=0.,FanGoal=0.,Blink=0.,ShowFor=0.,Heat=0.;
    bool On()const{return Supply && Power;}
    bool Closed()const{return Door<.004;}
    bool Active()const
    {
        return Phase!=EStage::Idle && Phase!=EStage::Ready && Phase!=EStage::Paused &&
            Phase!=EStage::Vent && Phase!=EStage::Cooling;
    }
    bool Hot()const{return Temperature>51.;}
    bool Locked()const{return VentSeconds>.0001;}
    bool Running()const{return Active() && Phase!=EStage::Delay && Phase!=EStage::Armed;}
};

struct FControls
{
    FState U[Count];
    double Rate=12.;
    ENotice Notice=ENotice::Ok;
    int Focus=-1;
    double Feedback=0.;

    FControls()
    {
        using S=EStage;
        U[Oven].Target=180; U[Oven].Minutes=25;
        U[Combi].Target=600; U[Combi].Minutes=3;
        U[Hood].Field=EField::Fan; U[Hood].Light=true;
        U[Cold].Target=4; U[Cold].AuxTarget=-18;
        U[Cold].Temperature=4.;U[Cold].Secondary=-18.;U[Cold].Phase=S::Cooling;
        U[Wine].Target=12; U[Wine].AuxTarget=7;
        U[Wine].Temperature=12.;U[Wine].Secondary=7.;U[Wine].Phase=S::Cooling;
        U[Rice].Target=103; U[Rice].Minutes=45; U[Rice].Field=EField::Menu;
        U[Air].Target=180; U[Air].Minutes=12;
        U[Wash0].Program=1; U[Wash1].Program=2;
        for(int I=Wash0;I<=Wash1;++I){Preset(I);U[I].Field=EField::Menu;}
        U[Plate].Target=205; U[Plate].Minutes=18;
        U[Grate].Target=185; U[Grate].Minutes=15;
    }

    void Show(int I,ENotice Msg=ENotice::Ok)
    {
        Focus=I; Notice=Msg;Feedback=2.25;
        if(I>=0 && I<Count)U[I].Blink=.32;
    }
    void Preset(int I)
    {
        FState& A=U[I];
        const int P=A.Program;
        // Each program selects a coherent temperature/time pair.
        if(I==Oven)
        {
            const int T[]={180,160,220,245},M[]={25,32,14,9};
            A.Target=T[P];A.Minutes=M[P];
        }
        else if(I==Combi)
        {
            const int T[]={600,180,160,180},M[]={3,18,13,6};
            A.Target=T[P];A.Minutes=M[P];
        }
        else if(I==Rice)
        {
            const int T[]={103,100,106,98,65},M[]={45,25,72,54,90};
            A.Target=T[P];A.Minutes=M[P]+(A.Extra && P!=4?5:0);
        }
        else if(I==Air)
        {
            const int T[]={180,170,185,155},M[]={12,11,9,19};
            A.Target=T[P];A.Minutes=M[P];
        }
        else if(Dishwasher(I))
        {
            const int T[]={21,49,60,67},M[]={12,54,92,118};
            A.Target=T[P];A.Minutes=M[P]+(A.Extra && P!=0?9:0);
        }
    }
    void Stop(int I,bool ElectricLoss=false)
    {
        FState& A=U[I];
        A.Heater=false;A.FanGoal=0.;A.Watts=0.;
        A.StepSeconds=0.;A.Remaining=0.;A.Wait=0.;A.NeedWater=false;
        A.ArmedResume=false;A.Saved=EStage::Idle;A.CancelDrain=false;
        A.DelayMinutes=0;
        if(I==Hood)A.Speed=0;
        A.Phase=EStage::Idle;
        if(I==Rice && A.Locked())A.Phase=EStage::Vent;
        if(Dishwasher(I) && A.Water>.01)
        {
            A.CancelDrain=true;
            A.Phase=!ElectricLoss && A.On() && A.Closed()?EStage::Drain:EStage::Paused;
            A.Saved=EStage::Drain;A.Remaining=A.Water/58.;
        }
    }
    // Clear pending commands and settings without losing stored water, heat,
    // pressure or the cumulative meters. A cold appliance stays cold.
    void Restore()
    {
        const FControls Defaults;
        for(int I=0;I<Count;++I)
        {
            auto& A=U[I];
            const FState Previous=A;
            A=Defaults.U[I];
            A.Supply=Previous.Supply;
            A.Temperature=Previous.Temperature;
            A.Secondary=Previous.Secondary;
            A.WattHours=Previous.WattHours;
            A.VentSeconds=Previous.VentSeconds;
            A.Water=Previous.Water;A.Intake=Previous.Intake;A.Discharged=Previous.Discharged;
            A.Door=Previous.Door;A.OtherDoor=Previous.OtherDoor;
            A.Heat=Previous.Heat;A.Fan=Previous.Fan;
            if(!Refrigerator(I) || !A.On())Stop(I);
        }
        Focus=-1;Feedback=0.;Notice=ENotice::Ok;
    }
    void Pause(int I)
    {
        FState& A=U[I];
        if(!A.Active() || A.Phase==EStage::Armed)return;
        A.Saved=A.Phase;A.Phase=EStage::Paused;A.Heater=false;A.FanGoal=0.;A.Watts=0.;
        if(I==Rice && A.Locked())A.Phase=EStage::Vent;
    }
    void StartCycle(int I)
    {
        FState& A=U[I];
        A.StepSeconds=0.;A.Heater=false;A.NeedWater=false;
        A.DelayMinutes=0;A.Wait=0.;
        if(Dishwasher(I)){A.Phase=EStage::Fill;A.Servings=0;A.CancelDrain=false;}
        else if(I==Rice)A.Phase=A.Program==4?EStage::Warm:EStage::Cook;
        else if(I==Combi && (A.Program==0 || A.Program==3))A.Phase=A.Program==3?EStage::Defrost:EStage::Cook;
        else A.Phase=(A.Temperature>=A.Target-3.)?EStage::Cook:EStage::Preheat;
    }
    void Prepare(int I)
    {
        FState& A=U[I];
        if(A.ArmedResume || A.Phase==EStage::Paused)
        {
            A.ArmedResume=false;
            A.Phase=A.Saved;
            if(A.Phase==EStage::Idle)StartCycle(I);
            return;
        }
        A.Nominal=A.Minutes*60.;
        A.Remaining=A.Nominal;
        A.Wait=A.DelayMinutes*60.;
        if(A.Wait>0.)A.Phase=EStage::Delay;
        else StartCycle(I);
    }
    void Start(int I)
    {
        FState& A=U[I];
        if(!A.On())return;
        if(I==Hood)
        {
            A.Speed=A.Speed?A.Speed:1;A.Phase=EStage::Extract;
            A.Remaining=A.DelayMinutes*60.;
            return;
        }
        if(Refrigerator(I)){A.Phase=EStage::Cooling;return;}
        if(I==Rice && A.Locked() && A.Phase==EStage::Vent){Show(I,ENotice::Pressure);return;}
        if(HasLid(I) && !A.Closed())
        {
            if(Dishwasher(I))
            {
                if(A.Phase==EStage::Armed)return;
                A.ArmedResume=A.Phase==EStage::Paused;
                A.Phase=EStage::Armed;Show(I,ENotice::Armed);
            }
            else Show(I,ENotice::CloseDoor);
            return;
        }
        if(A.Active() && A.Phase!=EStage::Armed)return;
        Prepare(I);
    }
    void Menu(int I,int Delta)
    {
        FState& A=U[I];
        if(Refrigerator(I))
        {
            A.Field=A.Field==EField::Auxiliary?EField::Temperature:EField::Auxiliary;
            return;
        }
        if(I==Hood){A.Light=!A.Light;return;}
        if(PlateZone(I)){Show(I,ENotice::NoAction);return;}
        if(A.Active() || A.Locked() || (Dishwasher(I)&&A.Water>.01))
        {Show(I,ENotice::Blocked);return;}
        if(A.Phase==EStage::Paused)Stop(I);
        A.Program=NextValue(A.Program,Delta,0,I==Rice?4:3);
        Preset(I);A.Field=(I==Rice || Dishwasher(I))?EField::Menu:EField::Temperature;
    }
    void Adjust(int I,int Delta)
    {
        FState& A=U[I];
        if(A.Field==EField::Delay)
        {
            const int Inc=Dishwasher(I)?60:I==Hood?5:10;
            if(A.Running() && I!=Hood){Show(I,ENotice::Blocked);return;}
            A.DelayMinutes=Clamp(A.DelayMinutes+Delta*Inc,0,I==Hood?30:720);
            if(A.Phase==EStage::Delay)A.Wait=A.DelayMinutes*60.;
            if(I==Hood && A.Speed)A.Remaining=A.DelayMinutes*60.;
        }
        else if(A.Field==EField::Time)
        {
            const int M=A.Minutes;
            A.Minutes=Clamp(M+Delta*(I==Rice?5:1),I==Rice?15:1,I==Air?60:I==Combi?99:120);
            const double D=(A.Minutes-M)*60.;
            if(A.Active() || A.Phase==EStage::Paused)
            {
                A.Remaining=Limit(A.Remaining+D,1.,7200.);
                A.Nominal=Limit(A.Nominal+D,60.,7200.);
            }
        }
        else if(A.Field==EField::Menu && !PlateZone(I))Menu(I,Delta);
        else if(A.Field==EField::Auxiliary && Refrigerator(I))
            A.AuxTarget=I==Wine?Clamp(A.AuxTarget+Delta,5,12):Clamp(A.AuxTarget+Delta,-22,-16);
        else if(I==Cold)A.Target=Clamp(A.Target+Delta,1,5);
        else if(I==Wine)A.Target=Clamp(A.Target+Delta,8,18);
        else if(I==Hood)
        {
            A.Speed=Clamp(A.Speed+Delta,0,4);A.Phase=A.Speed?EStage::Extract:EStage::Idle;
            if(!A.Speed)A.Remaining=0.;
        }
        else if(I==Combi && (A.Program==0 || A.Program==3))
        {
            const int P[]={90,180,360,600,900};
            int At=0;
            while(At<4 && P[At]<A.Target)++At;
            A.Target=P[Clamp(At+Delta,0,A.Program==3?2:4)];
        }
        else if(PlateZone(I))A.Target=Clamp(A.Target+5*Delta,110,270);
        else if(I==Rice || Dishwasher(I))Menu(I,Delta);
        else A.Target=Clamp(A.Target+5*Delta,I==Air?80:60,I==Air?200:250);
        A.ShowFor=2.4;
    }
    bool Key(int I,EKey Action)
    {
        if(I<0 || I>=Count || Action==EKey::NoneKey)return false;
        FState& A=U[I];Show(I);
        if(!A.Supply){Show(I,ENotice::Circuit);return true;}
        if(Action==EKey::Power)
        {
            A.Power=!A.Power;
            if(!A.Power){Stop(I);A.Light=false;}
            else if(Refrigerator(I))A.Phase=EStage::Cooling;
            else if(I==Hood)Start(I);
            return true;
        }
        if(Action==EKey::Stop){Stop(I);if(Refrigerator(I))A.Power=false;return true;}
        if(!A.Power){Show(I,ENotice::Circuit);return true;}
        if(A.Phase==EStage::Ready)A.Phase=EStage::Idle;
        using K=EKey;
        switch(Action)
        {
        case K::Start:Start(I);break;
        case K::Confirm:
            if(A.Phase==EStage::Armed)Stop(I);
            else if(A.Active())Pause(I);
            else Start(I);
            break;
        case K::Back:case K::Minus:Adjust(I,-1);break;
        case K::Next:case K::Plus:Adjust(I,1);break;
        case K::UpperMinus:case K::UpperPlus:case K::LowerMinus:case K::LowerPlus:
            if(!Refrigerator(I))return false;
            A.Field=(Action==K::UpperMinus || Action==K::UpperPlus)?EField::Temperature:EField::Auxiliary;
            Adjust(I,(Action==K::LowerMinus || Action==K::UpperMinus)?-1:1);break;
        case K::Chill:case K::Freeze:
            if(!Refrigerator(I))return false;
            A.Field=Action==K::Freeze?EField::Auxiliary:EField::Temperature;break;
        case K::ModeBack:Menu(I,-1);break;
        case K::ModeNext:Menu(I,1);break;
        case K::Menu:Menu(I,1);break;
        case K::SetTemp:
            if(I==Rice || Dishwasher(I) || I==Hood)return false;
            A.Field=EField::Temperature;A.ShowFor=2.4;break;
        case K::SetTime:case K::SetDelay:
            if(Refrigerator(I))return false;
            if(I==Hood)
            {
                A.DelayMinutes=NextValue(A.DelayMinutes,5,0,30);
                A.Remaining=A.DelayMinutes*60.;
                A.Field=EField::Fan;
            }
            else
            {
                const EField NewField=(Action==K::SetDelay || Dishwasher(I))?EField::Delay:EField::Time;
                if(A.Field==NewField)A.Field=(I==Rice || Dishwasher(I))?EField::Menu:EField::Temperature;
                else A.Field=NewField;
            }
            A.ShowFor=2.4;break;
        case K::Fan:
            if(I!=Hood)return false;
            A.Speed=(A.Speed+1)%5;A.Phase=A.Speed?EStage::Extract:EStage::Idle;
            A.Field=EField::Fan;if(!A.Speed)A.Remaining=0.;break;
        case K::Light:
            if(I!=Hood && !Refrigerator(I) && I!=Combi && I!=Oven)return false;
            A.Light=!A.Light;break;
        case K::Steam:
            if((!Dishwasher(I)&&I!=Rice) || A.Active() || A.Locked() || A.Phase==EStage::Paused ||
               (I==Rice && A.Program==4))return false;
            A.Extra=!A.Extra;
            if(Dishwasher(I))Preset(I);
            else A.Minutes=Clamp(A.Minutes+(A.Extra?5:-5),15,120);
            break;
        default:return false;
        }
        return true;
    }



    // A door request must arrive before a process step so a newly opening
    // microwave cannot remain live for one more frame. Closing alone never
    // restarts cooking. Drawers only begin after their own start key is armed.
    void Sensors(int I,bool Supply,double Door,double Other=0.)
    {
        FState& A=U[I];
        A.Door=Limit(Door,0.,1.);A.OtherDoor=Limit(Other,0.,1.);
        if(A.Supply!=Supply)
        {
            A.Supply=Supply;
            if(!Supply)
            {
                Stop(I,true);
                if(I==Hood)A.Light=false;
                if(Cooking(I))A.Power=false;
            }
            else if(Refrigerator(I) && A.Power)A.Phase=EStage::Cooling;
        }
        if(!A.On())return;
        if(!A.Closed() && HasLid(I))Pause(I);
        if(A.Closed() && A.Phase==EStage::Armed)Prepare(I);
        if(A.Closed() && A.CancelDrain && A.Phase==EStage::Paused)A.Phase=EStage::Drain;
    }

    static int Fills(const FState& A){return A.Program==0?1:A.Program==1?2:3;}
    static double Basin(const FState& A){return A.Program==0?1400.:A.Program==1?1650.:1800.;}
    static double DryTime(const FState& A)
    {
        return A.Program==0?0.:A.Program==1?492.+(A.Extra?540.:0.):1080.+(A.Extra?540.:0.);
    }
    static double SprayTime(const FState& A)
    {
        const double Sum=A.Nominal-Fills(A)*Basin(A)*(1./47.+1./58.)-DryTime(A);
        if(Fills(A)==1)return Sum;
        const double Main=Sum*(Fills(A)==2?.673:.587);
        return A.Servings==0?Main:(Sum-Main)/(Fills(A)-1);
    }
    void End(int I)
    {
        FState& A=U[I];
        A.Phase=EStage::Ready;A.Heater=false;A.Watts=0.;A.FanGoal=0.;
        A.Remaining=0.;A.Wait=0.;A.DelayMinutes=0;A.StepSeconds=0.;
        A.NeedWater=false;A.CancelDrain=false;A.Saved=EStage::Idle;
        if(Focus==I)Show(I,ENotice::Finished);
    }
    void DishStep(int I,double T,double Feed)
    {
        using S=EStage;
        FState& A=U[I];
        double Used=0.;
        A.NeedWater=false;
        const double Capacity=Basin(A);
        if(A.Phase==S::Fill)
        {
            if(Feed<=.001)
            {
                A.NeedWater=true;
                A.Temperature=EaseTo(A.Temperature,21.,T,1040.);
                return;
            }
            // Meter the inlet against the flow relay, not elapsed wall time.
            // A stopped line cannot create water or advance the wash timer.
            const double Add=Limit(Capacity-A.Water,0.,47.*T*Feed);
            if(Add>.0)A.Temperature=(A.Temperature*A.Water+18.*Add)/(A.Water+Add);
            A.Intake+=Add;A.Water+=Add;A.Watts=9.;Used=Add/47.;
            if(A.Water>=Capacity-.0001)
            {
                A.Phase=(A.Servings==0 && A.Program!=0)?S::Wash:S::Rinse;
                A.StepSeconds=SprayTime(A);
            }
        }
        else if(A.Phase==S::Wash || A.Phase==S::Rinse)
        {
            const double Set=A.Phase==S::Wash?double(A.Target):
                             A.Program==0?18.:A.Servings==Fills(A)-1?A.Target+2.:33.;
            A.Heater=A.Temperature<Set-(A.Heater?-.16:1.17);
            A.Watts=53.+(A.Heater?1120.:0.);
            A.Temperature=EaseTo(A.Temperature,21.,T,1510.)+
                (A.Heater?928.*T/(A.Water*4.184+1720.):0.);
            Used=Limit(T,0.,A.StepSeconds);A.StepSeconds-=Used;
            if(A.Water>=28. && A.On() && A.Closed()){
                if(A.Phase==S::Wash){
                    A.SprayMain+=Used;
                    A.SprayHeat+=Used*Limit((A.Temperature-21.)/28.,0.,1.26);
                }else A.SprayClear+=Used;
            }
            if(A.StepSeconds<=.0001){A.Phase=S::Drain;A.Heater=false;}
        }
        else if(A.Phase==S::Drain)
        {
            const double Draw=Limit(A.Water,0.,58.*T);
            A.Watts=32.;A.Discharged+=Draw;A.Water-=Draw;
            Used=Draw/58.;
            if(A.Water<=.0001)
            {
                A.Water=0.;
                if(A.CancelDrain){End(I);A.Phase=S::Idle;return;}
                if(++A.Servings<Fills(A))A.Phase=S::Fill;
                else if(DryTime(A)>.0){A.Phase=S::Dry;A.StepSeconds=DryTime(A);}
                else{End(I);return;}
            }
        }
        else if(A.Phase==S::Dry)
        {
            Used=Limit(T,0.,A.StepSeconds);A.StepSeconds-=Used;
            A.FanDry+=Used*(A.Extra?1.36:1.);
            A.FanGoal=A.Extra?.84:.52;A.Watts=A.Extra?68.:24.;
            A.Temperature=EaseTo(A.Temperature,A.Extra?46.:33.,T,380.);
            if(A.StepSeconds<=.0001){End(I);return;}
        }
        A.Remaining=Limit(A.Remaining-Used,.1,14400.);
    }

    void CoolStep(int I,double T)
    {
        FState& A=U[I];
        const bool Door=A.Door>.014;
        const bool Separate=I==Cold && A.OtherDoor>.014;
        const bool AuxDoor=I==Cold?Separate:Door;
        auto Compartment=[&](double& X,double Target,bool Open)
        {
            const bool Cool=A.On() && !Open;
            X=EaseTo(X,21.,T,Open?166.:I==Cold?16300.:11700.);
            if(Cool && X>Target)
            {
                X=EaseTo(X,Target,T,I==Cold?541.:376.);
                return true;
            }
            return false;
        };
        const bool Primary=Compartment(A.Temperature,A.Target,Door);
        const bool Other=Compartment(A.Secondary,A.AuxTarget,AuxDoor);
        if(A.On())
        {
            A.Phase=EStage::Cooling;
            A.FanGoal=(Primary || Other)?.42:0.;
            const double Load=Limit(.13+.088*((A.Temperature-A.Target)+(A.Secondary-A.AuxTarget)),0.,1.);
            A.Watts=1.7+(Door||Separate||A.Light?6.:0.)+(Primary||Other?(I==Cold?187.:89.)*Load:0.);
        }
    }

    void HeatStep(int I,double T)
    {
        using S=EStage;
        FState& A=U[I];
        const bool Microwave=I==Combi && (A.Program==0 || A.Program==3);
        if(Microwave)
        {
            const double Efficiency=.63;
            const double Fraction=A.Program==3?.58:1.;
            A.Heater=true;A.Watts=A.Target*Fraction/Efficiency+42.;
            // Small reference load, with a gentle phase-change shoulder.
            A.Temperature=Limit(EaseTo(A.Temperature,21.,T,860.)+T*A.Target*Fraction/(.55*4184.),-20.,98.7);
            A.FanGoal=.67;
        }
        else if(I==Rice)
        {
            const bool Keep=A.Phase==S::Warm;
            if(!Keep && A.Remaining<.132*A.Nominal)
                A.Phase=S::Rest;
            const bool Rest=A.Phase==S::Rest;
            const double Set=Keep?65.:Rest?88.:A.Target;
            A.Heater=A.Temperature<Set-(A.Heater?-.146:1.18);
            A.Watts=2.6+(A.Heater?(Keep?104.:A.Temperature<95.?1230.:431.):0.);
            A.Temperature=EaseTo(A.Temperature,21.,T,Keep?5260.:Rest?726.:2710.)+
                (A.Watts-2.6)*T*.847/4830.;
            if(!Keep && !Rest && A.Temperature>95.)A.VentSeconds=84.;
        }
        else
        {
            const bool Outdoor=PlateZone(I);
            const bool Basket=I==Air;
            const double Loss=Outdoor?(648.-A.Door*166.):Basket?218.:I==Combi?781.:713.;
            const double Capacity=Outdoor?3410.:Basket?1570.:4770.;
            // Hood fraction here is the open fraction. A lifted cover leaks
            // more heat and the same relay works visibly harder.
            const bool Combined=I==Combi && A.Program==2;
            // In mixed mode, a small microwave stage supplements the heater
            // after preheating. Its duty varies with load and relay state.
            const double Peak=Outdoor?2190.:Basket?2110.:I==Combi?1920.:A.Program==2?2290.:2730.;
            A.Heater=A.Temperature<(A.Target+(A.Heater?1.1:-1.43));
            const bool Pulse=Combined && A.Phase==S::Cook && std::fmod(A.Remaining,19.)<6.;
            const double Element=A.Heater?Peak:0.;
            const double Magnetron=Pulse?(A.Heater?180.:360.):0.;
            A.Watts=Element+Magnetron/.63+(Outdoor?1.:Basket?39.:24.);
            A.Temperature=EaseTo(A.Temperature,21.,T,Loss)+(Element*.897+Magnetron)*T/Capacity;
            A.FanGoal=Outdoor?0.:Basket?.98:I==Oven && A.Program==1?0.:.71;
            if(A.Phase==S::Preheat)
            {
                if(A.Temperature>=A.Target-2.)A.Phase=S::Cook;
                return;
            }
        }
        A.Remaining=Limit(A.Remaining-T,0.,14400.);
        if(A.Remaining<=.00001)
        {
            if(I==Rice && A.Phase!=S::Warm)
            {
                A.Phase=S::Warm;A.Heater=false;A.Remaining=3600.;A.Wait=0.;
            }
            else End(I);
        }
    }

    void Steps(double T,double Feed)
    {
        using S=EStage;
        for(int I=0;I<Count;++I)
        {
            FState& A=U[I];
            A.Watts=0.;A.FanGoal=0.;
            A.VentSeconds=Limit(A.VentSeconds-T,0.,120.);
            if(A.Phase==S::Vent && !A.Locked()){A.Phase=S::Idle;A.Saved=S::Idle;A.Remaining=0.;}
            if(Refrigerator(I))CoolStep(I,T);
            else if(!A.On() || !A.Running() || (HasLid(I)&&!A.Closed()))
            {
                A.Heater=false;
                const bool Exposure=HasLid(I) && A.Door>.09;
                A.Temperature=EaseTo(A.Temperature,21.,T,Exposure?128.:PlateZone(I)?183.:I==Air?185.:777.);
                if(A.On() && A.Phase==S::Delay)
                {
                    A.Wait=Limit(A.Wait-T,0.,43200.);
                    if(A.Wait<=0.)StartCycle(I);
                }
                if(A.Supply && A.Closed() && A.Hot() && (I==Air || I==Oven || I==Combi))
                {A.FanGoal=.216;A.Watts=9.6;}
            }
            else if(I==Hood)
            {
                A.FanGoal=A.Speed*.25;
                A.Watts=A.Speed?12.+76.*A.FanGoal*A.FanGoal:0.;
                if(A.Remaining>0.)
                {
                    A.Remaining=Limit(A.Remaining-T,0.,3600.);
                    if(A.Remaining<=0.)Stop(I);
                }
            }
            else if(Dishwasher(I))DishStep(I,T,Feed);
            else HeatStep(I,T);
            if(A.On() && I==Hood && A.Light)A.Watts+=6.9;
            if(A.Supply && A.Watts==0.)A.Watts=A.Power?1.07:.21;
            A.WattHours+=A.Watts*T/3600.;
            A.Heat=EaseTo(A.Heat,A.Heater?1.:0.,T,4.3);
        }
    }
    void Tick(double Seconds,double Feed)
    {
        Tick(Seconds,Feed,[](double){});
    }
    template<class FLoad> void Tick(double Seconds,double Feed,FLoad&& ApplyLoad)
    {
        for(int I=Wash0;I<=Wash1;++I){
            auto& B=U[I];B.SprayMain=B.SprayHeat=B.SprayClear=B.FanDry=0.;
        }
        if(!(Seconds>0. && Seconds<=10.))return;
        // One-second integration caps make a time-lapse frame independent
        // of the actual game frame rate. Real-time motion is never sped up.
        double Remaining=Seconds*Rate;
        while(Remaining>1.e-8)
        {
            const double Step=Limit(Remaining,0.,1.);
            Steps(Step,Limit(Feed,0.,1.));ApplyLoad(Step);Remaining-=Step;
        }
        for(FState& A:U)
        {
            A.Fan=EaseTo(A.Fan,A.FanGoal,Seconds,A.Fan>A.FanGoal?.322:.154);
            if(A.Fan<.00073)A.Fan=0.;
            A.Blink=Limit(A.Blink-Seconds,0.,1.);
            A.ShowFor=Limit(A.ShowFor-Seconds,0.,5.);
        }
        Feedback=Limit(Feedback-Seconds,0.,4.);
        if(!Feedback)Notice=ENotice::Ok;
    }
};
} // namespace QKitchen

