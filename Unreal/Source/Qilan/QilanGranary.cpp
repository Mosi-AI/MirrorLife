#include "QilanGranary.h"
#include "QilanHandling.h"
#include "QilanPawn.h"
#include "QilanEnvelope.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "GameFramework/Actor.h"

namespace QGranary
{
    const FVector Hopper(2907.6,881.8,130.2);
    const FVector Hinge(2907.6,874.6,130.15);
    constexpr double Mouth=5.7;
    FVector Point(const TSharedPtr<FJsonValue>& S)
    {
        const auto& A=S->AsArray();
        return FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber())*100.;
    }
    FVector World(QRoast::V V){return FVector(V.x,V.y,V.z);}
    QClear::V Vector(const FVector& V){return {V.X,V.Y,V.Z};}
    QClear::OBB Bounds(const FTransform& T,FVector H)
    {
        const auto Q=T.GetRotation();
        return {Vector(T.GetLocation()),Vector(H),{Vector(Q.GetAxisX()),Vector(Q.GetAxisY()),Vector(Q.GetAxisZ())}};
    }
    double Hit(const FTransform& T,const FVector& C,const FVector& Half,const FVector& Eye,const FVector& Ray)
    {
        const FVector P=T.InverseTransformPosition(Eye)-C;
        const FVector D=T.InverseTransformVectorNoScale(Ray);
        double A=0.,B=280.;
        for(int32 K=0;K<3;++K)
        {
            if(FMath::Abs(D[K])<1.e-7){if(FMath::Abs(P[K])>Half[K])return 1.e6;continue;}
            const double U=(-Half[K]-P[K])/D[K],V=(Half[K]-P[K])/D[K];
            A=FMath::Max(A,FMath::Min(U,V));B=FMath::Min(B,FMath::Max(U,V));
            if(A>B)return 1.e6;
        }
        return A;
    }
    UInstancedStaticMeshComponent* Prepare(UStaticMeshComponent* Seed,USceneComponent* Parent)
    {
        AActor* Site=Seed->GetOwner();
        auto* Cloud=NewObject<UInstancedStaticMeshComponent>(Site);
        Site->AddInstanceComponent(Cloud);
        Cloud->SetMobility(EComponentMobility::Movable);
        Cloud->SetupAttachment(Parent);
        Cloud->SetRelativeTransform(FTransform::Identity);
        Cloud->SetCanEverAffectNavigation(false);
        Cloud->SetGenerateOverlapEvents(false);
        Cloud->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Cloud->SetStaticMesh(Seed->GetStaticMesh());
        for(int32 I=0;I<Seed->GetNumMaterials();++I)Cloud->SetMaterial(I,Seed->GetMaterial(I));
        Cloud->SetCastShadow(true);
        Cloud->RegisterComponent();
        return Cloud;
    }
    void Upload(UInstancedStaticMeshComponent* Cloud,const TArray<FTransform>& Frames)
    {
        if(!Cloud)return;
        const int32 Old=Cloud->GetInstanceCount();
        if(Frames.IsEmpty())
        {
            if(Old>0)Cloud->ClearInstances();
            return;
        }
        if(Old>Frames.Num())
        {
            TArray<int32> Removed;
            for(int32 I=Old-1;I>=Frames.Num();--I)Removed.Add(I);
            Cloud->RemoveInstances(Removed,true);
        }
        else if(Old<Frames.Num())
        {
            TArray<FTransform> Fresh;
            Fresh.Append(Frames.GetData()+Old,Frames.Num()-Old);
            Cloud->AddInstances(Fresh,false,false,false);
        }
        if(Old>0)Cloud->BatchUpdateInstancesTransforms(0,Frames,false,true,true);
    }
}

FQilanGranary::FQilanGranary(FQilanHands& In):Hands(In){}

bool FQilanGranary::Add(UPrimitiveComponent* Part,const TSharedPtr<FJsonObject>& Data)
{
    if(!Data->HasField(TEXT("granary")))return false;
    const auto& Fields=Data->GetArrayField(TEXT("granary"));
    if(Fields.IsEmpty())return false;
    const int32 Role=int32(Fields[0]->AsNumber());
    if(Role==0)
    {
        if(Fields.Num()!=12 || int32(Fields[10]->AsNumber())!=QRoast::Batch::Count)return false;
        FirstLid=int32(Fields[1]->AsNumber());FirstJaw=int32(Fields[2]->AsNumber());
        Pin=QGranary::Point(Fields[3]);Pin2=QGranary::Point(Fields[4]);
        CapArc=FMath::DegreesToRadians(Fields[5]->AsNumber());
        JawArc=FMath::DegreesToRadians(Fields[6]->AsNumber());
        Base=QGranary::Point(Fields[7]);Scale=Fields[8]->AsNumber()*100.;
        Dry=Fields[9]->AsNumber();Grams=Fields[11]->AsNumber();
        return false;
    }
    if(Role==1)Cap.Add(Part);
    else if(Role==2)Lever.Add(Part);
    else if(Role>=3 && Role<=5)
    {
        Seeds[Role-3]=Part;
        Part->SetHiddenInGame(true);
        Part->SetVisibility(false);
    }
    return true;
}

void FQilanGranary::Setup()
{
    Index=Hands.Items.IndexOfByPredicate([](const auto& V){return V.ID==TEXT("ReserveBail");});
    if(Index<0 || FirstLid<=0 || FirstJaw<=FirstLid || Cap.IsEmpty() || Lever.IsEmpty() ||
       Scale<.103 || Scale>.104 || Grams<=0.)return;
    auto& V=Hands.Items[Index];
    Shell=Cast<UQilanEnvelope>(V.Shape.Get());
    if(!Shell.IsValid() || Shell->CellCount()<=FirstJaw)return;
    for(const auto& Seed:Seeds)if(!Cast<UStaticMeshComponent>(Seed.Get()))return;
    for(auto* Parts:{&Cap,&Lever})for(auto& Part:*Parts)if(Part.IsValid())
    {
        Part->AttachToComponent(Shell.Get(),FAttachmentTransformRules::KeepRelativeTransform);
        Part->SetRelativeTransform(FTransform::Identity,false,nullptr,ETeleportType::TeleportPhysics);
    }
    for(int32 K=0;K<3;++K)
    {
        auto* Seed=CastChecked<UStaticMeshComponent>(Seeds[K].Get());
        Inside[K]=QGranary::Prepare(Seed,Shell.Get());
        Inside[K]->SetHiddenInGame(true,false);
        Outside[K]=QGranary::Prepare(Seed,Seed->GetOwner()->GetRootComponent());
    }
    OriginalMass=V.MassShift;Ready=true;
    Reset();
    UE_LOG(LogTemp,Display,TEXT("QILAN_ROAST body=%d cells=%d,%d,%d beans=%d mass=%.3fg"),
        Index,FirstLid,FirstJaw-FirstLid,Shell->CellCount()-FirstJaw,Stock.Left,Grams*Stock.Left);
}

FVector FQilanGranary::At(double X,double Y,double Z)const
{
    return Base+FVector(X,Y,Z)*Scale;
}

FTransform FQilanGranary::Bend(bool IsLid,double Fraction)const
{
    const FQuat Q(FVector::ForwardVector,(IsLid?CapArc:JawArc)*Fraction);
    const FVector& Axis=IsLid?Pin:Pin2;
    return FTransform(Q,Axis-Q.RotateVector(Axis));
}

bool FQilanGranary::Move(bool IsLid,double Fraction)
{
    const FTransform T=Bend(IsLid,Fraction);
    if(!Shell.IsValid() || !Shell->SetCellPose(IsLid?FirstLid:FirstJaw,
            IsLid?FirstJaw:Shell->CellCount(),T))return false;
    for(auto& Part:(IsLid?Cap:Lever))if(Part.IsValid())
        Part->SetRelativeTransform(T,false,nullptr,ETeleportType::TeleportPhysics);
    if(IsLid && (Fraction==0.)!=(Lid==0.))
        for(const auto& Cloud:Inside)if(Cloud.IsValid())Cloud->SetHiddenInGame(Fraction==0.,false);
    (IsLid?Lid:Jaw)=Fraction;
    return true;
}

void FQilanGranary::Reset()
{
    if(!Ready || !Shell.IsValid())return;
    Release();
    if(Lid>0.)Move(true,0.);
    if(Jaw>0.)Move(false,0.);
    WantJaw=Jaw;WantLid=Lid;LastWasClose=false;Busy=false;Obstructed=false;Note=0;Notice=0.;
    Received=Falling=Resting=0;Settle=Accumulator=0.;
    for(auto& B:Loose)B=FLoose{};
    Stock.Reset(Scale);
    DryMoment=OriginalMass*(Dry+Stock.Left*Grams*.001)
               -(Base+QGranary::World(Stock.Mean))*(Stock.Left*Grams*.001);
    Weight(true);InsideDirty=OutsideDirty=true;
    Draw();
}

void FQilanGranary::Release()
{
    Progress=ReturnAngle=Motion=0.;Tip=false;Assisted=false;
}

bool FQilanGranary::Sealed()const
{
    return !Ready || (!Busy && Jaw==0. && Lid==0. && WantJaw==0. && WantLid==0.);
}

FString FQilanGranary::Identifier(int32 Button)
{
    return Button==KeeperButton?TEXT("PantryBail"):TEXT("PantryLid");
}

void FQilanGranary::Select(const FVector& Eye,const FVector& Ray)
{
    if(!Ready || !Shell.IsValid() || Hands.Stowed==Index || Hands.Items[Index].Broken)return;
    const FTransform T=Shell->GetComponentTransform();
    if(FVector::DistSquared(Eye,T.GetLocation())>306.*306.)return;
    const FTransform A=Bend(true,Lid)*T,B=Bend(false,Jaw)*T;
    const double Knob=QGranary::Hit(B,At(0.,66.3,184.6),FVector(16.2,6.2,15.8)*Scale,Eye,Ray);
    const double Top=QGranary::Hit(A,At(0.,0.,224.4),FVector(28.8,32.,9.8)*Scale,Eye,Ray);
    const double D=FMath::Min(Knob,Top);
    // Only the cap's centre and the actual pull tab actuate. The rim and the
    // two wires stay valid grasp points. Never steal a hit behind the wall.
    if(D>=280. || D>=Hands.Distance+(Hands.Picked==Index?.88:0.))return;
    FHitResult Wall;
    if(Shell->LineTraceComponent(Wall,Eye,Eye+Ray*D,FCollisionQueryParams::DefaultQueryParam) &&
       D*(1.-double(Wall.Time))>.88)return;
    Hands.Button=Knob<Top?KeeperButton:LidButton;
    Hands.Panel=Hands.Picked=INDEX_NONE;Hands.Distance=FMath::Min(Hands.Distance,D);
}

void FQilanGranary::Notify(int32 Value)
{
    Note=Value;Notice=1.9;Hands.Owner.NextSignal=0.f;
}

bool FQilanGranary::Toggle(int32 Button)
{
    if(!Ready || !Shell.IsValid() || Hands.Stowed==Index || Hands.Items[Index].Broken)return false;
    const bool Selected=Owns(Hands.Holding) || (Hands.Holding<0 &&
                  (Owns(Hands.Picked) || Key(Hands.Button)));
    if(!Selected)return false;
    if(Busy){Notify(1);return true;}
    if(Tip || Progress>.001){Notify(2);return true;}
    const bool Automatic=!Key(Button);
    const bool OpenLatch=Automatic?(Jaw<1. || (Lid==0. && LastWasClose)):Button==KeeperButton;
    if(OpenLatch)
    {
        if(Lid>0.){Notify(3);return true;}
        WantJaw=Jaw==0.?1.:Jaw==1.?0.:WantJaw>.5?0.:1.;
        LastWasClose=false;
    }
    else
    {
        if(Jaw<1.){Notify(4);return true;}
        WantLid=Lid==0.?1.:Lid==1.?0.:WantLid>.5?0.:1.;
        LastWasClose=WantLid==0.;
    }
    Obstructed=false;Busy=true;Notify(0);
    return true;
}

namespace QGranary
{
    template<class Check>
    bool Segments(bool IsLid,double S,const FVector& O,const FTransform& Pose,Check&& Test)
    {
        auto Try=[&](FVector C,FVector H)
        {
            return Test(FTransform(Pose.GetRotation(),Pose.TransformPosition(O+C*S)),H*S);
        };
        if(!IsLid)return Try({0.,64.,187.9},{13.,7.1,16.9}) &&
                         Try({0.,61.55,200.2},{19.2,4.6,4.6});
        // The actual lip is round. Leave its four empty corners usable.
        for(int32 I=-2;I<=2;++I)
        {
            const double Span=I==0?59.:FMath::Abs(I)==1?54.6:36.5;
            if(!Try({double(I)*23.5,0.,222.5},{11.8,Span,10.51}))return false;
        }
        if(!Try({0.,0.,233.4},{23.9,53.,2.44}))return false;
        for(int32 A:{-1,1})
            if(!Try({20.*A,60.1,215.3},{4.,3.96,17.48}))return false;
        return true;
    }
}

void FQilanGranary::Extra(const FTransform& Pose,TArray<QClear::OBB>& Result)const
{
    const auto Append=[&](const FTransform& T,FVector H)
    {
        Result.Add(QGranary::Bounds(T,H));
        return true;
    };
    if(Lid>0.)QGranary::Segments(true,Scale,Base,Bend(true,Lid)*Pose,Append);
    if(Jaw>0.)QGranary::Segments(false,Scale,Base,Bend(false,Jaw)*Pose,Append);
}

bool FQilanGranary::Allowed(const FTransform& Body,bool IsLid,double Fraction)const
{
    const FTransform T=Bend(IsLid,Fraction)*Body;
    TArray<QClear::OBB,TInlineAllocator<32>> Near;
    for(const auto& Weak:Hands.Colliders)
    {
        const auto* Other=Weak.Get();
        if(!Other || Other==Shell.Get())continue;
        if(FVector::DistSquared(Body.GetLocation(),Other->GetComponentLocation())>
           FMath::Square(Other->GetScaledBoxExtent().Size()+31.))continue;
        Near.Add(QGranary::Bounds(Other->GetComponentTransform(),Other->GetScaledBoxExtent()));
    }
    FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanKeeper),true);
    return QGranary::Segments(IsLid,Scale,Base,T,[&](const FTransform& W,FVector H)
    {
        const auto B=QGranary::Bounds(W,H);
        for(const auto& Obstacle:Near)if(QClear::clearance(B,Obstacle)<.007)return false;
        return !Hands.Owner.GetWorld()->OverlapBlockingTestByChannel(W.GetLocation(),W.GetRotation(),
              ECC_Visibility,FCollisionShape::MakeBox(H),Params);
    });
}

bool FQilanGranary::Clear(const FTransform& Pose)const
{
    return (Lid<=0. || Allowed(Pose,true,Lid)) && (Jaw<=0. || Allowed(Pose,false,Jaw));
}

void FQilanGranary::MotionStep(double Delta)
{
    if(!Busy)return;
    const bool Opening=Lid!=WantLid;
    const double Start=Opening?Lid:Jaw,End=Opening?WantLid:WantJaw;
    const double Span=Opening?.655:.386;
    const double Goal=FMath::Clamp(End,Start-Delta/Span,Start+Delta/Span);
    const int32 Steps=FMath::Max(1,FMath::CeilToInt(FMath::Abs(Goal-Start)*(Opening?90.:46.)));
    double Safe=Start;
    const auto Body=Shell->GetComponentTransform();
    for(int32 I=1;I<=Steps;++I)
    {
        const double Trial=I==Steps?Goal:FMath::Lerp(Start,Goal,double(I)/Steps);
        if(!Allowed(Body,Opening,Trial)){Obstructed=true;break;}
        Safe=Trial;
    }
    if(Safe!=Start)
    {
        if(!Move(Opening,Safe))Obstructed=true;
        else Weight(true);
    }
    if(Obstructed)
    {
        if(Lid==0. && Jaw==1.)LastWasClose=true;
        if(Lid==0. || Lid==1.)WantLid=Lid;
        if(Jaw==0. || Jaw==1.)WantJaw=Jaw;
        Busy=false;Notify(5);
    }
    else if(Safe==End){Busy=false;Notify(0);}
}

void FQilanGranary::Weight(bool Moved)
{
    auto& V=Hands.Items[Index];
    const double Load=Stock.Left*Grams*.001;
    const double Kg=Dry+Load;
    const FVector LidCentre=At(0.,3.6,222.6),JawCentre=At(0.,65.99,185.1);
    const FVector Local=Base+QGranary::World(Stock.Mean);
    const FVector Moment=DryMoment+Local*Load+
        (Bend(true,Lid).TransformPosition(LidCentre)-LidCentre)*.144+
        (Bend(false,Jaw).TransformPosition(JawCentre)-JawCentre)*.024;
    const FVector Next=Moment/Kg;
    const bool Changed=FMath::Abs(V.Kg-Kg)>1.e-8;
    const bool Update=Changed || Moved || !V.MassShift.Equals(Next,.012);
    V.Kg=Kg;
    if(!Update)return;
    V.MassShift=Next;
    if(!V.Active || !Shell.IsValid())return;
    if(Changed)Shell->SetMassOverrideInKg(NAME_None,float(Kg),true);
    if(Moved)
    {
        Shell->SetCenterOfMass(FVector::ZeroVector);
        V.NaturalCentre=Shell->GetComponentTransform().InverseTransformPosition(Shell->GetCenterOfMass());
    }
    Shell->SetCenterOfMass(Next-V.NaturalCentre);
}

bool FQilanGranary::Tilt(bool Down)
{
    if(!Owns(Hands.Holding))return false;
    if(!Down)
    {
        if(Tip)ReturnAngle=QRoast::PourDegrees(Motion);
        Tip=false;return true;
    }
    if(Tip)return true;
    if(Lid<1. || Busy || Hands.Stowed==Index)
    {
        if(Note!=6)Notify(6);
        return true;
    }
    if(!Stock.Left){if(Note!=7)Notify(7);return true;}
    if(Progress>.001)return true;
    const auto P=Shell->GetComponentTransform();
    const FVector Eye=Hands.Owner.GetActorLocation();
    const FVector To=QGranary::Hopper-Eye;
    const double Along=FVector::DotProduct(To,Hands.Direction);
    Assisted=Along>0. && Along<185. && (To-Hands.Direction*Along).Size()<9.4 &&
          FVector::DistSquared(P.GetLocation(),QGranary::Hopper)<78.*78.;
    Entry=P.GetLocation();EntryQ=P.GetRotation();EntryDistance=Hands.Length;
    Motion=0.;Progress=0.;ReturnAngle=0.;
    Tip=true;Notify(Assisted && Hands.Owner.BeanHatch()<=.997?8:0);
    return true;
}

void FQilanGranary::Guide(FVector& Position,FRotator& Wrist,double Dt)
{
    if(!Owns(Hands.Holding))return;
    if(!Tip && Progress<=0.)
    {
        if(!Hands.Pickup.Active && (FMath::Abs(Hands.Initial.Pitch)>.08 || FMath::Abs(Hands.Initial.Roll)>.08))
        {
            // Right a jar recovered from its side before the next pour.
            const double Upright=FMath::Min(.18,Dt*3.55);
            const auto R=Hands.Initial.Quaternion();
            const auto Level=FRotator(0.,Hands.Initial.Yaw,0.).Quaternion();
            Hands.Initial=FQuat::Slerp(R,Level,Upright).Rotator();
            Wrist=Hands.Initial;
            Wrist.Yaw+=Hands.Owner.GetActorRotation().Yaw-Hands.ViewYaw;
        }
        return;
    }
    if(Assisted)
    {
        const FVector To=QGranary::Hopper-Hands.Owner.GetActorLocation();
        const double Along=FVector::DotProduct(To,Hands.Direction);
        if(Along<=0. || Along>=205. || (To-Hands.Direction*Along).Size()>15. ||
           FMath::Abs(EntryDistance-Hands.Length)>13.)
            Tilt(false);
    }
    Dt=FMath::Clamp(Dt,0.,.055);
    if(Tip)
    {
        // Raise the base clear of the grinder first. The angular handle still
        // goes through the normal swept-volume and room-edge constraints.
        const double Deck=Assisted?.785:.545;
        if(Progress<1.)Progress=FMath::Min(1.,Progress+Dt/Deck);
        else Motion=FMath::Min(3.35,Motion+Dt);
    }
    else if(ReturnAngle>0.)ReturnAngle=FMath::Max(0.,ReturnAngle-Dt*167.);
    else
    {
        Progress=FMath::Max(0.,Progress-Dt/(Assisted?.79:.55));
        if(Progress==0.){Release();return;}
    }
    const double Degrees=Tip?QRoast::PourDegrees(Motion):ReturnAngle;
    const FQuat Turn(FVector::ForwardVector,-FMath::DegreesToRadians(Degrees));
    if(Assisted)
    {
        const double Align=QRoast::Smooth((Progress-.23)/.77);
        const double Lower=QRoast::Smooth(Progress/.57);
        const FQuat Yaw(FVector::UpVector,UE_DOUBLE_PI*.5);
        const FQuat Aim=Yaw*Turn;
        const FVector Lip=QGranary::Hopper+FVector(1.9,1.04,11.4);
        const FVector Hover=QGranary::Hopper+FVector(18.,2.1,6.8);
        const FVector Pour=Lip-Aim.RotateVector(At(0.,0.,212.));
        const FVector Hand=FMath::Lerp(Hover,Pour,QRoast::Smooth((Degrees-34.)/59.));
        const FVector Start=Tip?Entry:Position;
        const FQuat Rot=Tip?EntryQ:Wrist.Quaternion();
        // The hood's light trim sits 66 mm below the cabinet. Keep the lid
        // out in front until the jar has passed below the lower trim.
        Position=FMath::Lerp(Start,Hand,Align);
        Position.Z=FMath::Lerp(Start.Z,Hand.Z,Lower);
        Wrist=FQuat::Slerp(Rot,Aim,Align).GetNormalized().Rotator();
    }
    else
    {
        // As with the water cups, keep the falling stream to the right of
        // the sight line. The player can still aim and change grip distance.
        const auto Aim=FRotator(0.,Hands.Owner.GetActorRotation().Yaw-13.,0.).Quaternion();
        Wrist=(FQuat::Slerp(Wrist.Quaternion(),Aim,QRoast::Smooth(Progress))*Turn).Rotator();
    }
}

void FQilanGranary::Leave(int32 K,const QRoast::Grain& B,const FTransform& Pose)
{
    auto& O=Loose[K];O=FLoose{};
    O.P=Pose.TransformPosition(Base+QGranary::World(B.P));
    O.U=Pose.TransformVectorNoScale(QGranary::World(B.U));
    O.U+=Shell->GetPhysicsLinearVelocityAtPoint(O.P).GetClampedToMaxSize(115.);
    O.Roll=B.Roll;
    ++Falling;
    OutsideDirty=true;
}

void FQilanGranary::Travel(double Dt)
{
    if(Falling<=0)return;
    auto& Owner=Hands.Owner;
    OutsideDirty=true;
    FBox Air(ForceInit);
    for(int32 K=0;K<QRoast::Batch::Count;++K)
    {
        const auto& B=Loose[K];
        if(Stock.Beans[K].In || B.Accepted || B.Landed)continue;
        Air+=B.P;Air+=B.P+B.U*Dt;
    }
    Air=Air.ExpandBy(1.4);
    // Most supports are PhysicsOnly. Include them in addition to visible
    // triangle sweeps so a spilled bean can rest on a shelf or stair tread.
    TArray<QClear::OBB,TInlineAllocator<32>> Nearby;
    for(const auto& Weak:Hands.Colliders)
    {
        auto* Other=Weak.Get();
        if(!Other || Other==Shell.Get() || !Air.Intersect(Other->Bounds.GetBox()))continue;
        Nearby.Add(QGranary::Bounds(Other->GetComponentTransform(),Other->GetScaledBoxExtent()));
    }
    const double Hatch=Owner.BeanHatch();
    const FQuat LidQ(FVector::ForwardVector,FMath::DegreesToRadians(96.*Hatch));
    const FVector Disc=QGranary::Hinge+LidQ.RotateVector(FVector(0.,7.2,-.235));
    const FVector CapN=LidQ.GetAxisZ();
    const double G=Owner.GetWorld()->GetGravityZ();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanLooseCoffee),true);
    const auto& Port=QGranary::Hopper;
    for(int32 K=0;K<QRoast::Batch::Count;++K)
    {
        auto& B=Loose[K];
        if(Stock.Beans[K].In || B.Accepted || B.Landed)continue;
        const double R=Stock.Beans[K].R*.91;
        const FVector P=B.P;
        B.U.Z+=G*Dt*.5;
        const FVector D=B.U*Dt;
        B.U.Z+=G*Dt*.5;
        double Fraction=1.;
        FVector N=FVector::ZeroVector;
        const FVector To=P+D;
        const bool AtGrinder=FVector::DistSquared(P,Port)<18.*18.;
        const double Dz=D.Z;
        const bool Cross=AtGrinder && Dz<0. && P.Z>=Port.Z && To.Z<=Port.Z;
        const double Alpha=Cross?(Port.Z-P.Z)/Dz:1.;
        const FVector Rim=P+Alpha*D;
        const bool Window=AtGrinder && Hatch>.997 && FMath::Abs(Rim.Z-Port.Z)<1.85 &&
                            FVector::DistSquared2D(Rim,Port)<FMath::Square(QGranary::Mouth);
        if(AtGrinder)
        {
            // A closed or moving grinder hatch deflects the stream. Test both
            // faces analytically so a fast bean cannot tunnel through the lid.
            const double Sd=FVector::DotProduct(P-Disc,CapN),Slope=FVector::DotProduct(D,CapN);
            if(Sd*Slope<0.)
            {
                const double Sign=Sd<0.?-1.:1.;
                const double U=FMath::Max(0.,(Sign*(R+.465)-Sd)/Slope);
                if(U<1.)
                {
                    const FVector Side=LidQ.UnrotateVector(P+D*U-Disc);
                    if(Side.SizeSquared2D()<FMath::Square(6.8+R*.45))
                    {Fraction=U;N=CapN*Sign;}
                }
            }
        }
        if(!Window)
        {
            FHitResult Hit;
            if(Owner.GetWorld()->SweepSingleByChannel(Hit,P,To,FQuat::Identity,ECC_Visibility,
                FCollisionShape::MakeSphere(float(R)),Params) && Hit.Time<Fraction &&
                FVector::DotProduct(D,Hit.Normal)<-.00001)
            {
                Fraction=Hit.Time;N=Hit.Normal;
            }
            QClear::Hit Wall;
            const auto Box=QGranary::Bounds(FTransform(P),FVector(R*.98));
            for(const auto& Obstacle:Nearby)
                QClear::sweep(Box,QGranary::Vector(D),Obstacle,.002,Wall);
            if(Wall.blocked && Wall.t<Fraction)
            {
                Fraction=Wall.t;N=FVector(Wall.normal.x,Wall.normal.y,Wall.normal.z);
            }
        }
        if(Cross && Window && Alpha<=Fraction)
        {
            double Taken=0.;
            if(Owner.AcceptBeans(P,To,Grams,Taken) && FMath::IsNearlyEqual(Taken,Grams,1.e-6))
            {
                ++Received;--Falling;B.Accepted=true;
                continue;
            }
            // Full hopper. The top of the pile now supports loose beans.
            Fraction=FMath::Clamp((Port.Z+R-P.Z)/Dz,0.,Alpha);
            N=FVector::UpVector;
        }
        B.P=P+D*Fraction;
        B.Roll+=D.Size()*Fraction/R;
        if(!N.IsNearlyZero())
        {
            const double Normal=FVector::DotProduct(B.U,N);
            B.P+=N*.004;
            const double Spring=FMath::Abs(Normal)<13.?0.:.24+.095*QRoast::Hash(14*K+8);
            B.U=(B.U-N*Normal)*.752-N*Normal*Spring;
            if(N.Z>.58 && B.U.SizeSquared()<7.*7.)
            {
                B.Quiet+=Dt;
                if(B.Quiet>.067)
                {
                    B.Landed=true;B.U=FVector::ZeroVector;
                    --Falling;++Resting;
                }
            }
            else B.Quiet=0.;
        }
    }
    // Resolve neighbouring grains when they collect around the rim or on
    // the floor. Never trace an all-pairs set of 725 rigid-body components.
    if(Falling<=0)return;
    TMap<FIntVector,int32> Map;
    int32 Next[QRoast::Batch::Count];
    for(int32 Pass=0;Pass<2;++Pass)for(int32 K=0;K<QRoast::Batch::Count;++K)
    {
        auto& B=Loose[K];
        if(Stock.Beans[K].In || B.Accepted || (Pass==0)!=B.Landed)continue;
        const FIntVector Cell(FMath::FloorToInt(B.P.X),FMath::FloorToInt(B.P.Y),FMath::FloorToInt(B.P.Z));
        if(!B.Landed)for(int32 X=-1;X<=1;++X)for(int32 Y=-1;Y<=1;++Y)for(int32 Z=-1;Z<=1;++Z)
        {
            const auto* Head=Map.Find(Cell+FIntVector(X,Y,Z));
            if(!Head)continue;
            for(int32 J=*Head;J>=0;J=Next[J])
            {
                auto& A=Loose[J];
                const FVector D=B.P-A.P;
                const double Sq=D.SizeSquared(),Gap=.90*(Stock.Beans[K].R+Stock.Beans[J].R);
                if(Sq>=Gap*Gap || Sq<.000001)continue;
                const double L=FMath::Sqrt(Sq);
                const FVector N=D/L;
                const double Share=A.Landed?1.:.5;
                const double Speed=FMath::Min(0.,FVector::DotProduct(B.U-A.U,N));
                const FVector Push=N*((Gap-L)*Share*.79);
                B.P+=Push;B.U-=N*(Speed*Share);
                if(!A.Landed){A.P-=Push;A.U+=N*(Speed*Share);}
            }
        }
        const int32* Prev=Map.Find(Cell);
        Next[K]=Prev?*Prev:-1;Map.Add(Cell,K);
    }
}

void FQilanGranary::Draw()
{
    if(!InsideDirty && !OutsideDirty)return;
    TArray<FTransform> Local[3],World[3];
    for(int32 K=0;K<QRoast::Batch::Count;++K)
    {
        const auto& B=Stock.Beans[K];
        const auto& A=Loose[K];
        if(B.In?!InsideDirty:(!OutsideDirty || A.Accepted))continue;
        const double Size=B.R/.381;
        const double Slant=QRoast::Hash(216*K+7)-.5;
        const double Roll=B.In?B.Roll:A.Roll;
        const FQuat Turn(FVector(.86,Slant,.18).GetSafeNormal(),Roll+Slant*3.7);
        const FQuat Angle(FVector::UpVector,QRoast::Hash(191*K+27)*2.*UE_DOUBLE_PI);
        const FTransform Pose(Turn*Angle,B.In?Base+QGranary::World(B.P):A.P,FVector(Size));
        (B.In?Local[K%3]:World[K%3]).Add(Pose);
    }
    for(int32 I=0;I<3;++I)
    {
        if(InsideDirty)QGranary::Upload(Inside[I].Get(),Local[I]);
        if(OutsideDirty)QGranary::Upload(Outside[I].Get(),World[I]);
    }
    InsideDirty=OutsideDirty=false;
}

void FQilanGranary::Tick(double Dt)
{
    if(!Ready || !Shell.IsValid() || Dt<=0.)return;
    const double Frame=FMath::Min(.10,Dt);
    if(Notice>0. && (Notice-=Frame)<=0.)Note=0;
    if(Hands.Stowed!=Index&&!Hands.Items[Index].Broken)MotionStep(Frame);
    const FTransform Pose=Shell->GetComponentTransform();
    const bool InHand=Owns(Hands.Holding) && Hands.Stowed!=Index;
    const FVector Axis=Pose.GetRotation().UnrotateVector(FVector::UpVector);
    if(InHand && Axis.Z<.997)Settle=.67;
    const bool Running=InHand && Settle>0. && Stock.Left>0;
    if(!Running && Falling==0){Accumulator=0.;return;}
    if(Running)Settle=FMath::Max(0.,Settle-Frame);
    const FVector G=Axis*double(Hands.Owner.GetWorld()->GetGravityZ());
    Accumulator=FMath::Min(.1,Accumulator+Frame);
    while(Accumulator>=QRoast::Batch::Step)
    {
        if(Running)
        {
            Travel(QRoast::Batch::Step);
            Stock.Advance({G.X,G.Y,G.Z},CapArc*Lid,[&](int32 K,const QRoast::Grain& B){Leave(K,B,Pose);});
            InsideDirty=true;
        }
        else Travel(QRoast::Batch::Step);
        Accumulator-=QRoast::Batch::Step;
    }
    if(Running)Weight(false);
    Draw();
    checkSlow(Stock.Left+Received+Falling+Resting==QRoast::Batch::Count);
}

FString FQilanGranary::Status()const
{
    if(!Ready)return FString();
    const int32 Phase=Sealed()?0:LastWasClose && Lid==0.?3:Lid==0.?1:2;
    const bool Here=Owns(Hands.Holding) || (Hands.Holding<0 && (Owns(Hands.Picked) || Key(Hands.Button)));
    const double Angle=Shell.IsValid()?FMath::RadiansToDegrees(FMath::Acos(
        FMath::Clamp(Shell->GetUpVector().Z,-1.,1.))):0.;
    return FString::Printf(TEXT(",\"store\":[%d,%.4f,%.4f,%d,%d,%d,%.2f,%d,%d,%d,%d,%d,%d,%d,%.1f,%d]"),
        int32(Here),Jaw,Lid,int32(Sealed()),int32(Busy),Stock.Left,Grams*Stock.Left,
        Falling,Resting,Received,int32(Obstructed),Note,Phase,int32(Assisted),Angle,int32(Tip));
}
FString FQilanGranary::Hint()const
{
    if(!Ready || (!Owns(Hands.Holding) && !Owns(Hands.Picked) && !Key(Hands.Button)))return FString();
    if(Obstructed)return TEXT("Make room for the hinge, then try again");
    if(Busy)return TEXT("Moving the spring keeper or lid");
    if(Hands.Button==KeeperButton)return TEXT("Click the steel clasp");
    if(Hands.Button==LidButton)return TEXT("Click the walnut lid");
    if(Sealed())return TEXT("L to release the steel clasp");
    if(Lid==0.)return LastWasClose?TEXT("L to latch"):TEXT("L to open");
    return TEXT("Hold V to pour beans, release to level, L to close");
}
