#include "QilanGalley.h"
#include "QilanPawn.h"
#include "QilanWashSurface.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

// Use the same probe lighting as the tap, liquid surfaces and airborne drops.
// UV0 stores opacity and foam. VertexColor holds the linear scattering tint.
struct FQilanGalley::FBasin
{
    TWeakObjectPtr<UProceduralMeshComponent> Water;
    TArray<FVector> V,N;
    TArray<int32> F;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    QDrawerWater::FSlosh Wave;
    double Depth=0.,Volume=-1.,LastU=-1.,Next=0.;
    bool bShown=false,bMissing=false,bStill=false,bSudsy=false;

    UProceduralMeshComponent* Obtain(AActor& Host,UMaterialInterface* Mat)
    {
        if(auto* Part=Water.Get())return Part;
        if(bMissing)return nullptr;
        if(!Mat)
        {
            bMissing=true;
            UE_LOG(LogTemp,Warning,TEXT("QILAN_GALLEY drawer film unavailable: MI_WaterThread"));
            return nullptr;
        }
        auto* Part=NewObject<UProceduralMeshComponent>(&Host);
        Host.AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Host.GetRootComponent());
        Part->SetGenerateOverlapEvents(false);Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);Part->SetVisibleInRayTracing(false);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetAffectDynamicIndirectLighting(false);Part->SetAffectDistanceFieldLighting(false);
        Part->SetMaterial(0,Mat);Part->SetTranslucentSortPriority(1);
        Part->SetVisibility(false);Part->RegisterComponent();
        Water=Part;
        // Allocate once. Water and timers are independent between drawers.
        constexpr int32 Count=QDrawerWater::Vertices;
        V.SetNumUninitialized(Count);N.SetNumUninitialized(Count);
        UV.SetNumUninitialized(Count);Colors.SetNumUninitialized(Count);
        Tangents.SetNum(Count);
        F.Reset(3*QDrawerWater::Triangles);
        constexpr int32 W=QDrawerWater::NX,H=QDrawerWater::NY;
        for(int32 Y=0;Y<H-1;++Y)
        {
            for(int32 X=0;X<W-1;++X)
            {
                const int32 A=X+Y*W,B=A+1,C=A+W,D=C+1;
                // UE draws the reverse winding of the geometric +Z normal.
                F.Add(A);F.Add(D);F.Add(B);F.Add(A);F.Add(C);F.Add(D);
            }
        }
        return Part;
    }
    void Hide()
    {
        if(!bShown)return;
        if(auto* Part=Water.Get())Part->SetVisibility(false);
        bShown=false;
    }
    void Surface(UProceduralMeshComponent& Mesh)
    {
        constexpr int32 W=QDrawerWater::NX,H=QDrawerWater::NY;
        const FLinearColor Color=bSudsy?FLinearColor(.098f,.132f,.138f):FLinearColor(.052f,.087f,.096f);
        for(int32 Y=0;Y<H;++Y)
        {
            for(int32 X=0;X<W;++X)
            {
                const int32 I=X+Y*W;
                const auto P=QDrawerWater::Sample(X,Y,Depth,Wave,bSudsy);
                V[I]=FVector(P.X,P.Y,P.Z);
                Colors[I]=Color;
                UV[I]=FVector2D(P.Alpha,P.Foam);
            }
        }
        for(int32 Y=0;Y<H;++Y)
        {
            for(int32 X=0;X<W;++X)
            {
                const int32 I=X+Y*W;
                const FVector R=V[X+1<W?I+1:I]-V[X>0?I-1:I];
                const FVector T=V[Y+1<H?I+W:I]-V[Y>0?I-W:I];
                N[I]=FVector::CrossProduct(R,T).GetSafeNormal(1.e-17,FVector::UpVector);
                Tangents[I]=FProcMeshTangent(R.GetSafeNormal(1.e-12,FVector::ForwardVector),false);
            }
        }
        if(Mesh.GetNumSections())
            Mesh.UpdateMeshSection_LinearColor(0,V,N,UV,Colors,Tangents,false);
        else Mesh.CreateMeshSection_LinearColor(0,V,F,N,UV,Colors,Tangents,false,false);
    }
    void Update(AActor& Host,UMaterialInterface* Material,const FTransform& Pose,double U,double Ml,double Dt,double DistanceSq,
                bool Rinsed,bool Sudsy)
    {
        auto* Part=Obtain(Host,Material);
        if(!Part)return;
        // Visibility follows actual rail travel, never an inferred door speed.
        if(!bShown || LastU!=U)Part->SetWorldTransform(Pose);
        LastU=U;
        const bool Fresh=!bShown || bSudsy!=Sudsy || FMath::Abs(Volume-Ml)>.15;
        if(!bShown)Wave.Wake(U,Rinsed);
        if(Fresh)
        {
            Depth=QDrawerWater::Level(Ml);
            Volume=Ml;bSudsy=Sudsy;
        }
        Wave.Move(U,Dt,Depth);
        Next-=Dt;
        if(!Fresh && ((bStill && Wave.Idle()) || Next>0.))return;
        Next=DistanceSq<170.*170.?1./30.:1./14.;
        bStill=Wave.Idle();
        Surface(*Part);
        if(!bShown){Part->SetVisibility(true);bShown=true;}
    }
};

void FQilanGalley::WashFaces(double Dt)
{
    if(!Owner.Site)return;
    for(int32 I=0;I<2;++I)
    {
        const int32 Zone=QKitchen::Wash0+I;
        const auto& A=Sim.U[Zone];
        auto& Basin=Basins[I];
        // A tiny remainder stays under the filter. Closed drawers, empty
        // tubs and distant cameras incur no draw, uploads or component work.
        if(A.Water<28. || A.Door<.046)
        {
            if(Basin)Basin->Hide();
            continue;
        }
        const FVector Base(2758.3,1140.,I==0?15.7:50.8);
        const auto Pose=FTransform(Base)*Turn(Zone);
        const double D2=FVector::DistSquared(Owner.GetActorLocation(),Pose.GetTranslation());
        if(D2>435.*435.)
        {
            if(Basin)Basin->Hide();
            continue;
        }
        if(!Basin)Basin=MakeShared<FBasin>();
        const bool Wash=A.Saved==QKitchen::EStage::Wash;
        Basin->Update(*Owner.Site,Owner.FlowSurface(false),Pose,A.Door,A.Water,Dt,D2,Wash || A.Saved==QKitchen::EStage::Rinse,Wash);
    }
}

