#include "QilanGT.h"
#include "QilanTaskOptics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Components/BoxComponent.h"
#include "Components/LocalLightComponent.h"

namespace QGTWorld
{
    using namespace QGT;
    inline V V3(const FVector& P){return {P.X,P.Y,P.Z};}
    inline FVector UE(V p){return {p.x,p.y,p.z};}
    inline OBB FromShape(const UBoxComponent& Shape)
    {
        const FQuat Q=Shape.GetComponentQuat();
        return {V3(Shape.GetComponentLocation()),V3(Shape.GetScaledBoxExtent()),
            {V3(Q.GetAxisX()),V3(Q.GetAxisY()),V3(Q.GetAxisZ())}};
    }
    inline bool Near(V Center,const OBB& Item)
    {
        const double d=226.+std::sqrt(Item.half.sq());
        return (Item.c-Center).sq()<=d*d;
    }
    constexpr const TCHAR* Tokens[]={TEXT("gt_door"),TEXT("gt_latch"),TEXT("gt_seat"),
        TEXT("gt_start"),TEXT("gt_lamps"),TEXT("gt_tone"),TEXT("gt_hazard")};
    constexpr const TCHAR* Roles[]={TEXT("door"),TEXT("pane"),TEXT("outside"),TEXT("inside"),
        TEXT("start"),TEXT("lights"),TEXT("ambience"),TEXT("alarm"),TEXT("brace")};
    static_assert(UE_ARRAY_COUNT(Tokens)==Last-Outer+1);
    static_assert(UE_ARRAY_COUNT(Roles)==Parts);
    inline FLinearColor TrimColor(int32 Position)
    {
        if(Position==2)return FLinearColor(.57f,1.04f,1.76f);
        if(Position==3)return FLinearColor(.19f,1.08f,2.57f);
        return FLinearColor::White;
    }
}

bool FQilanGT::Add(const FString& Role,UPrimitiveComponent* Component,const FTransform& Home)
{
    int32 Index=0;
    for(const TCHAR* Id:QGTWorld::Roles)
    {
        if(Id==Role)
        {
            if(!Component)return false;
            const auto Expected=Current.part(Index,0.,0.);
            if(!Home.GetLocation().Equals(QGTWorld::UE(Expected.Origin),.07))return false;
            FPart& Part=Moving.AddDefaulted_GetRef();
            Part.Mesh=Component;Part.Role=Index;Part.Last=Home;
            return true;
        }
        ++Index;
    }
    return false;
}

bool FQilanGT::Setup()
{
    if(Moving.IsEmpty())return true;
    uint32 Seen=0;
    for(const FPart& Part:Moving)Seen|=1u<<Part.Role;
    if(Seen!=(1u<<QGT::Parts)-1u || !Owner.Hands)return false;
    for(int32 I=0;I<QGT::BodyCount;++I)
    {
        const auto& P=Current.Blade[I];
        Guard[I]=Owner.Hands->Box(QGTWorld::UE(P.half),FTransform(QGTWorld::UE(P.c)),true);
        if(!Guard[I].IsValid())return false;
    }
    // Kept out of the camera carousel. Access through the open driver's door.
    const auto Here=QGTWorld::UE(QGT::Home+QGT::Driver);
    const auto Aim=QGTWorld::UE(QGT::Sight-QGT::Driver).Rotation();
    DriverSeat=Owner.Stations.Add(AQilanPawn::FStation{TEXT("GTDriver"),Here,Aim,93.f,18.52f,10.f,79.f});
    auto& Station=Owner.Stations[DriverSeat];
    Station.Walk=QGTWorld::UE(QGT::Home+QGT::Entry);
    Station.Walk.Z=-338.;
    Station.HasLanding=Station.Seat=true;
    Station.Caption=TEXT("车库 · GT 驾驶位");
    for(int32 I=0;I<4;++I)Station.Hours[I]=18.52f;
    Pose();
    return true;
}

bool FQilanGT::Pilot() const{return OwnSeat(Owner.Station)&&Owner.bSeated;}
bool FQilanGT::HasLoad() const{return Owner.Hands&&Owner.Hands->Holding>=0;}
bool FQilanGT::Observe() const
{
    if(!Mounted()||Owner.bFly||Owner.bSeated||Owner.bInCar||Owner.Leap>0.||Owner.LeapSpeed!=0.)return false;
    const auto P=QGTWorld::V3(Owner.GetActorLocation())-QGT::Home;
    return P.x>=104. && P.x<=181. && P.y>=-150. && P.y<=78. && P.z>103. && P.z<206.;
}
bool FQilanGT::ClearExit() const
{
    if(!Mounted())return false;
    const auto Center=QGT::Home+QGT::Entry-QGT::V{0.,0.,65.};
    const QClear::OBB Person{Center,{17.2,17.2,76.}};
    for(const auto& Q:Current.Blade)if(QClear::clearance(Person,Q)<.1)return false;
    for(const auto& Item:Owner.Hands->Items)
    {
        const auto* Body=Item.Shape.Get();
        if(!Body)continue;
        const auto P=QGTWorld::FromShape(*Body);
        if(QGTWorld::Near(Center,P)&&QClear::clearance(Person,P)<.1)return false;
    }
    return true;
}
bool FQilanGT::MapSupply() const
{
    return Unit.mapSupply(QGTWorld::V3(Owner.GetActorLocation()),Pilot());
}
bool FQilanGT::MayBoard() const
{
    if(!Observe() || !Unit.open() || HasLoad())return false;
    auto D=QGTWorld::V3(Owner.GetActorLocation())-QGT::Home-QGT::Entry;
    D.z=0.;
    return D.sq()<39.*39. && D.y<24. && ClearExit();
}
void FQilanGT::Response(int Reason)
{
    Unit.reject(Reason);
    Owner.NextSignal=Owner.NextLamps=0.f;
}
bool FQilanGT::MayLeave()
{
    if(!Pilot())return true;
    if(HasLoad()){Response(QGT::Unhand);return false;}
    if(!Unit.open()){Response(QGT::OpenFirst);return false;}
    if(!ClearExit()){Response(QGT::StandClear);return false;}
    Unit.depart();
    Response(QGT::OK);
    return true;
}
void FQilanGT::ChangedView(int32 Next)
{
    if(Pilot() && !OwnSeat(Next))
    {
        Unit.depart();
        Unit.Courtesy=4.6;
        Response(QGT::OK);
    }
}
bool FQilanGT::Pass(const FVector& A,const FVector& B,double Ground) const
{
    return !Mounted() || Current.pass(QGTWorld::V3(A),QGTWorld::V3(B),Ground);
}
bool FQilanGT::PassThrough(int32 Button,const FVector& Center,const FVector& Half) const
{
    // Allow a hand to reach the exposed cushion through the measured portal.
    // No exemption for either adjacent bay or for ordinary loose articles.
    if(!Mounted() || !Unit.open() || (Button!=QGT::Seat && Button!=QGT::Inner))return false;
    const auto Local=QGTWorld::V3(Center)-QGT::Home;
    return FMath::Abs(Local.x)<.04 && FMath::Abs(Local.y+10.35)<.1 &&
           FMath::Abs(Half.X-97.6)<.08 && FMath::Abs(Half.Z-70.2)<.08;
}
int32 FQilanGT::Select(const FVector& Eye,const FVector& Direction,double& Distance) const
{
    if(!Mounted())return INDEX_NONE;
    const auto P=QGTWorld::V3(Eye);
    const auto D=QGTWorld::V3(Direction);
    if((P-QGT::Home).sq()>390.*390.)return INDEX_NONE;
    const int32 K=Current.pick(P,D,Pilot(),MayBoard(),Observe(),Distance);
    if(Key(K))return K;
    return Current.nearest(P,D)+.1<Distance?-2:INDEX_NONE;
}
FString FQilanGT::Action(int32 K) const
{
    return Key(K)?FString(QGTWorld::Tokens[K-QGT::Outer]):FString();
}
FString FQilanGT::Hint(int32 K) const
{
    if(!Key(K))return FString();
    if(K==QGT::Outer||K==QGT::Inner)return Unit.Want?TEXT("GT   /   Close driver door"):TEXT("GT   /   Release door");
    if(K==QGT::Seat)return TEXT("GT   /   Take driver's seat");
    if(K==QGT::Hazard)return TEXT("GT   /   Hazard lamps");
    if(Unit.ajar())return TEXT("GT   /   Close door first");
    if(K==QGT::Start)return Unit.Power?TEXT("GT   /   Standby"):TEXT("GT   /   Accessory power");
    if(!Unit.ready())return TEXT("GT   /   Accessory power required");
    return K==QGT::Tone?TEXT("GT   /   Cabin light"):TEXT("GT   /   Parking or dipped lamps");
}
void FQilanGT::Press(int32 K)
{
    if(!Key(K) || !Mounted())return;
    if(Owner.QueuedStation>=0){Response(QGT::Transition);return;}
    const int Why=Unit.action(K,Pilot(),Observe(),HasLoad());
    if(Why==QGT::OK && K==QGT::Seat)
    {
        if(!MayBoard()){Response(QGT::Approach);return;}
        Owner.GoTo(DriverSeat);
    }
    Response(Why);
}
bool FQilanGT::Aim(const FString& Op)
{
    QGT::V Target;
    float Fov=74.f;
    if(Op==TEXT("gt_ahead")){Target=QGT::Home+QGT::Sight;Fov=93.f;}
    else if(Op==TEXT("gt_console")){Target=QGT::Home+QGT::V{0.,-.5,61.};Fov=52.f;}
    else if(Op==TEXT("gt_handle")){Target=QGT::Pose::key(QGT::Inner,Current.Body).c;Fov=74.f;}
    else if(Op==TEXT("gt_roof")){Target=QGT::V{677.6,671.7,-203.236};Fov=69.f;}
    else return false;
    if(!Pilot()||HasLoad()){Response(HasLoad()?QGT::Unhand:QGT::TakeSeat);return true;}
    const auto View=(QGTWorld::UE(Target)-Owner.GetActorLocation()).Rotation();
    const auto Delta=(View-Owner.GetActorRotation()).GetNormalized();
    Owner.PendingLook=FVector2D(Delta.Yaw,Delta.Pitch);
    Owner.LensTarget=Fov;
    Response(QGT::OK);
    return true;
}
bool FQilanGT::Input(const FString& Op)
{
    if(!Mounted())return false;
    if(Op==TEXT("gt_exit"))
    {
        if(!Pilot())Response(QGT::TakeSeat);
        else if(!Owner.StandUp() && !Unit.Denied)Response(QGT::StandClear);
        return true;
    }
    if(Op==TEXT("gt_open")||Op==TEXT("gt_close"))
    {
        const bool Wants=Op==TEXT("gt_open");
        if(Wants!=Unit.Want)Press(Pilot()?QGT::Inner:QGT::Outer);
        return true;
    }
    if(Op==TEXT("gt_sleep"))
    {
        if(Pilot() || (Observe() && Unit.Follow>0.)){Unit.off();Response(QGT::OK);}
        else Response(QGT::TakeSeat);
        return true;
    }
    for(int K=QGT::Outer;K<=QGT::Last;++K)
        if(Op==QGTWorld::Tokens[K-QGT::Outer]){Press(K);return true;}
    return Aim(Op);
}


void FQilanGT::Pose()
{
    // The visible mesh and each kinematic cell use a common transform.
    const double Angle=Current.Theta;
    const FQuat Swing(FVector::UpVector,Angle);
    for(FPart& P:Moving)
    {
        auto* Mesh=P.Mesh.Get();
        if(!Mesh)continue;
        const int k=P.Role==QGT::StartPart?QGT::Start:P.Role==QGT::FlashPart?QGT::Hazard:
            P.Role==QGT::LampPart?QGT::Lamps:P.Role==QGT::TonePart?QGT::Tone:
            P.Role==QGT::InsidePart?QGT::Inner:QGT::Outer;
        const auto T=Current.part(P.Role,Unit.pull(k),Unit.pull(k));
        const FTransform At(FQuat(FVector::UpVector,T.Yaw),QGTWorld::UE(T.Origin),FVector(1.,T.Scale,1.));
        if(P.Last.Equals(At,.00001))continue;
        P.Last=At;
        Mesh->SetWorldTransform(At,false,nullptr,ETeleportType::TeleportPhysics);
    }
    for(int I=0;I<QGT::BodyCount;++I)
    {
        if(auto* B=Guard[I].Get())
        {
            const auto W=QGTWorld::UE(Current.Blade[I].c);
            if(!B->GetComponentLocation().Equals(W,.00001) || !B->GetComponentQuat().Equals(Swing,.00001))
                B->SetWorldLocationAndRotation(W,Swing,false,nullptr,ETeleportType::TeleportPhysics);
        }
    }
    if(auto* L=FootLight.Get())
    {
        const auto W=QGTWorld::UE(Current.Body.at(QGT::Puddle));
        if(!L->GetComponentLocation().Equals(W,.0001))L->SetWorldLocation(W);
    }
}
void FQilanGT::Tick(float Seconds)
{
    if(!Mounted() || !Unit.active())return;
    const bool Riding=Pilot(),Held=HasLoad();
    const auto Eye=QGTWorld::V3(Owner.GetActorLocation());
    const int OldStop=Unit.Halt;
    const double OldWelcome=Unit.welcome(),OldIgnition=Unit.Ignition,OldBeam=Unit.beam();
    const bool OldRun=Unit.moving(),OldBlink=Unit.pulse(),OldReady=Unit.ready();
    bool Strokes=false;
    for(const double T:Unit.Stroke)if(T>0.)Strokes=true;
    Unit.advance(FMath::Clamp(double(Seconds),0.,.25),Riding);
    bool Changed=false;
    // A long leaf can trap a visitor between the two parked cars if
    // it advances a fraction whenever they step aside. After a body stop
    // keep the leaf parked until the remainder of the arc is clear.
    const bool Yield=Unit.Halt==QGT::Person && QGT::stillInside(Current,Unit.Want,Eye,Riding,Owner.bFly);
    if(OldRun && !Yield)
    {
        const auto& Hands=*Owner.Hands;
        QGT::V Finger{};
        TArray<QClear::OBB,TInlineAllocator<8>> Nearby;
        const auto Center=QGT::Home+QGT::V{110.,5.,75.};
        for(int32 I=0;I<Hands.Items.Num();++I)
        {
            const auto* C=Hands.Items[I].Shape.Get();
            if(!C)continue;
            const auto P=QGTWorld::FromShape(*C);
            if(I==Hands.Holding)Finger=P.c;
            if(QGTWorld::Near(Center,P))Nearby.Add(P);
        }
        double Remaining=FMath::Clamp(double(Seconds),0.,.169);
        Unit.Halt=QGT::Free;
        while(Remaining>1.e-7 && Unit.moving())
        {
            const double Step=FMath::Min(Remaining,.025);
            const double Next=Unit.plan(Step);
            const QGT::Pose Trial(Next);
            Unit.Halt=QGT::guard(Current,Trial,Eye,Riding,Owner.bFly,Held,Finger,Nearby);
            if(Unit.Halt!=QGT::Free)break;
            Unit.Travel=Next;
            Remaining-=Step;
            Current=Trial;Changed=true;
        }
    }
    if(Changed || Strokes)Pose();
    if(OldStop!=Unit.Halt || OldRun!=Unit.moving() || OldBlink!=Unit.pulse() || OldReady!=Unit.ready())
        Owner.NextSignal=0.f;
    if(Changed || OldBlink!=Unit.pulse() || OldReady!=Unit.ready() || OldWelcome!=Unit.welcome() || OldIgnition!=Unit.Ignition || OldBeam!=Unit.beam())
        Owner.NextLamps=FMath::Min(Owner.NextLamps,.044f);
}
void FQilanGT::Bind(int32 Slot,ULocalLightComponent* Light)
{
    if(Slot==2 && Light)
    {
        FootLight=Light;
        Light->SetMobility(EComponentMobility::Movable);
    }
}
float FQilanGT::Flux(int32 Slot,float Distance) const
{
    const double Fade=QPortal::Ease((Distance-1210.)/540.);
    return Mounted()?float(Unit.level(Slot)*(1.-Fade)):0.f;
}
float FQilanGT::Footwell(FLinearColor& Color) const
{
    static const bool Original=FParse::Param(FCommandLine::Get(),TEXT("QOriginalGTFoot"));
    if(Original || !Mounted())return 0.f;
    const double Reading=Owner.TaskOptics?Owner.TaskOptics->Level(0,0.f):0.;
    Color=QGTWorld::TrimColor(Unit.ready()?Unit.Trim:1);
    return float(Unit.footwell(Reading));
}
float FQilanGT::Face(const FString& Name,FLinearColor& Color) const
{
    if(!Mounted())return 0.f;
    const bool Ready=Unit.ready();
    if(Name==TEXT("CWDigital"))
        return Unit.Power?float(1.39*QPortal::Ease((Unit.Ignition-.117)/.342)):0.f;
    if(Name==TEXT("GTLBeam"))return float(1.28*Unit.level(0));
    if(Name==TEXT("GTLArc"))return Unit.lamps()>0?float((Unit.lamps()==2?1.19:.51)*Unit.beam()):0.f;
    if(Name==TEXT("GTLTail"))return float(1.68*Unit.level(1));
    if(Name==TEXT("GTLSignal"))return Unit.pulse()?1.8f:0.f;
    if(Name==TEXT("GTLAlert"))return Unit.pulse()?.927f:Ready?.126f:Pilot()?.024f:0.f;
    if(Name==TEXT("GTLPuddle"))return float(.82*Unit.level(2));
    if(Name==TEXT("GTLSole"))return .61f*Footwell(Color);
    if(Name==TEXT("GTLStart"))return Unit.Power?.77f:float((Pilot()?.07:0.)+.24*Unit.welcome());
    if(Name==TEXT("GTLPanel"))return Ready?.63f:float(.16*Unit.welcome());
    if(Name==TEXT("GTLAmbient"))
    {
        Color=QGTWorld::TrimColor(Unit.Trim);
        return Ready?(Unit.Trim>0?.55f:0.f):float(.107*Unit.welcome());
    }
    return 0.f;
}
FString FQilanGT::Status() const
{
    if(!Mounted())return FString();
    return FString::Printf(TEXT(",\"gt\":{\"bus\":1,\"door\":%.4f,\"target\":%d,\"angle\":%.2f,\"drop\":%.2f,\"seat\":%d,\"near\":%d,\"board\":%d,\"power\":%d,\"ready\":%d,\"lamp\":%d,\"after\":%.1f,\"trim\":%d,\"hazard\":%d,\"blink\":%d,\"stop\":%d,\"why\":%d}"),
        Unit.Travel,Unit.Want?1:0,Current.Theta/QGT::Rad,19.5*Current.Pane,Pilot()?1:0,Observe()?1:0,MayBoard()?1:0,
        Unit.Power?1:0,Unit.ready()?1:0,Unit.lamps(),Unit.Follow,Unit.Trim,Unit.Flash?1:0,Unit.pulse()?1:0,Unit.Halt,Unit.Denied);
}
