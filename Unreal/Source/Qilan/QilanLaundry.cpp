#include "QilanLaundry.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/World.h"

namespace QRinseNative
{
    inline QClear::V Vec(const FVector& Point){return {Point.X,Point.Y,Point.Z};}
    inline FVector U(const QClear::V& Point){return FVector(Point.x,Point.y,Point.z);}
    inline QClear::OBB Body(const UBoxComponent& Component)
    {
        const FTransform Pose=Component.GetComponentTransform();
        const FQuat Q=Pose.GetRotation();
        return {Vec(Pose.GetLocation()),Vec(Component.GetScaledBoxExtent()),
                {Vec(Q.GetAxisX()),Vec(Q.GetAxisY()),Vec(Q.GetAxisZ())}};
    }
    inline int32 Number(QRinse::Phase Step)
    {
        using P=QRinse::Phase;
        switch(Step)
        {
        case P::Fill:case P::Wash:case P::Heat:return 1;
        case P::Rinse:case P::Dry:return 2;
        case P::Drain:case P::Air:return 3;
        case P::Spin:case P::Crease:return 4;
        default:return 0;
        }
    }
    inline FTransform HatchPose(const FVector& Pivot,double Angle)
    {
        return FTransform(FQuat(FVector::UpVector,Angle),Pivot);
    }
    inline void Move(TWeakObjectPtr<UBoxComponent> Shape,const FTransform& Pose)
    {
        if(auto* Box=Shape.Get())Box->SetWorldTransform(Pose);
    }
}

bool FQilanLaundry::Add(UStaticMeshComponent* Mesh,UInstancedStaticMeshComponent* Instances,
                       const TArray<FTransform>& Transforms,const TSharedPtr<FJsonObject>& Data)
{
    if(!Mesh||!Data.IsValid()||Transforms.IsEmpty())return false;
    const TArray<TSharedPtr<FJsonValue>>* Meta=nullptr;
    if(!Data->TryGetArrayField(TEXT("laundry"),Meta)||!Meta||Meta->Num()!=2)return false;
    double UnitId=0.,Type=0.;
    if(!(*Meta)[0].IsValid()||!(*Meta)[1].IsValid()||
       !(*Meta)[0]->TryGetNumber(UnitId)||!(*Meta)[1]->TryGetNumber(Type)||
       !(UnitId==0.||UnitId==1.)||!(Type>=0.&&Type<static_cast<double>(PartCount)))return false;
    const int32 K=static_cast<int32>(Type);
    if(Type!=K)return false;
    FMachine& M=Pair[static_cast<int32>(UnitId)];
    const uint32 Bit=1u<<K;
    // A porthole is exported as opaque metal plus an independent glass group.
    // Both must be driven by exactly the same physical pivot.
    if((M.Seen&Bit)!=0u&&K!=Hatch)return false;
    Mesh->SetAffectDistanceFieldLighting(false);
    Mesh->SetAffectDynamicIndirectLighting(false);
    if(K>=Timer&&K<=PhaseBar)
    {
        constexpr int32 Count[4]={28,5,3,4};
        if(!Instances||Transforms.Num()!=Count[K-Timer]||Instances->GetInstanceCount()!=Transforms.Num())return false;
        FSegment& D=M.Displays.AddDefaulted_GetRef();
        D.Kind=K;D.Lights=Instances;D.Home=Transforms;D.Current=Transforms;
        Mesh->SetCastShadow(false);
        Mesh->SetVisibleInRayTracing(false);
    }
    else
    {
        if(Instances||Transforms.Num()!=1)return false;
        const FTransform& T=Transforms[0];
        if(K==Hatch)
        {
            if((M.Seen&Bit)!=0u&&!T.GetLocation().Equals(M.Pivot,.006))return false;
            M.Pivot=T.GetLocation();
        }
        if(K==Cylinder)M.Hub=T.GetLocation();
        FBody& Part=M.Parts.AddDefaulted_GetRef();
        Part.Kind=K;Part.Home=T;Part.Mesh=Mesh;
    }
    M.Seen|=Bit;
    return true;
}

bool FQilanLaundry::Setup()
{
    if(bReady||(!Pair[0].Seen&&!Pair[1].Seen))return true;
    for(FMachine& M:Pair)
    {
        if(M.Seen!=((1u<<PartCount)-1u))return false;
        const FVector Expected=M.Hub+QRinseNative::U(QRinse::PivotFromCentre(M.Unit.bDry));
        if(!Expected.Equals(M.Pivot,.012))return false;
        for(const FBody& Part:M.Parts)
        {
            if(Part.Kind>=FirstLoad&&Part.Kind<=FrontLoad&&
               !Part.Home.GetLocation().Equals(M.Hub,.012))return false;
            if(Part.Kind>=Selector&&Part.Kind<=PowerKey)
            {
                const FVector Target=QRinseNative::U(QRinse::Switch(QRinseNative::Vec(M.Hub),Part.Kind).c);
                const FVector Diff=(Part.Home.GetLocation()-Target).GetAbs();
                if(Diff.X>.012||Diff.Y>1.42||Diff.Z>.012)return false;
            }
        }
    }
    for(FMachine& M:Pair)
    {
        Colliders(M);
        M.Unit.Supply(Owner.MEP.Live(M.Unit.bDry?QSupply::PDryer:QSupply::PWasher),Owner.MEP.Feed(QSupply::FLinen));
        Present(M,true);
    }
    bReady=true;
    UE_LOG(LogTemp,Display,TEXT("QILAN_LAUNDRY washer=%d dryer=%d hatch_shapes=%d motion_supports=%d"),
          Pair[0].Parts.Num(),Pair[1].Parts.Num(),QRinse::DoorParts,
          Pair[0].Cells.Num()+Pair[1].Cells.Num());
    return true;
}

void FQilanLaundry::Colliders(FMachine& M)
{
    auto& Hands=*Owner.Hands;
    for(int32 J=0;J<QRinse::DoorParts;++J)
    {
        const auto Part=QRinse::Cut(M.Unit.bDry,J);
        FSupport& S=M.Cells.AddDefaulted_GetRef();
        S.Local=FTransform(QRinseNative::U(Part.Centre));
        S.Shape=Hands.Box(QRinseNative::U(Part.Half),S.Local*FTransform(M.Pivot),true);
    }
    // Retain a real open bore. Only the walking envelope is rectangular.
    // An outer annulus and a short lip connect the fixed bellows to the tub;
    // the rear return stops objects without blocking the mouth.
    constexpr int32 Count=20;
    for(int32 J=0;J<Count;++J)
    {
        const FQuat Q(FVector::RightVector,QRinse::Tau*J/Count);
        Hands.Box(FVector(4.17,14.92,.45),
            FTransform(Q,M.Hub+Q.RotateVector(FVector(0.,-24.78,-25.62))),false);
        Hands.Box(FVector(4.13,1.394,3.87),
            FTransform(Q,M.Hub+Q.RotateVector(FVector(0.,-8.74,-21.875))),false);
    }
    Hands.Box(FVector(25.18,1.3,25.18),FTransform(M.Hub+FVector(0.,-41.,0.)),false);
    // Three separately supported folds on each axial band. The loose props
    // remain external and block the cycle if put through an open hatch.
    constexpr double Z[3]={-4.17,-5.12,-9.72};
    for(int32 J=0;J<3;++J)
    {
        for(int32 Side=-1;Side<=1;++Side)
        {
            const double Low=Side==0?-24.59:-20.23;
            const double High=Z[J]-(Side==0?0.:2.91);
            FSupport& S=M.Cells.AddDefaulted_GetRef();
            S.Load=J;
            S.Local=FTransform(FVector(Side*8.62,-33.7+9.8*J,.5*(Low+High)));
            S.Shape=Hands.Box(FVector(4.34,3.08,.5*(High-Low)),S.Local*FTransform(M.Hub),true);
        }
    }
}

bool FQilanLaundry::Unobstructed(const FMachine& M) const
{
    const QClear::V Hub=QRinseNative::Vec(M.Hub);
    for(const auto& Item:Owner.Hands->Items)
    {
        const auto* Shape=Item.Shape.Get();
        if(!Shape||FVector::DistSquared(Shape->GetComponentLocation(),M.Hub)>FMath::Square(65.+Item.Half.Size()))continue;
        if(QRinse::Foreign(Hub,QRinseNative::Body(*Shape)))return false;
    }
    return true;
}

bool FQilanLaundry::Swing(const FMachine& M,double Target) const
{
    const auto Pivot=QRinseNative::Vec(M.Pivot);
    const double Current=M.Unit.DoorAngle();
    const double Next=QRinse::Side(M.Unit.bDry)*QRinse::Limit*QRinse::Smooth(Target);
    const FVector Eye=Owner.GetActorLocation();
    const bool CheckBody=!Owner.bFly&&FVector::DistSquared2D(Eye,M.Pivot)<120.*120.;
    const auto P=QRinseNative::Vec(Eye);
    TArray<QClear::OBB,TInlineAllocator<24>> Obstacles;
    // The same capsule and full rigid envelopes used by handling. Stowed and
    // held objects both count, as do neighbouring swinging cabinet doors.
    auto Collect=[&](const UBoxComponent* Shape)
    {
        if(!Shape)return;
        const double Reach=53.+Shape->GetScaledBoxExtent().Size();
        if(FVector::DistSquared(Shape->GetComponentLocation(),M.Pivot)<Reach*Reach)
            Obstacles.Add(QRinseNative::Body(*Shape));
    };
    for(const auto& Item:Owner.Hands->Items)Collect(Item.Shape.Get());
    for(const auto& Joint:Owner.Hands->Joints)
    {
        Collect(Joint.Proxy.Get());
        for(const auto& Member:Joint.Tray)Collect(Member.Panel.Get());
    }
    if(!CheckBody&&Obstacles.IsEmpty())return true;
    for(int32 K=0;K<QRinse::DoorParts;++K)
    {
        const auto Piece=QRinse::Cut(M.Unit.bDry,K);
        const auto A=QRinse::At(Pivot,Current,Piece);
        const auto B=QRinse::At(Pivot,Next,Piece);
        if(CheckBody&&QRinse::InvadesBody(A,B,P,P,Owner.FootZ))return false;
        for(const auto& Obstacle:Obstacles)
            if(QRinse::InvadesItem(A,B,Obstacle))return false;
    }
    return true;
}

bool FQilanLaundry::CanPass(const FVector& From,const FVector& To,double Base) const
{
    if(!bReady)return true;
    for(const auto& M:Pair)
    {
        if(FVector::DistSquared2D(To,M.Pivot)>105.*105.)continue;
        for(int32 K=0;K<QRinse::DoorParts;++K)
        {
            const auto B=QRinse::At(QRinseNative::Vec(M.Pivot),M.Unit.DoorAngle(),QRinse::Cut(M.Unit.bDry,K));
            if(QRinse::InvadesBody(B,B,QRinseNative::Vec(From),QRinseNative::Vec(To),Base))return false;
        }
    }
    return true;
}

void FQilanLaundry::Illuminate(FMachine& M)
{
    const QRinse::Unit& U=M.Unit;
    using Mode=QRinse::Mode;
    const bool Running=U.State==Mode::Running;
    const bool Ready=U.State==Mode::Ready;
    const bool Done=U.State==Mode::Done;
    const bool Paused=U.State==Mode::Paused;
    const bool Waiting=U.State==Mode::Waiting;
    const bool Open=U.DoorU>0.||U.bWantOpen;
    const bool Pulse=std::fmod(static_cast<double>(Owner.GetWorld()->GetTimeSeconds()),1.)<.56;
    const bool Alert=U.Feedback()!=QRinse::Notice::Clear;
    const int32 Mark=Done?4:QRinseNative::Number(U.Stage());
    int32 Info=(!Running||Pulse)?3:0;
    if(Done)Info|=4;
    if(Running||U.State==Mode::Latching||((Waiting||Paused)&&Pulse))Info|=8;
    Info|=16;
    int32 Warning=U.bLocked?1:0;
    if((!U.bDry&&(!U.bWater||Waiting))||(U.bDry&&Running&&
       (U.Stage()==QRinse::Phase::Heat||U.Stage()==QRinse::Phase::Dry)))Warning|=2;
    if(Open||U.bDoorBlocked||U.Feedback()==QRinse::Notice::Obstruction)Warning|=4;
    if(Alert&&!Pulse)
    {
        if(U.Feedback()==QRinse::Notice::Locked)Warning&=~1;
        if(U.Feedback()==QRinse::Notice::Water)Warning&=~2;
        if(U.Feedback()==QRinse::Notice::Close||U.Feedback()==QRinse::Notice::Obstruction)Warning&=~4;
    }
    for(auto& D:M.Displays)
    {
        int32 Mask=0;
        if(U.Lit())
        {
            if(D.Kind==Timer)Mask=QRinse::ClockMask(U.Remaining());
            else if(D.Kind==Indicator)Mask=Info;
            else if(D.Kind==Caution)Mask=Warning;
            else if(!Ready)Mask=(1<<Mark)-1;
        }
        if(D.Last==Mask)continue;
        auto* Instances=D.Lights.Get();
        if(!Instances)continue;
        if(Mask==0)
        {
            Instances->SetVisibility(false);
            D.Last=0;
            continue;
        }
        for(int32 J=0;J<D.Home.Num();++J)
        {
            auto& T=D.Current[J];
            T=D.Home[J];
            if(D.Kind==Timer)
            {
                const int32 Index=J%7;
                if(Index==1||Index==2||Index==4||Index==5)
                    T.SetRotation(T.GetRotation()*FQuat(FVector::RightVector,QRinse::Tau*.25));
            }
            // Retire individual lenslets into the opaque substrate instead
            // of scaling an instance to zero. This keeps its basis invertible.
            if((Mask&(1<<J))==0)T.AddToTranslation(FVector(0.,-.72,0.));
        }
        if(Instances->BatchUpdateInstancesTransforms(0,D.Current,false,true,true))
        {
            if(D.Last<=0)Instances->SetVisibility(true);
            D.Last=Mask;
        }
    }
}

void FQilanLaundry::Present(FMachine& M,bool bNear)
{
    const QRinse::Unit& U=M.Unit;
    const double Yaw=U.DoorAngle();
    if(M.LastHatch!=Yaw)
    {
        const FTransform H=QRinseNative::HatchPose(M.Pivot,Yaw);
        for(const auto& Cell:M.Cells)
            if(Cell.Load<0)QRinseNative::Move(Cell.Shape,Cell.Local*H);
        M.LastHatch=Yaw;
    }
    for(FBody& P:M.Parts)
    {
        auto* Mesh=P.Mesh.Get();
        if(!Mesh)continue;
        // The hatch and mechanical interlock always have a live world pose.
        // The concealed rotating details are only redrawn near the room.
        if(!bNear&&P.Kind!=Hatch&&P.Kind!=Bolt)continue;
        double Angle=0.,Stroke=0.;
        int32 Fold=-1;
        if(P.Kind==Hatch)Angle=Yaw;
        else if(P.Kind==Selector)Angle=U.DialTurn;
        else if(P.Kind>=StartKey&&P.Kind<=PowerKey)Stroke=-.23*QRinse::Unit::ButtonDepth(U.Plunger[P.Kind-StartKey]);
        else if(P.Kind==Bolt)Stroke=-1.88*QRinse::Smooth(U.BoltU);
        else if(P.Kind==Cylinder)Angle=U.Angle;
        else if(P.Kind>=FirstLoad&&P.Kind<=FrontLoad)
        {
            Fold=P.Kind-FirstLoad;
            Angle=U.Load[Fold];
            Stroke=.1*QRinse::LiftMM(Angle,U.Angle,U.bDry,Fold);
        }
        if(FMath::Abs(P.Last-Angle)<1.e-7&&FMath::Abs(P.Previous-Stroke)<1.e-6)continue;
        FTransform T=P.Home;
        if(P.Kind==Hatch)T=QRinseNative::HatchPose(M.Pivot,Yaw);
        else if(P.Kind==Bolt)T.AddToTranslation(FVector(0.,0.,Stroke));
        else if(P.Kind>=StartKey&&P.Kind<=PowerKey)T.AddToTranslation(FVector(0.,Stroke,0.));
        else
        {
            T.SetRotation(T.GetRotation()*FQuat(FVector::RightVector,Angle));
            if(Fold>=0)
            {
                T.AddToTranslation(T.GetRotation().RotateVector(FVector(0.,0.,Stroke)));
                for(const auto& Cell:M.Cells)
                    if(Cell.Load==Fold)QRinseNative::Move(Cell.Shape,Cell.Local*T);
            }
        }
        Mesh->SetRelativeTransform(T);
        P.Last=Angle;P.Previous=Stroke;
    }
    Illuminate(M);
}

void FQilanLaundry::Tick(float DeltaSeconds)
{
    if(!bReady)return;
    const double Dt=FMath::Clamp(static_cast<double>(DeltaSeconds),0.,.5);
    const int32 Count=FMath::Max(1,FMath::CeilToInt(160.*Dt));
    const double Small=Dt/Count;
    const double Feed=Owner.MEP.Feed(QSupply::FLinen);
    for(auto& M:Pair)
    {
        QRinse::Unit& U=M.Unit;
        const int32 Port=U.bDry?QSupply::PDryer:QSupply::PWasher;
        U.Supply(Owner.MEP.Live(Port),Feed);
        double WattSum=0.;
        const double StartIntake=U.Intake,StartDrain=U.Discharged;
        for(int32 N=0;N<Count;++N)
        {
            if(U.Motion()!=0)
            {
                const double Target=U.NextDoor(Small);
                if(Swing(M,Target))U.DoorU=Target;
                else U.Strike();
            }
            U.Advance(Small);
            using Cycle=QRinse::Phase;
            const Cycle Stage=U.Stage();
            const bool Running=U.State==QRinse::Mode::Running;
            const double Motor=FMath::Min(520.,43.+3.7*FMath::Abs(U.Speed));
            const double Heater=(Stage==Cycle::Heat||Stage==Cycle::Dry)?1110.:
                Stage==Cycle::Wash&&U.Program<4&&U.Progress()<.31?1860.:0.;
            WattSum+=Running?Motor+Heater:(U.Lit()?3.2:.53);
        }
        Owner.MEP.Frame.Use(U.Intake-StartIntake);
        Owner.MEP.Frame.Drain(U.Discharged-StartDrain);
        Owner.MEP.Frame.Load(Port,WattSum/Count);
        U.Present(Dt,Owner.StreamFPS);
        const bool Near=FVector::DistSquared(Owner.GetActorLocation(),M.Hub)<740.*740.;
        Present(M,Near);
    }
}

int32 FQilanLaundry::Hit(const FVector& Eye,const FVector& Direction,double& Distance) const
{
    if(!bReady)return INDEX_NONE;
    int32 Id=INDEX_NONE;
    for(int32 I=0;I<2;++I)
    {
        const FMachine& M=Pair[I];
        const int32 K=QRinse::Select(QRinseNative::Vec(M.Hub),QRinseNative::Vec(M.Pivot),M.Unit,
                                      QRinseNative::Vec(Eye),QRinseNative::Vec(Direction),Distance);
        if(K>=0)Id=I*QRinse::ControlCount+K;
    }
    return Id;
}

bool FQilanLaundry::Press(int32 Id)
{
    if(!bReady||Id<0||Id>=2*QRinse::ControlCount)return false;
    FMachine& M=Pair[Id/QRinse::ControlCount];
    auto& U=M.Unit;
    U.Supply(Owner.MEP.Live(U.bDry?QSupply::PDryer:QSupply::PWasher),Owner.MEP.Feed(QSupply::FLinen));
    const auto Key=static_cast<QRinse::Action>(Id%QRinse::ControlCount);
    U.Press(Key,Key!=QRinse::Action::Start||Unobstructed(M));
    Illuminate(M);
    return true;
}

FString FQilanLaundry::Hint(int32 Id) const
{
    if(!bReady||Id<0||Id>=2*QRinse::ControlCount)return FString();
    const auto& U=Pair[Id/QRinse::ControlCount].Unit;
    const auto Key=static_cast<QRinse::Action>(Id%QRinse::ControlCount);
    const TCHAR* Label=U.bDry?TEXT("T8 dryer"):TEXT("W9 washer");
    const TCHAR* Message=TEXT("");
    if(Key==QRinse::Action::Door)
        Message=U.bLocked?TEXT("Door locked"):U.bDoorBlocked?TEXT("Obstruction   /   Click to reverse"):
            U.bWantOpen?TEXT("Click to close hatch"):TEXT("Click to open hatch");
    else if(!U.bGrid)Message=TEXT("Laundry circuit off");
    else if(Key==QRinse::Action::Power)Message=U.bOn?TEXT("Power off"):TEXT("Power on");
    else if(!U.bOn)Message=TEXT("Switch on first");
    else if(U.Feedback()==QRinse::Notice::Obstruction)Message=TEXT("Clear the hatch and drum");
    else if(Key==QRinse::Action::Cancel)Message=TEXT("Cancel and stop");
    else if(U.State==QRinse::Mode::Braking)Message=TEXT("Stopping   /   Locked");
    else if(Key==QRinse::Action::Dial)
        Message=U.State==QRinse::Mode::Ready||U.State==QRinse::Mode::Done?TEXT("Next programme"):TEXT("Cancel to change programme");
    else if(U.State==QRinse::Mode::Waiting)Message=TEXT("Waiting for water   /   Pause");
    else if(U.bLocked)Message=TEXT("Pause");
    else if(U.DoorU>0.||U.bWantOpen)Message=TEXT("Close hatch first");
    else Message=U.State==QRinse::Mode::Paused?TEXT("Resume"):TEXT("Start cycle");
    return FString::Printf(TEXT("%s   /   %s"),Label,Message);
}

FString FQilanLaundry::Status() const
{
    FString Out=TEXT(",\"laundry\":[");
    if(bReady)
    {
        for(int32 I=0;I<2;++I)
        {
            const QRinse::Unit& U=Pair[I].Unit;
            if(I>0)Out+=TEXT(",");
            Out+=FString::Printf(TEXT("[%d,%d,%d,%d,%.4f,%d,%d,%d,%d,%d]"),
                static_cast<int32>(U.VisibleState()),U.Program,U.Remaining(),QRinse::Duration(U.bDry,U.Program),
                QRinse::Smooth(U.DoorU),U.bLocked?1:0,static_cast<int32>(std::lround(U.Speed)),static_cast<int32>(U.Stage()),
                static_cast<int32>(U.Feedback()),U.Motion());
        }
    }
    Out+=TEXT("]");
    return Out;
}

int32 AQilanPawn::LaundryHit(const FVector& Eye,const FVector& Direction,double& Distance) const
{
    return LaundryRoom?LaundryRoom->Hit(Eye,Direction,Distance):INDEX_NONE;
}
bool AQilanPawn::LaundryPress(int32 Id)
{
    return LaundryRoom&&LaundryRoom->Press(Id);
}
FString AQilanPawn::LaundryHint(int32 Id) const
{
    return LaundryRoom?LaundryRoom->Hint(Id):FString();
}
bool AQilanPawn::LaundryCommand(const FString& Op)
{
    if(Op.Len()!=8||!Op.StartsWith(TEXT("laundry"),ESearchCase::CaseSensitive))return false;
    if(Op[7]<TEXT('0')||Op[7]>TEXT('9'))return false;
    return LaundryPress(static_cast<int32>(Op[7]-TEXT('0')));
}
FString AQilanPawn::LaundryStatus() const
{
    return LaundryRoom?LaundryRoom->Status():FString(TEXT(",\"laundry\":[]"));
}
