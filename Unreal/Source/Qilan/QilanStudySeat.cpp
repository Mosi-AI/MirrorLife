#include "QilanStudySeat.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"

namespace QStudySeat
{
    using namespace QOffice;
    inline FVector ToUE(V p){return {p.x,p.y,p.z};}
    inline V V3(const FVector& p){return {p.X,p.Y,p.Z};}
    inline FTransform PoseOf(const OBB& p)
    {
        return FTransform(FRotationMatrix::MakeFromXY(ToUE(p.a[0]),ToUE(p.a[1])).ToQuat(),ToUE(p.c));
    }
    inline OBB Shape(const UBoxComponent* Item)
    {
        const FQuat Q=Item->GetComponentQuat();
        return {V3(Item->GetComponentLocation()),V3(Item->GetScaledBoxExtent()),
                {V3(Q.GetAxisX()),V3(Q.GetAxisY()),V3(Q.GetAxisZ())}};
    }
}

FTransform FQilanStudySeat::CasterPose(int32 Bank,int32 Slot) const
{
    using namespace QStudySeat;
    const auto& Wheel=Path.forks[Slot];
    V P=pivot(Slot)+shift(Path.pos);
    FQuat Q(FVector::UpVector,Wheel.angle);
    if(Bank>0)
    {
        P=P+Wheel.hub(Bank==1?-1:1);
        Q=Q*FQuat(FVector::ForwardVector,Wheel.spin[Bank-1]);
    }
    return FTransform(Q,ToUE(P));
}

bool FQilanStudySeat::Add(UStaticMeshComponent* Part,const TArray<FTransform>& Homes,const TSharedPtr<FJsonObject>& Spec)
{
    const FString Role=Spec->GetStringField(TEXT("chairPart"));
    if(Role==TEXT("shell"))
    {
        if(!Part || Homes.Num()!=1 || Shell.IsValid() || !Spec->HasField(TEXT("chairWalk")))return false;
        const auto& Keys=Spec->GetArrayField(TEXT("chairWalk"));
        if(Keys.Num()!=3)return false;
        Desk=int32(Keys[2]->AsNumber());
        Walk[0]=int32(Keys[0]->AsNumber());Walk[1]=int32(Keys[1]->AsNumber());
        ChairHome=Homes[0];Shell=Part;
        return ChairHome.GetLocation().Equals(QStudySeat::ToUE(QOffice::Home),.002) &&
               ChairHome.GetRotation().AngularDistance(FQuat(FVector::UpVector,QOffice::Yaw))<.00008 &&
               ChairHome.GetScale3D().Equals(FVector::OneVector,.00001);
    }
    const int32 Bank=Role==TEXT("yoke")?0:Role==TEXT("port")?1:Role==TEXT("starboard")?2:-1;
    auto* Instances=Cast<UInstancedStaticMeshComponent>(Part);
    if(Bank<0 || Casters[Bank].IsValid() || !Instances || Homes.Num()!=QOffice::Tyres)return false;
    for(int32 I=0;I<Homes.Num();++I)
    {
        const auto Actual=CasterPose(Bank,I);
        if(!Homes[I].GetLocation().Equals(Actual.GetLocation(),.003) ||
           Homes[I].GetRotation().AngularDistance(Actual.GetRotation())>.00008 ||
           !Homes[I].GetScale3D().Equals(FVector::OneVector,.00001))return false;
    }
    Casters[Bank]=Instances;
    return true;
}

bool FQilanStudySeat::Setup()
{
    using namespace QStudySeat;
    const bool All=Casters[0].IsValid() && Casters[1].IsValid() && Casters[2].IsValid();
    if(!Shell.IsValid())return !Casters[0].IsValid() && !Casters[1].IsValid() && !Casters[2].IsValid();
    if(!All || !Owner.Hands || Walk[0]==Walk[1] || !Owner.WalkOnly.Contains(Desk) ||
       !Owner.Solids.IsValidIndex(Desk) || !Owner.Solids[Desk].Center.Equals(FVector(2596.5,358.9,403.1),.025))return false;
    for(int32 K=0;K<2;++K)
    {
        if(!Owner.Solids.IsValidIndex(Walk[K]) || !Owner.WalkOnly.Contains(Walk[K]))return false;
        FootHome[K]=Owner.Solids[Walk[K]].Center;
        const FVector Want=K?FVector(2537.2244,450.2796,437.2):FVector(2538.2,427.,407.961);
        if(!FootHome[K].Equals(Want,.01))return false;
    }
    // Restrict motion against actual local furniture, not the broad walk
    // extrusion under the desk. Cache only this study's barriers. Include
    // the wool edge, arm of the neighbouring chair, legs and apron.
    auto Cache=[&](const auto& B,int32 I)
    {
        const double Top=B.Center.Z+B.Half.Z;
        if(Top<=Home.z+.2 || B.Center.Z-B.Half.Z>Home.z+106.)return;
        const double X=std::abs(B.Center.X-Home.x)-std::abs(B.C)*B.Half.X-std::abs(B.S)*B.Half.Y;
        const double Y=std::abs(B.Center.Y-Home.y-Travel*.5)-std::abs(B.S)*B.Half.X-std::abs(B.C)*B.Half.Y;
        if(X>70. || Y>71.)return;
        if(I>=0 && Top<=Home.z+3.2)Levels.Add(I);
        Stops.Add(axes(V3(B.Center),V3(B.Half),std::atan2(B.S,B.C)));
    };
    for(int32 I=0;I<Owner.Solids.Num();++I)
        if(I!=Walk[0] && I!=Walk[1] && I!=Desk)Cache(Owner.Solids[I],I);
    for(const auto& B:Owner.HandSupports)Cache(B,-1);
    Index=Owner.Stations.IndexOfByPredicate([](const auto& S){return S.Name==TEXT("StudioSeat");});
    if(Index<0)return false;
    auto& S=Owner.Stations[Index];
    if(!S.Seat || !S.HasLanding || !S.Walk.Equals(ToUE(exitAt(0.,0)),.02))return false;
    EyeHome=S.Eye;AimHome=S.Eye+S.Aim.Vector()*S.FocusCm;
    if(!EyeHome.Equals(FVector(2537.9,434.4,487.7),.05))return false;
    // A single broad aggregate here would also block narrow hand sweeps
    // through empty space. These cells carry collision and hand contact.
    Updates.SetNum(Tyres);
    for(int32 I=0;I<Rail.firstFork;++I)
    {
        const auto& Q=Rail.cell[I].box;
        Bodies.Add(Owner.Hands->Box(ToUE(Q.half),PoseOf(Q),true));
    }
    TArray<TArray<FVector>> Cells;
    auto& Tyre=Cells.AddDefaulted_GetRef();
    for(double X:{-.777,.777})for(int J=0;J<20;++J)
    {
        const double A=J*QOffice::HalfTurn*.1;
        Tyre.Add(FVector(X,std::cos(A)*Radius,std::sin(A)*Radius));
    }
    for(int32 I=0;I<Tyres;++I)for(int32 Sign=-1;Sign<=1;++Sign)
    {
        const OBB Q=Rig::roller(Path,I,Sign);
        Bodies.Add(Owner.Hands->Box(ToUE(Q.half),PoseOf(Q),true,false,Sign?&Cells:nullptr));
    }
    for(const auto& B:Bodies)if(!B.IsValid())return false;
    return true;
}

void FQilanStudySeat::Pose()
{
    using namespace QStudySeat;
    const FVector Delta(0.,Path.pos,0.);
    Shell->SetWorldLocation(ChairHome.GetLocation()+Delta);
    for(int32 Bank=0;Bank<3;++Bank)
    {
        for(int32 I=0;I<Tyres;++I)Updates[I]=CasterPose(Bank,I);
        Casters[Bank]->BatchUpdateInstancesTransforms(0,Updates,false,true,true);
    }
    int32 J=0;
    for(;J<Rail.firstFork;++J)Bodies[J]->SetWorldLocation(ToUE(Rail.cell[J].box.c)+Delta);
    for(int32 I=0;I<Tyres;++I)for(int32 Sign=-1;Sign<=1;++Sign)
        Bodies[J++]->SetWorldTransform(PoseOf(Rig::roller(Path,I,Sign)));
    for(int32 I=0;I<2;++I)Owner.Solids[Walk[I]].Center=FootHome[I]+Delta;
    auto& S=Owner.Stations[Index];
    S.Eye=EyeHome+Delta;S.Aim=(AimHome-S.Eye).Rotation();
    S.FocusCm=float(FVector::Distance(AimHome,S.Eye));
    S.Walk=ToUE(exitAt(Path.pos,0));Side=0;
    for(int32 I:Levels)
    {
        const auto& B=Owner.Solids[I];
        if(B.Overlaps(S.Walk,4.1))S.Walk.Z=FMath::Max(S.Walk.Z,B.Center.Z+B.Half.Z);
    }
}

bool FQilanStudySeat::LoadInHand() const
{
    return Owner.Hands && (Owner.Hands->Holding>=0 || Owner.Hands->TestingDrops || Owner.Hands->Lower.Run);
}
bool FQilanStudySeat::Occupied() const{return Owner.bSeated && Own(Owner.Station);}
bool FQilanStudySeat::Nearby() const
{
    if(Owner.bFly && !Owner.bMoved && Owner.Stations.IsValidIndex(Owner.Station) &&
       Owner.Stations[Owner.Station].Name!=TEXT("Pellicle"))return false;
    return Mounted() && !Owner.WetLane && !Owner.bInCar && Owner.Leap<=0. && Owner.LeapSpeed==0. &&
        QOffice::Rig::reachable(QStudySeat::V3(Owner.GetActorLocation()),Path.pos);
}
bool FQilanStudySeat::Operating() const
{
    return Mounted() && !Owner.bSeated && Owner.QueuedStation<0 && Nearby();
}
void FQilanStudySeat::Obstacles(TArray<QClear::OBB>& Local) const
{
    using namespace QStudySeat;
    for(const auto& Item:Owner.Hands->Items)
    {
        const auto* C=Item.Shape.Get();
        if(!C || C->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        const auto D=V3(C->GetComponentLocation())-Home-V{0.,19.,78.};
        const double R=145.+C->GetScaledBoxExtent().Size();
        if(D.sq()<=R*R)Local.Add(Shape(C));
    }
}
bool FQilanStudySeat::Loaded() const
{
    TArray<QClear::OBB> Loose;
    Obstacles(Loose);
    for(const auto& B:Loose)if(QOffice::Rig::seatLoad(Path.pos,B))return true;
    return false;
}
int32 FQilanStudySeat::Permitted() const
{
    if(!Mounted())return QOffice::Far;
    if(Owner.bSeated)return QOffice::Rider;
    if(LoadInHand())return QOffice::Hands;
    if(!Operating())return QOffice::Far;
    return QOffice::Clear;
}
bool FQilanStudySeat::Pass(const FVector& From,const FVector& To,double Z) const
{
    using namespace QStudySeat;
    if(!Mounted() || std::abs(Z-Home.z)>25. || std::abs(To.X-Home.x)>95. ||
       std::abs(To.Y-Path.pos-Home.y)>95.)return true;
    return Rail.passes(Path.pos,Rig::person({From.X,From.Y,Z}),{To.X-From.X,To.Y-From.Y,0.});
}


bool FQilanStudySeat::PlaceToStand(FVector& Where,int32& Exit) const
{
    using namespace QStudySeat;
    TArray<OBB> Loose;
    Obstacles(Loose);
    // Test the complete path around the left arm, including both sides
    // of the 22.5 mm rug edge. Do not accept the old pose on the cushion.
    Exit=dismount(Path.pos,[&](V A,V B)
    {
        const int32 Steps=FMath::Max(1,FMath::CeilToInt(std::sqrt((B-A).sq())/9.));
        const OBB Walker=Rig::person(A);
        for(const auto& Q:Loose)
        {
            QClear::Hit Hit;
            if(QClear::clearance(Walker,Q)<.13)return false;
            QClear::sweep(Walker,B-A,Q,.13,Hit);
            if(Hit.blocked)return false;
        }
        double Base=A.z;
        FVector Last=ToUE(A);
        for(int32 J=0;J<=Steps;++J)
        {
            FVector P=ToUE(A+(B-A)*(double(J)/Steps));
            P.Z=Base+152.;
            if(!Owner.TryStep(Last,P,Base) || std::abs(Base-Home.z)>3.2)return false;
            Last=P;
        }
        Where=ToUE(B);Where.Z=Base;
        return true;
    });
    return Exit>=0;
}
bool FQilanStudySeat::HasSeat() const
{
    return Mounted() && !LoadInHand() && !Active() && !Loaded();
}
bool FQilanStudySeat::MaySit()
{
    if(!Mounted())return false;
    if(Occupied())return true;
    if(LoadInHand()){Respond(QOffice::Hands);return false;}
    if(Active()){Respond(QOffice::Moving);return false;}
    if(Loaded()){Respond(QOffice::Load);return false;}
    FVector Landing;
    int32 Which;
    if(!PlaceToStand(Landing,Which)){Respond(QOffice::Aisle);return false;}
    Owner.Stations[Index].Walk=Landing;Side=Which;Respond(QOffice::Clear);
    return true;
}
bool FQilanStudySeat::MayRise()
{
    if(!Occupied())return true;
    if(LoadInHand()){Respond(QOffice::Hands);return false;}
    FVector Landing;
    int32 Which;
    if(!PlaceToStand(Landing,Which)){Respond(QOffice::Aisle);return false;}
    Owner.Stations[Index].Walk=Landing;Side=Which;Respond(QOffice::Clear);
    return true;
}
void FQilanStudySeat::Respond(int32 Why)
{
    Path.reason=Why;
    Owner.NextSignal=0.f;
}
void FQilanStudySeat::SitHere()
{
    if(!Mounted())return;
    if(Owner.bSeated){Respond(QOffice::Rider);return;}
    if(!Operating()){Respond(QOffice::Far);return;}
    if(!MaySit())return;
    if(FVector::DistSquared2D(Owner.Stations[Index].Walk,Owner.GetActorLocation())>93.*93.)
    {Respond(QOffice::Far);return;}
    // Respect the same proximity and intervening geometry as native Y.
    const FVector Here=Owner.GetActorLocation();
    FVector There=Owner.Stations[Index].Walk;
    const int32 N=FMath::Max(1,FMath::CeilToInt(FVector::Dist2D(Here,There)/8.));
    FVector Last=Here;
    double H=Owner.Stations[Index].Walk.Z;
    for(int32 I=1;I<=N;++I)
    {
        FVector P=FMath::Lerp(Here,There,double(I)/N);
        P.Z=H+152.;
        if(!Owner.TryStep(Last,P,H)){Respond(QOffice::Aisle);return;}
        Last=P;
    }
    Owner.GoTo(Index);
}
FString FQilanStudySeat::Label(int32 Id)
{
    return Id==QOffice::Sit?TEXT("chair_sit"):Id==QOffice::Park?TEXT("chair_park"):TEXT("chair_pull");
}
FString FQilanStudySeat::Hint(int32 Id)
{
    if(Id==QOffice::Sit)return TEXT("Study chair   /   Sit down");
    return Id==QOffice::Park?TEXT("Drag chair   /   Click to push in"):TEXT("Drag chair   /   Click to pull out");
}
int32 FQilanStudySeat::Select(const FVector& Eye,const FVector& Aim,double& Range) const
{
    using namespace QStudySeat;
    if(!Mounted() || Occupied())return -1;
    const int K=Rail.pick(Path,V3(Eye),V3(Aim),Range);
    if(!Key(K))return K;
    return Operating()?K:-2;
}
void FQilanStudySeat::Press(int32 Id,const FVector& Eye,const FVector& Aim,double Range)
{
    if(!Mounted() || Path.captured)return;
    if(Id==QOffice::Sit){SitHere();return;}
    const int32 Why=Permitted();
    if(Why){Respond(Why);return;}
    if(Loaded()){Respond(QOffice::Load);return;}
    GrabKey=Id;
    Path.hold(QStudySeat::V3(Eye+Aim*Range));
    Respond(QOffice::Clear);
}
void FQilanStudySeat::Follow(const FVector& Eye,const FVector& Aim)
{
    if(Path.captured)Path.follow(QStudySeat::V3(Eye),QStudySeat::V3(Aim));
}
void FQilanStudySeat::Release(bool CancelGrab)
{
    if(Path.captured){Path.release(CancelGrab);Owner.NextSignal=0.f;}
}
void FQilanStudySeat::Cancel()
{
    if(Active()){Path.stop(QOffice::Clear);Owner.NextSignal=0.f;}
}
bool FQilanStudySeat::Input(const FString& Op)
{
    if(!Mounted())return false;
    if(Op==TEXT("chair_stop")){Cancel();return true;}
    if(Op==TEXT("chair_sit")){SitHere();return true;}
    if(Op==TEXT("chair_leave"))
    {
        if(Occupied())Owner.StandUp();else Respond(QOffice::Far);
        return true;
    }
    if(Op!=TEXT("chair_pull") && Op!=TEXT("chair_park"))return false;
    const int32 Why=Permitted();
    if(Why){Respond(Why);return true;}
    if(Path.captured){Respond(QOffice::Moving);return true;}
    if(Loaded()){Respond(QOffice::Load);return true;}
    Path.seek(Op==TEXT("chair_pull")?QOffice::Travel:0.);
    Respond(QOffice::Clear);
    return true;
}
void FQilanStudySeat::Tick(double Dt)
{
    using namespace QStudySeat;
    if(!Active())return;
    const int Why=Permitted();
    if(Why){Path.stop(Why);Owner.NextSignal=0.f;return;}
    TArray<OBB> Local;
    if(Path.rolling())Obstacles(Local);
    const auto At=Owner.GetActorLocation();
    const auto Walker=Rig::person({At.X,At.Y,Owner.FootZ});
    const bool Moved=Path.tick(Dt,[&](double P,double DS,double& Fraction)
    {
        int Stop=Owner.bFly?Clear:Rail.constrain(P,DS,Walker,Body,Fraction);
        for(const auto& Q:Stops)
        {
            const int R=Rail.constrain(P,DS,Q,Frame,Fraction);
            if(R!=Clear)Stop=R;
            if(Fraction<=0.)return Stop;
        }
        for(const auto& Q:Local)
        {
            const int R=Rail.constrain(P,DS,Q,Goods,Fraction);
            if(R!=Clear)Stop=R;
            if(Fraction<=0.)break;
        }
        return Stop;
    });
    if(Moved)Pose();
    if(!Path.rolling())Owner.NextSignal=FMath::Min(Owner.NextSignal,Path.captured?.07f:0.f);
}
FString FQilanStudySeat::Status() const
{
    if(!Mounted())return FString();
    const bool Here=Nearby();
    const bool Sat=Occupied();
    if(!Here && !Sat && !Active())return FString::Printf(
        TEXT(",\"office\":{\"near\":0,\"why\":%d,\"travel\":%.1f}"),Path.reason,Path.pos*10.);
    const auto& S=Owner.Stations[Index];
    const bool Can=Here && !Owner.bSeated && HasSeat() && FVector::DistSquared2D(S.Walk,Owner.GetActorLocation())<=93.*93.;
    return FString::Printf(TEXT(",\"office\":{\"near\":%d,\"travel\":%.1f,\"target\":%.1f,\"limit\":%.1f,\"busy\":%d,\"grab\":%d,\"sat\":%d,\"sit\":%d,\"why\":%d,\"load\":%d,\"side\":%d,\"aisle\":[%.4f,%.4f,%.4f],\"eye\":[%.4f,%.4f,%.4f],\"yaw\":%.3f,\"roll\":[%.3f,%.3f]}"),
        int32(Here),Path.pos*10.,Path.goal*10.,QOffice::Travel*10.,int32(Path.rolling()),int32(Path.captured),
        int32(Sat),int32(Can),Path.reason,int32(LoadInHand()),Side,
        S.Walk.X*.01,S.Walk.Y*.01,S.Walk.Z*.01,S.Eye.X*.01,S.Eye.Y*.01,S.Eye.Z*.01,
        Path.forks[2].angle,Path.forks[2].spin[0],Path.forks[2].spin[1]);
}
