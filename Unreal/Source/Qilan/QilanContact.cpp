#include "QilanHandling.h"
#include "QilanDrinks.h"
#include "QilanPawn.h"
#include "QilanClearance.h"
#include "QilanEnvelope.h"
#include "QilanSquall.h"
#include "QilanSnowFreight.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConvexElem.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"
#include "QilanSnowContact.inl"
#include "RallyRailFilter.h"

namespace
{
    // The optical glass is authored as a single top face. Its matching
    // furniture box is still needed for the hand's conservative sweeps. A
    // full box in the Chaos solve, however, kicks a convex bottle away from
    // the glass even when falling vertically. Complete the real mesh instead.
    bool CompleteGlassBearing(const UBoxComponent* Box,TArray<FVector>& Points,TArray<int32>& Faces)
    {
        const FVector Extent=Box->GetScaledBoxExtent();
        const FVector Top=Box->GetComponentLocation()+FVector(0.,0.,Extent.Z);
        auto Inside=[&](int32 K)
        {
            const FVector P=Points[K]-Top;
            // A container can rest exactly on the glass. Use just the rounded
            // corners of the shelf, then verify its complete loop and area.
            const double DX=Extent.X-FMath::Abs(P.X),DY=Extent.Y-FMath::Abs(P.Y);
            return FMath::Abs(P.Z)<.002 && DX>=-.10 && DX<=1.12 && DY>=-.10 && DY<=1.12;
        };
        // Accept a simple, planar, fully supported polygon only. Reject trim,
        // incomplete tops, holes, reversed normals and movable shelving.
        TArray<FIntPoint,TInlineAllocator<16>> Boundary;
        TArray<int32,TInlineAllocator<16>> Vertex;
        TArray<int32,TInlineAllocator<32>> Above;
        double Area=0.;
        for(int32 J=0;J<Faces.Num();J+=3)
        {
            const int32* F=Faces.GetData()+J;
            if(!Inside(F[0]) || !Inside(F[1]) || !Inside(F[2]))continue;
            const auto N=FVector::CrossProduct(Points[F[1]]-Points[F[0]],Points[F[2]]-Points[F[0]]);
            if(N.Z>=-.00001 || Above.Num()>=90)return false;
            Area-=N.Z*.5;
            for(int32 K=0;K<3;K++)
            {
                const int32 A=F[K],B=F[(K+1)%3];
                Above.Add(Vertex.AddUnique(A));
                if(!Boundary.RemoveSingle(FIntPoint(B,A)))Boundary.Emplace(A,B);
            }
        }
        if(Above.Num()<6 || FMath::Abs(Area/(4.*Extent.X*Extent.Y)-1.)>.01 ||
           Boundary.Num()!=Vertex.Num() || Above.Num()!=3*(Vertex.Num()-2))return false;
        for(int32 K:Vertex)
        {
            int32 Up=0,Down=0;
            for(const auto& E:Boundary){Up+=int32(E.X==K);Down+=int32(E.Y==K);}
            if(Up!=1 || Down!=1)return false;
        }
        const int32 Base=Points.Num();
        for(int32 I:Vertex)
        {
            const FVector Lower=Points[I]-FVector(0.,0.,2.*Extent.Z);
            Points.Add(Lower);
        }
        for(int32 I=0;I<Above.Num();I+=3)
        {
            Faces.Add(Base+Above[I]);Faces.Add(Base+Above[I+2]);Faces.Add(Base+Above[I+1]);
        }
        for(const auto& Edge:Boundary)
        {
            const int32 A=Base+Vertex.Find(Edge.X),B=Base+Vertex.Find(Edge.Y);
            Faces.Add(Edge.Y);Faces.Add(Edge.X);Faces.Add(A);
            Faces.Add(Edge.Y);Faces.Add(A);Faces.Add(B);
        }
        return true;
    }
}

UPhysicalMaterial* FQilanHands::Finish(int32 Style)
{
    check(Style>=0 && Style<int32(UE_ARRAY_COUNT(Materials)));
    if(Materials[Style].IsValid())return Materials[Style].Get();
    auto* M=NewObject<UPhysicalMaterial>(Owner.Site);
    // First eight slots also identify static triangle banks in rigid.bin.
    // Dry contact values remain immutable while local wetness is blended.
    struct FResponse { float Friction,Static,Restitution; };
    static constexpr FResponse Surface[]={
        {.590f,.692f,.075f}, // Stone
        {.490f,.592f,.105f}, // Timber
        {.330f,.432f,.120f}, // Metal
        {.530f,.632f,.035f}, // Wet rock
        {.760f,.862f,.063f}, // Bark
        {.840f,.942f,.012f}, // Soil
        {.390f,.492f,.080f}, // Ceramic foot
        {.730f,.832f,.038f}, // Textile
        {.190f,.231f,.091f}, // Polished drinkware
        {.320f,.395f,.095f}, // Clear and amber bottles
        {.790f,.911f,.067f}, // Rubber pads
        {.460f,.551f,.104f}, // Polymer casing
        {.354f,.440f,.032f}, // Dry bar soap
        {.585f,.695f,.044f}, // Leather and binding
        {.653f,.784f,.157f}, // Rind
        {.550f,.668f,.042f}, // Paper-backed chip
    };
    static_assert(UE_ARRAY_COUNT(Surface)==UE_ARRAY_COUNT(Materials));
    M->Friction=Surface[Style].Friction;
    M->StaticFriction=Surface[Style].Static;
    M->Restitution=Surface[Style].Restitution;
    Materials[Style]=M;
    return M;
}

void FQilanHands::Simulate(FRigid& V)
{
    if(V.Broken)return;
    auto* C=V.Shape.Get();
    if(!C)return;
    if(!V.Active)
    {
        C->SetSimulatePhysics(true);
        C->SetMassOverrideInKg(NAME_None,float(V.Kg),true);
        // MassShift is measured from the authored origin. A compound's
        // unadjusted centre already accounts for the distribution of volume.
        C->SetCenterOfMass(FVector::ZeroVector);
        V.NaturalCentre=C->GetComponentTransform().InverseTransformPosition(C->GetCenterOfMass());
        C->SetCenterOfMass(V.MassShift-V.NaturalCentre);
        C->SetLinearDamping(.27f);C->SetAngularDamping(V.DrySpin);
        C->SetUseCCD(true);
        V.Active=true;
    }
    C->WakeAllRigidBodies();
}

void FQilanHands::LoadContacts(const TSharedPtr<FJsonObject>& World)
{
    const double T0=FPlatformTime::Seconds();
    const auto& Info=World->GetObjectField(TEXT("staticFit"));
    const FString File=ContactDirectory()/TEXT("rigid.bin");
    TArray<uint8> Data;
    if(!FFileHelper::LoadFileToArray(Data,*File) || Data.Num()!=Info->GetIntegerField(TEXT("bytes")))
    {
        UE_LOG(LogTemp,Error,TEXT("QILAN_SOLID bad contact mesh size"));
        return;
    }
    FMemoryReader Input(Data);
    uint32 Magic=0,Count=0;
    Input << Magic << Count;
    if(Magic!=0x514D3531u || Count>1024u || Count!=uint32(Info->GetIntegerField(TEXT("chunks"))))
    {
        UE_LOG(LogTemp,Error,TEXT("QILAN_SOLID contact header mismatch"));
        return;
    }
    const TArray<FVector> Normals;
    const TArray<FVector2D> UV;
    const TArray<FColor> Colors;
    const TArray<FProcMeshTangent> Tangents;
    TArray<FVector> Corners;
    TArray<FVector3f> Local;
    TArray<int32> Index;
    TArray<UBoxComponent*> Shelves;
    for(const auto& Weak:Colliders)
    {
        UBoxComponent* ThinSupport=Weak.Get();
        if(!ThinSupport || ThinSupport->GetCollisionEnabled()!=ECollisionEnabled::PhysicsOnly ||
           ThinSupport->GetMobility()!=EComponentMobility::Static || !ThinSupport->GetComponentQuat().IsIdentity(1.e-6))continue;
        const FVector E=ThinSupport->GetScaledBoxExtent();
        if(E.Z>=.2 && E.Z<=.60 && FMath::Min(E.X,E.Y)>=6.)Shelves.Add(ThinSupport);
    }
    int32 Triangles=0;
    for(uint32 I=0;I<Count;++I)
    {
        uint32 NV=0,NF=0,Flags=0,Kind=0;
        Input << NV << NF << Flags << Kind;
        if(Input.IsError() || NV<3 || NF<1 || Flags>15 || Kind>=8 || NV>2100000 || NF>4200000 ||
           Input.TotalSize()-Input.Tell()<int64(NV+NF)*12)
        {
            UE_LOG(LogTemp,Error,TEXT("QILAN_SOLID bad section %u"),I);
            return;
        }
        static_assert(sizeof(FVector3f)==12);
        Local.SetNumUninitialized(NV,EAllowShrinking::No);
        Corners.SetNumUninitialized(NV,EAllowShrinking::No);
        Index.SetNumUninitialized(NF*3,EAllowShrinking::No);
        Input.Serialize(Local.GetData(),int64(NV)*12);
        Input.Serialize(Index.GetData(),int64(NF)*12);
        for(uint32 V=0;V<NV;++V)Corners[V]=FVector(Local[V]);
        for(int32 J:Index)
            if(uint32(J)>=NV){UE_LOG(LogTemp,Error,TEXT("QILAN_SOLID invalid index"));return;}
        TArray<UBoxComponent*,TInlineAllocator<4>> Complete;
        if(Kind==6 && Flags==15)
            for(UBoxComponent* Shelf:Shelves)
                if(Shelf->GetCollisionEnabled()==ECollisionEnabled::PhysicsOnly &&
                   CompleteGlassBearing(Shelf,Corners,Index))Complete.Add(Shelf);
        if(Owner.TableRobot(0)){
            const auto Slice=QRallyRail::Locate(Kind,Flags,Local.GetData(),Local.Num(),Index.GetData(),Index.Num());
            if(Slice.count>0){
                Index.RemoveAt(Slice.begin,Slice.count,EAllowShrinking::No);
                NF=uint32(Index.Num()/3);
                UE_LOG(LogTemp,Display,TEXT("QILAN_RETIRED_TRACK group=%u removed=%d"),I,Slice.count/3);
            }
        }
        auto* C=NewObject<UProceduralMeshComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Static);
        C->SetupAttachment(Owner.Site->GetRootComponent());
        C->SetVisibility(false);
        C->SetHiddenInGame(true);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
        C->SetCanEverAffectNavigation(false);
        C->SetGenerateOverlapEvents(false);
        C->SetCollisionObjectType(ECC_WorldStatic);
        C->SetCollisionResponseToAllChannels(ECR_Ignore);
        C->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
        C->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
        C->SetCollisionEnabled((Flags&(1u<<Owner.Season))?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
        C->SetPhysMaterialOverride(Finish(Kind));
        C->bUseAsyncCooking=false;
        C->bUseComplexAsSimpleCollision=true;
        C->CreateMeshSection(0,Corners,Index,Normals,UV,Colors,Tangents,true);
        C->SetMeshSectionVisible(0,false);
        C->RegisterComponent();
        FContactSection& Section=Contacts.AddDefaulted_GetRef();
        Section.Surface=C;Section.Seasons=Flags;Section.Style=int32(Kind);
        if(!Complete.IsEmpty() && C->IsPhysicsStateCreated())
        {
            for(UBoxComponent* Shelf:Complete)Shelf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            UE_LOG(LogTemp,Display,TEXT("QILAN_BEARING section=%u panels=%d closed_faces=%d"),
                I,Complete.Num(),Index.Num()/3-int32(NF));
        }
        Triangles+=Index.Num()/3;
    }
    ContactSeason=Owner.Season;
    UE_LOG(LogTemp,Display,TEXT("QILAN_SOLID sections=%d triangles=%d boxes=%d pocket=%d seconds=%.3f"),
        Contacts.Num(),Triangles,Colliders.Num(),PocketBoxes.Num(),FPlatformTime::Seconds()-T0);
    PrepareSnowBed();
}

void FQilanHands::ContactsForSeason()
{
    if(ContactSeason==Owner.Season || Contacts.IsEmpty())return;
    if(Owner.Season==3)SwitchSnowBed(true);
    for(const FContactSection& S:Contacts)
        if(S.Seasons!=15 && S.Surface.IsValid())
            S.Surface->SetCollisionEnabled((S.Seasons&(1u<<Owner.Season))?
                ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
    if(ContactSeason==3)SwitchSnowBed(false);
    ContactSeason=Owner.Season;
}

bool FQilanHands::CheckPocket(int32 Index,const FVector& Destination)
{
    if(!PocketBoxes.IsValidIndex(Index))return true;
    UBoxComponent* C=PocketBoxes[Index].Get();
    if(!C)return true;
    const auto& Door=Owner.Sliders[Index];
    const FVector Target=Destination+FVector(0,0,(Door.Height-6.7)*.5+1.2);
    const auto Vec=[](const FVector& V){return QClear::V{V.X,V.Y,V.Z};};
    const auto Shape=[&](const UBoxComponent* B)
    {
        const auto Q=B->GetComponentQuat();
        return QClear::OBB{Vec(B->GetComponentLocation()),Vec(B->GetScaledBoxExtent()),
                {Vec(Q.GetAxisX()),Vec(Q.GetAxisY()),Vec(Q.GetAxisZ())}};
    };
    const auto A=Shape(C);
    const auto Delta=Vec(Target-C->GetComponentLocation());
    for(const auto& V:Items)
    {
        if(!V.Shape.IsValid())continue;
        QClear::Hit Contact;
        QClear::sweep(A,Delta,Shape(V.Shape.Get()),.021,Contact);
        if(Contact.blocked && Contact.t<1.)return false;
    }
    C->SetWorldLocation(Target);
    return true;
}


// One short ray per *contact*, not per frame or per browser. Only accept the
// same static scene components that supply friction and restitution to Chaos.
int32 FQilanHands::Footing(const FVector& Sole,const FVector& Along,double& Damp)const
{
    const auto* World=Owner.GetWorld();
    if(!World)return -1;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(QilanFooting),true,&Owner);
    FHitResult Surface;
    double Top=Sole.Z-14.1;
    int32 Family=-1;
    if(World->LineTraceSingleByChannel(Surface,Sole+FVector(0.,0.,10.4),Sole-FVector(0.,0.,14.1),ECC_Visibility,Query)
        && Surface.ImpactNormal.Z>=.47)
    {
        for(const auto& Section:Contacts)
        {
            if(Section.Surface.Get()!=Surface.GetComponent())continue;
            Top=Surface.ImpactPoint.Z;Family=Section.Style;break;
        }
    }
    // Terrain beds, many sills, and precise floor supports are PhysicsOnly
    // boxes. Keep them out of normal sight traces. The same half extents and
    // floor-finish table let the foot choose the topmost bearing underneath.
    auto Sample=[&](const auto& B,int32 Style)
    {
        const double Z=B.Center.Z+FMath::Max(B.Half.Z,.13);
        // Broad support slabs lie up to 2 mm above the recesses of the wood
        // grain. At that seam retain the actual finish, never the backing slab.
        const double Grain=(Family>0 && Style==0)?.275:.039;
        if(Z<=Top+Grain || Z>Sole.Z+10.4)return;
        const double X=Sole.X-B.Center.X,Y=Sole.Y-B.Center.Y;
        if(FMath::Abs(X*B.C+Y*B.S)>FMath::Max(B.Half.X,.13) || FMath::Abs(Y*B.C-X*B.S)>FMath::Max(B.Half.Y,.13))return;
        Top=Z;Family=Style;
    };
    for(int32 I=0;I<Owner.Solids.Num();++I)
        if(!Owner.WalkOnly.Contains(I))Sample(Owner.Solids[I],0);
    for(const auto& B:Owner.BathSupports)Sample(B,0);
    for(int32 I=0;I<Owner.HandSupports.Num();++I)
        Sample(Owner.HandSupports[I],BearingFinish.FindRef(I));
    if(Family>=0 && Drinks)Damp=Drinks->DampUnder(FVector(Sole.X,Sole.Y,Top),Along);
    return Family;
}
