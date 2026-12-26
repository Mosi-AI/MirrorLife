// Kinematic instrument parts receive forces only from real Chaos bodies.
// The deliberately wider screen-picking regions never become solid objects.
#include "QilanEnvelope.h"
#include "QilanScoreCap.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/BoxElem.h"
#include "CollisionShape.h"
#include "QilanScoreKeyBed.h"
#include "QilanScorePluck.h"
#include "Components/SphereComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"

// Use a compound of measured rectangular contact faces. With these
// small, coplanar convexes CCD can stop motion at an edge without ever
// producing a support impulse. Boxes retain a distinct planar manifold.
// The bevels remain on the visual mesh.
bool UQilanScoreCap::FitPlayingSurfaces(const TArray<TArray<FVector>>& Cells,const FVector& Axis)
{
    if(IsRegistered()||bMeasured||Cells.Num()<2||Cells.Num()>3||
        !Axis.IsNormalized()||FMath::Abs(Axis.Z)>.00001)return false;
    const FRotator Orientation=Axis.Rotation();
    const FQuat Local=Orientation.Quaternion();
    auto* Setup=NewObject<UBodySetup>(this,NAME_None,RF_Transient);
    bUseArchetypeBodySetup=false;
    ShapeBodySetup=Setup;
    Setup->AddToCluster(this);
    Setup->CollisionTraceFlag=CTF_UseSimpleAsComplex;
    Setup->bGenerateMirroredCollision=false;
    Setup->bNeverNeedsCookedCollisionData=true;
    Setup->BodySetupGuid=FGuid::NewGuid();
    for(const auto& Points:Cells)
    {
        FBox SurfaceBounds(ForceInit);
        for(const auto& P:Points)SurfaceBounds+=Local.UnrotateVector(P);
        const FVector D=SurfaceBounds.GetSize();
        if(!SurfaceBounds.IsValid||D.GetMin()<.15||D.X>2.4||D.Y>27.||D.Z>3.)return false;
        auto& Face=Setup->AggGeom.BoxElems.Emplace_GetRef(float(D.X),float(D.Y),float(D.Z));
        Face.Center=Local.RotateVector(SurfaceBounds.GetCenter());
        Face.Rotation=Orientation;
    }
    bMeasured=true;
    Setup->InvalidatePhysicsData();
    Setup->CreatePhysicsMeshes();
    return Setup->AggGeom.BoxElems.Num()==Cells.Num();
}

void UQilanScoreCap::UpdateBodySetup()
{
    if(!bMeasured)Super::UpdateBodySetup();
}

bool FQilanScore::FitBody(const QMusic::Obj& Spec,UStaticMeshComponent* Comp,bool Tool)
{
    const auto& Pieces=Spec->GetArrayField(TEXT("cells"));
    if(Pieces.IsEmpty()||Pieces.Num()>16)return false;
    FVector Half(.08);
    TArray<TArray<FVector>> Cells;
    for(const auto& Piece:Pieces)
    {
        const auto& In=Piece->AsArray();
        if(In.Num()<4||In.Num()>128)return false;
        auto& Cloud=Cells.AddDefaulted_GetRef();
        Cloud.Reserve(In.Num());
        for(const auto& Vertex:In)
        {
            const auto& V=Vertex->AsArray();
            if(V.Num()!=3)return false;
            const FVector P(100.*V[0]->AsNumber(),100.*V[1]->AsNumber(),100.*V[2]->AsNumber());
            if(P.ContainsNaN()||P.GetAbsMax()>215.)return false;
            Half=Half.ComponentMax(P.GetAbs());Cloud.Add(P);
        }
    }
    const FString Surface=Spec->GetStringField(TEXT("surface"));
    auto*& Finish=Surfaces.FindOrAdd(Surface);
    const bool Wire=Surface==TEXT("wire");
    if(!Finish)
    {
        auto* Material=NewObject<UPhysicalMaterial>(Owner.Site);
        // Dry sliding coefficients and restitution are initial estimates.
        // The contact faces, material assignments and lever arms come from the meshes.
        const bool Metal=Surface==TEXT("metal");
        const bool Skin=Surface==TEXT("skin"),Soft=Surface==TEXT("felt");
        Material->Friction=Wire?.30f:Metal?.29f:Skin?.53f:Soft?.71f:Surface==TEXT("wood")?.42f:.35f;
        Material->StaticFriction=Material->Friction+.092f;
        Material->Restitution=Skin?.53f:Soft?.09f:Metal?.29f:Wire?.15f:.19f;
        Finish=Material;
    }
    const bool Note=!Tool&&Members.Last().Desk==QScore::Piano&&Members.Last().Slot<QScore::Soft;
    auto* Cap=Note?NewObject<UQilanScoreCap>(Owner.Site):nullptr;
    auto* Envelope=Note?nullptr:NewObject<UQilanEnvelope>(Owner.Site);
    UBoxComponent* Body=Note?static_cast<UBoxComponent*>(Cap):static_cast<UBoxComponent*>(Envelope);
    if(!Body||!Finish)return false;
    Owner.Site->AddInstanceComponent(Body);
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetupAttachment(Comp);
    Body->SetRelativeTransform(FTransform::Identity);
    Body->InitBoxExtent(Half);
    if(Cap)
    {
        const auto& M=Members.Last();
        if(!Cap->FitPlayingSurfaces(Cells,M.Rest.InverseTransformVectorNoScale(M.Axis)))return false;
    }
    else Envelope->Install(Cells);
    Body->SetCanEverAffectNavigation(false);
    Body->SetGenerateOverlapEvents(false);
    Body->SetHiddenInGame(true);Body->SetVisibility(false);
    Body->SetPhysMaterialOverride(Finish);
    Body->SetCollisionObjectType(ECC_WorldDynamic);
    Body->SetCollisionResponseToAllChannels(ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    // Animated tools park offstage, and may change target between camera
    // cuts. Query only: an instantaneous relocation must not throw a cup.
    if(Tool)
    {
        FHand& H=Tools.Last();H.Body=Envelope;
        Body->SetCollisionEnabled(H.Shown?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
    }
    else
    {
        auto& S=Contacts.Add(Body);
        S.Keybed=Body;S.Index=Members.Num()-1;
        const auto& M=Members.Last();
        const bool Key=M.Desk==QScore::Piano,Pedal=Key&&M.Slot>=QScore::Soft;
        // Only piano notes store a calibrated torque in N cm. Derive each
        // front edge from its physical hull, never the larger picking region.
        S.Threshold=Pedal?11.7:1.e6;
        if(Key&&!Pedal)
        {
            double FrontCm=0.;
            for(const auto& Hull:Cells)
                for(const FVector& V:Hull)
                    FrontCm=FMath::Max(FrontCm,FVector::CrossProduct(M.Axis,M.Rest.TransformVector(V)).Z);
            S.Threshold=QScore::KeyBed::RequiredNcm(M.Slot,FrontCm);
            if(!(S.Threshold>0.))return false;
        }
        if(Wire&&QScore::Amplified(M.Desk))
        {
            S.StringTarget=Targets.IndexOfByPredicate([&M](const QScore::Region& R)
            {
                return R.id==M.Desk&&R.slot==M.Slot&&R.role==QScore::Role::String&&!R.hasLeft;
            });
            if(Targets.IsValidIndex(S.StringTarget))
            {
                const auto& R=Targets[S.StringTarget];
                const FVector Start(R.start.x,R.start.y,R.start.z),End(R.end.x,R.end.y,R.end.z);
                const FVector Along=(End-Start).GetSafeNormal();
                for(const auto& Hull:Cells)for(const FVector& V:Hull)
                {
                    const FVector Delta=M.Rest.TransformPosition(V)*.01-Start;
                    const double Radius=FVector::CrossProduct(Along,Delta).Size();
                    S.WireRadiusM=FMath::Max(S.WireRadiusM,Radius);
                    // End ring versus the ring at the midpoint of the string.
                    const double Depth=FMath::Abs(FVector::DotProduct(M.Rest.TransformVector(V)*.01,Along));
                    if(Depth<.25*(End-Start).Size())S.WireEndM=FMath::Max(S.WireEndM,Depth);
                }
                for(auto& Pair:Contacts)
                {
                    auto& Previous=Pair.Value;
                    if(Previous.Keybed==Body||Previous.StringTarget!=S.StringTarget)continue;
                    Previous.Mate=Body;S.Mate=Previous.Keybed;break;
                }
            }
        }
        S.Work=Pedal?.021:Key?.00192:Wire?.00027:.00052;
        Body->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
        Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Body->SetNotifyRigidBodyCollision(true);
        Body->OnComponentHit.AddUniqueDynamic(&Owner,&AQilanPawn::ScoreContact);
    }
    Body->RegisterComponent();
    CellCount+=Cells.Num();
    return Body->IsRegistered()&&(Tool||Body->IsPhysicsStateCreated());
}
void AQilanPawn::ScoreContact(UPrimitiveComponent* Keybed,AActor*,UPrimitiveComponent* Striker,
    FVector NormalImpulse,const FHitResult& Hit)
{
    if(MusicRoom)MusicRoom->Contact(Keybed,Striker,NormalImpulse,Hit);
}
void FQilanScore::Contact(UPrimitiveComponent* Keybed,UPrimitiveComponent* Other,const FVector& Impulse,const FHitResult& Hit)
{
    if(!Enabled||!IsValid(Other)||!Other->IsSimulatingPhysics()||
       Other->GetCollisionObjectType()!=ECC_PhysicsBody||!IsInGameThread())return;
    auto* P=Contacts.Find(Keybed);if(!P||!Members.IsValidIndex(P->Index))return;
    const auto& M=Members[P->Index];
    // A fallen object does not supply a violin bow or a left-hand slide.
    if(M.Desk==QScore::Violin||M.IsBend)return;
    int Voice=M.Slot;
    if(M.Desk==QScore::Kit)
    {
        // Keep the pedal boards and skins active. The shaft, moving chain,
        // cam and tension spring already have solid collision, not voices.
        if(M.Slot==0&&M.Group!=TEXT("ScoreKitM000")&&M.Group!=TEXT("ScoreKitM006"))return;
        if(M.Slot==QScore::Clutch)
        {
            if(M.Group==TEXT("ScoreKitM013"))
            {
                // This plate follows the pedal rod kinematically. An object
                // striking it still sounds the playing cymbal, not GM 44.
                const FVector Local=Keybed->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
                if(Local.SizeSquared2D()<1.5*1.5||Local.Z>3.44||Local.Z<-.4)return;
                Voice=QScore::Hat;
            }
            else if(M.Group!=TEXT("ScoreKitM011"))return;
        }
        if(M.Slot==9)
        {
            // The bell and bow share a rigid profile and one swing channel.
            // Test distance to the current plate axis in cm, never screen width.
            if(const auto* Bell=Targets.FindByPredicate([](const QScore::Region& R)
                {return R.id==QScore::Kit&&R.slot==10;}))
            {
                const FVector Normal(Bell->normal.x,Bell->normal.y,Bell->normal.z);
                const FVector LocalAxis=M.Rest.InverseTransformVectorNoScale(Normal).GetSafeNormal();
                const FVector Local=Keybed->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
                const double Radius2=FVector::CrossProduct(Local,LocalAxis).SizeSquared();
                if(Radius2<=5.30*5.30)Voice=10;
            }
        }
    }
    const double Kg=Other->GetMass();
    const double Ns=Impulse.Size()*.01; // kg cm/s -> N s
    if(!FMath::IsFinite(Kg)||!FMath::IsFinite(Ns)||Kg<.00025||Ns<.00004)return;
    const FVector N=Hit.ImpactNormal.GetSafeNormal();
    const bool Key=M.Desk==QScore::Piano;
    // A plate follows a single suspension even when the strike was on
    // the ride bell or on the upper hi-hat. Do not bind a pedal on behalf
    // of a load resting on the upper plate.
    const bool KitSurface=M.Desk==QScore::Kit&&Voice>0&&Voice!=QScore::Clutch;
    const bool DrumBoard=M.Desk==QScore::Kit&&
        (M.Group==TEXT("ScoreKitM006")||M.Group==TEXT("ScoreKitM011"));
    if(DrumBoard)
    {
        // Both footplates dip with positive rotation about their heel.
        // Support and drive come from above, with a closing moment.
        if(FMath::Abs(N.Z)<.60||Other->GetCenterOfMass().Z<Hit.ImpactPoint.Z)return;
        const FVector Arm=Hit.ImpactPoint-Keybed->GetComponentLocation();
        const FVector Downward=N.Z<0.?N:-N;
        if(!(FVector::DotProduct(M.Axis,FVector::CrossProduct(Arm,Downward))>0.))return;
    }
    const bool Resonant=KitSurface||M.Desk==QScore::Bars||M.Desk==QScore::Zither||QScore::Amplified(M.Desk);
    if((Key||M.Desk==QScore::Bars)&&FMath::Abs(N.Z)<.60)return;
    const bool Persist=Other==P->Load.Get();
    auto* Twin=P->Mate?Contacts.Find(P->Mate):nullptr;
    const bool Crossing=Twin&&Twin->Load.Get()==Other&&Twin->Landed!=ContactTime;
    const bool Above=(Key||Resonant||DrumBoard)&&FMath::Abs(N.Z)>.38&&Other->GetCenterOfMass().Z>=Hit.ImpactPoint.Z;
    // A normal impulse on the underside or on the far side of the
    // balance rail cannot drive the action in its playing direction.
    if(Key&&M.Slot<QScore::Soft)
    {
        if(!Above)return;
        const FVector Arm=Hit.ImpactPoint-Keybed->GetComponentLocation();
        if(FVector::CrossProduct(M.Axis,Arm).Z<=0.)return;
    }
    if(Above&&(Ns>P->Strongest||P->Seen!=ContactTime))
    {
        const FTransform Frame=Keybed->GetComponentTransform();
        P->SurfacePoint=Frame.InverseTransformPosition(Hit.ImpactPoint);
        P->ContactPoint=Other->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
        if(!Persist){P->Landed=Crossing?Twin->Landed:ContactTime;P->Down=Crossing&&Twin->Down;}
        P->Seen=ContactTime;P->Load=Other;P->Strongest=Ns;
        // A footplate is an actuator. Retain its contact anchor against
        // repeats, without treating its load as a finger damping a skin.
        P->Lever=DrumBoard?0.:1.;
        if(Key&&M.Slot>=QScore::Soft)
        {
            const FVector Arm=M.Rest.TransformVector(P->SurfacePoint);
            const FVector Dip=M.Travel+FQuat(M.Axis,M.Angle).RotateVector(Arm)-Arm;
            P->Lever=FMath::Clamp(-Dip.Z/1.56,0.,1.05);
        }
        HaveContact=true;
    }
    if(P->Struck||Playing()||Demonstrating()||(Persist&&P->Landed!=ContactTime)||ContactTime<P->Cooldown)return;
    if(Twin&&(Crossing||Twin->Struck||ContactTime<Twin->Cooldown||Blocked(M.Desk,M.Slot)))return;
    double Effective=Kg;
    if(auto* Body=Other->GetBodyInstance();Body&&Body->IsValidBodyInstance())
    {
        const FTransform Center=Body->GetMassSpaceToWorldSpace();
        const FVector Arm=Hit.ImpactPoint-Center.GetTranslation();
        const FVector R=Center.GetRotation().UnrotateVector(FVector::CrossProduct(Arm,N));
        const FVector I=Body->GetBodyInertiaTensor(); // kg cm^2, in principal axes
        Effective=QScore::Load::EffectiveKg(Kg,R.X,R.Y,R.Z,I.X,I.Y,I.Z);
    }
    QScore::Load::FAttack Attack{};
    double Peak=-1.;
    if(Targets.IsValidIndex(P->StringTarget))
    {
        const FTransform Frame=Keybed->GetComponentTransform();
        const FVector At=M.Rest.TransformPosition(Frame.InverseTransformPosition(Hit.ImpactPoint));
        const FVector J=M.Rest.TransformVectorNoScale(Frame.InverseTransformVectorNoScale(Impulse));
        const auto Response=QScore::Pluck::Resolve(&Targets[P->StringTarget],
            QMusic::ToMetres(At*.01),QMusic::ToMetres(J*.01),Ns,Effective,P->Work,M.Angle,P->WireRadiusM,0,P->WireEndM);
        Attack=Response.Attack;Peak=Response.Motion.Peak;
    }
    else if(Above&&((Key&&M.Slot<QScore::Soft)||M.Desk==QScore::Bars||KitSurface||DrumBoard))
    {
        const FVector Upward=N.Z>=0.?N:-N;
        const auto* World=Owner.GetWorld();
        const double Post=.01*FVector::DotProduct(Other->GetPhysicsLinearVelocity(),Upward);
        const double Travel=FMath::Clamp(double(World->GetDeltaSeconds()),0.,.100);
        const double Gravity=Other->IsGravityEnabled()?-.01*Upward.Z*World->GetGravityZ()*Travel:0.;
        Attack=QScore::Load::KeyStrike(Kg,Effective,Ns,Post,Gravity,P->Work);
#if !UE_BUILD_SHIPPING
        static const bool Measure=FParse::Param(FCommandLine::Get(),TEXT("QScoreLoads"))&&
            FParse::Param(FCommandLine::Get(),TEXT("QScoreProbe"))&&FParse::Param(FCommandLine::Get(),TEXT("NullRHI"));
        if(Measure)
            UE_LOG(LogTemp,Display,TEXT("QILAN_SUPPORT id=%d slot=%d kg=%.6f effective=%.6f ns=%.7f post_mps=%.6f gravity_mps=%.6f residual_mps=%.6f uj=%.2f vel=%d"),M.Desk,M.Slot,Kg,Effective,Ns,Post,Gravity,Ns/Kg-Post-Gravity,Attack.Work*1.e6,Attack.V);
#endif
    }
    else Attack=QScore::Load::Excite(Effective,Ns,P->Work);
    // One physical onset per wire. A seam manifold can report both half-bodies.
    if(Attack.V<=P->Intensity||(Twin&&Attack.V<=Twin->Intensity))return;
    if(Twin)Twin->Intensity=0;
    P->WirePeak=Peak;
    P->SwayDrive=QScore::Sway::None;
    if(M.Desk==QScore::Kit&&Voice>=0&&Voice<=4&&M.Group!=TEXT("ScoreKitM006"))
    {
        // Use the same continuous radial colour as Point. Resolve from
        // this winning impulse, before any later contact can move the anchor.
        // Deformation, kick patch and damper height are axially projected out.
        P->SkinTint=7;
        if(const auto* Face=Targets.FindByPredicate([Voice](const QScore::Region& R)
            {return R.id==QScore::Kit&&R.slot==Voice&&R.round&&
                (R.role==QScore::Role::Drum||R.role==QScore::Role::Kick);}))
        {
            const FTransform Frame=Keybed->GetComponentTransform();
            const FVector At=M.Rest.TransformPosition(Frame.InverseTransformPosition(Hit.ImpactPoint))*.01;
            const FVector Center(Face->center.x,Face->center.y,Face->center.z);
            const FVector Normal(Face->normal.x,Face->normal.y,Face->normal.z);
            const double Radius=.5*FMath::Min(Face->dims.x,Face->dims.y);
            const double Span=FVector::CrossProduct(At-Center,Normal.GetSafeNormal()).Size();
            if(Radius>1.e-6&&Normal.SizeSquared()>.5&&FMath::IsFinite(Radius+Span))
            {
                const double Reach=FMath::Clamp(Span/Radius,0.,1.);
                P->SkinTint=FMath::RoundToInt((Reach-.414)*123.);
            }
        }
    }
    if(M.Desk==QScore::Bars)
    {
        // Store the point of the winning impulse only. As with skin strikes,
        // transform from the moving support back into the authored rest frame.
        P->SkinTint=7;
        if(const auto* Bar=Targets.FindByPredicate([Voice](const QScore::Region& R)
            {return R.id==QScore::Bars&&R.slot==Voice&&R.role==QScore::Role::Bar;}))
        {
            const auto Frame=Keybed->GetComponentTransform();
            const FVector At=M.Rest.TransformPosition(Frame.InverseTransformPosition(Hit.ImpactPoint))*.01;
            P->SkinTint=QMusic::BarTint(*Bar,QMusic::ToMetres(At));
        }
    }
    if(M.Desk==QScore::Kit&&Voice>=7&&Voice<=10)
    {
        // The pivot and contact are in the current pose, never a screen hitbox.
        const FVector ArmM=(Hit.ImpactPoint-Keybed->GetComponentLocation())*.01;
        const FVector J=Impulse*.01;
        const FVector Into=(Hit.ImpactPoint-Other->GetCenterOfMass()).GetSafeNormal();
        const double Align=FVector::DotProduct(Into,J.GetSafeNormal());
        const double Axial=FVector::DotProduct(M.Axis,FVector::CrossProduct(ArmM,J));
        P->SwayDrive=QScore::Sway::Drive(Voice,Axial,Align,M.Angle,Attack.Work);
    }
    HaveContact=true;
    P->Voice=Voice;P->Intensity=Attack.V;
}
void FQilanScore::ResetContacts()
{
    for(auto& It:Contacts)
    {
        auto& P=It.Value;
        // Clearing the voices must not teleport a depressed key through a weight.
        P.Struck=false;P.Intensity=0;P.Voice=-1;P.Cooldown=-1.;
    }
    ActiveContacts=0;HaveContact=false;
}
// Free return only. The last frame's box and the proposed one are both at
// the *current* time of the dynamic body. Do not extrapolate a future hit.
// Test the actual compound shapes, not either component's picking envelope.
static void QilanGuardKeyReturn(UBoxComponent* Cap,UPrimitiveComponent* Obstacle,
    const FVector& Hinge,double SignedStroke,double Shown,double Before,QScore::Load::FTravel& Travel)
{
    if(!Obstacle||!Obstacle->IsPhysicsCollisionEnabled()||!Cap->IsPhysicsCollisionEnabled()||
       Obstacle->GetCollisionResponseToComponent(Cap)!=ECR_Block||
       !(Shown>Travel.Position&&Before>Travel.Position&&Shown<=1.&&Travel.Position>=0.)||
       FMath::Abs(Shown-Before)>.00021)return;
    const FBodyInstance* Body=Obstacle->GetBodyInstance();
    const auto* Setup=Cap->GetBodySetup();
    if(!Body||!Body->IsValidBodyInstance()||!Setup)return;
    const FTransform Frame=Cap->GetComponentTransform();
    if(!Frame.GetScale3D().Equals(FVector::OneVector,1.e-6))return;
    // The thinnest part of the measured key is 4.7 mm. Check <= 1/4 stroke
    // at a time (about 2.6 mm at the front). The fitted top is much deeper.
    for(const auto& Cell:Setup->AggGeom.BoxElems)
    {
        const FVector Lever=Frame.TransformVector(Cell.Center);
        const FQuat Base=Frame.GetRotation()*Cell.Rotation.Quaternion();
        const FCollisionShape Box=FCollisionShape::MakeBox(.5*FVector(Cell.X,Cell.Y,Cell.Z));
        auto DepthAt=[&](double Position)
        {
            const FQuat Turn(Hinge,SignedStroke*(Position-Shown));
            const FVector Center=Frame.GetLocation()+Turn.RotateVector(Lever);
            FMTDResult Hit;
            return Body->OverlapTest(Center,(Turn*Base).GetNormalized(),Box,&Hit)?double(Hit.Distance):0.;
        };
        // 0.01 mm numerical allowance, in UE cm. A pre-existing overlap is
        // allowed to resolve. Return can never force the key further down.
        constexpr double Tolerance=.001;
        const double Destination=Travel.Position;
        const double Delta=Shown-Destination;
        const int Steps=Delta>.75?4:Delta>.5?3:Delta>.25?2:1;
        double Safe=Shown,Prior=-1.;
        for(int Step=1;Step<=Steps;++Step)
        {
            double Limit=Shown-Delta*double(Step)/Steps;
            const double Depth=DepthAt(Limit);
            if(Depth>Tolerance)
            {
                if(Prior<0.)Prior=DepthAt(Safe);
                const double Allow=FMath::Max(Prior,Tolerance);
                if(Depth>Allow)
                {
                    for(int Pass=0;Pass<12;++Pass)
                    {
                        const double Mid=.5*(Safe+Limit);
                        if(DepthAt(Mid)>Allow)Limit=Mid;
                        else Safe=Mid;
                    }
                    Travel.Position=FMath::Min(Before,Safe);
                    Travel.Rate=0.;
                    break;
                }
            }
            Prior=Depth;Safe=Limit;
        }
    }
}
// A sleeping anchor can outlive the motion of the key. Only discard it
// when *all* physical cap cells, padded by half a mm on every face,
// have lost the supported body's actual collision geometry. The old
// contact point alone is insufficient when a bar has tipped onto an edge.
static bool QilanKeySeatClear(UBoxComponent* Cap,UPrimitiveComponent* Obstacle)
{
    if(!Obstacle->IsPhysicsCollisionEnabled()||!Cap->IsPhysicsCollisionEnabled()||
       Obstacle->GetCollisionResponseToComponent(Cap)!=ECR_Block)return false;
    const FBodyInstance* Body=Obstacle->GetBodyInstance();
    const auto* Setup=Cap->GetBodySetup();
    if(!Body||!Body->IsValidBodyInstance()||!Setup)return false;
    const FTransform Frame=Cap->GetComponentTransform();
    if(!Frame.GetScale3D().Equals(FVector::OneVector,1.e-6))return false;
    bool Tested=false;
    for(const auto& Cell:Setup->AggGeom.BoxElems)
    {
        const FVector Center=Frame.GetLocation()+Frame.TransformVector(Cell.Center);
        const FQuat Orientation=(Frame.GetRotation()*Cell.Rotation.Quaternion()).GetNormalized();
        const FVector Half=.5*FVector(Cell.X,Cell.Y,Cell.Z)+FVector(.05,.05,.05);
        if(Body->OverlapTest(Center,Orientation,FCollisionShape::MakeBox(Half)))return false;
        Tested=true;
    }
    return Tested;
}
void FQilanScore::ContactTick(double Dt)
{
    ContactTime+=FMath::Clamp(Dt,.0,.25);
    if(!HaveContact&&!ActiveContacts&&!Watching)return;
    HaveContact=false;Watching=false;
    struct FKeySupports
    {
        int Count=0,Notes=0;
        FVector Pivots=FVector::ZeroVector;
        FVector Along=FVector::ZeroVector,Start=FVector::ZeroVector;
        TArray<QScore::KeyBed::FRailPoint,TInlineAllocator<4>> Rail;
        bool Aligned=true,Distributed=false;

        void AddKey(int Slot,const FVector& Origin,const FVector& Axis,double RestNcm=0.)
        {
            ++Notes;
            Pivots+=Origin;
            // The 88 modeled keys rotate around one horizontal line.
            // Other rigs, staggered pivots and non-note contacts keep
            // their established rule. All lengths below are world cm.
            if(Notes==1){Start=Origin;Along=Axis;}
            const FVector Offset=Origin-Start;
            if(!Along.Equals(Axis,1.e-8)||FMath::Abs(Axis.Z)>1.e-8||
                FVector::CrossProduct(Along,Offset).SizeSquared()>1.e-6)Aligned=false;
            Rail.Add(QScore::KeyBed::FRailPoint{Slot,FVector::DotProduct(Along,Origin),0.,RestNcm});
        }
        bool Eligible()const{return Aligned&&Notes>=3&&Notes==Count;}
        void Balance(const FVector& Center,double Kg=0.)
        {
            Distributed=QScore::KeyBed::Distribute(Rail.GetData(),Notes,Count,
                FVector::DotProduct(Along,Center));
            if(Distributed&&Notes==3)
                QScore::KeyBed::HoldThree(Rail.GetData(),Notes,FVector::DotProduct(Along,Center),Kg,
                    FVector::CrossProduct(Along,Center-Start).Z);
        }
        double Fraction(int Slot,double Projection,double Span2) const
        {
            return Distributed?QScore::KeyBed::PortionFor(Rail.GetData(),Notes,Slot):
                QScore::KeyBed::Share(Count,Notes,Projection,Span2);
        }
    };
    TMap<UPrimitiveComponent*,FKeySupports,TInlineSetAllocator<8>> Supports;
    TArray<UPrimitiveComponent*,TInlineAllocator<4>> NearReturns;
    TArray<UPrimitiveComponent*,TInlineAllocator<2>> Dislodged;
    for(auto& Pair:Contacts)
    {
        auto& P=Pair.Value;P.Strongest=0.;
        auto* Load=P.Load.Get();
        bool Valid=Load&&Load->IsSimulatingPhysics()&&Load->GetCollisionEnabled()!=ECollisionEnabled::NoCollision;
        if(Valid)
        {
            // Remember the bodies involved this tick, including an anchor
            // that is about to fail. No contact or weight survives by virtue
            // of this list. A body bridging a neighbouring note is included.
            if(Members[P.Index].Desk==QScore::Piano&&Members[P.Index].Slot<QScore::Soft)
                NearReturns.AddUnique(Load);
            const FVector K=P.Keybed->GetComponentTransform().TransformPosition(P.SurfacePoint);
            const FVector S=Load->GetComponentTransform().TransformPosition(P.ContactPoint);
            const FVector Delta=S-K;
            // Keep sleeping bodies. Awake sliders refresh both local anchors.
            const bool Settling=ContactTime-P.Landed<.126;
            Valid=Delta.SizeSquared2D()<1.44&&Delta.Z<(Settling?1.28:.38)&&Delta.Z>-.70;
            if(ContactTime-P.Seen>.108&&Load->IsAnyRigidBodyAwake()&&Delta.Z>.10)Valid=false;
            if(Valid&&!Settling&&P.Down&&!P.Struck&&!P.Intensity&&Delta.Z>.05&&
               ContactTime-P.Seen>.108&&!Load->IsAnyRigidBodyAwake())
            {
                const auto& Seat=Members[P.Index];
                if(Seat.Desk==QScore::Piano&&Seat.Slot<QScore::Soft&&Seat.Previous>=.99979f&&
                   Seat.Bearing.Position==1.&&Seat.Bearing.Rate==0.&&!Playing()&&!Demonstrating()&&
                   !Concert.Held(Seat.Desk,Seat.Slot)&&QilanKeySeatClear(P.Keybed,Load))
                {
                    Valid=false;
                    Dislodged.AddUnique(Load);
                }
            }
        }
        if(!Valid){P.Load.Reset();P.Down=false;continue;}
        auto& Support=Supports.FindOrAdd(Load);++Support.Count;Watching=true;
        const auto& Member=Members[P.Index];
        if(Member.Desk==QScore::Piano&&Member.Slot<QScore::Soft)
        {
            const bool Idle=!P.Down&&!P.Struck&&!P.Intensity&&Member.Previous<=0.f&&
                Member.Bearing.Position==0.&&Member.Bearing.Rate==0.&&!Playing()&&!Demonstrating();
            Support.AddKey(Member.Slot,P.Keybed->GetComponentLocation(),Member.Axis,Idle?P.Threshold:0.);
        }
    }
    // Resolve every anchor against the same pre-wake pose, once per load.
    for(auto* Released:Dislodged)Released->WakeRigidBody();
    // Resolve once per rigid load after every retained contact is known.
    for(auto& Entry:Supports)
        if(Entry.Value.Eligible())Entry.Value.Balance(Entry.Key->GetCenterOfMass(),
            Entry.Value.Notes==3?double(Entry.Key->GetMass()):0.);
    auto Sink=[this](const QScore::FMessage& E){Notice(E);};
    // Both supports have passed the anchor checks above. Evaluate the two
    // halves together so map iteration order cannot decide whether a wire rings.
    const auto WireLoad=[this,&Supports](FWeight& W,const FWeight* OtherHalf)
    {
        auto* Object=W.Load.Get();
        if(!Object)return false;
        const double Shares=OtherHalf&&OtherHalf->Load.Get()==Object?2.:1.;
        const int SupportCount=Supports.FindChecked(Object).Count;
        const double Force=QScore::Load::BearingN(Object->GetMass(),Shares,SupportCount);
        W.Down=QScore::Load::Push(Force,.026,W.Down);
        return W.Down&&ContactTime-W.Landed>=.085;
    };
    TArray<int> Occupied;
    const bool Manual=Playing()||Demonstrating();
    for(auto& Pair:Contacts)
    {
        auto& P=Pair.Value;auto& M=Members[P.Index];
        const bool Piano=M.Desk==QScore::Piano;
        auto* OtherHalf=P.Mate?Contacts.Find(P.Mate):nullptr;
        double PassiveTorque=0.;
        if(auto* Load=P.Load.Get();Load&&!OtherHalf)
        {
            const auto& Support=Supports.FindChecked(Load);
            if(Piano&&M.Slot<QScore::Soft)
            {
                // Static moment uses the COM projection, not the first vertex
                // of a contact manifold. Both vectors are in world cm.
                const FTransform Frame=P.Keybed->GetComponentTransform();
                const FVector Origin=Frame.GetLocation();
                const FVector Radius=Load->GetCenterOfMass()-Origin;
                const FVector Axis=Frame.TransformVectorNoScale(M.Rest.InverseTransformVectorNoScale(M.Axis));
                const FVector Span=Support.Pivots-2.*Origin;
                const double Portion=Support.Fraction(M.Slot,FVector::DotProduct(Radius,Span),Span.SizeSquared());
                PassiveTorque=QScore::KeyBed::AppliedNcm(M.Slot,P.Threshold,Load->GetMass(),
                    FVector::CrossProduct(Axis,Radius).Z,Portion);
                P.Down=QScore::KeyBed::Down(M.Slot,P.Threshold,PassiveTorque,P.Down);
            }
            else
            {
                const double Force=QScore::Load::BearingN(Load->GetMass(),P.Lever,Support.Count);
                P.Down=QScore::Load::Push(Force,Piano?P.Threshold:.026,P.Down);
            }
        }
        if(Piano)
        {
            const double Before=M.Bearing.Position;
            if(PassiveTorque>0.)
            {
                const double KeySweepRadians=FMath::Abs(double(M.Angle));
                const double ArcM=.01*KeySweepRadians*P.Keybed->GetScaledBoxExtent().Size();
                QScore::KeyBed::Advance(M.Bearing,Dt,P.Down,M.Slot,P.Threshold,PassiveTorque,ArcM,KeySweepRadians);
            }
            else M.Bearing.Step(Dt,P.Down);
            // Limit only an unloaded, freely returning key. A valid light
            // load must still be able to ride up with its supporting key.
            if(M.Slot<QScore::Soft&&Before>M.Bearing.Position&&!P.Load.IsValid()&&
               !P.Down&&!P.Struck&&!P.Intensity&&!Manual&&!Concert.Held(M.Desk,M.Slot)&&
               !NearReturns.IsEmpty()&&M.Travel.IsNearlyZero())
            {
                const FVector Hinge=P.Keybed->GetComponentTransform().TransformVectorNoScale(
                    M.Rest.InverseTransformVectorNoScale(M.Axis));
                for(auto* Obstacle:NearReturns)
                    QilanGuardKeyReturn(P.Keybed,Obstacle,Hinge,double(M.Angle),double(M.Previous),Before,M.Bearing);
            }
            if(M.Bearing.Position>0.||M.Bearing.Rate!=0.)Watching=true;
        }
        const bool Occupies=OtherHalf?(WireLoad(P,OtherHalf)||WireLoad(*OtherHalf,&P)):
            P.Down&&ContactTime-P.Landed>=.085;
        if(Occupies)
        {
            const bool TopHat=M.Desk==QScore::Kit&&M.Group==TEXT("ScoreKitM013");
            const int SupportedNote=TopHat?QScore::Hat:M.Slot;
            const bool Ride=M.Desk==QScore::Kit&&M.Slot==9;
            Occupied.AddUnique(128*M.Desk+SupportedNote);
            if(Ride)Occupied.AddUnique(128*M.Desk+10);
            const bool Held=Concert.Held(M.Desk,SupportedNote);
            // Up on a plucked string intentionally lets it ring. A weight
            // arriving after that Up must still damp the residual tail once.
            // The second contact can arrive after the played stick has
            // already left the surface. Stop that tail once as well.
            const bool Percussion=M.Desk==QScore::Bars||M.Desk==QScore::Kit;
            auto StopUnderWeight=[&](int Note,bool Pressed)
            {
                if((Manual&&Pressed)||((OtherHalf||Percussion)&&!Pressed&&Concert.Nodes[M.Desk][Note].Ringing))
                {
                    Concert.Stop(M.Desk,Note,Sink);
                    if(OtherHalf)Mechanics.DampenWire(M.Desk,Note);
                    if(!OtherHalf||InRoom())Post(3,M.Desk,Note);
                }
            };
            StopUnderWeight(SupportedNote,Held);
            if(Ride)StopUnderWeight(10,Concert.Held(M.Desk,10));
        }
        if(P.Intensity)
        {
            const int V=P.Intensity;P.Intensity=0;
            const int Tint=(M.Desk==QScore::Kit||M.Desk==QScore::Bars)?P.SkinTint:7;
            // This branch is reachable only outside manual and score playback.
            // Keep Notice for every message except a resolved plate's movement.
            const auto BodySink=[this,&P](const QScore::FMessage& E)
            {
                if(E.Op==QScore::ETouch::Strike&&E.Id==QScore::Kit&&Mechanics.SwayPlate(E.Slot,P.SwayDrive))
                {
                    RestTime=3.;return;
                }
                Notice(E);
            };
            if(!Manual&&!Concert.Held(M.Desk,P.Voice)&&Concert.Down(M.Desk,P.Voice,V,0,Tint,BodySink))
            {
                if(P.WirePeak>=0.)Mechanics.ShapePluck(M.Desk,P.Voice,P.WirePeak);
                P.Onset=ContactTime;P.Struck=true;P.Until=ContactTime+.093;
                ++PhysicalAttacks;++ActiveContacts;
                if(InRoom())Post(0,M.Desk,P.Voice,V,0,Tint);
            }
        }
        if(Piano&&M.Slot<QScore::Soft&&!Manual&&P.Down&&P.Struck)
            Mechanics.FollowPassiveKey(M.Slot,M.Bearing.Position);
        if(!P.Struck||ContactTime<P.Until)continue;
        if(Piano&&P.Down)continue;
        P.Struck=false;P.Cooldown=ContactTime+.122;
        --ActiveContacts;
        const bool Damped=!Piano&&Occupies;
        if(Damped)
        {
            Concert.Stop(M.Desk,P.Voice,Sink);
            if(OtherHalf)Mechanics.DampenWire(M.Desk,P.Voice);
        }
        else Concert.Up(M.Desk,P.Voice,Sink);
        if(InRoom())Post(Damped?3:1,M.Desk,P.Voice);
    }
    if(Occupied!=Obstructions)
    {
        Obstructions=MoveTemp(Occupied);
        Owner.NextSignal=0.f;
        if(!Obstructions.IsEmpty()&&Demonstrating())Flush();
    }
    if(!Watching)RestTime=FMath::Max(RestTime,.12);
}
