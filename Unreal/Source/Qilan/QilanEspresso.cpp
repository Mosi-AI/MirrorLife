#include "QilanEspresso.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "QilanDrinks.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"

namespace QCimaSite
{
    // These are the two actual dark recesses, not the centre of the filtrate head.
    const FVector Beak[3]={{2873.5,904.9,107.315},{2876.1,904.9,107.315},{2863.1,910.,107.11}};
    constexpr double Grate=98.86;
    const TCHAR* const Names[]={TEXT("Paddle"),TEXT("Power"),TEXT("WaterWheel"),TEXT("Drain"),TEXT("Hatch"),
        TEXT("Grind"),TEXT("Filter"),TEXT("PumpNeedle"),TEXT("SteamNeedle"),TEXT("Float"),TEXT("PumpPilot"),
        TEXT("HeaterPilot"),TEXT("MotorPilot"),TEXT("WorkLamp"),TEXT("Cone"),TEXT("Drum"),TEXT("Pile"),TEXT("Belt"),TEXT("Grounds")};
    double Ray(FVector A,FVector D,const FVector& Half,bool Disc)
    {
        double Near=0.,Far=260.;
        for(int32 Axis=0;Axis<3;++Axis)
        {
            if(FMath::Abs(D[Axis])<1.e-8){if(FMath::Abs(A[Axis])>Half[Axis])return 1.e5;continue;}
            double L=(-Half[Axis]-A[Axis])/D[Axis],R=(Half[Axis]-A[Axis])/D[Axis];
            if(L>R)Swap(L,R);
            Near=FMath::Max(Near,L);Far=FMath::Min(Far,R);
            if(Far<Near)return 1.e5;
        }
        if(Disc && (A+D*Near).SizeSquared2D()>FMath::Square(Half.X))return 1.e5;
        return Near;
    }
}
bool FQilanEspresso::Attach(const FString& Key,UStaticMeshComponent* Piece)
{
    static_assert(UE_ARRAY_COUNT(QCimaSite::Names)==Parts);
    if(!Piece)return false;
    for(int32 I=0;I<Parts;++I)if(Key==QCimaSite::Names[I])
    {
        auto& P=Part[I];
        if(P.Mesh.IsValid())return false;
        P.Mesh=Piece;P.Rest=Piece->GetComponentTransform();
        return true;
    }
    return false;
}
bool FQilanEspresso::Setup()
{
    int32 Count=0;
    for(const auto& P:Part)Count+=P.Mesh.IsValid()?1:0;
    if(!Count)return true; // Older non-espresso scenes remain loadable.
    if(Count!=Parts || !Owner.Hands || !Owner.Hands->Drinks)return false;
    auto Guard=[&](EPart I,const FVector& Half,FVector Offset,FQuat Rotation,
                   const TArray<TArray<FVector>>* Cells=nullptr)
    {
        auto& P=Part[I];
        P.Socket=FTransform(Rotation,Offset);
        P.Guard=Owner.Hands->Box(Half,P.Socket*P.Rest,true,false,Cells);
    };
    // Inscribed loose fit. Guard only the moving wooden and metal surfaces.
    Guard(Lever,{6.63,1.32,1.29},{0.,14.1,0.},FQuat::Identity);
    const FQuat Diagonal(FVector::UpVector,FMath::DegreesToRadians(42.));
    const FQuat Decline(FVector::ForwardVector,FMath::DegreesToRadians(-9.));
    const FQuat Shaft=Diagonal*Decline;
    Guard(Handle,{1.42,8.48,1.4},FVector(0.,2.9,-4.7)+Shaft.RotateVector({0.,9.18,0.}),Shaft);
    TArray<TArray<FVector>> Disk;auto& Points=Disk.AddDefaulted_GetRef();
    for(int32 J=0;J<28;++J)
    {
        const double A=J*(2.*PI/28.);
        for(double Z:{-.376,.376})Points.Emplace(6.765*FMath::Cos(A),6.765*FMath::Sin(A),Z);
    }
    Guard(Lid,{6.77,6.77,.382},{0.,7.2,-.24},FQuat::Identity,&Disk);
    Guard(Tap,{2.72,2.61,2.72},{0.,3.19,0.},FQuat::Identity);
    auto* P=NewObject<UPointLightComponent>(Owner.Site);
    Owner.Site->AddInstanceComponent(P);
    P->SetMobility(EComponentMobility::Movable);
    P->SetupAttachment(Owner.Site->GetRootComponent());
    P->SetRelativeLocation({2881.,908.5,113.11});
    P->SetIntensityUnits(ELightUnits::Lumens);
    P->SetIntensity(1.42f);P->SetSourceRadius(.59f);P->SetSoftSourceRadius(.86f);
    P->SetAttenuationRadius(25.f);P->SetSpecularScale(.54f);
    P->SetUseTemperature(true);P->SetTemperature(3190.f);
    P->SetCastShadows(true);P->SetVolumetricScatteringIntensity(0.f);
    P->SetIndirectLightingIntensity(0.f);P->RegisterComponent();Light=P;
    Threads=Owner.Hands->Drinks->Drawable(false);
    if(!Threads.IsValid())return false;
    Threads->SetTranslucentSortPriority(2);
    Active=true;Reset();
    UE_LOG(LogTemp,Display,TEXT("QILAN_ESPRESSO fitted %d moving parts, %.2fg hopper"),Count,Model.Beans*QCima::BeanG);
    return true;
}
void FQilanEspresso::Reset()
{
    if(!Active)return;
    Model={};LastBeans=-1;Survey=HoldSec=0.;Tone=-1.;
    for(auto& C:Owner.Hands->Drinks->Cups)C.Crema=C.CremaShown=0.;
    Probe();
    if(!Sensors.Mains){Model.On=false;Model.PowerStroke=0.;}
    Render();Draw(false);
}
FString FQilanEspresso::Label(int32 Code)const
{
    return IsKey(Code)?FString(TEXT("Cima"))+QCimaSite::Names[Code-QCima::Start]:FString();
}
FString FQilanEspresso::Hint(int32 Code)const
{
    switch(Code-QCima::Start)
    {
    case QCima::Paddle:
        if(Model.Running())return TEXT("Click to stop the extraction");
        if(Model.Basket==QCima::Used)return TEXT("Empty or refill the filter first");
        if(Model.Basket==QCima::Vacant)return TEXT("Click to flush the group");
        return Sensors.Aligned()?TEXT("Click to start espresso"):TEXT("Center a cup under both spouts");
    case QCima::Power:return Model.On?TEXT("Click to switch off"):TEXT("Click to warm the espresso machine");
    case QCima::Water:return TEXT("Hold the left wheel for hot water");
    case QCima::Drain:return TEXT("Click to empty the drip tray");
    case QCima::Hatch:return Model.Opened?TEXT("Close bean hopper"):TEXT("Lift bean lid");
    case QCima::Grind:return Model.Grinding?TEXT("Click to pause grinder"):TEXT("Grind one double dose");
    case QCima::Filter:return TEXT("Turn the filter to clear the puck or fit a new dose");
    default:return {};
    }
}
int32 FQilanEspresso::Select(const FVector& Eye,const FVector& Dir,double& Distance)const
{
    if(!Active || FVector::DistSquared(Eye,FVector(2890.,900.,115.))>FMath::Square(284.))return INDEX_NONE;
    int32 Code=INDEX_NONE;
    auto Test=[&](EPart I,FVector Offset,FVector Half,bool Disc=false,FQuat Tilt=FQuat::Identity)
    {
        const auto* Mesh=Part[I].Mesh.Get();
        if(!Mesh)return;
        const auto& T=Mesh->GetComponentTransform();
        const FVector A=Tilt.UnrotateVector(T.InverseTransformPosition(Eye)-Offset);
        const FVector D=Tilt.UnrotateVector(T.InverseTransformVectorNoScale(Dir));
        const double T0=QCimaSite::Ray(A,D,Half,Disc);
        if(T0<Distance){Distance=T0;Code=QCima::Start+int32(I);}
    };
    if(Eye.Y>915. && Dir.Y<-.12)
    {
        Test(Lever,{0.,14.1,0.},{6.79,1.42,1.65});
        Test(Rocker,{0.,.24,0.},{1.43,.61,1.53});
        Test(Tap,{0.,3.83,0.},{3.04,2.32,3.04});
        Test(Button,{0.,.24,0.},{1.36,.49,1.32});
        const FQuat Axis=FQuat(FVector::UpVector,FMath::DegreesToRadians(42.))*
                         FQuat(FVector::ForwardVector,FMath::DegreesToRadians(-9.));
        Test(Handle,FVector(0.,2.9,-4.7)+Axis.RotateVector({0.,11.66,0.}),{1.66,6.39,1.67},false,Axis);
    }
    if(Eye.Z>126. && Eye.Y>888.)
        Test(Lid,{0.,7.2,-.25},{6.95,6.95,.631},true);
    if(Eye.Y>900. && Dir.Y<-.18 && Eye.Z<151.)Test(Doser,{0.,.1,0.},{1.44,.53,1.5});
    return Code;
}
void FQilanEspresso::Press(int32 Code,FVector2D Pointer)
{
    if(!Active || !IsKey(Code) || Model.Touch>=0)return;
    Down=Pointer;HoldSec=0.;Probe();
    Model.Press(Code-QCima::Start,Sensors);Owner.NextSignal=0.f;
}
void FQilanEspresso::Release(bool Abort,FVector2D Pointer)
{
    if(!Active || Model.Touch<0)return;
    Probe();
    const FVector2D Delta=Pointer-Down;
    if(Model.Touch==QCima::Paddle)
    {
        // A tap toggles. A deliberate drag must follow the direction of travel.
        if(FMath::Abs(Delta.Y)>.074 || FMath::Abs(Delta.X)>.18 ||
            (Model.Running()?Delta.X>.042:Delta.X<-.042))Abort=true;
    }
    else if(Delta.SizeSquared()>.055*.055)Abort=true;
    if(!Abort && Model.Touch==QCima::Filter && Guarded(Handle))
    {
        Model.Fault=QCima::Obstruct;Abort=true;
    }
    Model.Release(Abort,Sensors);
    Owner.NextSignal=0.f;
}
bool FQilanEspresso::Guarded(EPart Key)const
{
    const bool Cover=Key==Lid;
    const FVector Center=Cover?FVector(2907.6,880.69,136.71):FVector(2868.3,915.7,108.74);
    const FVector Size=Cover?FVector(7.06,8.51,7.86):FVector(7.92,10.32,2.93);
    for(const auto& V:Owner.Hands->Items)
    {
        const auto* Body=V.Shape.Get();
        if(!Body||V.Broken)continue;
        const FVector D=Body->GetComponentLocation()-Center;
        if(D.SizeSquared()>FMath::Square(V.Half.Size()+Size.Size()))continue;
        const auto& T=Body->GetComponentTransform();
        const FVector R=T.GetUnitAxis(EAxis::X).GetAbs()*V.Half.X+
                        T.GetUnitAxis(EAxis::Y).GetAbs()*V.Half.Y+
                        T.GetUnitAxis(EAxis::Z).GetAbs()*V.Half.Z+Size;
        if(FMath::Abs(D.X)<=R.X && FMath::Abs(D.Y)<=R.Y && FMath::Abs(D.Z)<=R.Z)return true;
    }
    return false;
}
bool FQilanEspresso::Accept(const FVector& From,const FVector& To,double Grams,double& Taken)
{
    Taken=0.;
    constexpr double Z=130.2;
    if(!Active || From.Z<Z || To.Z>Z || From.Z<=To.Z || !FMath::IsFinite(Grams))return false;
    const FVector P=From+(To-From)*((From.Z-Z)/(From.Z-To.Z));
    if(FMath::Square(P.X-2907.6)+FMath::Square(P.Y-881.8)>5.7*5.7 || !Model.Add(Grams))return false;
    Taken=Grams;
    return true;
}
bool AQilanPawn::AcceptBeans(const FVector& From,const FVector& To,double Grams,double& TakenGrams)
{
    TakenGrams=0.;
    return Espresso && Espresso->Accept(From,To,Grams,TakenGrams);
}
double AQilanPawn::BeanHatch()const{return Espresso?Espresso->Aperture():0.;}

FVector FQilanEspresso::Outlet(int32 I){return QCimaSite::Beak[I];}
void FQilanEspresso::Probe()
{
    Sensors.Mains=Owner.MEP.Live(QSupply::PEspresso);
    Sensors.Grinder=Owner.MEP.Live(QSupply::PGrinder);
    Sensors.Water=Owner.MEP.Drinking();
    auto& H=*Owner.Hands;
    auto& Drinks=*H.Drinks;
    for(int32 I=0;I<3;++I)
    {
        auto& R=Sensors.End[I];
        const FVector From=QCimaSite::Beak[I],To(From.X,From.Y,QCimaSite::Grate);
        R={};R.Travel=R.Depth=From.Z-To.Z;
        Objects[I]=INDEX_NONE;
        const auto Hit=Drinks.Intercept(From,To,INDEX_NONE);
        if(Drinks.Cups.IsValidIndex(Hit.Index))
        {
            const auto& Cup=Drinks.Cups[Hit.Index];
            R.Body=Cup.Body;
            const auto T=Drinks.Frame(Cup);
            const auto N=T.InverseTransformVectorNoScale(FVector::UpVector);
            R.Upright=N.Z>.928;
            R.Volume=Cup.Drink.Ml;R.Capacity=Cup.Shape.Capacity;
            R.Travel=FMath::Max(0.,From.Z-Hit.Position.Z);
            const FVector Lip=T.InverseTransformPosition(Hit.Position);
            const bool Shown=Cup.Live && Cup.LastLevel>=.002 && FVector::DotProduct(Cup.LastN,N)>.5;
            const FVector Normal=Shown?Cup.LastN:N;
            const double Fill=Shown?Cup.Head:Cup.Shape.PlaneFor(N.Z,R.Volume);
            const double Depth=(FVector::DotProduct(Normal,Lip)-Fill)/FVector::DotProduct(Normal,N);
            R.Depth=FMath::Clamp(R.Travel+Cup.Shape.ThreadDepth(Lip.X,Lip.Y,Lip.Z,N.X,N.Y,N.Z,Depth),R.Travel,From.Z-To.Z);
        }
        // A hand-held tool can cross the jets above a perfectly aligned cup.
        // Query the real open cells; a blind outer-box test plugs every mug.
        for(int32 K=0;K<H.Items.Num();++K)
        {
            if(K==R.Body)continue;
            const auto& V=H.Items[K];
            auto* Shape=V.Shape.Get();
            if(V.Broken || !Shape || FVector::DistSquared(Shape->GetComponentLocation(),From)>FMath::Square(V.Half.Size()+9.2))continue;
            FHitResult Contact;
            if(!Shape->LineTraceComponent(Contact,From,To,FCollisionQueryParams::DefaultQueryParam))continue;
            const double ToBody=From.Z-Contact.ImpactPoint.Z;
            if(ToBody+.014>=R.Travel)continue;
            Objects[I]=K;R={};R.Body=-2;
            R.Travel=R.Depth=FMath::Max(0.,ToBody);
        }
    }
}
void FQilanEspresso::Receive(const QCima::Credits& Amount)
{
    auto& Drinks=*Owner.Hands->Drinks;
    for(int32 I=0;I<3;++I)
    {
        const double Ml=Amount.Ml[I];
        if(Ml>0.)
        {
            if(auto* C=Drinks.Cup(Sensors.End[I].Body))
            {
                const double Coffee=Amount.Dark[I];
                QPour::Mix Value;Value.Add(Ml,Coffee,2);
                Drinks.Added+=Ml;
                Drinks.Fill(*C,Value,Coffee>.0?2:0,Model.Brew*(Coffee>0.?.927:.954));
                if(Coffee>0.)
                {
                    C->Crema=FMath::Min(1.,C->Crema+.159*Coffee);
                    C->CremaShown=C->Crema;
                }
            }
        }
        if(Amount.Impact[I]>0. && Objects[I]!=INDEX_NONE)
            Drinks.Dampen(Objects[I],QCimaSite::Beak[I]-FVector::UpVector*Sensors.End[I].Travel,Amount.Impact[I]);
    }
}
void FQilanEspresso::Pose(EPart I,FTransform World,bool Shown)
{
    auto& P=Part[I];
    if(auto* Mesh=P.Mesh.Get())
    {
        if(!World.Equals(Mesh->GetComponentTransform(),.000008))
        {
            Mesh->SetWorldTransform(World,false,nullptr,ETeleportType::TeleportPhysics);
            if(auto* Guard=P.Guard.Get())Guard->SetWorldTransform(P.Socket*World,false,nullptr,ETeleportType::TeleportPhysics);
        }
        if(Shown!=Mesh->IsVisible())Mesh->SetVisibility(Shown);
    }
}
void FQilanEspresso::Rotate(EPart I,FVector Axis,double Angle)
{
    FTransform T=Part[I].Rest;
    T.SetRotation(FQuat(Axis,FMath::DegreesToRadians(Angle)));
    Pose(I,T);
}
void FQilanEspresso::Slide(EPart I,FVector Offset,FVector Scale,bool Shown)
{
    FTransform T=Part[I].Rest;
    T.AddToTranslation(Offset);
    T.SetScale3D(Scale);
    Pose(I,T,Shown);
}
void FQilanEspresso::Render()
{
    const auto& M=Model;
    Rotate(Lever,FVector::UpVector,10.35-20.7*QCima::Ease(M.Valve));
    Rotate(Rocker,FVector::ForwardVector,(M.PowerStroke*2.-1.)*13.3);
    Rotate(Tap,FVector::RightVector,-69.*M.Wheel);
    Slide(Button,{0.,-.302*M.DrainStroke,0.});
    Slide(Doser,{0.,-.288*M.GrindStroke,0.});
    Rotate(Lid,FVector::ForwardVector,96.*Aperture());
    const double Twist=QCima::Ease((M.Load-.033)/.524)*(1.-QCima::Ease((M.Load-.864)/.467));
    Rotate(Handle,FVector::UpVector,-34.1*Twist);
    Rotate(Manometer,FVector::RightVector,-222.+22.*M.Pressure);
    Rotate(Steam,FVector::RightVector,-222.+44.*M.Boiler);
    Slide(Flag,{0.,0.,-.523+1.048*QCima::Clamp(M.Tray/QCima::TrayCap)});
    const bool Power=Sensors.Mains && M.On;
    const bool Ready=Power && M.Hot() && Sensors.Water>.33;
    Pose(ReadyLamp,Part[ReadyLamp].Rest,Ready);
    Pose(Heater,Part[Heater].Rest,Power && (!Ready || M.Running() || M.Phase==QCima::Gun));
    Pose(Motor,Part[Motor].Rest,Sensors.Grinder && (M.Grinding || M.Ground==QCima::Portion));
    Pose(Lamp,Part[Lamp].Rest,Power);
    const double Lux=Power?(M.Running() || M.Phase==QCima::Gun?2.88:1.42):0.;
    if(Tone!=Lux && Light.IsValid())
    {
        Light->SetIntensity(float(Lux));Light->SetVisibility(Power);Tone=Lux;
    }
    if(LastBeans!=M.Beans)
    {
        LastBeans=M.Beans;
        const double H=QCima::Level(M.Beans),A=QCima::Clamp(H/2.8);
        const double Radius=(3.57+2.43*A)/6.;
        Slide(SeedCone,{0,0,0},{Radius,Radius,FMath::Max(.002,A)},M.Beans>0);
        Slide(SeedDrum,{0,0,0},{1.,1.,FMath::Max(.002,(H-2.8)/4.1)},H>2.8);
        const double Layer=FMath::Min(Radius,FMath::Sqrt(M.Beans/69.));
        Slide(SeedPile,{0,0,H-2.8},{FMath::Max(.02,Layer),FMath::Max(.02,Layer),1.},M.Beans>0);
        Slide(SeedBelt,{0,0,H-2.8},{1.,1.,1.},H>4.36);
    }
    Slide(Powder,FVector::ZeroVector,{1.,1.,FMath::Max(.002,M.Ground/double(QCima::Portion))},M.Ground>0);
}
void FQilanEspresso::Tick(double WallTime)
{
    if(!Active)return;
    const double Dt=FMath::Clamp(WallTime,0.,1.);
    const bool Feeding=Model.Running() || Model.Phase!=QCima::Idle || Model.LiquidAir>0.;
    const bool Check=Feeding || Survey<=0. || Model.Touch>=0 || Owner.Hands->Holding>=0;
    if(Check){Probe();Survey=.167;}
    else
    {
        Sensors.Mains=Owner.MEP.Live(QSupply::PEspresso);
        Sensors.Grinder=Owner.MEP.Live(QSupply::PGrinder);
        Sensors.Water=Owner.MEP.Drinking();
    }
    Survey-=Dt;
    if(Model.Touch>=0 && (HoldSec+=Dt)>8.8)Model.Release(true,Sensors);
    const bool CoverMotion=Model.Cover!=(Model.Opened?1.:0.);
    QCima::Credits Batch;
    const double StartMl=Model.LiquidIn,TrayMl=Model.Drained;
    Model.Advance(Dt,Sensors,CoverMotion && Guarded(Lid),Batch);
    Owner.MEP.Frame.Drink(Model.LiquidIn-StartMl);
    Owner.MEP.Frame.Drain(Model.Drained-TrayMl);
    const bool DrawingWater=Model.Running()||Model.Phase==QCima::Gun;
    const bool Heat=Sensors.Water>.33&&(DrawingWater||!Model.Hot());
    Owner.MEP.Frame.Load(QSupply::PEspresso,Model.On?(Heat?1443.:26.):.5);
    Owner.MEP.Frame.Load(QSupply::PGrinder,Model.Grinding?277.:.6);
    Receive(Batch);
    for(auto& Cup:Owner.Hands->Drinks->Cups)if(Cup.Crema>0.)
    {
        Cup.Crema=Cup.Drink.Ml<.02?0.:FMath::Max(0.,Cup.Crema-Dt/142.);
        if(FMath::Abs(Cup.CremaShown-Cup.Crema)>.012 || Cup.Crema<=0.)
        {
            Cup.LastLevel=-1.;Cup.CremaShown=Cup.Crema;
        }
    }
    if(Check)
    {
        for(int32 I=0;I<3;++I)
        {
            auto& R=Sensors.End[I];
            if(R.Body>=0)if(const auto* C=Owner.Hands->Drinks->Cup(R.Body))R.Volume=C->Drink.Ml;
        }
    }
    Render();
    Draw(Feeding || Model.Phase!=QCima::Idle);
    if(Model.Running() || Model.Phase==QCima::Gun || Model.Phase==QCima::Coast ||
        Model.Grinding || Model.Loading || CoverMotion || Model.Fill>0.)
        Owner.NextSignal=FMath::Min(Owner.NextSignal,.109f);
}
FString FQilanEspresso::Status()const
{
    if(!Active)return TEXT("[]");
    const auto& S=Model;
    const bool Aligned=Sensors.Aligned();
    const int32 Mask=int32(Sensors.Mains)+2*int32(Sensors.Water>.33)+4*int32(S.On)+8*int32(S.Hot())+
        16*int32(Aligned)+32*int32(S.Grinding)+64*int32(S.Loading)+128*int32(S.Opened)+
        256*int32(S.Fill>0.)+512*int32(Sensors.End[2].Body>=0);
    return FString::Printf(TEXT("[%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.4f,%.2f,%.2f,%d,%.3f,%.3f,%.3f,%d,%.4f,%.4f,%.2f,%.4f,%.4f,%d]"),
        S.Phase,S.Fault,Mask,S.Valve,S.Pressure,S.Boiler,S.Rate,S.Delivered,S.ShotTime,S.Tray,S.Brew,Aperture(),
        S.Beans*QCima::BeanG,S.Ground*QCima::BeanG,S.Basket,S.InCup,Aligned?Sensors.End[0].Volume:0.,
        Aligned?Sensors.End[0].Capacity:0.,S.Touch,S.LiquidIn,S.LiquidOut,S.Accepted*QCima::BeanG,S.Drained,S.RinseMl,S.Cycle);
}
