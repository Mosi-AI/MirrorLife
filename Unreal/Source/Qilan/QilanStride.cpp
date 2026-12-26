#include "QilanStride.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "QilanPacePanel.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace QTreadmill
{
    using namespace QPace;
    inline FVector Unreal(V q){return {q.x,q.y,q.z};}
    inline FVector Site(V q){return Unreal((q+Origin)*100.);}
    inline V World(const FVector& q){return {q.X,q.Y,q.Z};}
    inline V Local(const FVector& q){return World(q)*.01-Origin;}
    constexpr const TCHAR* Parts[]={TEXT("StridePower"),TEXT("StrideStart"),TEXT("StrideStop"),
        TEXT("StrideMagnet"),TEXT("StrideMinus"),TEXT("StridePlus")};
    constexpr const TCHAR* Tags[]={TEXT("stride_power"),TEXT("stride_start"),TEXT("stride_stop"),
        TEXT("stride_key"),TEXT("stride_less"),TEXT("stride_more"),TEXT("stride_walk"),TEXT("stride_run"),
        TEXT("stride_board"),TEXT("stride_pause"),TEXT("stride_off"),TEXT("stride_reset"),TEXT("stride_leave")};
    static_assert(UE_ARRAY_COUNT(Tags)==Limit-Mains);
}
FString FQilanStride::Action(int32 Id)
{
    return Key(Id)?FString(QTreadmill::Tags[Id-QPace::Mains]):FString();
}
FString FQilanStride::Help(int32 Id)
{
    using namespace QPace;
    switch(Id)
    {
        case Board:return TEXT("Step onto the stationary belt");
        case Tether:return TEXT("Remove or reseat safety key");
        case Mains:return TEXT("Treadmill power switch");
        case Lower:return TEXT("Slower   /   -0.5 km/h");
        case Raise:return TEXT("Faster   /   +0.5 km/h");
        case Walk:return TEXT("Walk preset   /   4.0 km/h");
        case RunFast:return TEXT("Jog preset   /   7.5 km/h");
        case Start:return TEXT("Start   /   Pause   /   Resume");
        case Stop:return TEXT("End session   /   Press again to clear");
        default:return TEXT("Treadmill");
    }
}

bool FQilanStride::Add(const FString& Name,UStaticMeshComponent* Part,const TArray<FTransform>& Home)
{
    using namespace QTreadmill;
    if(!Part || Home.IsEmpty())return false;
    auto* Set=Cast<UInstancedStaticMeshComponent>(Part);
    if(Set)
    {
        if(Name==TEXT("StrideCleat") && Home.Num()==Cleats)Lugs=Set;
        else if(Name==TEXT("StrideLink") && Home.Num()==Links)Line=Set;
        else if(Name==TEXT("StrideRoller") && Home.Num()==2)Drums=Set;
        else return false;
        return true;
    }
    if(Name==TEXT("StrideClasp"))
    {
        Clip=Part;
        return Home[0].GetLocation().Equals(Site(Hook),.01);
    }
    for(int32 I=0;I<6;++I)if(Name==Parts[I])
    {
        Cap[I]=Part;CapHome[I]=Home[0];
        return Home[0].GetLocation().Equals(Site(face(I)),.01);
    }
    return false;
}
void FQilanStride::Bind(const FString& Name,UMaterialInstanceDynamic* MID)
{
    if(Name==TEXT("StrideLCD"))Display=MID;
    if(Name==TEXT("FitnessDarkTread"))Rubber=MID;
    if(Name==TEXT("StridePilot"))Pilot=MID;
}
bool FQilanStride::Setup()
{
    using namespace QTreadmill;
    Station=Owner.Stations.IndexOfByPredicate([](const auto& Mark){return Mark.Name==TEXT("Stride");});
    if(Station<0)return !Lugs.IsValid() && !Display.IsValid();
    if(!Owner.Hands || !Lugs.IsValid() || !Drums.IsValid() || !Line.IsValid() ||
       !Display.IsValid() || !Rubber.IsValid() || !Pilot.IsValid() || !Clip.IsValid())return false;
    for(const auto& Part:Cap)if(!Part.IsValid())return false;
    const auto& S=Owner.Stations[Station];
    if(!S.HasLanding || !S.Seat || !S.Eye.Equals(Site(EyePoint),.01) || !S.Walk.Equals(Site(Landing),.15))return false;
    Ready=true;
    Laces.SetNum(Links);Treads.SetNum(Cleats);Rollers.SetNum(2);
    Sense();Track();Console();Draw();
    return true;
}
bool FQilanStride::Aboard() const{return Own(Owner.Station) && Owner.bSeated;}
bool FQilanStride::Near() const
{
    return Aboard() || (Ready && !Owner.bSeated && !Owner.bFly && Owner.Leap==0. && Owner.LeapSpeed==0. &&
        !Owner.bInCar && !Owner.WetLane && QPace::zone(QTreadmill::Local(Owner.GetActorLocation())));
}
bool FQilanStride::Held() const
{
    return Owner.Hands && (Owner.Hands->Holding>=0 || Owner.Hands->TestingDrops || Owner.Hands->Lower.Run);
}
bool FQilanStride::Loaded(int32 Path) const
{
    using namespace QTreadmill;
    for(const auto& Item:Owner.Hands->Items)
    {
        const auto* Body=Item.Shape.Get();
        if(!Body || Body->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        const auto Center=Local(Body->GetComponentLocation());
        if(std::abs(Center.x)>1.92 || std::abs(Center.y)>2.1 || std::abs(Center.z-.94)>2.3)continue;
        const auto Q=Body->GetComponentQuat();
        const OBB Obj={Center,World(Body->GetScaledBoxExtent())*.01,
                       {World(Q.GetAxisX()),World(Q.GetAxisY()),World(Q.GetAxisZ())}};
        if(intercept(Path,Obj))return true;
    }
    return false;
}
void FQilanStride::UseSide(int32 Path)
{
    if(Side==Path)return;
    Side=Path;
    Owner.Stations[Station].Walk=QTreadmill::Site(QPace::aisle(Path));
    Owner.NextSignal=0.f;
}
bool FQilanStride::ExitFree(int32 Path) const
{
    if(Loaded(Path))return false;
    double Base=QPace::Slab*100.;
    FVector P=QTreadmill::Site(QPace::aisle(Path))+FVector(0.,0.,152.);
    return Owner.TryStep(P,P,Base) && FMath::Abs(Base-QPace::Slab*100.)<1.7;
}
void FQilanStride::Tell(int32 Why)
{
    Drive.why=Why;Dirty=true;Owner.NextSignal=0.f;
}
void FQilanStride::Sense()
{
    if(!Ready)return;
    // The fitness branch feeds the motor independently of the house's
    // lighting master. AV 4 is only the media layer on the idle display.
    Drive.supply(Owner.MEP.Live(QSupply::PStride));
    Media=Owner.DeviceOn(4);
    Drive.sense(Loaded(0),Held());
}
bool FQilanStride::Able() const
{
    if(!Ready || Drive.active() || Held() || !Near())return false;
    const auto P=QTreadmill::Local(Owner.GetActorLocation());
    return !Aboard() && QPace::approach(P) && !Loaded(0) && !Loaded(QPace::side(P));
}
bool FQilanStride::MayBoard()
{
    using namespace QPace;
    if(!Ready)return false;
    if(Aboard())return true;
    if(Drive.active()){Tell(Brake);return false;}
    if(Held()){Tell(Hands);return false;}
    if(Loaded(0)){Tell(Loose);return false;}
    const bool FromFloor=Near();
    int32 Path=FromFloor?side(QTreadmill::Local(Owner.GetActorLocation())):-1;
    if(!ExitFree(Path))
    {
        // A direct view can use either aisle. A nearby walker may not jump
        // to the far side through the handrails when this aisle is blocked.
        if(FromFloor || !ExitFree(-Path)){Tell(Aisle);return false;}
        Path=-Path;
    }
    UseSide(Path);
    return true;
}
bool FQilanStride::MayLeave()
{
    using namespace QPace;
    if(!Aboard())return true;
    if(Drive.active())
    {
        if(!Drive.leaving)Drive.command(Leave);
        if(Drive.active()){Tell(Brake);return false;}
    }
    Drive.leaving=false;
    if(Held()){Tell(Hands);return false;}
    if(!ExitFree(Side))
    {
        if(!ExitFree(-Side)){Tell(Aisle);return false;}
        UseSide(-Side);
    }
    Tell(Good);
    return true;
}
void FQilanStride::Change(int32 Target)
{
    if(!Ready || Drive.rider==Own(Target))return;
    Drive.occupy(Own(Target));
    Dirty=true;
}
void FQilanStride::Enter()
{
    if(!Ready || Aboard())return;
    if(!Near() || Owner.QueuedStation>=0){Tell(QPace::Far);return;}
    if(!MayBoard())return;
    if(!Able()){Tell(QPace::Aisle);return;}
    const FVector Start=Owner.GetActorLocation();
    const FVector End=QTreadmill::Site(QPace::aisle(Side));
    double Base=Owner.FootZ;
    FVector Previous=Start;
    const int32 N=FMath::Max(1,FMath::CeilToInt(FVector::Dist2D(Start,End)/5.));
    for(int32 I=1;I<=N;++I)
    {
        FVector Next=FMath::Lerp(Start,End,double(I)/N);
        Next.Z=Base+152.;
        if(!Owner.TryStep(Previous,Next,Base)){Tell(QPace::Aisle);return;}
        Previous=Next;
    }
    Owner.GoTo(Station);
}
int32 FQilanStride::Select(const FVector& Eye,const FVector& Dir,double& Distance) const
{
    if(!Near())return -1;
    double Range=Distance*.01;
    const int32 K=QPace::pick(QTreadmill::Local(Eye),QTreadmill::World(Dir),Range,Drive.cord,Aboard());
    if(!Key(K) || (K==QPace::Board && !Able()) ||
        ((K==QPace::RunFast || K==QPace::Walk) && !Drive.powered()))return -1;
    Distance=Range*100.;
    return K;
}
void FQilanStride::Press(int32 Id)
{
    using namespace QPace;
    if(!Ready || !Key(Id))return;
    if(!Near() || Owner.QueuedStation>=0){Tell(Far);return;}
    if(Id==Board){Enter();return;}
    if(Id==Leave){if(Aboard())Owner.StandUp();else Tell(BoardFirst);return;}
    Sense();
    if(Held() && Id!=Stop && Id!=Pause && Id!=Off && !(Id==Tether && Drive.pin))
    {Tell(Hands);return;}
    Drive.command(Id);
    if(Id>=Mains && Id<=Raise)Console();
    Tell(Drive.why);
}
bool FQilanStride::Input(const FString& Op)
{
    if(!Ready)return false;
    for(int32 Id=QPace::Mains;Id<QPace::Limit;++Id)if(Op.Equals(QTreadmill::Tags[Id-QPace::Mains],ESearchCase::CaseSensitive))
    {
        Press(Id);return true;
    }
    return false;
}


namespace QTreadmill
{
    static void ApplyPose(UInstancedStaticMeshComponent* Mesh,const TArray<FTransform>& Now,
                          TArray<FTransform>& Prior,bool Reset)
    {
        // UE 5.9 transforms mark the instance data dirty. Rebuild the
        // proxy once, when we first allocate its velocity history. Keep
        // updating the same instances in order around the curved ends.
        const bool First=Prior.Num()!=Now.Num();
        if(First)Mesh->SetHasPerInstancePrevTransforms(true);
        Mesh->BatchUpdateInstancesTransforms(0,Now,(Reset||First)?Now:Prior,false,First,true);
        Prior=Now;
    }
}
void FQilanStride::Track()
{
    using namespace QTreadmill;
    const double Offset=positive(Drive.travel,Loop);
    for(int32 I=0;I<Cleats;++I)
    {
        const auto Point=belt(Offset+(I+.5)*QPace::Pitch);
        Treads[I]=FTransform(FQuat(FVector::ForwardVector,Point.roll),Site({0.,Point.y,Point.z}));
    }
    // A long hitch must not emit a motion streak across the return roller.
    const bool Reset=!Drive.moving() || Drive.travel-GearTravel>Radius*4.;
    GearTravel=Drive.travel;
    ApplyPose(Lugs.Get(),Treads,PreviousTreads,Reset);
    const FQuat Spin(FVector::ForwardVector,-positive(Drive.travel/Radius,Tau));
    Rollers[0]=FTransform(Spin,Site({0.,DrumY,Hub}));
    Rollers[1]=FTransform(Spin,Site({0.,End,Hub}));
    ApplyPose(Drums.Get(),Rollers,PreviousRollers,Reset);
    Rubber->SetScalarParameterValue(TEXT("BeltTravel"),float(Offset*21./Loop));
}
void FQilanStride::Console()
{
    using namespace QTreadmill;
    for(int32 I=0;I<6;++I)
    {
        FTransform Pose=CapHome[I];
        if(I==3)Pose.SetLocation(Site(fob(Drive.cord)));
        else if(I==0)Pose.SetRotation(FQuat(FVector::ForwardVector,(Drive.rocker?-.086:.086)));
        else
        {
            const double U=Drive.depress[I]/.225;
            Pose.AddToTranslation(Unreal(normal())*(-.32*smooth(U*2.6)));
        }
        Cap[I]->SetWorldTransform(Pose);
    }
    Clip->SetWorldLocation(Site(clip(ClipOut)));
    const Lead Cord(Drive.cord,ClipOut);
    FVector A=Site(Cord.key);
    for(int32 I=0;I<Links;++I)
    {
        const FVector B=Site(Cord.point((I+1.)/Links));
        const FVector D=B-A;
        Laces[I]=FTransform(FRotationMatrix::MakeFromZ(D).ToQuat(),(A+B)*.5,
                             FVector(1.,1.,D.Size()+.061));
        A=B;
    }
    const bool Stowed=ClipOut==(Aboard()?1.:0.) && Drive.cord==(Drive.pin?0.:1.);
    ApplyPose(Line.Get(),Laces,PreviousLaces,Stowed);
}
void FQilanStride::Draw()
{
    using namespace QPace;
    const bool On=Drive.powered();
    const bool PanelOn=On&&Owner.AVSupply(4);
    Display->SetScalarParameterValue(TEXT("ScreenPower"),PanelOn?1.f:0.f);
    Display->SetScalarParameterValue(TEXT("Dimmer"),PanelOn?1.58f:0.f);
    Display->SetVectorParameterValue(TEXT("RunDial"),FLinearColor(float(Drive.v*36.),float(Drive.preset),float(Drive.state)));
    Display->SetVectorParameterValue(TEXT("RunLog"),FLinearColor(float(Drive.clock),float(Drive.distance),float(Drive.remain)));
    Display->SetVectorParameterValue(TEXT("RunMode"),FLinearColor(Drive.pin?1.f:0.f,Drive.rider?1.f:0.f,
                         Drive.blocked?2.f:Media?1.f:0.f));
    Pilot->SetScalarParameterValue(TEXT("Dimmer"),On?.78f:0.f);
    const auto Hue=(!Drive.pin || Drive.blocked || Drive.state==Tripped)?FLinearColor(1.f,.079f,.021f):
                  Drive.driving()?FLinearColor(.23f,.95f,.66f):FLinearColor(.977f,.59f,.22f);
    Pilot->SetVectorParameterValue(TEXT("LampSpectrum"),Hue);
    DisplayAge=0.;Dirty=false;
}
void FQilanStride::Tick(double Dt)
{
    using namespace QTreadmill;
    if(!Ready)return;
    const bool Here=Aboard(),Branch=Owner.MEP.Live(QSupply::PStride);
    Owner.MEP.Frame.Load(QSupply::PStride,Drive.watts()+.6);
    const bool Adjacent=!Here && Near();
    if(Adjacent)UseSide(side(Local(Owner.GetActorLocation())));
    if(Drive.rider!=Here)Change(Here?Station:INDEX_NONE);
    if(Branch!=Drive.branch || Media!=Owner.DeviceOn(4))Dirty=true;
    if(!Dirty && !Drive.changing() && ClipOut==(Here?1.:0.))
    {
        // A dropped item on an unoccupied tread also has to blank the
        // idle map and illuminate the warning lamp. No polling at a distance.
        if(!Here && !Adjacent)return;
        IdleCheck-=Dt;
        if(IdleCheck>0.)return;
        IdleCheck=Here?.19:.28;
    }
    else IdleCheck=0.;
    const int Before=Drive.state;
    const bool Load=Drive.blocked,Mechanical=Drive.controlMotion(),Belt=Drive.moving();
    Sense();
    if(Drive.driving() && Owner.bViewerConfirmed)Watched=true;
    if(Drive.driving() && Watched && Owner.bIdleStream)Drive.cut(Watch);
    if(!Drive.active())Watched=false;
    Drive.tick(Dt);
    const double Prior=ClipOut;
    ClipOut=sat(ClipOut+(Here?Dt:-Dt)/.35);
    if(Belt || Drive.moving())Track();
    if(Prior!=ClipOut || Mechanical || Dirty)Console();
    if(Here)
    {
        // Retain the calibrated seat camera. Apply a small physical stride
        // offset about its fixed home, never accumulate relative offsets.
        const double Scale=Owner.Hands->Mode?0.:smooth(Drive.v*.5);
        const double T=Pi*Drive.steps;
        const FVector Shift(.31*std::sin(T)*Scale,.075*std::sin(2.*T)*Scale,.64*std::cos(2.*T)*Scale);
        const FVector Target=Owner.Stations[Station].Eye+Shift;
        if(!Owner.GetActorLocation().Equals(Target,.00005))Owner.SetActorLocation(Target);
    }
    if(Before!=Drive.state || Load!=Drive.blocked || (Belt && !Drive.moving())){Dirty=true;Owner.NextSignal=0.f;}
    DisplayAge+=Dt;
    if(Dirty || (DisplayAge>=1./13. && (Belt || Drive.changing())))Draw();
    if(Drive.changing() || ClipOut!=Prior || Mechanical)Owner.NextSignal=FMath::Min(Owner.NextSignal,.094f);
    if(Here && Drive.leaving && !Drive.active() && Owner.QueuedStation<0)Owner.StandUp();
}
FString FQilanStride::Status() const
{
    if(!Ready)return FString();
    const auto& D=Drive;
    const bool Here=Near();
    if(!Here && !D.active())return FString::Printf(
        TEXT(",\"stride\":{\"near\":0,\"board\":0,\"phase\":%d,\"speed\":0,\"why\":%d,\"m\":%.4f,\"sec\":%.3f}"),
        D.state,D.why,D.distance,D.clock);
    return FString::Printf(
        TEXT(",\"stride\":{\"near\":%d,\"board\":%d,\"can\":%d,\"line\":%d,\"switch\":%d,\"on\":%d,\"pin\":%d,\"release\":%.3f,\"phase\":%d,\"speed\":%.4f,\"set\":%.1f,\"m\":%.4f,\"sec\":%.3f,\"count\":%.3f,\"steps\":%.2f,\"travel\":%.5f,\"w\":%.1f,\"wh\":%.4f,\"busy\":%d,\"leaving\":%d,\"cargo\":%d,\"why\":%d,\"av\":%d,\"grip\":%.3f,\"side\":%d}"),
        int32(Here),int32(Aboard()),int32(Able()),int32(D.branch),int32(D.rocker),int32(D.powered()),
        int32(D.pin),D.cord,D.state,D.v*3.6,D.preset*.1,D.distance,D.clock,D.remain,D.steps,D.travel,
        D.watts(),D.work,int32(D.active()),int32(D.leaving),int32(D.blocked),D.why,int32(Media),ClipOut,Side);
}
