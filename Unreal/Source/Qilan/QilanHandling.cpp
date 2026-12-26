#include "QilanHandling.h"
#include "QilanFracture.h"
#include "QilanFabrics.h"
#include "QilanStudySeat.h"
#include "QilanGrip.h"
#include "QilanTartine.h"
#include "QilanGrill.h"
#include "QilanBakery.h"
#include "QilanDrinks.h"
#include "QilanHome.h"
#include "QilanPlumbing.h"
#include "QilanRain.h"
#include "QilanDew.h"
#include "QilanPortal.h"
#include "QilanIrrigation.h"
#include "QilanDesk.h"
#include "QilanFinder.h"
#include "QilanGT.h"
#include "QilanFeeder.h"
#include "QilanGalley.h"
#include "QilanEspresso.h"
#include "QilanIce.h"
#include "QilanJade.h"
#include "QilanRiver.h"
#include "QilanCue.h"
#include "QilanLamplight.h"
#include "QilanRally.h"
#include "QilanStride.h"
#include "QilanTaskOptics.h"
#include "QilanEnvelope.h"
#include "QilanGouache.h"
#include "QilanGranary.h"
#include "QilanReader.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/ConvexElem.h"
#include "Chaos/Convex.h"
#include "QilanClearance.h"
#include "QilanPawn.h"
#include "QilanGrid.h"
#include "QilanRemote.h"
#include "QilanSeatAV.h"
#include "QilanStorey.h"
#include "QilanLiftGuard.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "UnrealClient.h"
#include "QilanMilkProbe.inl"

FQilanHands::FQilanHands(AQilanPawn& Pawn):Owner(Pawn)
{
    Drinks=MakeShared<FQilanDrinks>(*this);
    Gouache=MakeShared<FQilanGouache>(*this);
    Granary=MakeShared<FQilanGranary>(*this);
    Reader=MakeShared<FQilanReader>(*this);
    Breakfast=MakeShared<FQilanTartine>(*this);
}

bool FQilanHands::IsStorageSealed(int32 Body)const
{
    return Gouache->Packed(Body) && (!Granary->Owns(Body) || Granary->Sealed());
}

bool AQilanPawn::DrinkDrain(const FVector& ImpactCm)const
{
    return Plumbing && Plumbing->Captures(ImpactCm);
}

namespace QHandling
{
    QClear::V Vec(const FVector& P){return {P.X,P.Y,P.Z};}
    FVector World(QClear::V P){return {P.x,P.y,P.z};}
    QClear::OBB Shape(const FTransform& M,const FVector& Half)
    {
        const auto Q=M.GetRotation();
        return {Vec(M.GetLocation()),Vec(Half),
                {Vec(Q.GetAxisX()),Vec(Q.GetAxisY()),Vec(Q.GetAxisZ())}};
    }
    QClear::OBB Shape(const UBoxComponent* B)
    {
        return Shape(B->GetComponentTransform(),B->GetScaledBoxExtent());
    }
    // Test a pair of fitted bodies directly. A world component sweep
    // excludes the moving actor, which also owns every other cup and tool.
    // false means no cooked hull was available, so retain the box fallback.
    bool SweepParts(UBoxComponent* Moving,UPrimitiveComponent* Fixed,FVector Origin,FVector Delta,
                    double Pad,QClear::Hit& Contact,bool TriangleMesh=false,QMilkProbe::FProbe* Milk=nullptr)
    {
        const double Distance=Delta.Size();
        if(Distance<1.e-6 || !Moving->GetComponentScale().Equals(FVector::OneVector,.00001))return false;
        UBodySetup* Setup=Moving->GetBodySetup();
        if(!Setup || Setup->AggGeom.ConvexElems.IsEmpty())return false;
        const FQuat Q=Moving->GetComponentQuat();
        const FVector End=Origin+Delta*((Distance+Pad)/Distance);
        FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanParts),TriangleMesh);
        const auto* Articulated=Cast<UQilanEnvelope>(Moving);
        int32 Part=0;
        for(const FKConvexElem& Cell:Setup->AggGeom.ConvexElems)
        {
            const auto& Convex=Cell.GetChaosConvexMesh();
            if(!Convex)return false;
            FHitResult R;
            const auto& Local=Articulated?Articulated->CellPose(Part++):FTransform::Identity;
            const auto Offset=Q.RotateVector(Local.GetLocation());
            if(!Fixed->SweepComponent(R,Origin+Offset,End+Offset,Q*Local.GetRotation(),*Convex.GetReference(),ECC_PhysicsBody,
                   Params,FCollisionResponseParams::DefaultResponseParam,
                   FCollisionObjectQueryParams::DefaultObjectQueryParam))continue;
            // A contact already at rest cannot prevent withdrawal.
            if(FVector::DotProduct(Delta,R.Normal)>=-1.e-7)continue;
            const double Time=FMath::Max(0.,(double(R.Time)*(Distance+Pad)-Pad)/Distance);
            if(Time<Contact.t){
                Contact={Time,Vec(R.Normal),true};
                if(Milk)Milk->Record(TriangleMesh?TEXT("mesh-cells"):TEXT("body-cells"),
                    Contact,Fixed,nullptr,Part-1,R.FaceIndex);
            }
        }
        return true;
    }
    double Smooth(double T){return T*T*(3.-2.*T);}
    FVector Point(const TSharedPtr<FJsonValue>& V,double K=100.)
    {
        const auto& A=V->AsArray();
        return FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber())*K;
    }
    // Ray vs. a closed convex box in its own axes. Ignore the box enclosing
    // the eye (some still-camera marks start just inside a walk collider).
    double Trace(const FTransform& Pose,FVector E,const FVector& D,FVector Half)
    {
        double Lo=0.,Hi=1210.;
        FVector P=Pose.InverseTransformPosition(E);
        FVector R=Pose.InverseTransformVectorNoScale(D);
        for(int32 I=0;I<3;++I)
        {
            if(FMath::Abs(R[I])<1.e-8)
            {
                if(FMath::Abs(P[I])>Half[I])return 1.e6;
                continue;
            }
            const double A=(-Half[I]-P[I])/R[I],B=(Half[I]-P[I])/R[I];
            Lo=FMath::Max(Lo,FMath::Min(A,B));Hi=FMath::Min(Hi,FMath::Max(A,B));
            if(Hi<Lo)return 1.e6;
        }
        return Lo>1.?Lo:1.e6;
    }
    // Project only the narrow segments of a non-vertical lid into walking space.
    // The observer is a vertical capsule. A pitched lid is not a vertical panel.
    double HeadClearance(const FTransform& T,const FVector& H,const FVector& P,double Foot)
    {
        const FVector D=P-T.GetLocation();
        const auto Q=T.GetRotation();
        const FVector E=Q.GetAxisX().GetAbs()*H.X+Q.GetAxisY().GetAbs()*H.Y+Q.GetAxisZ().GetAbs()*H.Z;
        if(T.GetLocation().Z+E.Z<Foot+14. || T.GetLocation().Z-E.Z>Foot+174.)return 1.e8;
        return FMath::Square(FMath::Max(0.,FMath::Abs(D.X)-E.X))+FMath::Square(FMath::Max(0.,FMath::Abs(D.Y)-E.Y));
    }
    bool BodyBarrier(const FTransform& T,const FVector& H,const FVector& From,const FVector& To,double Foot)
    {
        const double After=HeadClearance(T,H,To,Foot);
        return After<17.2*17.2 && After<HeadClearance(T,H,From,Foot);
    }
    double Offset2(const FTransform& Pose,const FVector& Point,const FVector& Half)
    {
        const FVector Diff=Pose.InverseTransformPosition(Point).GetAbs()-Half;
        return FMath::Square(FMath::Max(0.,Diff.X))+FMath::Square(FMath::Max(0.,Diff.Y));
    }
}

FTransform FQilanHands::FJoinery::Turn(double Time) const
{
    const double Alpha=QHandling::Smooth(Time);
    const FQuat Q(Axis,FMath::DegreesToRadians(Alpha*Angle));
    return FTransform(Q,Pivot-Q.RotateVector(Pivot)+Slide*Alpha);
}
FTransform FQilanHands::FJoinery::Pose(double Time) const
{
    return FTransform(FRotator(0,Yaw,0),Center)*Turn(Time);
}
UBoxComponent* FQilanHands::Box(const FVector& Half,const FTransform& Transform,bool Moves,bool Rigid,const TArray<TArray<FVector>>* Cells)
{
    UBoxComponent* C=(Cells && Cells->Num()>0)?NewObject<UQilanEnvelope>(Owner.Site):NewObject<UBoxComponent>(Owner.Site);
    Owner.Site->AddInstanceComponent(C);
    C->SetMobility(Moves?EComponentMobility::Movable:EComponentMobility::Static);
    C->SetupAttachment(Owner.Site->GetRootComponent());
    C->SetRelativeTransform(Transform);
    C->InitBoxExtent(Half.ComponentMax(FVector(.13)));
    if(Cells && Cells->Num()>0)CastChecked<UQilanEnvelope>(C)->Install(*Cells);
    C->SetCanEverAffectNavigation(false);
    C->SetGenerateOverlapEvents(false);
    C->SetHiddenInGame(true);
    C->SetVisibility(false);
    C->SetCollisionEnabled(Moves?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::PhysicsOnly);
    C->SetCollisionObjectType(Rigid?ECC_PhysicsBody:Moves?ECC_WorldDynamic:ECC_WorldStatic);
    C->SetCollisionResponseToAllChannels(ECR_Ignore);
    C->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
    if(Rigid)
    {
        C->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
        C->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
        // Low-mass compound objects often balance on a narrow foot. Resolve
        // the contacts and friction before integrating the next substep.
        // Leave fixed scenery, joints, the lift and sleep thresholds alone.
        if(auto* Body=C->GetBodyInstance())
        {
            Body->SetOverrideIterationCounts(true);
            Body->SetPositionSolverIterationCount(24);
            Body->SetVelocitySolverIterationCount(8);
        }
        C->SetUseCCD(true);
    }
    C->SetPhysMaterialOverride(Finish(Rigid?6:Moves?1:0));
    C->RegisterComponent();
    Colliders.Add(C);
    return C;
}

void FQilanHands::Add(UPrimitiveComponent* Object,const TSharedPtr<FJsonObject>& Data)
{
    using namespace QHandling;
    if(Owner.Finder && Data->HasField(TEXT("draught")) && Owner.Finder->Part(Object,Data->GetStringField(TEXT("draught"))))return;
    if(Gouache->Add(Object,Data))return;
    if(Granary->Add(Object,Data))return;
    if(Data->HasField(TEXT("dialHand")))
    {
        const auto& A=Data->GetArrayField(TEXT("dialHand"));
        if(A.Num()!=4)return;
        auto& H=DialHands.AddDefaulted_GetRef();
        H.Body=A[0]->AsString();
        H.Slot=int32(A[1]->AsNumber());
        H.Pin=Point(A[2]);
        H.Axis=Point(A[3],1.).GetSafeNormal();
        H.Blade=Object;
        return;
    }
    if(Data->HasField(TEXT("draught"))){Drinks->AddArt(Object,Data->GetStringField(TEXT("draught")));return;}
    if(Data->HasField(TEXT("joint")))
    {
        const auto& A=Data->GetArrayField(TEXT("joint"));
        const FString Key=A[0]->AsString();
        FJoinery* Found=Joints.FindByPredicate([&](const FJoinery& V){return V.ID==Key;});
        if(!Found)
        {
            auto& J=Joints.AddDefaulted_GetRef();
            J.ID=Key;J.Pivot=Point(A[1]);J.Angle=A[2]->AsNumber();J.Slide=Point(A[3]);
            J.Center=Point(A[4]);J.Half=Point(A[5],50.);J.Yaw=A[6]->AsNumber();J.Track=A[7]->AsString();
            if(A.Num()>=9)
            {
                const FVector Axis=Point(A[8],1.).GetSafeNormal();
                if(!Axis.IsNearlyZero())J.Axis=Axis;
            }
            const FTransform Home=J.Pose(0.);
            J.Proxy=Box(J.Half,Home,true);
            // A hood has a hollow shell. Each blade retains its own tangent,
            // so the moving collider never fills the food space inside it.
            if(A.Num()>=10)
            {
                for(const auto& Row:A[9]->AsArray())
                {
                    const auto& Cell=Row->AsArray();
                    if(Cell.Num()!=3)continue;
                    auto& Segment=J.Tray.AddDefaulted_GetRef();
                    Segment.Role=4;
                    Segment.Center=Home.InverseTransformPosition(Point(Cell[0]));
                    Segment.Half=Point(Cell[1],50.);
                    const FQuat Normal(J.Axis,FMath::DegreesToRadians(Cell[2]->AsNumber()));
                    Segment.LocalOrientation=Home.InverseTransformRotation(Normal);
                    Segment.Panel=Box(Segment.Half,Segment.At(Home),true);
                }
                UE_LOG(LogTemp,Display,TEXT("QILAN_HINGE %s segments=%d"),*J.ID,J.Tray.Num());
            }
            Found=&J;
        }
        Found->Parts.Add(Object);
        return;
    }
    const auto& A=Data->GetArrayField(TEXT("body"));
    const FString Key=A[0]->AsString();
    FRigid* Item=Items.FindByPredicate([&](const FRigid& V){return V.ID==Key;});
    if(!Item)
    {
        Item=&Items.AddDefaulted_GetRef();
        Item->ID=Key;Item->Kg=A[1]->AsNumber();Item->Half=Point(A[2]);Item->Volume=A[3]->AsNumber();
        Item->Home=Object->GetComponentTransform();
        if(A.Num()>4&&A[4]->AsString()==TEXT("kiln"))Item->Home.SetScale3D(FVector::OneVector);
        // The visible origin is not the centre of the oriented physics box.
        if(A.Num()>5)Item->Home=FTransform(Point(A[5]))*Item->Home;
        if(A.Num()>6)Item->MassShift=Point(A[6]);
        if(Data->HasField(TEXT("shelfSpace")))
        {
            const auto& Space=Data->GetArrayField(TEXT("shelfSpace"));
            if(Space.Num()==3)Item->ShelfSpace=FVector(Space[0]->AsNumber(),Space[1]->AsNumber(),Space[2]->AsNumber())*100.;
        }
        if(Data->HasField(TEXT("homeLift")))
        {
            const double Metres=Data->GetNumberField(TEXT("homeLift"));
            if(Metres>.001 && Metres<=.15)Item->HomeLift=Metres*100.;
        }
        TArray<TArray<FVector>> Cells;
        if(A.Num()>7)
        {
            for(const auto& Cell:A[7]->AsArray())
            {
                auto& Points=Cells.AddDefaulted_GetRef();
                for(const auto& Vertex:Cell->AsArray())Points.Add(Point(Vertex));
            }
        }
        Item->Shape=Box(Item->Half,Item->Home,true,true,&Cells);
        // Dry bearing surfaces and spin by item. The pastry bears on its
        // porcelain plate. Loose sample blocks rest on paper backing.
        const auto Bearing=[&](int32 Material,float Spin)
        { Item->FinishId=Material;Item->DrySpin=Spin; };
        if(Key==TEXT("Skipper1") || Key==TEXT("Skipper2") ||
                Key==TEXT("Skipper3"))Bearing(0,1.290f);
        else if(Key==TEXT("KitchenSponge") || Key==TEXT("VanityHandTowel"))Bearing(7,2.610f);
        else if(Key.StartsWith(TEXT("EmberFillet")))Bearing(12,2.510f);
        else if(Key==TEXT("BakePan"))Bearing(6,1.710f);
        else if(Key.StartsWith(TEXT("Bake")))Bearing(15,2.770f);
        else if(Key.StartsWith(TEXT("EmberSkewer")))Bearing(14,2.280f);
        else if(Key==TEXT("FloatBoard"))Bearing(10,2.370f);
        else if(Key==TEXT("SalonSpectacles"))Bearing(11,1.980f);
        else if(Key==TEXT("SalonTeapot"))Bearing(6,1.600f);
        else if(Key==TEXT("SalonTeaCup") || Key==TEXT("SalonSpareCup") ||
                Key==TEXT("KitchenTeaCup") ||
                Key==TEXT("SalonReadingCup") || Key==TEXT("SalonEndCup") ||
                Key==TEXT("SuiteMug") || Key==TEXT("GuestTea") ||
                Key==TEXT("DiningCoffeeEast") || Key==TEXT("DiningCoffeeWest") ||
                Key==TEXT("DiningTea") || Key==TEXT("NookTea"))Bearing(8,1.380f);
        else if(Key==TEXT("DiningGlassEast") || Key==TEXT("DiningGlassWest") ||
                Key==TEXT("KitchenGlass"))Bearing(8,1.020f);
        else if(Key==TEXT("KitchenPitcher"))Bearing(2,1.140f);
        else if(Key==TEXT("DiningMilk"))Bearing(8,1.350f);
        else if(Key==TEXT("SalonRemote") || Key==TEXT("StudyKeyboard"))Bearing(2,1.780f);
        else if(Key==TEXT("SalonMonograph") || Key==TEXT("GuestBook") ||
                Key==TEXT("SalonDiary"))Bearing(13,2.340f);
        else if(Key==TEXT("DiningBerries") || Key==TEXT("DiningCroissant") ||
                Key==TEXT("VanityJewels"))Bearing(6,1.960f);
        else if(Key==TEXT("DiningOrange") || Key==TEXT("DiningBerryJam") ||
                Key==TEXT("KitchenOlive") || Key==TEXT("KitchenLiquid") ||
                Key==TEXT("VanityWash") || Key==TEXT("VanitySerum") ||
                Key==TEXT("ElderWash"))Bearing(9,1.170f);
        else if(Key==TEXT("DiningJamLid"))Bearing(2,.950f);
        else if(Key==TEXT("DiningForkWest") || Key==TEXT("DiningForkSouth") ||
                Key==TEXT("DiningKnifeEast") || Key==TEXT("DiningKnifeWest") ||
                Key==TEXT("DiningSpoonEast") || Key==TEXT("DiningSpoonWest") ||
                Key==TEXT("KitchenKnife"))Bearing(2,1.780f);
        else if(Key==TEXT("KitchenKettle") || Key==TEXT("KitchenTamper") || Key==TEXT("CaddyPan"))Bearing(2,1.400f);
        else if(Key==TEXT("CaddySpoon"))Bearing(1,1.690f);
        else if(Key==TEXT("CaddyTongs") || Key==TEXT("CaddyTurner"))Bearing(2,1.780f);
        else if(Key==TEXT("CaddyBowl") || Key==TEXT("CaddyPlate"))Bearing(8,1.380f);
        else if(Key==TEXT("GalleyTumbler") || Key==TEXT("RackTumbler"))Bearing(8,1.020f);
        else if(Key==TEXT("KitchenSpice") || Key==TEXT("VanityCotton") ||
                Key==TEXT("VanityCup"))Bearing(6,1.580f);
        else if(Key==TEXT("KitchenHandWash") || Key==TEXT("VanityCream") ||
                Key==TEXT("PowderWash"))Bearing(11,1.510f);
        else if(Key==TEXT("KitchenLemon"))Bearing(14,2.140f);
        else if(Key==TEXT("NookPaintbox"))Bearing(2,1.830f);
        else if(Key==TEXT("NookPencil") || Key==TEXT("NookWoodBrush") ||
                Key==TEXT("NookBlueBrush"))Bearing(1,.960f);
        else if(Key==TEXT("VanityComb"))Bearing(1,1.830f);
        else if(Key==TEXT("SuiteSpeaker") || Key==TEXT("StudyCamera"))Bearing(10,2.020f);
        else if(Key==TEXT("StudyMouse"))Bearing(6,1.650f);
        else if(Key==TEXT("StudyArchitectRule") || Key==TEXT("StudyBowCompass"))Bearing(2,1.690f);
        else if(Key==TEXT("StudyClutchPencil"))Bearing(2,.890f);
        else if(Key==TEXT("StudyChip1") || Key==TEXT("StudyChip2") ||
                Key==TEXT("StudyChip3") || Key==TEXT("StudyChip4") ||
                Key==TEXT("StudyChip5") || Key==TEXT("StudyChip6"))Bearing(15,2.110f);
        else if(Key==TEXT("VanitySoap") || Key==TEXT("FamilySoap"))Bearing(12,1.800f);
        else if(Key==TEXT("SalonGamepad") || Key==TEXT("SalonGamepadGuest"))Bearing(11,1.840f);
        if(Data->HasField(TEXT("bearing")))
        {
            // Optional dry surface family and independently measured angular damping.
            const auto& Pair=Data->GetArrayField(TEXT("bearing"));
            if(Pair.Num()==2)
            {
                const double Family=Pair[0]->AsNumber(),Spin=Pair[1]->AsNumber();
                if(Family>=0. && Family<UE_ARRAY_COUNT(Materials) && Spin>=0. && Spin<=8.)
                    Bearing(int32(Family),float(Spin));
            }
        }
        Item->Shape->SetPhysMaterialOverride(Finish(Item->FinishId));
        if(Data->HasField(TEXT("pad")))Drinks->AddPad(Items.Num()-1,Data);
        if(Data->HasField(TEXT("soapPump")))Drinks->AddPump(Items.Num()-1,Data,A.Num()>5?Point(A[5]):FVector::ZeroVector);
        if(Data->HasField(TEXT("vessel")))Drinks->Add(Items.Num()-1,Data,A.Num()>5?Point(A[5]):FVector::ZeroVector);
    }
    // A cup's liquid and glaze, and metal and fabric sections on a speaker
    // all follow a single body. Never scale the source vertices at pickup.
    Object->AttachToComponent(Item->Shape.Get(),FAttachmentTransformRules::KeepWorldTransform);
    Item->Coatings.Add(Object);
}
void FQilanHands::Setup(const TSharedPtr<FJsonObject>& World)
{
    // Append a third tea bowl without moving the two in the salon or
    // reindexing any packed body. Share porcelain only. The collision shell,
    // liquid, tea leaves, temperature and reset transform are independent.
    if(World && World->HasField(TEXT("meshes")) &&
       !Items.ContainsByPredicate([](const FRigid& V){return V.ID==TEXT("KitchenTeaCup");}))
    {
        const auto* Bowl=Items.FindByPredicate([](const FRigid& V){return V.ID==TEXT("SalonSpareCup");});
        auto* Source=Bowl && !Bowl->Coatings.IsEmpty()?Cast<UStaticMeshComponent>(Bowl->Coatings[0].Get()):nullptr;
        if(Source && Source->GetStaticMesh())for(const auto& Entry:World->GetArrayField(TEXT("meshes")))
        {
            const auto& Record=Entry->AsObject();
            if(!Record || !Record->HasField(TEXT("body")) || !Record->HasField(TEXT("vessel")))continue;
            const auto& Body=Record->GetArrayField(TEXT("body"));
            if(Body.IsEmpty() || Body[0]->AsString()!=TEXT("SalonSpareCup"))continue;
            auto Copy=Body;
            Copy[0]=MakeShared<FJsonValueString>(TEXT("KitchenTeaCup"));
            auto Data=MakeShared<FJsonObject>();
            Data->SetArrayField(TEXT("body"),MoveTemp(Copy));
            Data->SetArrayField(TEXT("vessel"),Record->GetArrayField(TEXT("vessel")));
            auto* Cup=NewObject<UStaticMeshComponent>(Owner.Site);
            Owner.Site->AddInstanceComponent(Cup);
            Cup->SetMobility(EComponentMobility::Movable);
            Cup->SetupAttachment(Owner.Site->GetRootComponent());
            Cup->SetRelativeLocation(FVector(3015.65,909.35,94.17));
            Cup->SetStaticMesh(Source->GetStaticMesh());
            for(int32 I=0;I<Source->GetNumMaterials();++I)Cup->SetMaterial(I,Source->GetMaterial(I));
            Cup->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Cup->SetGenerateOverlapEvents(false);
            Cup->SetCanEverAffectNavigation(false);
            Cup->RegisterComponent();
            Add(Cup,Data);
            break;
        }
    }
    // The packed soap tray has three silicone strips on the walnut bed.
    // Bring legacy pad origins up to their measured 962.745 mm crowns.
    // Keep the collision, mesh and the reset pose aligned before activation.
    for(auto& V:Items)if(V.ID==TEXT("KitchenSponge") && V.Shape.IsValid())
    {
        FVector P=V.Home.GetLocation();
        const double Seat=96.2745+V.Half.Z+.008;
        if(P.Z<Seat-.001 && P.Z>Seat-.22)
        {
            P.Z=Seat;
            V.Home.SetLocation(P);
            V.Shape->SetWorldTransform(V.Home,false,nullptr,ETeleportType::TeleportPhysics);
        }
    }
    if(Owner.Galley)Owner.Galley->LoadRack(World);
    AttachDials();
    if(Owner.Finder)Owner.Finder->Attach();
    Drinks->Setup(World);
    Granary->Setup();
    Breakfast->Setup(World);
    Gouache->Setup();
    Grill=MakeShared<FQilanGrill>(*this);
    Grill->Setup(World);
    int32 TrayCount=0,Members=0;
    if(World->HasField(TEXT("drawers")))
    {
        const auto& Guides=World->GetObjectField(TEXT("drawers"));
        for(auto& J:Joints)
        {
            if(!Guides->HasField(J.ID))continue;
            ++TrayCount;
            for(const auto& Row:Guides->GetArrayField(J.ID))
            {
                const auto& Cells=Row->AsArray();
                auto& B=J.Tray.AddDefaulted_GetRef();
                B.Role=int32(Cells[0]->AsNumber());B.Center=QHandling::Point(Cells[1]);
                B.Half=QHandling::Point(Cells[2],50.);
                B.Panel=Box(B.Half,B.At(J.Pose(0.)),true);
                ++Members;
            }
        }
    }
    // Resolve the shelf at the authored pose. This makes the reset origin
    // move with a half-open drawer without hard-coding any cabinet names.
    for(auto& Item:Items)
    {
        if(!Item.Shape.IsValid() || (!Item.ID.StartsWith(TEXT("Caddy")) && Item.ID!=TEXT("GalleyTumbler")))continue;
        const auto* Profile=Cast<UQilanEnvelope>(Item.Shape.Get());
        const FVector Sole=Profile?Profile->Sole():Item.Home.GetLocation()-FVector(0.,0.,Item.Half.Z);
        Item.HomeTray=Joints.IndexOfByPredicate([&](const FJoinery& J)
        {
            if(!FMath::IsNearlyZero(J.Angle) || J.Slide.IsNearlyZero())return false;
            return J.Tray.ContainsByPredicate([&](const FTrayMember& B)
            {
                if(B.Role!=0)return false;
                const FVector P=B.At(J.Pose(0.)).InverseTransformPosition(Sole);
                return FMath::Abs(P.X)<B.Half.X && FMath::Abs(P.Y)<B.Half.Y && FMath::Abs(P.Z-B.Half.Z)<.125;
            });
        });
        if(Item.HomeTray<0)UE_LOG(LogTemp,Warning,TEXT("QILAN_CADDY no home shelf for %s"),*Item.ID);
    }
    Bakery=MakeShared<FQilanBakery>(*this);
    Bakery->Setup();
    UE_LOG(LogTemp,Display,TEXT("QILAN_DRAWERS %d trays %d individual supports"),TrayCount,Members);
    if(!Items.IsEmpty())
    {
        int32 Slot=-1;
        for(const auto& B:Owner.Solids)
        {
            if(Owner.WalkOnly.Contains(++Slot))continue;
            const FRotator R(0,FMath::RadiansToDegrees(FMath::Atan2(B.S,B.C)),0);
            auto* FixedShape=Box(B.Half,FTransform(R,B.Center),false);
            if(B.Half.IsZero() && B.Center.Z==-4096.)FixedShape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        for(const auto& B:Owner.BathSupports)
            Box(B.Half,FTransform(FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(B.S,B.C)),0),B.Center),false);
        BearingFinish.Reset();
        if(World->HasField(TEXT("floorFit")))
        {
            const auto& Floor=World->GetObjectField(TEXT("floorFit"));
            if(Floor->HasField(TEXT("finish")))
            {
                for(const auto& Group:Floor->GetArrayField(TEXT("finish")))
                {
                    const auto& Indices=Group->AsArray();
                    if(Indices.Num()<2)continue;
                    const int32 Style=int32(Indices[0]->AsNumber());
                    if(Style<=0 || Style>=8)continue;
                    for(int32 J=1;J<Indices.Num();++J)BearingFinish.Add(int32(Indices[J]->AsNumber()),Style);
                }
            }
        }
        int32 Surface=0;
        for(const auto& B:Owner.HandSupports)
        {
            auto* C=Box(B.Half,FTransform(FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(B.S,B.C)),0),B.Center),false);
            if(const auto* Style=BearingFinish.Find(Surface))C->SetPhysMaterialOverride(Finish(*Style));
            ++Surface;
        }
        // Terrain below the lawn. Leave the basement and the two basins open.
        if(!World->HasField(TEXT("floorFit")))
            Box(FVector(654.,361.,3.),FTransform(FVector(1745.,1391.,-13.6)),false);
        for(const auto& Door:Owner.Sliders)
        {
            const double H=(Door.Height-6.7)*.5;
            const FTransform Base=FTransform(FVector(0,0,H+1.2))*Door.Closed;
            PocketBoxes.Add(Box(FVector(Door.HalfWidth-4.95,3.051,H),Base,true));
        }
        if(World->HasField(TEXT("staticFit")))LoadContacts(World);
        auto* H=NewObject<UPhysicsHandleComponent>(&Owner);
        Owner.AddInstanceComponent(H);
        H->RegisterComponent();
        H->SetInterpolationSpeed(19.f);
        Hand=H;
        auto PanelAt=[&](FVector Offset,FVector Half,double Slide=0.,int32 Stop=INDEX_NONE)
        {
            FCarHull& H0=Hull.AddDefaulted_GetRef();
            H0.Panel=Box(Half,FTransform(Offset+FVector(0.,0.,Stop<0?0.:QLift::Deck[Stop])),true);
            H0.Offset=Offset;H0.Slide=Slide;H0.Stop=Stop;
        };
        if(!Owner.CarParts.IsEmpty())
        {
            PanelAt({2017.5,414.8,-1.45},{60.,84.,1.45});
            // The moving sill meets the fixed landing support at y=507.6.
            PanelAt({2017.5,503.15,-1.45},{54.,4.45,1.45});
            PanelAt({2017.5,336.,114.},{60.,1.8,114.});
            PanelAt({2017.5,347.5,89.2},{42.4,1.84,1.84});
            PanelAt({2017.5,410.45,236.7},{59.,78.45,1.4});
            PanelAt({2074.35,462.1,123.8},{1.30,11.05,55.7});
            for(int32 Side:{-1,1})
            {
                PanelAt({2017.5+60.2*Side,416.,114.},{2.3,84.,114.});
                PanelAt({2017.5+51.6*Side,493.4,115.},{10.55,4.50,115.});
                const auto Rail=[&](QLiftGuard::Rail Profile,int32 Stop)
                {
                    PanelAt({QLiftGuard::Axis+Side*Profile.X,Profile.Y,QLiftGuard::CenterZ},
                        {Profile.HalfX,Profile.HalfY,QLiftGuard::HalfZ},Side*Profile.Travel,Stop);
                };
                Rail(QLiftGuard::FastCab,INDEX_NONE);
                Rail(QLiftGuard::SlowCab,INDEX_NONE);
                for(int32 Stop=0;Stop<QLift::StopCount;++Stop)
                {
                    // The 17 mm return closes the sliver between the EPDM
                    // seal (411 mm) and the existing stone proxy (428 mm).
                    Box({.85,4.475,115.},FTransform(FVector(QLiftGuard::Axis+Side*41.95,
                        523.975,QLift::Deck[Stop]+115.)),false);
                    Rail(QLiftGuard::LandingLeaf,Stop);
                }
            }
        }
    }
    int32 Cells=0,FitCount=0;
    for(const auto& V:Items)
        if(const auto* P=Cast<UQilanEnvelope>(V.Shape.Get())){Cells+=P->CellCount();++FitCount;}
    UE_LOG(LogTemp,Display,TEXT("QILAN_FITTED bodies=%d cells=%d"),FitCount,Cells);
    SetupDrops();
    if(!TestingDrops&&World->HasField(TEXT("fractureStock")))
    {
        Fracture=MakeShared<FQilanFracture>(*this);
        if(!Fracture->Setup(World))
        {
            Fracture.Reset();
            UE_LOG(LogTemp,Error,TEXT("QILAN_FRAGILE invalid packet"));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_HANDS joints=%d bodies=%d hull=%d"),Joints.Num(),Items.Num(),Hull.Num());
}

// Resolve markers with the same lens, reach, occluders, selector and
// milliframe quantisation as a real pointer. A point alone never grabs a
// remote object. Press still performs a fresh trace on the current frame.
void FQilanHands::LocateObjects()
{
    Markers.Reset();
    if((Owner.Office && Owner.Office->Captured()>=0) || (Owner.Cloth && Owner.Cloth->Clasped()>=0) || (Owner.Utilities && Owner.Utilities->Captured()>=0))return;
    if(!Mode || !Finding || Holding>=0)return;
    const auto* Client=Owner.GetWorld()->GetGameViewport();
    const FIntPoint Size=Client && Client->Viewport?Client->Viewport->GetSizeXY():FIntPoint(16,9);
    const double Tan=FMath::Tan(FMath::DegreesToRadians(Owner.Lens->FieldOfView*.5));
    if(Tan<.001 || Size.X<1 || Size.Y<1)return;
    const FTransform Lens=Owner.Lens->GetComponentTransform();
    const auto Save=Pointer;
    int32 Samples=0;
    for(int32 I=0;I<Items.Num() && Samples<42;++I){
        const FRigid& V=Items[I];
        if(V.Broken||!V.Shape.IsValid())continue;
        if(Owner.Jade && Owner.Jade->Locks(I))continue;
        const auto Body=V.Shape->GetComponentTransform();
        const auto Center=Lens.InverseTransformPositionNoScale(Body.GetLocation());
        if(Center.X<3. || Center.SizeSquared()>FMath::Square(280.+V.Half.Size()))continue;
        const double Span=Center.X*Tan;
        if(FMath::Abs(Center.Y)>Span+V.Half.Size() ||
           FMath::Abs(Center.Z)>Span*Size.Y/Size.X+V.Half.Size())continue;
        const FVector Radius=V.Half;
        // From the island, the inverted glass can cover the sponge's
        // centre and top. Project one point on its visible upper corner.
        // The ordinary line-of-sight test still chooses the nearest body.
        const FVector Upper=V.ID==TEXT("KitchenSponge")
            ?FVector(-.20*Radius.X,-.76*Radius.Y,.77*Radius.Z):FVector(0.,0.,Radius.Z*.48);
        const FVector Points[]={FVector::ZeroVector,Upper,
            FVector(0.,0.,-Radius.Z*.43),FVector(Radius.X*.42,0.,0.),FVector(0.,-Radius.Y*.43,0.)};
        for(const FVector& Sample:Points){
            const FVector P=Lens.InverseTransformPositionNoScale(Body.TransformPositionNoScale(Sample));
            if(P.X<2.)continue;
            const int32 X=FMath::RoundToInt(500.+500.*P.Y/(Tan*P.X));
            const int32 Y=FMath::RoundToInt(500.-500.*P.Z*Size.X/(Tan*P.X*Size.Y));
            if(X<9||Y<9||X>991||Y>991)continue;
            Pointer=FVector2D(.001*X,.001*Y);
            ++Samples;
            Select();
            if(Picked!=I || Button!=-4)continue;
            if(!Markers.IsEmpty())Markers+=TEXT(",");
            Markers+=FString::Printf(TEXT("[\"%s\",%d,%d]"),*V.ID,X,Y);
            break;
        }
    }
    Pointer=Save;
    Select();
}

bool FQilanHands::LiftBeam(double Height) const
{
    const auto Gate=QLiftGuard::Beam(Height);
    for(int32 I=0;I<Items.Num();++I)
    {
        if(Items[I].Broken)continue;
        const auto* Rigid=Items[I].Shape.Get();
        if(!Rigid)continue;
        const auto Center=QHandling::Vec(Rigid->GetComponentLocation());
        if(I==Holding && QLiftGuard::ReachesThrough(Gate,QHandling::Vec(Owner.GetActorLocation()),Center))return true;
        const auto Half=QHandling::Vec(Rigid->GetScaledBoxExtent());
        if((Center-Gate.c).sq()>2.*(Gate.half.sq()+Half.sq())+1.)continue;
        if(QLiftGuard::BreaksBeam(Gate,QHandling::Shape(Rigid)))return true;
    }
    return false;
}
bool FQilanHands::BehindLiftDoor(const FVector& Eye,const FVector& Ray,double Reach) const
{
    if(Hull.IsEmpty())return false;
    const FVector Middle=Eye+Ray*(Reach*.5);
    if(FMath::Abs(Middle.X-QLiftGuard::Axis)>Reach*.5+68. ||
       FMath::Abs(Middle.Y-508.7)>Reach*.5+11.1)return false;
    for(const auto& H:Hull)
    {
        const auto* PanelShape=H.Panel.Get();
        if(!PanelShape || H.Slide==0.)continue;
        if(QHandling::Trace(PanelShape->GetComponentTransform(),Eye,Ray,PanelShape->GetScaledBoxExtent())+.05<Reach)return true;
    }
    return false;
}
void FQilanHands::Select()
{
    const auto* Client=Owner.GetWorld()->GetGameViewport();
    const auto Size=Client && Client->Viewport?Client->Viewport->GetSizeXY():FIntPoint(16,9);
    const double Fov=Owner.Lens->FieldOfView*.5;
    const double F=FMath::Tan(FMath::DegreesToRadians(Fov));
    const double Aspect=Size.X>0&&Size.Y>0?double(Size.Y)/double(Size.X):9./16.;
    Direction=Owner.Lens->GetComponentQuat().RotateVector(
        FVector(1.,(2.*Pointer.X-1.)*F,(1.-2.*Pointer.Y)*F*Aspect).GetSafeNormal());
    if(Holding>=0 || AimPanel())return;
    const FVector Eye=Owner.Lens->GetComponentLocation();
    Distance=280.;Picked=Panel=-1;Liquid=FWaterPick();Button=-4;
    if(Owner.Utilities && Owner.Utilities->Captured()>=0)
    {
        Owner.Utilities->Drag(Pointer);
        const int32 Grip=Owner.Utilities->Captured();
        if(Grip>=0){Button=Grip;return;}
    }
    if(Owner.Cloth && Owner.Cloth->Clasped()>=0)
    {
        Owner.Cloth->Pull(Eye,Direction);
        const int32 Grip=Owner.Cloth->Clasped();
        if(Grip>=0){Button=Grip;return;}
    }
    if(Owner.Office && Owner.Office->Captured()>=0)
    {
        Owner.Office->Follow(Eye,Direction);Button=Owner.Office->Captured();return;
    }
    if(Owner.Showers && Owner.Showers->Captured()>=0)
    {
        Owner.Showers->Aim(Pointer);Button=Owner.Showers->Captured();return;
    }
    // Aim at the physical landing switch or the engraved car panel itself.
    // The active face is deliberately a little larger than the metal cap.
    const int32 At=Owner.AtLift();
    auto Switch=[&](int32 Key,FVector C,FVector H)
    {
        const double Hit=QHandling::Trace(FTransform(C),Eye,Direction,H);
        if(Hit<Distance){Button=Key;Distance=Hit;}
    };
    if(At>=0 && Eye.Y>532.72)Switch(-1,{2074.2,532.72,109.4+QLift::Deck[At]},{4.24,1.31,5.21});
    if(Owner.InsideCar() && Eye.X<2073.2)
    {
        for(int32 I=0;I<QLift::StopCount;I++)
            Switch(I,{2073.2,462.1,Owner.CarHeight+QLift::ButtonZ[I]},{1.51,4.33,4.43});
        Switch(-1,{2073.5,457.7,Owner.CarHeight+86.1},{1.6,3.13,3.18});
        Switch(-2,{2073.5,466.5,Owner.CarHeight+86.1},{1.6,3.13,3.18});
    }
    if(Button!=-4)
    {
        if(BehindLiftDoor(Eye,Direction,Distance)){Button=-4;Distance=280.;}
        return;
    }
    // A cushion's broad walk proxy encloses its own armrest. Exempt only
    // that exact proxy, only while selecting the seated user's local panel.
    int32 ArmProxy=INDEX_NONE;
    // Pick the physical handles and projected images from their front sides.
    // The same wall occlusion test below applies to switches, furniture and water.
    if(Eye.Y<824. && Eye.Y>706. && Eye.Z<-62. && Eye.Z>-338.)
        for(const auto& Unit:Owner.WallSwitches)
            Switch(20+Unit.Channel,Unit.Home.GetLocation()+FVector(0.,-3.1,0.),{8.4,3.56,7.8});
    if(Button==-4)
    {
        // Rear cinema seats and the far end of the karaoke banquette can
        // control the image. This never expands pickup or joinery reach.
        Distance=Owner.bSeated && Eye.Z<-364. && Eye.X<1240.?845.:580.;
        if(Eye.Z>0 && Eye.Z<335. && Eye.Y>868.)Switch(40,{1624.2,867.709,143.5},{96.2,.9,54.});
        // Cabinet power key. A tilted face, 3 mm edge allowance and
        // the normal 2.8 m hand range. No through-wall or back-face pick.
        if(Eye.Z>0. && Eye.Z<335. && Eye.Y>893.21)
        {
            const double Key=QSeatAV::Face(Eye,Direction,{1718.,893.217806,51.686559},
                                           {1.,0.,0.},{0.,-.040963,-.999161},.724,.971);
            if(Key<FMath::Min(280.,Distance)){Button=40;Distance=Key;}
        }
        if(Eye.Z>361. && Eye.Z<690.)
        {
            // The bed pillows hide the wall keypad from the headboard.
            if(Eye.Y>860. && Eye.Y<1032. && !(Owner.bSeated && Owner.ActiveAV()==1))
                Switch(41,{1508.2,860.5,456.7},{9.41,1.47,6.58});
            // Even at the parked stop the copper bottom rail is visible.
            if(Eye.Y<1130.)Switch(41,{1384.3,1130.,QSeatAV::RailHeight(Owner.Extension)},{90.7,2.1,2.4});
            if(Owner.Extension>.992f && Eye.Y<1130.)Switch(41,{1384.3,1129.94,500.6},{87.2,1.1,49.1});
        }
        if(Eye.Z<-364.)
        {
            if(Eye.Y>924. && Eye.Y<1773. && Eye.X<1240.)Switch(42,{875.,1772.72,-531.6},{258.,1.4,108.});
            if(Owner.bSeated && Owner.ActiveAV()==2)
            {
                for(int32 I=0;I<Owner.Solids.Num();++I)
                {
                    const auto& Base=Owner.Solids[I];
                    if(!Base.Overlaps(Eye,.05))continue;
                    const double Hit=QSeatAV::Arm(Eye,Direction,Base.Center,Base.Half,Base.C,Base.S);
                    if(Hit<Distance){Button=42;Distance=Hit;ArmProxy=I;}
                }
            }
            if(Eye.X>522. && Eye.X<1185. && Eye.Y<709.)
            {
                Switch(43,{522.18,505.,-533.1},{1.42,121.35,68.25});
                const double Hit=QSeatAV::SongPad(Eye,Direction);
                if(Hit<Distance){Button=43;Distance=Hit;}
            }
            if(Eye.X>2100. && Eye.Y>404. && Eye.Y<708.)
            {
                // The old proxy encloses the lower LCD, in front of both
                // real touch targets. Keep media control only on its idle map.
                if(!Owner.Stride || Owner.Stride->IdleMap())
                    Switch(44,{2409.7,420.8,-569.6},{22.57,3.6,10.9});
                Switch(44,{2539.6,437.2,-585.6},{7.93,2.74,4.93});
            }
        }
        if(Button==-4)Distance=280.;
    }
    // The handle, door and things on the counter compete for the nearest ray hit.
    if(Owner.Plumbing)
    {
        const int32 Valve=Owner.Plumbing->Select(Eye,Direction,Distance);
        if(Valve>=0)Button=120+Valve;
    }
    if(Owner.Showers)
    {
        const int32 Nozzle=Owner.Showers->Select(Eye,Direction,Distance);
        if(Nozzle>=0)Button=Nozzle;
    }
    const int32 Machine=Owner.LaundryHit(Eye,Direction,Distance);
    if(Machine>=0)Button=100+Machine;
    for(int32 I=0;I<Joints.Num();++I)
    {
        const FJoinery& J=Joints[I];
        const double Hit=QHandling::Trace(J.Pose(J.U),Eye,Direction,J.Half+FVector(.08,.82,.06));
        if(Hit<FMath::Min(280.,Distance)){Distance=Hit;Panel=I;Button=-4;}
        for(const FTrayMember& B:J.Tray)
        {
            if(!B.Panel.IsValid())continue;
            const double Near=QHandling::Trace(B.Panel->GetComponentTransform(),Eye,Direction,B.Half);
            if(Near<FMath::Min(280.,Distance)){Distance=Near;Panel=I;Button=-4;}
        }
    }
    for(int32 I=0;I<Items.Num();++I)
    {
        const FRigid& V=Items[I];
        if(V.Broken||!V.Shape.IsValid())continue;
        if(Owner.Jade && Owner.Jade->Locks(I))continue;
        double Hit=QHandling::Trace(V.Shape->GetComponentTransform(),Eye,Direction,V.Half+FVector(.56));
        // A spoon inside a mug must remain selectable through the opening.
        // Determine the first actual rigid. A long, narrow skewer has
        // visible gaps between the vegetables inside its broad-phase box.
        if(Hit<Distance && (V.ID==TEXT("Scan_ceramic_vase_01") || V.ShelfSpace.X>0. || Gouache->Owns(I) || Granary->Owns(I) || Drinks->Contains(I) || V.ID.StartsWith(TEXT("EmberSkewer")) ||
                             V.ID.StartsWith(TEXT("EmberFillet")) || V.ID.StartsWith(TEXT("Bake"))))
        {
            FHitResult Surface;
            if(!V.Shape->LineTraceComponent(Surface,Eye,Eye+Direction*Distance,
                                            FCollisionQueryParams::DefaultQueryParam))continue;
            Hit=double(Surface.Time)*Distance;
        }
        if(Hit<FMath::Min(280.,Distance)){Distance=Hit;Panel=-1;Picked=I;Button=-4;}
    }
    Granary->Select(Eye,Direction);
    Gouache->Select(Eye,Direction);
    // Test the power glyph in the actual rigid frame, so tipping the
    // handset over, picking it up and moving it work as before.
    if(Owner.Finder && Picked>=0 && !Finding)
    {
        const int32 K=Owner.Finder->Select(Picked,Eye,Direction);
        if(FQilanFinder::Key(K)){Button=K;Picked=-1;}
    }
    if(Owner.Remote && Owner.Remote->Handles(Picked))
    {
        const int32 Cap=Owner.Remote->Select(Picked,Eye,Direction,Distance);
        if(Cap>=700){Button=Cap;Picked=-1;}
    }
    else if(Items.IsValidIndex(Picked) && Items[Picked].ID==TEXT("SalonRemote"))
    {
        const auto Pose=Items[Picked].Shape->GetComponentTransform();
        const double Hit=QSeatAV::PowerKey(Pose.InverseTransformPosition(Eye),
                                            Pose.InverseTransformVectorNoScale(Direction));
        if(Hit<280.){Button=40;Picked=-1;Distance=Hit;}
    }
    if(Owner.Facilities)
    {
        const int32 Key=Owner.Facilities->Select(Eye,Direction,Distance);
        if(Key>=0){Button=60+Key;Picked=Panel=-1;}
    }
    if(Owner.Ice)
    {
        const int32 Chip=Owner.Ice->Select(Eye,Direction,Distance);
        if(FQilanIce::Key(Chip)){Button=Chip;Picked=Panel=-1;}
    }
    if(Owner.River)
    {
        const int32 RiverCode=Owner.River->Select(Eye,Direction,Distance);
        if(FQilanRiver::Key(RiverCode)){Button=RiverCode;Picked=Panel=-1;}
    }
    if(Owner.CueTable)
    {
        const int32 Key=Owner.CueTable->Select(Eye,Direction,Distance);
        if(FQilanCue::IsKey(Key)){Button=Key;Picked=Panel=-1;}
    }
    if(Owner.Jade)
    {
        const int32 Key=Owner.Jade->Select(Eye,Direction,Distance);
        if(FQilanJade::IsKey(Key)){Button=Key;Picked=Panel=-1;}
    }
    if(Owner.Espresso)
    {
        const int32 Key=Owner.Espresso->Select(Eye,Direction,Distance);
        if(FQilanEspresso::IsKey(Key)){Button=Key;Picked=Panel=-1;}
    }
    if(Owner.Galley)
    {
        const int32 Code=Owner.Galley->Select(Eye,Direction,Distance);
        if(Code>=200 && Code<420){Button=Code;Picked=Panel=-1;}
    }
    if(Owner.LocalLamps)
    {
        const int32 Key=Owner.LocalLamps->Select(Eye,Direction,Distance);
        if(FQilanLamplight::IsButton(Key)){Button=Key;Picked=Panel=-1;}
    }
    if(Owner.Cloth)
    {
        const int32 Shade=Owner.Cloth->Select(Eye,Direction,Distance);
        if(Shade>=600){Button=Shade;Panel=Picked=-1;}
    }
    if(Owner.StudyDesk)
    {
        Owner.StudyDesk->Track(Eye,Direction);
        const int32 K=Owner.StudyDesk->Select(Eye,Direction,Distance);
        if(FQilanDesk::Key(K)){Button=K;Panel=Picked=-1;}
    }
    if(Owner.Irrigation)
    {
        const int32 Key=Owner.Irrigation->Select(Eye,Direction,Distance);
        if(FQilanIrrigation::IsKey(Key)){Button=Key;Panel=Picked=-1;}
    }
    if(Owner.Rally)
    {
        const int32 Table=Owner.Rally->Select(Eye,Direction,Distance);
        if(FQilanRally::Key(Table)){Button=Table;Picked=Panel=-1;}
    }
    if(Owner.Stride)
    {
        const int32 Exercise=Owner.Stride->Select(Eye,Direction,Distance);
        if(FQilanStride::Key(Exercise)){Button=Exercise;Picked=Panel=-1;}
    }
    if(Owner.Dew)
    {
        const int32 Mirror=Owner.Dew->Select(Eye,Direction,Distance);
        if(FQilanDew::Key(Mirror)){Button=Mirror;Picked=Panel=-1;}
    }
    if(Owner.TaskOptics)
    {
        const int32 Key=Owner.TaskOptics->Select(Eye,Direction,Distance);
        if(FQilanTaskOptics::IsKey(Key)){Button=Key;Panel=Picked=-1;}
    }
    if(Owner.Feeder)
    {
        const int32 Key=Owner.Feeder->Select(Eye,Direction,Distance);
        if(FQilanFeeder::Key(Key)){Button=Key;Picked=Panel=-1;}
    }
    // A farther door, chair or car can veto a ray. Give each blocker the
    // nearest service hit first, so it only masks controls behind it.
    if(Owner.Utilities)
    {
        const int32 Selector=Owner.Utilities->Select(Eye,Direction,Distance);
        if(FQilanGrid::Key(Selector)){Button=Selector;Picked=Panel=-1;}
    }
    if(Owner.GrandTour)
    {
        const int32 Control=Owner.GrandTour->Select(Eye,Direction,Distance);
        if(Control==-2){Panel=Picked=-1;Button=-4;Liquid=FWaterPick();return;}
        if(FQilanGT::Key(Control)){Panel=Picked=-1;Button=Control;}
    }
    if(Owner.Portals)
    {
        const int32 Portal=Owner.Portals->Select(Eye,Direction,Distance);
        if(Portal==-2){Panel=Picked=-1;Button=-4;Liquid=FWaterPick();return;}
        if(FQilanPortal::Key(Portal)){Panel=Picked=-1;Button=Portal;}
    }
    if(Owner.Office)
    {
        const int32 SeatHit=Owner.Office->Select(Eye,Direction,Distance);
        if(SeatHit==-2){Panel=Picked=-1;Button=-4;Liquid=FWaterPick();return;}
        if(FQilanStudySeat::Key(SeatHit)){Panel=Picked=-1;Button=SeatHit;}
    }
    if(Picked<0 && Panel<0 && Button==-4)
    {
        if(!Owner.Water)return;
        Liquid=Owner.Water->Select(Eye,Direction);
        if(Liquid.Index<0)return;
        Distance=Liquid.Distance;
        if(Owner.Portals && Owner.Portals->Select(Eye,Direction,Distance)==-2){Liquid=FWaterPick();return;}
    }
    if(BehindLiftDoor(Eye,Direction,Distance)){Panel=Picked=-1;Button=-4;Liquid=FWaterPick();return;}
    auto Intersects=[&](const auto& B,double Tolerance)
    {
        const FVector Delta=B.Center-Eye;
        if(Delta.SizeSquared()>FMath::Square(Distance+B.Half.Size()+24.))return false;
        const FTransform W(FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(B.S,B.C)),0),B.Center);
        return QHandling::Trace(W,Eye,Direction,B.Half)+Tolerance<Distance;
    };
    int32 Slot=-1;
    for(const auto& B:Owner.Solids)
    {
        ++Slot;
        if(Owner.WalkOnly.Contains(Slot) || (Button==42 && Slot==ArmProxy))continue;
        if(FQilanLamplight::IsButton(Button) && Owner.LocalLamps && Owner.LocalLamps->OwnGuard(Button,B.Center,B.Half))continue;
        if(Owner.GrandTour && Owner.GrandTour->PassThrough(Button,B.Center,B.Half))continue;
        if(Intersects(B,6.4)){Panel=Picked=-1;Button=-4;Liquid=FWaterPick();return;}
    }
    for(const auto& B:Owner.BathSupports)
        if(Intersects(B,.15)){Panel=Picked=-1;Button=-4;Liquid=FWaterPick();return;}
    for(const auto& B:Owner.HandSupports)
    {
        if(!Intersects(B,.15))continue;
        // A cover plate can project slightly beyond its own curved or
        // tilted control. This never exempts a different intervening body.
        if(Owner.Irrigation && Owner.Irrigation->OwnGuard(Button,B.Center,B.Half))continue;
        if(Owner.StudyDesk && Owner.StudyDesk->OwnGuard(Button,B.Center,B.Half))continue;
        Panel=Picked=-1;Button=-4;Liquid=FWaterPick();return;
    }
}
#include "QilanCarry.inl"
#include "QilanSetDown.inl"
#include "QilanBail.inl"

void FQilanHands::Grab(int32 Index)
{
    if(Owner.Jade && Owner.Jade->Locks(Index))return;
    FRigid& V=Items[Index];
    if(V.Broken)return;
    auto* C=V.Shape.Get();
    auto* H=Hand.Get();
    if(!H || !C)return;
    if(Bakery && Mode && !TestingDrops && !Bakery->CanTake(Index))return;
    Simulate(V);
    // Keep the initial orientation when the wrist translates. An article
    // taken from a fitted recess starts on the actual point under the pointer.
    Holding=LastBody=Index;
    if(Owner.Galley)Owner.Galley->RackGrab(Index);
    const FVector P=C->GetComponentLocation();
    Initial=C->GetComponentRotation();
    ViewYaw=Owner.GetActorRotation().Yaw;
    QGrip::Tune(*H,V.Kg);
    const FVector Eye=Owner.GetActorLocation();
    const bool AtRest=Mode && !TestingDrops && Picked==Index && V.HomeLift>0. &&
        FVector::DistSquared(P,V.Home.GetLocation())<.16 &&
        C->GetComponentQuat().AngularDistance(V.Home.GetRotation())<.026;
    const bool Socket=AtRest && (V.ShelfSpace.X>0. || V.ID==TEXT("BalladCoral") || V.ID==TEXT("BalladJade"));
    Pickup.Start(P,AtRest?V.HomeLift:0.,Socket,QGrip::LiftAllowance(V.Kg,Owner.GetWorld()->GetGravityZ()));
    if(Socket && V.ShelfSpace.X>0.)Pickup.Shelf(V.ShelfSpace.X,V.ShelfSpace.Y,V.ShelfSpace.Z);
    FVector Touch=P;
    if(Pickup.Active)
    {
        FHitResult Impact;
        if(C->LineTraceComponent(Impact,Eye,Eye+Direction*280.,FCollisionQueryParams::DefaultQueryParam))
            Touch=Impact.ImpactPoint;
        Length=FMath::Clamp(FVector::DotProduct(Touch-Eye,Direction),24.,235.);
        PickupWrist=C->GetComponentQuat();
        TouchArm=PickupWrist.UnrotateVector(Touch-P);
        TouchBias=Touch-(Eye+Direction*Length);
    }
    else Length=FMath::Clamp(FVector::Distance(P,Eye)-6.,26.,218.);
    // Preserve the ray through the exact touched point, including a grip
    // on the edge. The hand supports the load around its centre of mass.
    // Lifting by a single point on the mesh otherwise rotates a long stem
    // into its own socket before the angular spring can react.
    // A pump's off-axis nozzle moves the bounding-box origin away from
    // the bottle axis. A pull at that origin leaves a persistent torque
    // even after the pointer stops. Support the actual load instead.
    const bool Vessel=Mode && !TestingDrops && !Pickup.Active && Drinks->Contains(Index);
    const FVector Grip=(Pickup.Active || Drinks->IsDispenser(Index) || Vessel || Breakfast->Knife(Index) ||
        (Mode && !TestingDrops && Gouache->IsTool(Index)))?C->GetCenterOfMass():P;
    if(Vessel)
    {
        const double Rest=QGrip::LiftAllowance(V.Kg,Owner.GetWorld()->GetGravityZ())-.58;
        Drinks->TakeSlack(P-(Eye+Direction*Length)+FVector(0.,0.,Rest));
    }
    GripArm=C->GetComponentQuat().UnrotateVector(Grip-P);
    H->GrabComponentAtLocationWithRotation(C,NAME_None,Grip,Initial);
    if(Bakery && Mode && !TestingDrops)Bakery->Grab(Index,Eye+Direction*Length);
    if(Grill && Mode && !TestingDrops)Grill->Grab(Index,Eye+Direction*Length,Length);
    UE_LOG(LogTemp,Display,TEXT("QILAN_PICK %s mass=%.3f length=%.2f"),*V.ID,C->GetMass(),Length);
}

void FQilanHands::Release(bool Throw)
{
    if(Bail.Phase)
    {
        BailClose();
        Bail.Phase=0;
    }
    Reader->Release();
    Lower.Run=Lower.Unlatched=false;

    FinishPanel(Throw);
    if(Owner.Office)Owner.Office->Release(Throw);
    if(Owner.Finder)Owner.Finder->PutDown();
    if(Owner.Ice)Owner.Ice->Release(Throw,Pointer);
    if(Owner.Espresso)Owner.Espresso->Release(Throw,Pointer);
    if(Owner.StudyDesk)Owner.StudyDesk->Release();
    if(Owner.Dew)Owner.Dew->Release();
    if(Owner.Showers)Owner.Showers->Release();
    if(Owner.Utilities)Owner.Utilities->LetGo(false);
    if(Owner.Cloth)Owner.Cloth->LetGo(false);
    if(Holding<0)return;
    Gouache->Release();
    Granary->Release();
    Breakfast->Release();
    Drinks->Release();
    if(Grill)Grill->Release();
    if(auto* H=Hand.Get())H->ReleaseComponent();
    auto& Item=Items[Holding];
    if(auto* C=Item.Shape.Get())
    {
        C->SetPhysicsLinearVelocity(C->GetPhysicsLinearVelocity().GetClampedToMaxSize(Throw?235.:122.));
        if(Throw)
        {
            const double Speed=FMath::Clamp(356./FMath::Sqrt(Item.Kg+.26),145.,530.);
            C->AddImpulse((Direction+FVector(0.,0.,.142))*(Speed*Item.Kg));
        }
        if(Drinks->IsDispenser(Holding))
        {
            const double Lean=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(C->GetUpVector().Z,-1.,1.)));
            UE_LOG(LogTemp,Display,TEXT("QILAN_BOTTLE %s tilt=%.4f deg speed=%.4f cm/s spin=%.4f deg/s"),
                *Item.ID,Lean,C->GetPhysicsLinearVelocity().Size(),C->GetPhysicsAngularVelocityInDegrees().Size());
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_DROP %s push=%d pos=%s"),*Item.ID,int32(Throw),*C->GetComponentLocation().ToString());
    }
    Pickup.Start(FVector::ZeroVector,0.);
    Holding=-1;Picked=-1;
    if(Bakery)Bakery->Release(Throw);
}
FTransform FQilanHands::ReturnPose(const FRigid& V)const
{
    FTransform Home=V.Home;
    if(Joints.IsValidIndex(V.HomeTray))
    {
        const auto& J=Joints[V.HomeTray];
        Home=Home*J.Turn(J.U);
    }
    return Home;
}

int32 FQilanHands::ReturnConflict(int32 Index)const
{
    const auto& V=Items[Index];
    const FTransform Home=ReturnPose(V);
    const auto Target=QHandling::Shape(Home,V.Half);
    for(int32 I=0;I<Items.Num();++I)
    {
        const auto& P=Items[I];
        if(I==Index||I==Stowed||P.Broken||!P.Shape.IsValid())continue;
        const auto Here=P.Shape->GetComponentTransform();
        if(FVector::DistSquared(Home.GetLocation(),Here.GetLocation())>FMath::Square(P.Half.Size()+V.Half.Size()+.1))continue;
        // Some sets are nested at the factory (e.g. the breakfast service).
        // Preserve that clearance, allowing submillimetre support settling.
        const double Overlap=QClear::clearance(Target,QHandling::Shape(Here,P.Half));
        if(Overlap>=-.06)continue;
        const FTransform Prior=ReturnPose(P);
        if(Prior.GetLocation().Equals(Here.GetLocation(),.12)&&
            Prior.GetRotation().AngularDistance(Here.GetRotation())<.025)continue;
        return I;
    }
    return INDEX_NONE;
}

void FQilanHands::Reset(FRigid& V)
{
    auto* C=V.Shape.Get();
    if(!C)return;
    if(V.Active)
    {
        C->SetPhysicsLinearVelocity(FVector::ZeroVector);
        C->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        C->SetSimulatePhysics(false);
    }
    const FTransform Home=ReturnPose(V);
    C->SetWorldTransform(Home,false,nullptr,ETeleportType::TeleportPhysics);
    V.Active=false;V.Wet=0.;
}
void FQilanHands::Press()
{
    if(Holding>=0 || Pull.Active())return;
    if(FetchNext){FetchCarry();return;}
    if(FQilanGrid::Key(Button) && Owner.Utilities){Owner.Utilities->Take(Button,Pointer);return;}
    if(FQilanRiver::Key(Button) && Owner.River){Owner.River->Press(Button);return;}
    if(FQilanCue::IsKey(Button) && Owner.CueTable){Owner.CueTable->Press(Button);return;}
    if(FQilanJade::IsKey(Button) && Owner.Jade){Owner.Jade->Press(Button);return;}
    if(FQilanFinder::Key(Button) && Owner.Finder){Owner.Finder->Press(Button);return;}
    if(FQilanIce::Key(Button) && Owner.Ice){Owner.Ice->Press(Button,Pointer);return;}
    if(FQilanEspresso::IsKey(Button) && Owner.Espresso){Owner.Espresso->Press(Button,Pointer);return;}
    if(FQilanGouache::Key(Button)){Gouache->Toggle(Button);return;}
    if(FQilanGranary::Key(Button)){Granary->Toggle(Button);return;}
    if(FQilanGT::Key(Button) && Owner.GrandTour){Owner.GrandTour->Press(Button);return;}
    if(FQilanFeeder::Key(Button) && Owner.Feeder){Owner.Feeder->Press(Button);return;}
    if(FQilanDesk::Key(Button) && Owner.StudyDesk){Owner.StudyDesk->Press(Button);return;}
    if(FQilanIrrigation::IsKey(Button))
    {
        if(Owner.Irrigation)Owner.Irrigation->Press(Button);
        return;
    }
    if(FQilanStudySeat::Key(Button) && Owner.Office)
    {
        Owner.Office->Press(Button,Owner.Lens->GetComponentLocation(),Direction,Distance);
        return;
    }
    if(FQilanTaskOptics::IsKey(Button))
    {
        if(Owner.TaskOptics)Owner.TaskOptics->Press(Button);
        return;
    }
    if(FQilanRally::Key(Button) && Owner.Rally){Owner.Rally->Press(Button);return;}
    if(FQilanStride::Key(Button) && Owner.Stride){Owner.Stride->Press(Button);return;}
    if(Owner.Remote && FQilanRemote::IsKey(Button)){Owner.Remote->Press(Button);return;}
    if(FQilanLamplight::IsButton(Button) && Owner.LocalLamps){Owner.LocalLamps->Press(Button);return;}
    if(Owner.Cloth && FQilanClothSystem::IsShade(Button))
    {
        Owner.Cloth->Take(Button,Owner.Lens->GetComponentLocation(),Direction,Distance);
        return;
    }
    if(Button>=200 && Button<420){Owner.Galley->Press(Button);return;}
    if(FQilanPortal::Key(Button) && Owner.Portals){Owner.Portals->Press(Button);return;}
    if(FQilanDew::Key(Button)&&Owner.Dew){Owner.Dew->Press(Button);return;}
    if(FQilanRain::IsButton(Button) && Owner.Showers){Owner.Showers->Press(Button,Pointer);return;}
    if(Button>=120 && Button<132){Owner.Plumbing->Toggle(Button-120);return;}
    if(Button>=100 && Button<110){Owner.LaundryPress(Button-100);return;}
    if(Button>=60 && Button<70){Owner.Facilities->Press(Button-60);return;}
    if(Button==43 && Owner.Remote && Owner.DeviceOn(3) && (Owner.Remote->AVLive(3)||Owner.Remote->AVLive(4)))
    {
        const FVector Eye=Owner.Lens->GetComponentLocation();
        const double T=QSeatAV::SongPad(Eye,Direction);
        if(T<QSeatAV::Miss)
        {
            if(Owner.Remote->AVFrame(4)<0)return;
            const FVector P=Eye+Direction*T-FVector(892.0203,526.8416,-651.1897);
            const double U=.5+FVector::DotProduct(P,FVector(.309017,-.951057,0.))/26.8;
            // The V axis goes from the UV top edge down the inclined glass.
            const double V=.5+FVector::DotProduct(P,FVector(.887888,.288491,-.358368))/10.504;
            // Album cover and centre key toggle. The lower corners jump to
            // the beginning and the first refrain. Hit the wall screen for power.
            const TCHAR* Cmd=V>.643 && U>.79?TEXT("remote_3_chorus"):
                V>.643 && U>.36 && U<.525?TEXT("remote_3_again"):TEXT("remote_3_toggle");
            Owner.Remote->Input(Cmd);
            return;
        }
    }
    if(Button>=40){if(Owner.AVSupply(Button-40))Owner.UseCommand(FString::Printf(TEXT("media%d"),Button-40));return;}
    if(Button>=20){Owner.UseCommand(FString::Printf(TEXT("line%d"),Button-20));return;}
    if(Button!=-4){Owner.LiftRequest(Button);return;}
    if(Picked>=0){Grab(Picked);return;}
    if(Liquid.Index>=0 && Owner.Water){Owner.Water->Tap(Liquid,Direction);return;}
    if(Panel>=0)StartPanel();
}
void FQilanHands::Leave()
{
    FinishPanel(true);
    FetchNext=false;
    if(Bail.Phase)
    {
        // A second view, tab blur or a dropped player must never leave a tap
        // running. Finish the reverse stroke even outside the camera frustum.
        BailReturn(7);Mode=false;Button=-4;Finding=false;Markers.Reset();
        Liquid=FWaterPick();Panel=Picked=-1;Owner.NextSignal=0.f;
        return;
    }
    if(Owner.Office)Owner.Office->Release(true);
    // Loss of focus, a station jump or leaving X must not count as a click.
    if(Owner.Ice)Owner.Ice->Release(true,Pointer);
    if(Owner.Espresso)Owner.Espresso->Release(true,Pointer);
    Release(false);
    Finding=false;Markers.Reset();
    Mode=false;Button=-4;
    Liquid=FWaterPick();
    Panel=Picked=-1;
    Owner.NextSignal=0.;
}

bool FQilanHands::Input(const FString& Op)
{
    if(Op==TEXT("brew_drink"))return Owner.Galley && Owner.Galley->Input(Op);
    if(Fracture&&Op.StartsWith(TEXT("frag_"),ESearchCase::CaseSensitive))return Fracture->Input(Op);
    if(Op.StartsWith(TEXT("bail_"),ESearchCase::CaseSensitive))return BailAction(Op);
    if(Bail.Phase && (Op.StartsWith(TEXT("hand_")) || Op.StartsWith(TEXT("pick_")) ||
        Op==TEXT("drop") || Op==TEXT("push") || Op==TEXT("near") || Op==TEXT("far") ||
        Op==TEXT("fineNear") || Op==TEXT("fineFar") || Op==TEXT("carry") ||
        Op==TEXT("lid") || Op==TEXT("place") || Op==TEXT("tilt") || Op==TEXT("pump") ||
        Op==TEXT("tapHere") || Op==TEXT("tap0") || Op.StartsWith(TEXT("ice_"))))return true;
    if(Op.StartsWith(TEXT("cue_"),ESearchCase::CaseSensitive))
        return Owner.CueTable && Owner.CueTable->Input(Op);
    if(Owner.CueTable&&Owner.CueTable->Playing())return false;
    if(Op==TEXT("spread"))return Breakfast->Toggle();
    if(Op.StartsWith(TEXT("ice_")))return Mode && !TestingDrops && Owner.Ice && Owner.Ice->Control(Op);
    if(Op==TEXT("place"))
    {
        if(!Mode || TestingDrops || Pull.Active())return false;
        AskSetDown();
    }
    else if(Lower.Run && (Op==TEXT("carry") || Op==TEXT("pump") || Op==TEXT("tilt") ||
        Op==TEXT("lid") || Op==TEXT("near") || Op==TEXT("far") || Op==TEXT("fineNear") || Op==TEXT("fineFar")))return true;
    else if(Op==TEXT("carry"))
    {
        if(!Mode || TestingDrops || Pull.Active())return false;
        CarryAction();
    }
    else if(Op==TEXT("rest"))
    {
        // The eight-ball controller owns its own commands above. A chess,
        // mahjong or tennis control must not reset items or another table.
        if(TableOwnsKeys(Mode))return false;
        FinishPanel(true);
        if(Owner.Ice)Owner.Ice->Release(true,Pointer);
        if(Owner.Office)Owner.Office->Cancel();
        if(Owner.Espresso)Owner.Espresso->Release(true,Pointer);
        Release(false);
        Lower.Code=0;RestoreCarry();CarryResult=0;++CarrySeq;
        if(Owner.Water)Owner.Water->Reset();
        if(Owner.Plumbing)Owner.Plumbing->Reset();
        if(Fracture)Fracture->Reset();
        for(auto& V:Items)Reset(V);
        Drinks->Reset();
        Gouache->Reset();
        Granary->Reset();
        Reader->Reset();
        Breakfast->Reset();
        if(Owner.Finder)Owner.Finder->Reset();
        if(Grill)Grill->Reset();
        if(Bakery)Bakery->Reset();
        if(Owner.Remote)Owner.Remote->Restore();
        if(Owner.Dew)Owner.Dew->Reset();
        if(Owner.Showers)Owner.Showers->Reset();
        if(Owner.Portals)Owner.Portals->Reset();
        if(Owner.Facilities)Owner.Facilities->Reset();
        if(Owner.Galley)Owner.Galley->Reset();
        if(Owner.Espresso)Owner.Espresso->Reset();
        if(Owner.Ice)Owner.Ice->Reset();
        if(Owner.River)Owner.River->Reset();
        if(Owner.Jade)Owner.Jade->Reset();
        if(Owner.CueTable)Owner.CueTable->Reset();
        if(Owner.Cloth)Owner.Cloth->Restore();
        for(auto& J:Joints){J.Glide={};J.Target=0.;}
        Recent=-1;
    }
    else if(Owner.Galley && Op.StartsWith(TEXT("kitchen_"),ESearchCase::CaseSensitive))
    {
        // Only split the fixture prefix. Multi-word controls use underscores.
        FString Area,Key;
        if(!Op.Mid(8).Split(TEXT("_"),&Area,&Key) || Area.IsEmpty() || Key.IsEmpty())return false;
        return Owner.Galley->Input(FString::Printf(TEXT("kitchen:%s:%s"),*Area,*Key));
    }
    else if(Owner.River && Op.StartsWith(TEXT("xiang_"),ESearchCase::CaseSensitive))return Owner.River->Action(Op);
    else if(Owner.Jade && (Op.StartsWith(TEXT("jade_"),ESearchCase::CaseSensitive) ||
        Op.StartsWith(TEXT("club_"),ESearchCase::CaseSensitive)))return Owner.Jade->Input(Op);
    else if(Owner.Cloth && Op.StartsWith(TEXT("shade_")))return Owner.Cloth->Command(Op);
    else if(Op==TEXT("guide") || Op==TEXT("unguided"))
    {
        if(!Mode)return false;
        Finding=Op==TEXT("guide");
        RefreshMarkers=0.;Markers.Reset();
    }
    else if(Op==TEXT("flip"))
    {
        if(!Mode || !Grill || !Grill->Flip())return false;
        Owner.NextSignal=0.f;
    }
    else if(Op==TEXT("pump"))
    {
        if(!Mode || !Drinks->Pump(Holding>=0?Holding:Picked))return false;
        Owner.NextSignal=0.f;
    }
    else if(Op==TEXT("leaf_980") || Op==TEXT("leaf_981") || Op==TEXT("leaf_982"))
    {
        if(!Reader->Request(Op==TEXT("leaf_980")?980:Op==TEXT("leaf_981")?981:982))return false;
    }
    else if(Op==TEXT("lid"))
    {
        if(!Mode || (!Reader->Request(980) && !Granary->Toggle() && !Gouache->Toggle() && !Drinks->ToggleLid(Holding>=0?Holding:Picked)))return false;
        Owner.NextSignal=0.f;
    }
    else if(Op.StartsWith(TEXT("portal_"),ESearchCase::CaseSensitive) && Owner.Portals)return Owner.Portals->Input(Op);
    else if(Op.StartsWith(TEXT("dew"),ESearchCase::CaseSensitive) && Owner.Dew)
    {
        if(Op.Len()!=4||Op[3]<TEXT('0')||Op[3]>TEXT('5'))return false;
        Owner.Dew->Press(1060+Op[3]-TEXT('0'));
    }
    else if(Op.StartsWith(TEXT("rain"),ESearchCase::CaseSensitive) && Owner.Showers)
    {
        if(!Owner.Showers->Input(Op))return false;
    }
    else if(Op==TEXT("tapHere") && Owner.Plumbing)
    {
        const int32 I=NearbyTap();
        if(I<0)return false;
        Owner.Plumbing->Toggle(I);
    }
    else if(Op==TEXT("tapsOff") && Owner.Plumbing)
    {
        for(int32 I=0;I<12;++I)if(Owner.Plumbing->IsOpen(I))Owner.Plumbing->Toggle(I);
    }
    else if(Op.StartsWith(TEXT("tap"),ESearchCase::CaseSensitive) && Owner.Plumbing)
    {
        const FString Key=Op.Mid(3);
        if(Key.IsEmpty() || Key.Len()>2 || !Key.IsNumeric())return false;
        const int32 Index=FCString::Atoi(*Key);
        if(Index<0 || Index>=12 || Key!=FString::FromInt(Index))return false;
        Owner.Plumbing->Toggle(Index);
    }
    else if(Owner.LaundryCommand(Op)){Owner.NextSignal=0.f;return true;}
    else if(Op==TEXT("withdraw"))Leave();
    else if(Op==TEXT("end"))
    {
        // The original direct client uses pick + end as a short click.
        FinishPanel(false);
        if(Owner.Utilities)Owner.Utilities->LetGo(true);
        if(Owner.Cloth)Owner.Cloth->LetGo(true);
        Leave();
    }
    else if(Op==TEXT("tilt") || Op==TEXT("level"))
    {
        const bool Down=Op==TEXT("tilt") && Mode;
        if(!Gouache->Pressure(Down) && !Granary->Tilt(Down))Drinks->SetTilt(Down);
    }
    else if(Op==TEXT("drop"))Unclasp();
    else if(Op==TEXT("push") && Mode){if(!Reader->Defer(QQuire::Throw))Release(true);}
    else if(Op==TEXT("fineNear") || Op==TEXT("fineFar"))
    {
        // Change the requested reach, never the transform. MoveGrip tests
        // the full contact hull and still rejects a wall or shelf lip.
        if(Mode && Holding>=0)
        {
            Length=FMath::Clamp(Length+(Op==TEXT("fineNear")?-1.:1.),24.,235.);
            Owner.NextSignal=0.f;
        }
    }
    else if(Op==TEXT("near") || Op==TEXT("far"))
    {
        if(Holding>=0 && !Reader->Active())Length=FMath::Clamp(Length+(Op==TEXT("near")?-9.:9.),24.,235.);
        else if(Pull.Active() && Pull.Nudge(Op==TEXT("near")?.035:-.035))RequestPanel();
        else if(Mode && !Pull.Active() && Owner.Showers && FQilanRain::IsButton(Button) && (Button-140)%4==0)
        {
            const int32 Room=(Button-140)/4;
            Owner.Showers->Input(FString::Printf(TEXT("rain%d%d"),Room,Op==TEXT("near")?8:7));
            Owner.NextSignal=0.f;
        }
    }
    else
    {
        TArray<FString> Parts;
        Op.ParseIntoArray(Parts,TEXT("_"),false);
        if(Parts.Num()!=3 || (Parts[0]!=TEXT("hand") && Parts[0]!=TEXT("pick")))return false;
        for(int32 I=1;I<3;++I)
        {
            if(Parts[I].Len()<1 || Parts[I].Len()>4)return false;
            for(TCHAR C:Parts[I])if(C<'0'|| C>'9')return false;
            if(FCString::Atoi(*Parts[I])>1000)return false;
        }
        Pointer=FVector2D(FCString::Atoi(*Parts[1])*.001,FCString::Atoi(*Parts[2])*.001);
        Mode=true;
        Select();
        if(Parts[0]==TEXT("pick"))Press();
    }
    LastInput=0.;
    if(Op.StartsWith(TEXT("hand_")))Owner.NextSignal=FMath::Min(Owner.NextSignal,.084f);
    else Owner.NextSignal=0.;
    return true;
}
int32 FQilanHands::NearbyTap()const
{
    if(!Mode || !Owner.Plumbing || !Items.IsValidIndex(Holding))return INDEX_NONE;
    auto* Body=Items[Holding].Shape.Get();
    if(!Body)return INDEX_NONE;
    FVector Lever=FVector::ZeroVector;
    const int32 I=Owner.Plumbing->Nearby(Body->GetComponentLocation(),Lever);
    if(I<0)return I;
    const FVector Eye=Owner.GetActorLocation(),Ray=Lever-Eye;
    const double Range=Ray.Size();
    const FVector Dir=Ray.GetSafeNormal();
    for(int32 J=0;J<Owner.Solids.Num();++J){
        const auto& B=Owner.Solids[J];
        if(Owner.WalkOnly.Contains(J) || B.Half.Z<48. ||
           FVector::DistSquared(B.Center,Eye)>FMath::Square(Range+B.Half.Size()))continue;
        const FTransform W(FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(B.S,B.C)),0),B.Center);
        if(QHandling::Trace(W,Eye,Dir,B.Half)+6.4<Range)return INDEX_NONE;
    }
    return I;
}
bool FQilanHands::TableOwnsKeys(bool UsingHands) const
{
    if(!UsingHands || TestingDrops || Holding>=0 || Lower.Run || FetchNext || Finding)return false;
    if(Owner.Rally && Owner.Rally->Player())return true;
    if(!Owner.Stations.IsValidIndex(Owner.Station))return false;
    const FString& View=Owner.Stations[Owner.Station].Name;
    return (Owner.Jade && Owner.Jade->PanelHere(View)) ||
           (Owner.River && Owner.River->PanelHere(View));
}

bool FQilanHands::Native(APlayerController* PC)
{
    if(Bail.Phase || (PC->IsInputKeyDown(EKeys::X) && BailHere()))
    {
        const bool Use=PC->WasInputKeyJustPressed(EKeys::K);
        if(Use && !Bail.Phase)return BailAction(TEXT("bail_fetch"));
        if(Bail.Phase)
        {
            if(Use && Bail.Phase==5)BailAction(TEXT("bail_fill"));
            else if(Use && Bail.Phase==6)BailAction(TEXT("bail_stop"));
            if(PC->WasInputKeyJustPressed(EKeys::Enter))BailAction(TEXT("bail_home"));
            if(BailHere())Bail.Silence=0.;
            return true;
        }
    }
    if(!PC->IsInputKeyDown(EKeys::X))
    {
        if(Mode)Leave();
        return false;
    }
    Mode=true;LastInput=0.;
    int32 W=0,H=0;
    PC->GetViewportSize(W,H);
    float X,Y;
    if(PC->GetMousePosition(X,Y) && W>0 && H>0)Pointer=FVector2D(X/W,Y/H);
    Select();
    if(TableOwnsKeys(true))
    {
        // Restore a stowed tile by the same explicit key as the tablet.
        if(Owner.Jade && Owner.Stations.IsValidIndex(Owner.Station) &&
            Owner.Jade->PanelHere(Owner.Stations[Owner.Station].Name) &&
            Owner.Jade->Shortcuts(PC))return true;
        if(Stowed>=0 && PC->WasInputKeyJustPressed(EKeys::Y) && Owner.Jade &&
           Owner.Stations.IsValidIndex(Owner.Station) &&
           Owner.Jade->PanelHere(Owner.Stations[Owner.Station].Name))CarryAction();
        if(PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))Press();
        else if(!PC->IsInputKeyDown(EKeys::LeftMouseButton))Unclasp();
        return true;
    }
    if(PC->WasInputKeyJustPressed(EKeys::PageUp))Reader->Request(981);
    if(PC->WasInputKeyJustPressed(EKeys::PageDown))Reader->Request(982);
    if(!Pull.Active() && PC->WasInputKeyJustPressed(EKeys::Enter))AskSetDown();
    if(!Lower.Run && !Pull.Active() && PC->WasInputKeyJustPressed(EKeys::Y))CarryAction();
    if(PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))Press();
    if(PC->WasInputKeyJustPressed(EKeys::RightMouseButton) || PC->WasInputKeyJustPressed(EKeys::G)){if(!Reader->Defer(QQuire::Throw))Release(true);}
    else if(!PC->IsInputKeyDown(EKeys::LeftMouseButton))Unclasp();
    if(Holding>=0 && Owner.Finder && Items[Holding].ID==TEXT("StudyCamera"))
    {
        const FKey CameraKeys[]={EKeys::V,EKeys::N,EKeys::B,EKeys::J,EKeys::U,EKeys::L,EKeys::O,EKeys::K};
        for(int32 I=0;I<8;++I)if(PC->WasInputKeyJustPressed(CameraKeys[I]))Owner.Finder->Press(880+I);
    }
    else if(!Gouache->Pressure(PC->IsInputKeyDown(EKeys::V)) &&
            !Granary->Tilt(PC->IsInputKeyDown(EKeys::V)))Drinks->SetTilt(PC->IsInputKeyDown(EKeys::V));
    const bool FineReach=Holding>=0 && Mode &&
        (PC->IsInputKeyDown(EKeys::LeftShift)||PC->IsInputKeyDown(EKeys::RightShift));
    if(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))Input(FineReach?TEXT("fineNear"):TEXT("near"));
    if(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))Input(FineReach?TEXT("fineFar"):TEXT("far"));
    if(PC->WasInputKeyJustPressed(EKeys::Z))Input(TEXT("rest"));
    return true;
}

// Keep the handle's target on the accessible side of the first obstruction.
// Contact response, load, friction and buoyancy continue to be handled by Chaos.
// No trace channel changes: these components also protect the car and the bath.
void FQilanHands::MoveGrip(const FVector& Destination,const FRotator& Wrist)
{
    using namespace QHandling;
    auto* Self=Items[Holding].Shape.Get();
    if(!Self)return;
    const auto A=Shape(Self);
    const FVector Start=Self->GetComponentLocation();
    QMilkProbe::FProbe Note;
    QMilkProbe::FProbe* Watcher=nullptr;
    if(QMilkProbe::Level()>0 && Items[Holding].ID==TEXT("ColdMilk") &&
       Start.X>3340. && Start.X<3445. && Start.Y>860. && Start.Y<940. && Start.Z>86. && Start.Z<118.)
    {
        Watcher=&Note;Note.Pre=Blocked;
    }
    const FVector Half=Self->GetScaledBoxExtent();
    const FVector Travel=Destination-Start;
    const FVector Center=Start+Travel*.5;
    TArray<QClear::OBB> Wings;
    const bool HasLid=Gouache->Extended(Holding);
    if(HasLid)Gouache->Extra(Self->GetComponentTransform(),Wings);
    if(Granary->Extended(Holding))Granary->Extra(Self->GetComponentTransform(),Wings);
    const double Radius=Wings.IsEmpty()?Half.Size():FMath::Max(Half.Size(),29.);
    const double MaxSize=Radius+Travel.Size()*.5+1.;
    TArray<QClear::OBB,TInlineAllocator<128>> Near;
    TArray<TPair<QClear::OBB,UBoxComponent*>,TInlineAllocator<8>> Loose;
    TArray<QClear::OBB,TInlineAllocator<4>> OnSheet;
    const bool Fitted=Self->IsA<UQilanEnvelope>();
    for(const auto& Weak:Colliders)
    {
        UBoxComponent* Other=Weak.Get();
        if(!Other || Other==Self)continue;
        if(FVector::DistSquared(Center,Other->GetComponentLocation())>
           FMath::Square(MaxSize+Other->GetScaledBoxExtent().Size()+(Gouache->Wide(Other)?8.:0.)))continue;
        if(Bakery && Bakery->Passenger(Other))OnSheet.Add(Shape(Other));
        else if(Fitted && Other->IsA<UQilanEnvelope>())Loose.Emplace(Shape(Other),Other);
        else Near.Add(Shape(Other));
    }
    const auto Query=[&](const QClear::OBB& Box,QClear::V Delta,double Pad,QClear::Hit& Hit)
    {
        if(Watcher)Watcher->Enter(World(Box.c),World(Delta),Pad);
        for(const auto& Obstacle:Near)
        {
            const double PrevTime=Hit.t;
            const bool HadHit=Hit.blocked;
            QClear::sweep(Box,Delta,Obstacle,Pad,Hit);
            if(Watcher && Hit.blocked && (!HadHit || Hit.t<PrevTime))
                Watcher->Record(TEXT("proxy-box"),Hit,nullptr,&Obstacle);
        }
        for(auto Wing:Wings)
        {
            Wing.c=Wing.c+(Box.c-A.c);
            for(const auto& Obstacle:Near)QClear::sweep(Wing,Delta,Obstacle,Pad,Hit);
        }
        // A resting roll does not obstruct the very tray lifting it. Protect
        // the *combined* height against a shelf or a loose item overhead;
        // leave the simulated body contacts and friction fully enabled.
        for(auto Rider:OnSheet)
        {
            Rider.c=Rider.c+(Box.c-A.c);
            for(const auto& Obstacle:Near)QClear::sweep(Rider,Delta,Obstacle,Pad,Hit);
            for(const auto& Other:Loose)QClear::sweep(Rider,Delta,Other.Key,Pad,Hit);
        }
        for(const auto& Other:Loose)
        {
            QClear::Hit Candidate;
            QClear::sweep(Box,Delta,Other.Key,Pad,Candidate);
            if(Wings.IsEmpty() && !Gouache->Wide(Other.Value) && !Candidate.blocked && QClear::clearance(Box,Other.Key)>Pad)continue;
            if(!SweepParts(Self,Other.Value,World(Box.c),World(Delta),Pad,Hit,false,Watcher) &&
               Candidate.blocked && Candidate.t<Hit.t){
                Hit=Candidate;
                if(Watcher)Watcher->Record(TEXT("body-box"),Hit,Other.Value,&Other.Key);
            }
        }
        if(!Contacts.IsEmpty() && Delta.sq()>1.e-7)
        {
            // The tabletop may be a box but the chair back, tap and rim next
            // to it are not. Sweep the actual oriented item along each slide.
            const FVector Origin=World(Box.c),Step=World(Delta);
            // All the moving objects and the triangle meshes share an owner.
            // Sweep the actual convex cells against nearby static sections
            // on the axial part of insertion. A world component sweep would
            // exclude siblings. A single box spans both sides of the lip.
            if(Fitted && (Pickup.Axial() || !Wings.IsEmpty() || Gouache->Engaged()))
            {
                bool Tested=true;
                const FVector Middle=Origin+Step*.5;
                const double Bound=FMath::Square(Radius+Step.Size()*.5+Pad+1.);
                for(const auto& Section:Contacts)
                {
                    UPrimitiveComponent* Surface=Section.Surface.Get();
                    if(!Surface || !Surface->IsQueryCollisionEnabled() ||
                       Surface->Bounds.GetBox().ComputeSquaredDistanceToPoint(Middle)>Bound)continue;
                    if(!SweepParts(Self,Surface,Origin,Step,Pad,Hit,true,Watcher)){Tested=false;break;}
                }
                if(Tested)return;
            }
            const FVector Skin=(Half-FVector(.035)).ComponentMax(FVector(.101));
            FHitResult TraceResult;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanSlide),true);
            Params.bFindInitialOverlaps=false;
            if(Owner.GetWorld()->SweepSingleByChannel(TraceResult,Origin,Origin+Step,Self->GetComponentQuat(),
                ECC_Visibility,FCollisionShape::MakeBox(Skin),Params) &&
               !TraceResult.bStartPenetrating && TraceResult.Time<Hit.t &&
               FVector::DotProduct(Step,TraceResult.Normal)<-1.e-6 &&
               TraceResult.Component.IsValid() && TraceResult.Component->GetOwner()==Owner.Site)
            {
                Hit={FMath::Max(0.,double(TraceResult.Time)-(.033+Pad)/Step.Size()),Vec(TraceResult.Normal),true};
                if(Watcher)Watcher->Record(TEXT("mesh-box"),Hit,TraceResult.Component.Get(),nullptr,-1,TraceResult.FaceIndex);
            }
        }
    };
    const FVector Target=World(QClear::slide(A,Vec(Destination),.054,Query,Blocked));
    // Turning a tray or a book in front of a wall may move a corner farther
    // than the hand itself. Test the angular path at both ends of the slide.
    const FQuat StartQ=Self->GetComponentQuat(),EndQ=Wrist.Quaternion();
    const double Angle=StartQ.AngularDistance(EndQ);
    FQuat Safe=StartQ;
    if(Angle>1.e-6)
    {
        const int32 Steps=FMath::Clamp(FMath::CeilToInt(Angle*Radius/.54),1,96);
        QClear::OBB B=A;
        B.c=Vec(Target);
        // Rotating a long skewer next to the spill tray is different from
        // translating it. Check fixed mesh edges between the hand poses.
        const bool Inspect=((Grill && Grill->Turning()) || Reader->Active() || Gouache->Engaged()) && !Contacts.IsEmpty();
        auto Touches=[&](const FVector& P,const FQuat& Q)
        {
            const auto Skin=(Half-FVector(.022)).ComponentMax(FVector(.1));
            FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanGrillTurn),true);
            return Owner.GetWorld()->OverlapBlockingTestByChannel(P,Q,ECC_Visibility,
                FCollisionShape::MakeBox(Skin),Params);
        };
        const bool FreeStart=Inspect && !Touches(Start,StartQ);
        const bool FreeEnd=Inspect && !Touches(Target,StartQ);
        for(int32 I=1;I<=Steps;++I)
        {
            const FQuat R=FQuat::Slerp(StartQ,EndQ,double(I)/Steps);
            const auto Trial=Shape(FTransform(R,Start),Half);
            auto Final=Trial;
            Final.c=B.c;
            bool Allowed=true;
            for(const auto& Obstacle:Near)
            {
                if(QClear::clearance(Trial,Obstacle)<FMath::Min(.041,QClear::clearance(A,Obstacle))-.007 ||
                   QClear::clearance(Final,Obstacle)<FMath::Min(.041,QClear::clearance(B,Obstacle))-.007)
                {
                    if(Watcher)Watcher->Spin(TEXT("turn-box"),I,Steps,nullptr,&Obstacle);
                    Allowed=false;break;
                }
            }
            if(Allowed)for(const auto& Other:Loose)
            {
                // Include the angular path when the two enclosing boxes
                // overlap inside a cup or between the ear and the body.
                auto Enters=[&](const QClear::OBB& Bounds,const FVector& At)
                {
                    if(!Gouache->Wide(Other.Value) && QClear::clearance(Bounds,Other.Key)>.01)return false;
                    const auto& Params=FCollisionQueryParams::DefaultQueryParam;
                    return Other.Value->ComponentOverlapComponent(Self,At,R,Params) &&
                          !Other.Value->ComponentOverlapComponent(Self,At,StartQ,Params);
                };
                if(Enters(Trial,Start) || Enters(Final,Target)){
                    if(Watcher)Watcher->Spin(TEXT("turn-body"),I,Steps,Other.Value,&Other.Key);
                    Allowed=false;break;
                }
            }
            if(Allowed && ((FreeStart && Touches(Start,R)) || (FreeEnd && Touches(Target,R))))
                Allowed=false;
            if(Allowed && HasLid && (!Gouache->Clear(FTransform(R,Start)) ||
                    !Gouache->Clear(FTransform(R,Target))))Allowed=false;
            if(Allowed && !HasLid && !Wings.IsEmpty() && (!Granary->Clear(FTransform(R,Start)) ||
                    !Granary->Clear(FTransform(R,Target))))Allowed=false;
            if(!Allowed){Blocked=true;break;}
            Safe=R;
        }
    }
    else Safe=EndQ;
    if(!Self->RigidBodyIsAwake() && ((Target-Start).SizeSquared()>.0169 || Angle>.012))
        Self->WakeRigidBody();
    // The swept geometry is in the authored frame. Apply the mass-centred
    // constraint only after the physical path and rotation were accepted.
    FVector Grip=Target+Safe.RotateVector(GripArm);
    // Keep the collision sweep in the authored frame. Compensate only the
    // load of the held table knife after its translation and turn were checked.
    if(Breakfast->Assisting() && !Lower.Run)
        Grip.Z+=QGrip::LiftAllowance(Items[Holding].Kg,Owner.GetWorld()->GetGravityZ())-.58;
    Hand->SetTargetLocationAndRotation(Grip,Safe.Rotator());
    if(Watcher && QMilkProbe::Report(Self,Blocked,Angle,EndQ.AngularDistance(Safe)))
    // Included at the end of MoveGrip, only after three settled blocked frames.
    {
        const auto LogEvent=[&](const QMilkProbe::FEvent& E)
        {
            UPrimitiveComponent* Victim=E.Other;
            int32 BoxId=INDEX_NONE,SectionId=INDEX_NONE;
            FString Label=TEXT("-");
            if(E.Box || Victim)for(int32 Slot=0;Slot<Colliders.Num();++Slot){
                auto* Peer=Colliders[Slot].Get();
                if(!Peer)continue;
                if(Peer==Victim || (!Victim && E.Box &&
                    Peer->GetComponentLocation().Equals(E.Obstacle,.0002) &&
                    Peer->GetScaledBoxExtent().Equals(E.Half,.0002))){
                    Victim=Peer;BoxId=Slot;break;
                }
            }
            if(Victim)
            {
                for(int32 Slot=0;Slot<Contacts.Num();++Slot)
                    if(Contacts[Slot].Surface.Get()==Victim){SectionId=Slot;break;}
                for(const auto& OtherItem:Items)
                    if(OtherItem.Shape.Get()==Victim){Label=OtherItem.ID;break;}
                for(const auto& Joint:Joints){
                    if(Joint.Proxy.Get()==Victim){Label=Joint.ID;break;}
                    for(int32 PartId=0;PartId<Joint.Tray.Num();++PartId)
                        if(Joint.Tray[PartId].Panel.Get()==Victim)
                            Label=Joint.ID+FString::Printf(TEXT("[%d]"),PartId);
                }
            }
            const FVector At=E.Box?E.Obstacle:Victim?Victim->Bounds.Origin:FVector::ZeroVector;
            const FVector Ext=E.Box?E.Half:Victim?Victim->Bounds.BoxExtent:FVector::ZeroVector;
            UE_LOG(LogTemp,Display,TEXT("QILAN_MILK_HIT stage=%s pass=%d id=%s object=%s collider=%d section=%d convex=%d face=%d obstacle_cm=[%s] half_cm=[%s] normal=[%s] time=%.7f pad_mm=%.4f from=[%s] shift=[%s]"),
                E.Stage,E.Pass,*Label,*GetNameSafe(Victim),BoxId,SectionId,E.Cell,E.Face,
                *At.ToString(),*Ext.ToString(),*E.Normal.ToString(),E.At,E.Pad*10.,*E.From.ToString(),*E.Delta.ToString());
        };
        const double BoxDepth=A.extent({0.,0.,1.});
        const double Gap=(Start.Z-BoxDepth-90.9)*10.;
        const double Cap=(113.9-Start.Z-BoxDepth)*10.;
        double Down=BoxDepth,Up=BoxDepth;
        int32 Pieces=0;
        if(auto* Envelope=Cast<UQilanEnvelope>(Self)){
            Down=Envelope->LowerExtent();
            if(auto* Setup=Self->GetBodySetup()){
                Up=-1.e9;
                const FVector Axis=StartQ.UnrotateVector(FVector::UpVector)*Self->GetComponentScale();
                for(const auto& Part:Setup->AggGeom.ConvexElems){
                    const auto& Pose=Envelope->CellPose(Pieces++);
                    for(const auto& P:Part.VertexData)
                        Up=FMath::Max(Up,FVector::DotProduct(Axis,Pose.TransformPosition(P)));
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_MILK_TRACE frame=%llu pre=%d samples=%d component=%s actual_cm=[%s] actual_rot=[%s] asked_cm=[%s] asked_rot=[%s] allowed_cm=[%s] safe_rot=[%s] grip_cm=[%s] arm_local_cm=[%s] mass_cm=[%s]"),
            static_cast<unsigned long long>(GFrameCounter),int32(Watcher->Pre),Watcher->Current.Pass,
            *GetNameSafe(Self),*Start.ToString(),*StartQ.Rotator().ToString(),*Destination.ToString(),
            *Wrist.ToString(),*Target.ToString(),*Safe.Rotator().ToString(),*Grip.ToString(),
            *GripArm.ToString(),*Self->GetCenterOfMass().ToString());
        UE_LOG(LogTemp,Display,TEXT("QILAN_MILK_GAP hulls=%d shelf_mm=%.3f top_mm=%.3f coarse_shelf_mm=%.3f coarse_top_mm=%.3f velocity=[%s] spin=[%s] ray=[%s] reach_cm=%.3f pickup=%d axial=%d turn_error_deg=%.4f"),
            Pieces,(Start.Z-Down-90.9)*10.,(113.9-Start.Z-Up)*10.,Gap,Cap,
            *Self->GetPhysicsLinearVelocity().ToString(),*Self->GetPhysicsAngularVelocityInDegrees().ToString(),
            *Direction.ToString(),Length,int32(Pickup.Active),int32(Pickup.Axial()),FMath::RadiansToDegrees(Angle));
        if(QMilkProbe::Level()>=2)
        {
            const auto* Handle=Hand.Get();
            const double RequestError=FMath::RadiansToDegrees(Angle);
            const double Limiting=FMath::RadiansToDegrees(EndQ.AngularDistance(Safe));
            const double Tracking=FMath::RadiansToDegrees(StartQ.AngularDistance(Safe));
            const FTransform& Motor=Handle->CurrentTransform;
            const FVector Pin=Start+StartQ.RotateVector(GripArm);
            const FVector Mass=Self->GetCenterOfMass();
            const double K=FMath::Max(.0001,double(Handle->LinearStiffness));
            const double Sag=FMath::Abs(double(Owner.GetWorld()->GetGravityZ()))/K;
            const FVector Expected=Target-FVector(0.,0.,Sag);
            UE_LOG(LogTemp,Display,TEXT("QILAN_MILK_SERVO block=%d error_deg=%.4f clipped_deg=%.4f tracking_deg=%.4f motor_deg=%.4f spin_lock=%d soft=%d/%d accel=%.3f/%.3f spin=%.3f/%.3f interp=%d/%.3f active=%d awake=%d"),
                int32(Blocked),RequestError,Limiting,Tracking,FMath::RadiansToDegrees(StartQ.AngularDistance(Motor.GetRotation())),
                int32(Handle->bRotationConstrained),int32(Handle->bSoftLinearConstraint),int32(Handle->bSoftAngularConstraint),
                double(Handle->LinearStiffness),double(Handle->LinearDamping),double(Handle->AngularStiffness),double(Handle->AngularDamping),
                int32(Handle->bInterpolateTarget),double(Handle->InterpolationSpeed),int32(Self->IsSimulatingPhysics()),int32(Self->RigidBodyIsAwake()));
            UE_LOG(LogTemp,Display,TEXT("QILAN_MILK_DRIVE motor_cm=[%s] motor_rot=[%s] pin_cm=[%s] pin_to_com_mm=[%s] drive_to_pin_mm=[%s] sag_mm=%.3f settled_mm=[%s] targetclip_mm=[%s] rawray_cm=[%s]"),
                *Motor.GetLocation().ToString(),*Motor.GetRotation().Rotator().ToString(),*Pin.ToString(),
                *((Mass-Pin)*10.).ToString(),*((Pin-Motor.GetLocation())*10.).ToString(),Sag*10.,
                *((Start-Expected)*10.).ToString(),*((Target-Destination)*10.).ToString(),
                *(Owner.GetActorLocation()+Direction*Length).ToString());
            double Minimum=1.e9;
            QMilkProbe::FEvent Nearest;
            for(const auto& Obstacle:Near)
            {
                const double Here=QClear::clearance(A,Obstacle);
                if(Here>=Minimum)continue;
                Minimum=Here;
                Nearest.Box=true;Nearest.Stage=TEXT("nearest-obb");
                Nearest.Obstacle=World(Obstacle.c);Nearest.Half=World(Obstacle.half);
                Nearest.At=0.;Nearest.From=Start;
            }
            if(Nearest.Box){
                UE_LOG(LogTemp,Display,TEXT("QILAN_MILK_CLOSEST signed_mm=%.4f near=%d loose=%d"),Minimum*10.,Near.Num(),Loose.Num());
                LogEvent(Nearest);
            }
            // Read-only convex probes at the measured orientation. These are
            // evidence, not part of the movement decision; a negative distance
            // means no static triangle within the requested 35 mm test.
            for(int32 Sign:{-1,1})
            {
                QClear::Hit Touch;
                QMilkProbe::FProbe Sensor;
                const FVector Shift(0.,0.,3.5*Sign);
                Sensor.Enter(Start,Shift,0.);
                for(const auto& Bank:Contacts){
                    UPrimitiveComponent* Surface=Bank.Surface.Get();
                    if(!Surface || !Surface->IsQueryCollisionEnabled() ||
                       Surface->Bounds.GetBox().ComputeSquaredDistanceToPoint(Start)>FMath::Square(Radius+4.))continue;
                    SweepParts(Self,Surface,Start,Shift,0.,Touch,true,&Sensor);
                }
                UE_LOG(LogTemp,Display,TEXT("QILAN_MILK_STATIC axis=%d measured_mm=%.4f"),Sign,Touch.blocked?Touch.t*35.:-1.);
                if(Sensor.Last.Pass){
                    Sensor.Last.Stage=Sign<0?TEXT("observe-down"):TEXT("observe-up");
                    LogEvent(Sensor.Last);
                }
            }
        }
        if(Watcher->First.Pass)LogEvent(Watcher->First);
        if(Watcher->Last.Pass!=Watcher->First.Pass)LogEvent(Watcher->Last);
        if(Watcher->Turn.Pass)LogEvent(Watcher->Turn);
        if(!Watcher->First.Pass && !Watcher->Turn.Pass)
            UE_LOG(LogTemp,Display,TEXT("QILAN_MILK_HIT stage=%s"),Watcher->Pre?TEXT("upstream"):Blocked?TEXT("auxiliary"):TEXT("servo"));
    }
}

bool FQilanHands::TryMoveTray(FJoinery& J,double T)
{
    using namespace QHandling;
    const FTransform Before=J.Pose(J.U),After=J.Pose(T);
    const FVector Translation=After.GetLocation()-Before.GetLocation();
    // A hinge traces a circular arc. Break it into short chords; translation
    // along a runner is linear, so a single continuous test suffices.
    const double Degrees=FMath::Abs(J.Angle*(Smooth(T)-Smooth(J.U)));
    const int32 Steps=FMath::Clamp(FMath::CeilToInt(Degrees/.831),1,128);
    TArray<UBoxComponent*,TInlineAllocator<8>> Riding;
    for(int32 I=0;I<Items.Num();++I)
    {
        const auto& Item=Items[I];
        UBoxComponent* C=Item.Shape.Get();
        if(!C||Item.Broken||I==Stowed)continue;
        if(FVector::DistSquared(C->GetComponentLocation(),Before.GetLocation())>
           FMath::Square(190.+J.Half.Size()+Item.Half.Size()+Translation.Size()))continue;
        auto Rigid=Shape(C);
        bool Passenger=false;
        const bool Stored=Joints.IsValidIndex(Item.HomeTray) && &Joints[Item.HomeTray]==&J;
        if((Item.Active || Stored) && Holding!=I && Degrees<.001)
        {
            const auto* Profile=Cast<UQilanEnvelope>(C);
            const FVector Sole=Profile ? Profile->Sole() :
                C->GetComponentLocation()-FVector(0.,0.,Rigid.extent({0,0,1}));
            for(const auto& B:J.Tray)
            {
                if(B.Role!=0)continue;
                const auto Shelf=B.At(Before);
                const FVector L=Shelf.InverseTransformPosition(Sole);
                const double Height=L.Z-B.Half.Z;
                if(FMath::Abs(L.X)<B.Half.X && FMath::Abs(L.Y)<B.Half.Y && Height>-.29 && Height<.35 &&
                   FMath::Abs(C->GetPhysicsLinearVelocity().Z)<14.)
                {Passenger=true;break;}
            }
        }
        if(Passenger){Riding.Add(C);continue;}
        FTransform Last=Before;
        for(int32 K=1;K<=Steps;++K)
        {
            const FTransform Goal=K==Steps?After:J.Pose(FMath::Lerp(J.U,T,double(K)/Steps));
            auto Invades=[&](const FTransform& Start,const FTransform& End,const FVector& Half)
            {
                const auto P=Shape(Start,Half);
                QClear::Hit Contact;
                QClear::sweep(P,Vec(End.GetLocation()-Start.GetLocation()),Rigid,.023,Contact);
                if(Contact.blocked && Contact.t<.9999)return true;
                if(Degrees<.001)return false;
                return QClear::clearance(Shape(End,Half),Rigid)<FMath::Min(.021,QClear::clearance(P,Rigid))-.002;
            };
            if(Invades(Last,Goal,J.Half))return false;
            for(const auto& B:J.Tray)if(Invades(B.At(Last),B.At(Goal),B.Half))return false;
            Last=Goal;
        }
    }
    // Check all carried articles before moving any. Do not close a tall item
    // into the worktop, pull it through a handle or leave it in the old drawer.
    for(auto* C:Riding)
    {
        QClear::Hit Contact;
        const auto Article=Shape(C);
        for(const auto& Weak:Colliders)
        {
            const auto* B=Weak.Get();
            if(!B || B==J.Proxy.Get() || Riding.Contains(B))continue;
            if(J.Tray.ContainsByPredicate([&](const FTrayMember& V){return V.Panel.Get()==B;}))continue;
            QClear::sweep(Article,Vec(Translation),Shape(B),.018,Contact);
            if(Contact.blocked && Contact.t<.9999)return false;
        }
    }
    for(auto* C:Riding)
    {
        C->SetWorldLocation(C->GetComponentLocation()+Translation,false,nullptr,ETeleportType::TeleportPhysics);
        C->WakeAllRigidBodies();
    }
    return true;
}

void FQilanHands::Advance(FJoinery& J,double Dt)
{
    if(J.U==J.Target || Dt<=0.)return;
    const bool Held=Pull.Active() && &J==&Joints[Pull.Index];
    if(Held && !Pull.Moved && J.Target==Pull.Expected)return;
    if(J.Target>J.U && Owner.Galley && !Owner.Galley->MayOpen(J.ID))
    {
        StopPanel(J);J.Target=0.;Blocked=true;return;
    }
    if(Held && Pull.Moved){Pull.Stepped=true;Pull.Fresh=false;Pull.Waiting=false;}
    if(Bakery && !Bakery->Permit(int32(&J-Joints.GetData())))
    {
        if(Held)Pull.Waiting=true;
        return;
    }
    if(J.Target>J.U && !J.Track.IsEmpty())
        for(const auto& K:Joints)if(&K!=&J && K.Track==J.Track && K.U>.003)
        {
            if(Held)Pull.Waiting=true;
            return;
        }
    const double Duration=FMath::Abs(J.Angle)>0.?.784:.53+J.Slide.Size()*.0048;
    const double T=J.Glide.Managed(J.Target)?
        J.Glide.Step(J.U,J.Target,Dt,FMath::Abs(J.Angle),J.Slide.Size()):
        FMath::FInterpConstantTo(J.U,J.Target,Dt,1./Duration);
    const auto P=J.Pose(T);
    if(!Owner.bFly && (FMath::Abs(J.Axis.Z)<.999 || J.ID.StartsWith(TEXT("GalleyWash_")) || J.ID==TEXT("BakeRunner_0_0")))
    {
        const FVector Eye=Owner.GetActorLocation();
        const auto Before=J.Pose(J.U);
        auto Enters=[&](const FTransform& A,const FTransform& B,const FVector& H)
        {
            const double Next=QHandling::HeadClearance(B,H,Eye,Owner.FootZ);
            return Next<17.2*17.2 && Next<QHandling::HeadClearance(A,H,Eye,Owner.FootZ);
        };
        if(Enters(Before,P,J.Half)){StopPanel(J);Blocked=true;return;}
        for(const auto& Part:J.Tray)
            if(Enters(Part.At(Before),Part.At(P),Part.Half)){StopPanel(J);Blocked=true;return;}
    }
    else if(!Owner.bFly)
    {
        const auto Eye=Owner.GetActorLocation();
        const auto Before=J.Pose(J.U);
        auto EntersUpright=[&](const FTransform& A,const FTransform& B,const FVector& Half)
        {
            if(B.GetLocation().Z+Half.Z<=Owner.FootZ+3. || B.GetLocation().Z-Half.Z>=Eye.Z+11.)return false;
            const double After=QHandling::Offset2(B,Eye,Half);
            return After<16.*16. && After<QHandling::Offset2(A,Eye,Half);
        };
        if(EntersUpright(Before,P,J.Half)){StopPanel(J);Blocked=true;return;}
        for(const auto& Part:J.Tray)
            if(EntersUpright(Part.At(Before),Part.At(P),Part.Half)){StopPanel(J);Blocked=true;return;}
    }
    if(!TryMoveTray(J,T))
    {
        if(Bakery)Bakery->Obstruction(int32(&J-Joints.GetData()));
        StopPanel(J);Blocked=true;return;
    }
    J.U=T;
    if(!Held && J.U==J.Target)J.Glide={};
    const auto Transform=J.Turn(T);
    for(auto& V:J.Parts)if(V.IsValid())V->SetWorldTransform(Transform);
    // TryMoveTray has already advanced supported bodies by this stroke.
    // Move the swept prismatic carrier in the very same frame. Generating
    // a second kinematic velocity made the tines strike their own glass.
    const auto Carrier=(!J.Tray.IsEmpty() && FMath::IsNearlyZero(J.Angle))?
        ETeleportType::TeleportPhysics:ETeleportType::None;
    if(J.Proxy.IsValid())J.Proxy->SetWorldTransform(P,false,nullptr,Carrier);
    for(const auto& B:J.Tray)
        if(B.Panel.IsValid())B.Panel->SetWorldTransform(B.At(P),false,nullptr,Carrier);
}
bool FQilanHands::CanPass(const FVector& From,const FVector& To,double Z) const
{
    if(Owner.Office && !Owner.Office->Pass(From,To,Z))return false;
    if(Owner.GrandTour && !Owner.GrandTour->Pass(From,To,Z))return false;
    if(Owner.Portals && !Owner.Portals->CanPass(From,To,Z))return false;
    for(const auto& J:Joints)
    {
        if(FMath::Abs(J.Axis.Z)<.999 || J.ID.StartsWith(TEXT("GalleyWash_")) || J.ID==TEXT("BakeRunner_0_0"))
        {
            const auto Pose=J.Pose(J.U);
            if(QHandling::BodyBarrier(Pose,J.Half,From,To,Z))return false;
            for(const auto& Part:J.Tray)
                if(QHandling::BodyBarrier(Part.At(Pose),Part.Half,From,To,Z))return false;
            continue;
        }
        if(J.U<=0.)continue;
        const auto T=J.Pose(J.U);
        auto NearUpright=[&](const FTransform& Pose,const FVector& Half)
        {
            if(Pose.GetLocation().Z+Half.Z<Z+16. || Pose.GetLocation().Z-Half.Z>Z+169.)return false;
            const double D=QHandling::Offset2(Pose,To,Half);
            return D<16.*16. && D<QHandling::Offset2(Pose,From,Half);
        };
        if(NearUpright(T,J.Half))return false;
        for(const auto& Part:J.Tray)
            if(NearUpright(Part.At(T),Part.Half))return false;
    }
    return true;
}
void FQilanHands::Tick(double Dt,double WallSeconds)
{
    ContactsForSeason();
    if(Fracture)Fracture->Begin(Dt);
#include "QilanClothProbe.inl"
    if(TestingDrops)
    {
        MeasureDrops(Dt);
#if !UE_BUILD_SHIPPING
        if(!ProbeLifts.IsEmpty() || Holding>=0)return;
#endif
    }
    if(Mode && (LastInput+=Dt)>3.6)Leave();
    Blocked=false;
    // Web clients can deliberately hold a slow, high resolution video mode.
    // Subdivide long frames for door guards, including sliding trays and
    // passengers. Never move the rigid-body integrator on an unbounded step.
    const double TravelTime=FMath::Clamp(TestingDrops?Dt:WallSeconds,0.,.45);
    if(Pull.Tick(TravelTime))RequestPanel();
    const bool HadMotion=JoineryMoving;
    JoineryMoving=false;
    for(auto& J:Joints)
    {
        if(J.Glide.State!=QPull::Motor::Mode::Automatic && !J.Glide.Managed(J.Target))J.Glide={};
        if(J.U==J.Target)continue;
        const int32 Pieces=FMath::Clamp(FMath::CeilToInt(TravelTime*40.),1,18);
        const double Step=TravelTime/double(Pieces);
        const double StartU=J.U;
        for(int32 I=0;I<Pieces && J.U!=J.Target;++I)
        {
            const double Last=J.U;
            Advance(J,Step);
            if(Last==J.U)break;
        }
        if(J.U!=StartU)
        {
            if(J.U==J.Target)Owner.NextSignal=0.f;
            else JoineryMoving=true;
        }
    }
    if(HadMotion!=JoineryMoving)Owner.NextSignal=0.f;
    if(PrevLift!=Owner.CarHeight || PrevDoor!=Owner.CarDoor)
    {
        const bool DoorMoved=PrevDoor!=Owner.CarDoor;
        PrevLift=Owner.CarHeight;PrevDoor=Owner.CarDoor;
        const double Aperture=QHandling::Smooth(PrevDoor);
        for(auto& H:Hull)if(H.Panel.IsValid())
        {
            if(H.Stop>=0 && (!DoorMoved || H.Stop!=Owner.Landing))continue;
            H.Panel->SetWorldLocation(H.Offset+FVector(H.Slide*Aperture,0.,
                H.Stop<0?PrevLift:QLift::Deck[H.Stop]));
        }
    }
    if(Mode)Select();
    if(Owner.Dew)Owner.Dew->Continue(Mode?Button:-1);
    if(Finding && Mode){
        if(Holding>=0 || (Owner.Showers && Owner.Showers->Captured()>=0) || (Owner.Cloth && Owner.Cloth->Clasped()>=0) || (Owner.Utilities && Owner.Utilities->Captured()>=0)){Markers.Reset();RefreshMarkers=0.;}
        else if((RefreshMarkers-=TravelTime)<=0.){LocateObjects();RefreshMarkers=.29;}
    }
    if(Bail.Phase)BailStep(Dt);
    else if(Lower.Run)LowerStep(Dt);
    else if(Holding>=0 && Hand.IsValid())
    {
        const FVector Eye=Owner.GetActorLocation();
        FRotator Wrist=Initial;
        Wrist.Yaw+=Owner.GetActorRotation().Yaw-ViewYaw;
        FVector GripPoint=Eye+Direction*Length;
        if(!Owner.Galley || !Owner.Galley->RackAim(GripPoint,Wrist,Dt))Wrist=Drinks->Wrist(Wrist,Dt);
        GripPoint=Drinks->WipeAim(GripPoint,Wrist,Dt);
        Drinks->GuideLift(GripPoint,Dt);
        if(Pickup.Active)
        {
            const FVector Measured=Items[Holding].Shape->GetComponentLocation();
            const FQuat Asked=Wrist.Quaternion();
            const double Arc=PickupWrist.AngularDistance(Asked);
            const double Limit=3.7*FMath::Clamp(Dt,0.,.04);
            const FQuat Trial=Arc>Limit && Arc>1.e-8?
                FQuat::Slerp(PickupWrist,Asked,Limit/Arc).GetNormalized():Asked;
            const FVector Centre=GripPoint+TouchBias-Trial.RotateVector(TouchArm);
            if(!Pickup.Filter(Measured,Centre,Arc,Dt,GripPoint))PickupWrist=Trial;
            Wrist=PickupWrist.Rotator();
        }
        if(Owner.Finder)Owner.Finder->Guide(GripPoint,Wrist);
        if(Grill)Grill->Guide(GripPoint,Wrist,TravelTime);
        if(Bakery)Bakery->Guide(GripPoint,Wrist,TravelTime);
        Gouache->Guide(GripPoint,Wrist,TravelTime);
        Granary->Guide(GripPoint,Wrist,TravelTime);
        if(Owner.Ice)Owner.Ice->Guide(GripPoint,Wrist);
        Reader->Guide(GripPoint,Wrist);
        Breakfast->Guide(GripPoint,Wrist,TravelTime);
        if(Owner.Portals)GripPoint=Owner.Portals->Reach(Eye,GripPoint,Blocked);
        MoveGrip(GripPoint,Wrist);
        if(FVector::DistSquared(Items[Holding].Shape->GetComponentLocation(),Eye)>FMath::Square(395.))Release(false);
    }
    for(auto& V:Items)
    {
        if(!V.Active || !V.Shape.IsValid())continue;
        const FVector P=V.Shape->GetComponentLocation();
        if(Owner.Water)
        {
            const bool WasSubmerged=V.Wet>0.;
            const int32 RigidIndex=int32(&V-Items.GetData());
            Owner.Water->FloatBody(V.Shape.Get(),V.Half,V.Kg,V.Volume,V.Wet,Dt,
                [this,RigidIndex](double LevelCm,double Covered)
                {
                    return TestingDrops?-1.:Drinks->Displace(RigidIndex,LevelCm,Covered);
                });
            if(WasSubmerged && V.Wet<=0.)V.Shape->SetAngularDamping(V.DrySpin);
        }
        if(TestingDrops)continue;
        if(P.Z < -944. || P.Z>1270. || P.X<0 || P.X>4500. || P.Y<-400 || P.Y>4100.)Reset(V);
    }
    if(!TestingDrops)Gouache->Tick(Dt);
    if(!TestingDrops)Drinks->Tick(Dt);
    if(!TestingDrops)Granary->Tick(Dt);
    if(!TestingDrops)Reader->Tick(Dt);
    if(!TestingDrops)Breakfast->Tick(Dt);
    if(Fracture)Fracture->Observe(Dt);
    // Every appliance sees the new contact edge before Model::Advance.
    if(Owner.Utilities)Owner.Utilities->Actuate(WallSeconds);
}
FString FQilanHands::Status() const
{
    const int32 H=Holding>=0?Holding:Picked;
    const int32 J=Panel>=0?Panel:Recent;
    static const TCHAR* Keys[]={TEXT("shut"),TEXT("call"),TEXT("B1"),TEXT("F1"),TEXT("F2"),TEXT("B2"),TEXT("RF")};
    static_assert(UE_ARRAY_COUNT(Keys)==QLift::StopCount+2);
    const bool LampKey=FQilanLamplight::IsButton(Button) && Owner.LocalLamps.IsValid();
    const bool ShadeKey=FQilanClothSystem::IsShade(Button) && Owner.Cloth.IsValid();
    const bool RadioKey=FQilanRemote::IsKey(Button) && Owner.Remote.IsValid();
    const bool FinderKey=FQilanFinder::Key(Button) && Owner.Finder.IsValid();
    const bool Touring=FQilanGT::Key(Button) && Owner.GrandTour.IsValid();
    const bool Feeding=FQilanFeeder::Key(Button) && Owner.Feeder.IsValid();
    const bool WorkKey=FQilanDesk::Key(Button) && Owner.StudyDesk.IsValid();
    const bool LawnKey=FQilanIrrigation::IsKey(Button) && Owner.Irrigation.IsValid();
    const bool OpticKey=FQilanTaskOptics::IsKey(Button) && Owner.TaskOptics.IsValid();
    const bool Fogged=FQilanDew::Key(Button)&&Owner.Dew.IsValid();
    const bool Raining=FQilanRain::IsButton(Button) && Owner.Showers.IsValid();
    const bool DoorKey=FQilanPortal::Key(Button) && Owner.Portals.IsValid();
    const bool LooseIce=FQilanIce::Key(Button) && Owner.Ice.IsValid();
    const bool Brewing=FQilanEspresso::IsKey(Button) && Owner.Espresso.IsValid();
    const bool PaintKey=FQilanGouache::Key(Button);
    const bool StoreKey=FQilanGranary::Key(Button);
    const bool RiverKey=FQilanRiver::Key(Button) && Owner.River.IsValid();
    const bool JadeKey=FQilanJade::IsKey(Button) && Owner.Jade.IsValid();
    const bool CueKey=FQilanCue::IsKey(Button)&&Owner.CueTable.IsValid();
    const bool GridKey=FQilanGrid::Key(Button)&&Owner.Utilities.IsValid();
    const FString ID=GridKey?FString(TEXT("net_"))+Owner.Utilities->Label(Button):FQilanRally::Key(Button)?FQilanRally::Action(Button):CueKey?FString(TEXT("CueTable")):LooseIce?FString::Printf(TEXT("ice_%d"),Button-960):Feeding?FQilanFeeder::Label(Button):RiverKey?Owner.River->Label(Button):JadeKey?Owner.Jade->Label(Button):FQilanStride::Key(Button)?FQilanStride::Action(Button):Touring?Owner.GrandTour->Action(Button):PaintKey?FQilanGouache::Identifier(Button):StoreKey?FQilanGranary::Identifier(Button):Brewing?Owner.Espresso->Label(Button):FinderKey?FString::Printf(TEXT("finder%d"),Button-880):WorkKey?Owner.StudyDesk->Identifier(Button):LawnKey?Owner.Irrigation->Label(Button):DoorKey?Owner.Portals->Focus(Button):Fogged?FString::Printf(TEXT("dew%d"),Button-1060):Raining?FString::Printf(TEXT("rain%d"),Button-140):OpticKey?Owner.TaskOptics->Action(Button):RadioKey?Owner.Remote->Action(Button):ShadeKey?Owner.Cloth->Action(Button):LampKey?Owner.LocalLamps->Action(Button):Button>=420?FString():Button>=200?Owner.Galley->Action(Button):Button>=120?FString::Printf(TEXT("tap%d"),Button-120):
        Button>=100?FString::Printf(TEXT("laundry%d"),Button-100):Button>=60?FString::Printf(TEXT("unit%d"),Button-60):Button>=40?FString::Printf(TEXT("media%d"),Button-40):Button>=20?FString::Printf(TEXT("line%d"),Button-20):Button!=-4?FString(Keys[Button+2]):H>=0?Items[H].ID:Panel>=0?Joints[Panel].ID:Liquid.Label;
    const FString Last=Recent<0?FString():Joints[Recent].ID;
    const int32 Kind=GridKey?39:FQilanRally::Key(Button)?35:LooseIce?25:CueKey?37:Feeding?26:Reader->Held()?27:RiverKey?38:JadeKey?(Button>=1140?36:29):FQilanStride::Key(Button)?31:Touring?24:PaintKey?30:StoreKey?22:Brewing?21:FinderKey?23:WorkKey?18:LawnKey?20:DoorKey?17:Fogged?32:Raining?16:OpticKey?19:RadioKey?15:ShadeKey?14:LampKey?13:Button>=420?0:Button>=200?12:Button>=120?11:Button>=100?9:Button>=60?10:Button>=40?8:Button>=20?7:Button!=-4?6:H>=0?1:Panel>=0?(Joints[Panel].Angle==0?3:2):Liquid.Index>=0?(Liquid.Ring?5:4):0;
    const double U=J<0?0.:QHandling::Smooth(Joints[J].U);
    const int32 Observe=PaintKey?Gouache->Subject(Button):StoreKey?Granary->Subject():H>=0?H:LastBody;
    const auto* Body=Observe>=0?Items[Observe].Shape.Get():nullptr;
    const FVector P=Body?Body->GetComponentLocation()*.01:FVector::ZeroVector;
    const float Speed=Body?float(Body->GetPhysicsLinearVelocity().Size()*.01):0.f;
    const bool SeatKey=FQilanStudySeat::Key(Button);
    return FString::Printf(TEXT(",\"hand\":{\"on\":%d,\"focus\":\"%s\",\"kind\":%d,\"held\":%d,\"pos\":[%.3f,%.3f,%.3f],\"last\":\"%s\",\"open\":%.3f,\"target\":%d,\"block\":%d,\"reach\":%.2f,\"speed\":%.3f,\"tracked\":\"%s\",\"valve\":%d,\"locating\":%d,\"nearby\":[%s],\"grams\":%d%s}"),
        int32(Mode),SeatKey?*FQilanStudySeat::Label(Button):*ID,SeatKey?28:Kind,int32(Holding>=0),P.X,P.Y,P.Z,*Last,U,J<0?0:int32(Joints[J].Target>=.5),int32(Blocked),Length*.01,Speed,Observe>=0?*Items[Observe].ID:TEXT(""),NearbyTap(),int32(Finding),*Markers,H>=0?int32(FMath::RoundToInt(Items[H].Kg*1000.)):0,*(Drinks->Status(Observe)+Breakfast->Status(Observe)+Granary->Status()+Reader->Status()+CarryReadout()+SetDownReadout()+BailReadout()+PanelReadout()+Gouache->Status()+DialReading(Observe)+(Grill?Grill->HandStatus(Observe):FString())+(Bakery?Bakery->HandStatus(Observe):FString())))+(Fracture?Fracture->Status(Observe):FString());
}
FString FQilanHands::Hint() const
{
    if(Reader->Held())return Reader->Hint();
    if(Breakfast->KnifeHeld())return Breakfast->Assisting()?
        TEXT("Guide the point to the open berry preserve, then stroke across the croissant. L to finish."):
        TEXT("L to dip, spread or rinse the table knife");
    const FString WashHint=Gouache->Hint();
    if(!WashHint.IsEmpty())return WashHint;
    const FString Storage=Granary->Hint();
    if(!Storage.IsEmpty())return Storage;
    if(FQilanRiver::Key(Button) && Owner.River)return Owner.River->Hint(Button);
    if(FQilanCue::IsKey(Button)&&Owner.CueTable)return TEXT("Play eight-ball at the real table");
    if(FQilanJade::IsKey(Button) && Owner.Jade)return Owner.Jade->Hint(Button);
    if(Owner.Jade && Button==-4 && Picked<0 && Panel<0 && Holding<0 && !FetchNext && !Finding)
    {
        const FString TableHint=Owner.Jade->Hint(INDEX_NONE);
        if(!TableHint.IsEmpty())return TableHint;
    }
    if(FQilanGrid::Key(Button) && Owner.Utilities)return Owner.Utilities->Hint(Button);
    if(FQilanRally::Key(Button))return FQilanRally::Help(Button);
    if(FQilanStride::Key(Button))return FQilanStride::Help(Button);
    if(FQilanFinder::Key(Button))return TEXT("Operate camera control");
    if(FQilanIce::Key(Button) && Owner.Ice)return TEXT("Collect spilled ice");
    if(FQilanEspresso::IsKey(Button) && Owner.Espresso)return Owner.Espresso->Hint(Button);
    if(FQilanGT::Key(Button) && Owner.GrandTour)return Owner.GrandTour->Hint(Button);
    if(FQilanFeeder::Key(Button) && Owner.Feeder)return Owner.Feeder->Hint(Button);
    if(FQilanDesk::Key(Button))return TEXT("Use the solar study or change cabinet light");
    if(FQilanIrrigation::IsKey(Button))return TEXT("Click to switch the rotary sprinkler circuit");
    if(FQilanTaskOptics::IsKey(Button) && Owner.TaskOptics)return Owner.TaskOptics->Hint(Button);
    if(FQilanStudySeat::Key(Button))return FQilanStudySeat::Hint(Button);
    if(Owner.Remote && FQilanRemote::IsKey(Button))return Owner.Remote->Hint(Button);
    if(FQilanLamplight::IsButton(Button) && Owner.LocalLamps)return Owner.LocalLamps->Hint(Button);
    if(FQilanClothSystem::IsFabric(Button))return TEXT("Hold a fold, drag to pull, then release.");
    if(FQilanClothSystem::IsShade(Button))return TEXT("Drag curtain along the rail. Click for motor or stop.");
    if(Button>=200 && Button<420)return Owner.Galley->Hint(Button);
    if(FQilanPortal::Key(Button) && Owner.Portals)return Owner.Portals->Hint(Button);
    if(FQilanDew::Key(Button)&&Owner.Dew)return Owner.Dew->Hint(Button);
    if(FQilanRain::IsButton(Button) && Owner.Showers)return Owner.Showers->Hint(Button);
    if(Button>=120 && Button<132)return Owner.Plumbing->IsOpen(Button-120)?TEXT("Click to close the tap"):TEXT("Click to open the tap");
    if(Button>=100 && Button<110)return Owner.LaundryHint(Button-100);
    if(Button>=60 && Button<70)return Owner.Facilities->Hint(Button-60);
    if((HoldingRemote() || Button>=40) && !Owner.AVSupply(HoldingRemote()?0:Button-40))return TEXT("AV supply off");
    if(Holding>=0 && Owner.Galley)
    {
        const FString Guide=Owner.Galley->RackHint();
        if(!Guide.IsEmpty())return Guide;
    }
    if(Grill)
    {
        const FString Advice=Grill->Hint(Holding>=0?Holding:Picked);
        if(!Advice.IsEmpty())return Advice;
    }
    if(Bakery)
    {
        const FString Advice=Bakery->Hint(Holding>=0?Holding:Picked,Panel);
        if(!Advice.IsEmpty())return Advice;
    }
    const FString SoapGuide=Drinks->PumpHint(Holding>=0?Holding:Picked);
    if(!SoapGuide.IsEmpty())return SoapGuide;
    if(Drinks->Contains(Holding)||Drinks->IsPad(Holding))return Drinks->Hint(Holding);
    if(Owner.Remote && Owner.Remote->Handles(Holding))return Owner.Remote->Hint(INDEX_NONE);
    if(Lower.Run)return TEXT("Lowering gently   /   Enter to cancel");
    if(HoldingRemote())return TEXT("U   TV power       Scroll   Reach       Release   Drop");
    if(Holding>=0)return TEXT("Scroll reach    Enter set down    Right button throw    Release drop    Z restore");
    if(Button>=40)return Owner.DeviceOn(Button-40)?TEXT("Click to switch off"):TEXT("Click to switch on");
    if(Button>=20)return TEXT("Click to toggle circuit");
    if(Button!=-4)return TEXT("Click to use the lift panel");
    if(Pull.Active())return Pull.Denied?TEXT("Locked"):Pull.Halted?TEXT("Obstructed"):TEXT("Drag or wheel    /    Release to hold");
    if(Panel>=0 && Joints[Panel].ID==TEXT("EmberHood"))return Joints[Panel].Target>=.5?TEXT("Lift grill lid"):TEXT("Lower grill lid");
    if(Panel>=0)return Joints[Panel].Target>=.5?TEXT("Click to close    /    Drag"):TEXT("Click to open    /    Drag");
    if(Picked>=0)return TEXT("Hold left mouse to lift");
    if(Liquid.Index>=0)return Liquid.Ring?TEXT("Click to push the float"):TEXT("Click to stir the water");
    return TEXT("Point at an object or a cabinet door     /     Z restore");
}
