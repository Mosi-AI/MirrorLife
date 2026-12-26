#include "QilanHome.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "QilanPortal.h"
#include "QilanSquall.h"
#include "Components/PrimitiveComponent.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "DockPins.inl"
#include "SweepEnvelope.inl"

namespace QDomestic
{
    bool HitBox(const FVector& Eye,const FVector& Ray,const FVector& Half,double& Max)
    {
        double Near=.0,Far=Max;
        for(int K=0;K<3;K++){
            if(FMath::Abs(Ray[K])<1.e-7){
                if(FMath::Abs(Eye[K])>Half[K])return false;
                continue;
            }
            const double Inv=1./Ray[K],T=-Eye[K]*Inv,R=Half[K]*FMath::Abs(Inv);
            Near=FMath::Max(Near,T-R);Far=FMath::Min(Far,T+R);
            if(Far<Near)return false;
        }
        if(Near<.5 || Near>=Max)return false;
        Max=Near;return true;
    }
}

bool FQilanHome::Powered(int32 Id)const
{
    return Id>=0 && Id<10 && Owner.MEP.Live(QSupply::HomePort(Id));
}
bool FQilanHome::On(int32 Id)const
{
    if(Id<0 || Id>=10)return false;
    if(Id==3)return Drive.Running&&!Drive.Pause;
    return Powered(Id) && (Active&(1u<<FMath::Min(Id,7)))!=0;
}
void FQilanHome::Add(UPrimitiveComponent* Object,const TSharedPtr<FJsonObject>& Data)
{
    const auto& A=Data->GetArrayField(TEXT("domestic"));
    auto& Part=Parts.AddDefaulted_GetRef();
    Part.Mesh=Object;Part.Home=Object->GetComponentTransform();
    Part.Target=int32(A[0]->AsNumber());Part.Kind=int32(A[1]->AsNumber());
}
void FQilanHome::Setup()
{
    if(Parts.IsEmpty())return;
    const auto Hulls=QDomestic::SweepEnvelope();
    Chassis.Add(Owner.Hands->Box(FVector(17.145,17.05,4.64),QDomestic::SweepEnvelopePose(CleanerBody()),true,false,&Hulls));
    QDomestic::InstallDock(Owner.Site.Get(),DockPads,DockPins);
    Reset();
    UE_LOG(LogTemp,Display,TEXT("QILAN_SERVICE moving=%d drive=%d"),Parts.Num(),Chassis.Num());
}
void FQilanHome::Digits()
{
    const int32 Value=On(7)?Level:-1;
    if(Value==LastDigits)return;
    LastDigits=Value;
    for(const auto& P:Parts)if(P.Kind==4 && P.Mesh.IsValid())
        P.Mesh->SetVisibility(Value>=0 && QService::Segment(Value,P.Target));
}
void FQilanHome::Reset()
{
    Active=BaseLights;Level=23;Focus=-1;
    Drive={};AutoClean=true;NextPatrol=2.5;Heater=Oskar=AirCycle=Elapsed=0.;AirAngle=-18.;
    Airflow.Reset();
    for(const auto& B:Owner.Solids)
        Airflow.Walls.Add({B.Center.X*.01,B.Center.Y*.01,B.Center.Z*.01},
            {B.Half.X*.01,B.Half.Y*.01,B.Half.Z*.01},{B.C,B.S});
    Humidity=43.;Dust=6.;Temperature=24.8;
    LastDigits=-2;
    Digits();Move();
    for(const auto& P:Parts)
        if(P.Kind>=3 && P.Mesh.IsValid())P.Mesh->SetWorldTransform(P.Home);
    bUpdate=true;
    Owner.NextLamps=Owner.NextSignal=0.f;
}
void FQilanHome::StartPatrol()
{
    Drive.Plan(FMath::RandBool(),FMath::FRand(),FMath::FRand(),FMath::FRand());
    Drive.Toggle();
    NextPatrol=FMath::FRandRange(5.f,13.f);
    Owner.NextSignal=0.f;
}
void FQilanHome::ResumePatrol()
{
    if(Drive.Running && Drive.Pause && Owner.MEP.Charge>0.)Drive.Pause=false;
    AutoClean=true;
    if(!Drive.Running)NextPatrol=1.;
}
void FQilanHome::Press(int32 Id)
{
    if(Id<0||Id>=10)return;
    Focus=Id;
    Owner.NextSignal=0.;
    if(Id==3){
        // On its own battery a machine may return even if the base has lost
        // mains power. It cannot start a new pass from an unpowered charger.
        if(!Drive.Running && (!Powered(3)||Owner.MEP.Charge<QSupply::Model::Pack*.1))return;
        AutoClean=false;
        if(Drive.Running)Drive.Toggle();else StartPatrol();
    }else{
        if(!Powered(Id))return;
        if(Id==8 || Id==9){
            Active|=1u<<7;
            Level=FMath::Clamp(Level+(Id==8?-1:1),16,30);
        }else Active^=(1u<<Id);
        if(Id==2)Oskar=.274;
        if(Id==4)Heater=0.;
    }
    Owner.NextLamps=0.f;Digits();bUpdate=true;
    UE_LOG(LogTemp,Display,TEXT("QILAN_APPLIANCE id=%d power=%d level=%d plate=%d"),Id,int32(On(Id)),Level,int32(Drive.Running));
}
bool FQilanHome::Input(const FString& Op)
{
    if(Op==TEXT("sweep_auto")){ResumePatrol();return true;}
    if(!Op.StartsWith(TEXT("unit"),ESearchCase::CaseSensitive) || Op.Len()!=5 || Op[4]<'0'||Op[4]>'9')return false;
    Press(int32(Op[4]-'0'));return true;
}
int32 FQilanHome::Select(const FVector& Eye,const FVector& Ray,double& Distance)const
{
    if(Parts.IsEmpty())return INDEX_NONE;
    int32 Id=INDEX_NONE;
    double Max=FMath::Min(241.,Distance);
    const auto Target=[&](int32 Code,const FVector& P,const FVector& Half){
        if(FVector::DistSquared(Eye,P)>FMath::Square(Max+Half.Size()))return;
        if(QDomestic::HitBox(Eye-P,Ray,Half,Max))Id=Code;
    };
    // Enlarged to finger size on touch displays but tightly centred on the
    // actual switch, not an invisible rectangle across the whole appliance.
    Target(0,{2479.6,379.6,484.7},{1.68,.86,1.29});
    Target(1,{1301.76,1111.,57.62},{4.13,4.17,1.04});
    Target(1,{1318.05,1111.,47.3},{.95,2.72,2.65});
    // The physical key is also the selection datum. Keep it fixed throughout
    // the brief press travel, even if the pedestal moves in the next survey.
    for(const auto& Key:Parts)if(Key.Target==2 && Key.Kind==3 && Key.Mesh.IsValid()){
        Target(2,Key.Home.GetLocation()+FVector(0.,0.,.03),{2.17,3.13,1.27});
        break;
    }
    const FVector Button=CleanerBody().TransformPosition(FVector(7.,0.,8.71));
    Target(3,Button,{5.3,5.3,1.8});
    Target(3,{Drive.X,Drive.Y,Drive.Height()+9.1},{4.8,4.8,.7});
    Target(3,{2657.62,336.5,15.71},{1.06,5.37,2.77});
    Target(4,{1468.,679.8,481.37},{1.72,1.05,2.42});
    Target(5,{1315.5,916.81,-226.11},{13.9,1.38,3.57});
    Target(6,{1699.22,886.8,-191.52},{1.77,2.54,2.59});
    Target(7,{1422.,859.31,120.44},{3.52,.72,2.64});
    Target(7,{1422.,859.31,116.96},{.92,.78,1.1});
    Target(8,{1419.79,859.32,117.1},{1.11,.78,1.18});
    Target(9,{1424.21,859.32,117.1},{1.11,.78,1.18});
    if(Id>=0)Distance=Max;
    return Id;
}

bool FQilanHome::Clear(double X,double Y,double Dx,double Dy)const
{
    const FVector P(X,Y,4.5),Ahead(X+Dx*4.3,Y+Dy*4.3,4.5);
    const FVector Eye=Owner.GetActorLocation();
    if(!Owner.bFly && Eye.Z>10. && Eye.Z<213. && FVector::DistSquared2D(Eye,Ahead)<FMath::Square(36.) &&
       FVector::DistSquared2D(Eye,Ahead)<FVector::DistSquared2D(Eye,P))return false;
    for(const auto& V:Owner.Hands->Items){
        if(!V.Shape.IsValid())continue;
        const FTransform T=V.Shape->GetComponentTransform();
        if(FVector::DistSquared(T.GetLocation(),P)>FMath::Square(V.Half.Size()+27.))continue;
        const FVector D=(T.InverseTransformPosition(Ahead).GetAbs()-V.Half).ComponentMax(FVector::ZeroVector);
        if(D.Z<5.4 && D.SizeSquared2D()<FMath::Square(17.84)){
            const FVector Before=(T.InverseTransformPosition(P).GetAbs()-V.Half).ComponentMax(FVector::ZeroVector);
            if(D.SizeSquared2D()<=Before.SizeSquared2D())return false;
        }
    }
    for(const auto& J:Owner.Hands->Joints){
        if(!J.Proxy.IsValid() || J.U<.004)continue;
        const FTransform T=J.Proxy->GetComponentTransform();
        const FVector D=(T.InverseTransformPosition(Ahead).GetAbs()-J.Half).ComponentMax(FVector::ZeroVector);
        if(D.Z<5.43 && D.SizeSquared2D()<FMath::Square(18.8))return false;
    }
    return true;
}
void FQilanHome::Move()
{
    QDomestic::MoveDock(CleanerBody(),DockPads,DockPins);
    const FVector Body(Drive.X,Drive.Y,Drive.Height());
    const FQuat Pose=FRotator(0,Drive.Angle,0.).Quaternion();
    for(const auto& Part:Parts)if(auto* Mesh=Part.Mesh.Get()){
        if(Part.Kind==1){
            Mesh->SetWorldLocationAndRotation(Body,Pose);
            // Retain the existing service ID / input target, hide the old shell.
            if(Mesh->IsVisible()){Mesh->SetVisibility(false);Mesh->SetHiddenInGame(true);Mesh->SetCastShadow(false);}
        }
        if(Part.Kind==2){
            const FVector P=Body+Pose.RotateVector(FVector(-9.5,9.2,0.));
            Mesh->SetWorldLocationAndRotation(P,FRotator(0.,Drive.Angle+Drive.Brush,0.));
        }
    }
    for(auto& B:Chassis)if(B.IsValid())B->SetWorldTransform(QDomestic::SweepEnvelopePose(CleanerBody()));
}
void FQilanHome::Tick(double Dt)
{
    if(Parts.IsEmpty())return;
    Elapsed+=Dt;
    if(!Powered(4))Active&=~(1u<<4);
    const double LastPress=Oskar;
    Oskar=FMath::Max(0.,Oskar-Dt);
    // Charge and perch exactly as in the interactive service model.
    // After a manual return, wait at the dock before resuming automatic runs.
    if(!AutoClean && !Drive.Running){AutoClean=true;NextPatrol=16.;}
    if(AutoClean && !Drive.Running && Powered(3) && Owner.MEP.Charge>=QSupply::Model::Pack*.33){
        NextPatrol-=Dt;
        if(NextPatrol<=0.)StartPatrol();
    }
    Owner.MEP.Dock(Dt,Drive.Running,Drive.Sensor||Drive.Pause);
    if(Drive.Running&&!Drive.Back&&Owner.MEP.Charge<QSupply::Model::Pack*.06)Drive.Toggle();
    if(Drive.Running&&Owner.MEP.Charge<=0.)Drive.Pause=true;
    const bool Working=Drive.Running;
    if(Working){
        const bool Seen=Drive.Sensor;
        Drive.Advance(Dt,[this](double X,double Y,double Dx,double Dy){return Clear(X,Y,Dx,Dy);});
        if(!Drive.Running || Drive.Sensor!=Seen)Owner.NextSignal=Owner.NextLamps=0.f;
        Move();
    }
    const double LastTemp=Heater,LastVanes=AirAngle;
    Heater=FMath::FInterpConstantTo(Heater,On(4)?1.:0.,Dt,6.7);
    AirCycle+=Dt*(On(7)?.66:0.);
    AirAngle=FMath::FInterpConstantTo(AirAngle,On(7)?14.+11.73*FMath::Sin(AirCycle):-15.,Dt,48.);
    QVent::Schedule AirRoutes;
    if(Owner.Portals)Owner.Portals->ReadOpenings(AirRoutes);
    QVent::Climate Climate;
    Climate.Hour=Owner.Hour;
    Climate.Season=Owner.Season;
    Climate.Sun=Owner.Daylight;
    Climate.Rain=Owner.Weather?Owner.Weather->Load():0.;
    const auto Wind=Owner.Weather?Owner.Weather->DriftVector():
        FVector2D(.94*Owner.WindGain,-.68*Owner.WindGain);
    Climate.Wind={Wind.X,Wind.Y};
    const auto& Front=Owner.Climate;
    if(Front.Active)
    {
        // The storm clock has already applied Gust, AirFactor and the resident's
        // wind control. Use its actual precipitation, not the selected preset.
        Climate.Front=true;
        Climate.Overcast=Front.Overcast;
        Climate.Fog=Front.Fog;
        Climate.FrontGain=Front.AirFactor();
        Climate.ColdAir=Front.ColdAir;
        Climate.Rain=FMath::Max(Front.Rain,Front.Snow);
    }
    Climate.Recovery=On(5);Climate.Conditioner=On(7);
    Climate.Purifier=On(1);Climate.Humidifier=On(2);Climate.Dryer=On(4);
    Climate.Set=Level;Climate.Vane=AirAngle;
    Climate.Walking=!Owner.bFly && !Owner.bSeated && !Owner.InsideCar();
    const auto Eye=Owner.GetActorLocation()*.01;
    Climate.Eye={Eye.X,Eye.Y,Eye.Z};Climate.Station=Owner.Station;
    Airflow.Tick(Dt,Climate,AirRoutes);
    // Preserve units[] as the real thermostat in the ground-floor lounge.
    const auto& Sensor=Airflow.Rooms[QVent::Day].Inside;
    Temperature=Sensor.Temperature;Humidity=Sensor.RH();Dust=Sensor.Dust;
    auto& Use=Owner.MEP.Frame;
    Use.Load(QSupply::PDesk,On(0)?238.:2.4);
    Use.Load(QSupply::PPure,On(1)?32.:.6);
    Use.Load(QSupply::POskar,On(2)?19.:.4);
    Use.Load(QSupply::PNural,On(4)?1455.:.3);
    Use.Load(QSupply::PVent,On(5)?141.:2.6);
    Use.Load(QSupply::PRack,On(6)?87.:1.9);
    Use.Load(QSupply::PClimate,On(7)?87.+FMath::Min(3420.,FMath::Abs(Temperature-Level)*465.):1.9);
    if(LastPress>0.||bUpdate||LastTemp!=Heater||AirAngle!=LastVanes){
        for(const auto& P:Parts)if(auto* Visual=P.Mesh.Get()){
            if(P.Kind==3 && (bUpdate || LastPress>0.)){
                const double U=FMath::Clamp(FMath::Min((.274-Oskar)/.073,Oskar/.141),0.,1.);
                Visual->SetWorldLocation(P.Home.GetLocation()-FVector(0.,0.,.097*U));
            }
            if(P.Kind==5)Visual->SetWorldRotation(P.Home.GetRotation()*FQuat(FVector::ForwardVector,FMath::DegreesToRadians(AirAngle)));
            if(P.Kind==6 && (bUpdate||LastTemp!=Heater))Visual->SetWorldLocation(P.Home.GetLocation()+FVector(0.,0.,Heater*.68));
        }
        bUpdate=false;
    }
    Digits();
}


float FQilanHome::Emission(const FString& Name,float Day)const
{
    int32 Id=Name==TEXT("BluePower")?1:Name==TEXT("OskarPower")?2:Name==TEXT("DockPilot")?3:
        Name==TEXT("HeatPilot")?4:Name==TEXT("RecovPanel")?5:Name==TEXT("ClimateDigit")?7:6;
    if(Id==3){
        if(Drive.Sensor || Drive.Pause)return FMath::Sin(Elapsed*8.)>0.?.78f:.054f;
        if(Drive.Running)return .52f+3.14f*Day;
        if(!Powered(3))return 0.f;
        return (.32f+1.81f*Day)*(.87f+.13f*float(FMath::Sin(Elapsed*2.16)));
    }
    if(!On(Id))return 0.f;
    if(Id==6){
        if(Name==TEXT("HouseRadio"))return .514f+1.734f*Day;
        if(Name==TEXT("FibreLink") || Name==TEXT("LinkOrange")){
            const double Pulse=Name==TEXT("LinkOrange")?11.38:16.13;
            return float(FMath::Sin(Elapsed*Pulse)+.31*FMath::Sin(Elapsed*3.21)>.34?.83:.287);
        }
        return .783f;
    }
    return Id==4?1.46f+4.75f*Day:Id==5?.746f:.724f+4.37f*Day;
}
FString FQilanHome::Status()const
{
    uint32 Power=0;
    for(int32 I=0;I<8;I++)if(On(I))Power|=1u<<I;
    FString Report=FString::Printf(TEXT(",\"units\":[%u,%d,%.2f,%.1f,%.1f,%d,%d,%d,%d,%.3f,%.3f,%d,%.2f,%d]"),
        Power,Level,Temperature,Humidity,Dust,int32(Drive.Running),int32(Drive.Back),int32(Drive.Sensor),int32(Drive.Pause),
        Drive.X*.01,Drive.Y*.01,Drive.Target,Drive.Travel*.01,Focus);
    if(!Airflow.Ready)return Report;
    const auto& A=Airflow;
    Report+=FString::Printf(TEXT(",\"breeze\":{\"v\":[%.4f,%.4f,%.3f],\"outside\":[%.2f,%.2f,%.2f],\"flow\":[%.4f,%.3f,%.3f,%.1f,%.6f],\"mouth\":["),
        A.Weather.X,A.Weather.Y,A.Rain,A.Outdoor.Temperature,A.Outdoor.RH(),A.Outdoor.Dust,
        A.ExternalArea,A.Inflow*1000.,A.Exhaust*1000.,A.Fresh*3600.,A.Balance*1000.);
    for(int32 I=0;I<QVent::ExposureCount;++I)
    {
        if(I)Report+=TEXT(",");
        const auto& Jet=A.Jets[I];const auto& Pipe=A.Pipes[I];
        Report+=FString::Printf(TEXT("[%.5f,%.2f,%.2f,%.4f,%.4f]"),A.Openings[I].Area,
            Pipe.Through*1000.,Pipe.Exchange*1000.,Jet.Push.X,Jet.Push.Y);
    }
    Report+=TEXT("],\"zones\":[");
    for(int32 I=0;I<QVent::RoomCount;++I)
    {
        if(I)Report+=TEXT(",");
        const auto& R=A.Rooms[I];
        Report+=FString::Printf(TEXT("[%.3f,%.2f,%.2f,%.2f,%.4f]"),R.Inside.Temperature,
            R.Inside.RH(),R.Intake*1000.,R.Supply*1000.,R.Pressure);
    }
    return Report+TEXT("]}");
}
FString FQilanHome::Hint(int32 Id)const
{
    if(Id==3 && Drive.Running)return Drive.Back?(Drive.Pause?TEXT("Resume return"):TEXT("Pause return")):TEXT("Return to dock");
    if(!Powered(Id))return TEXT("Circuit open");
    if(Id==3&&Owner.MEP.Charge<QSupply::Model::Pack*.1)return TEXT("Recharging cleaner");
    if(Id==3)return TEXT("Start a cleaning pass");
    if(Id==8 || Id==9)return Id==8?TEXT("Lower temperature"):TEXT("Raise temperature");
    return On(Id)?TEXT("Click to switch off"):TEXT("Click to switch on");
}
