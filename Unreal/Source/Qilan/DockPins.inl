// Coupler for QilanHome. Units in cm. The four mesh components carry only
// the contact details; chassis and station retain their original collision.
#pragma once
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace QDomestic
{
struct FDockSkin
{
    TArray<FVector> Vert, Norm;
    TArray<FVector2D> UV;
    TArray<int32> Tri;
    void Turn(const FVector& Centre,const FVector& Axis,const TArray<FVector2D>& Profile)
    {
        constexpr int32 Count=32;
        const FVector Tangent=FVector::CrossProduct(Axis,FVector::UpVector).GetSafeNormal();
        const FVector Second=FVector::CrossProduct(Axis,Tangent);
        const int32 Begin=Vert.Num();
        for(int32 K=0;K<Profile.Num();++K){
            const FVector2D P=Profile[K];
            const FVector2D Slope=Profile[FMath::Min(K+1,Profile.Num()-1)]-Profile[FMath::Max(0,K-1)];
            for(int32 J=0;J<=Count;++J){
                const double Phase=double(J)/double(Count),A=Phase*6.283185307179586;
                const FVector Radial=Tangent*FMath::Cos(A)+Second*FMath::Sin(A);
                Vert.Add(Centre+Axis*P.X+Radial*P.Y);
                const FVector N=P.Y==0.?Axis*(K==0?-1.:1.):(Radial*Slope.X-Axis*Slope.Y).GetSafeNormal();
                Norm.Add(N);
                UV.Emplace(Phase,double(K)/double(Profile.Num()-1));
                if(J==Count || K==0)continue;
                const int32 L=Begin+(K-1)*(Count+1)+J,H=L+Count+1;
                if(Profile[K-1].Y>0.){Tri.Add(L);Tri.Add(H);Tri.Add(L+1);}
                if(P.Y>0.){Tri.Add(L+1);Tri.Add(H);Tri.Add(H+1);}
            }
        }
    }
    UPrimitiveComponent* Submit(AActor* Site,UMaterialInterface* Finish,const FVector& Origin)
    {
        auto* Skin=NewObject<UProceduralMeshComponent>(Site);
        Site->AddInstanceComponent(Skin);
        Skin->SetMobility(EComponentMobility::Movable);
        Skin->SetupAttachment(Site->GetRootComponent());
        Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Skin->SetCanEverAffectNavigation(false);
        Skin->SetGenerateOverlapEvents(false);
        Skin->SetMaterial(0,Finish);
        Skin->CreateMeshSection(0,Vert,Tri,Norm,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
        Skin->RegisterComponent();
        Skin->SetWorldLocation(Origin);
        return Skin;
    }
};
static FVector DockLand(int32 I)
{
    return I==0?FVector(-15.526446,5.5,3.363334):FVector(-15.522939,-5.5,3.363294);
}
static FVector DockAxis(int32 I)
{
    return (I==0?FVector(-.948346,.313831,.046362):FVector(-.944984,-.322800,.052967)).GetSafeNormal();
}
static FVector DockRest(int32 I){return FVector(2672.405,I==0?331.:342.,3.125);}
static void MoveDock(const FTransform& Body,TWeakObjectPtr<UPrimitiveComponent>& Pads,TWeakObjectPtr<UPrimitiveComponent>* Pins)
{
    if(!Pads.IsValid())return;
    Pads->SetWorldTransform(Body);
    for(int32 I=0;I<2;++I)if(auto* Pin=Pins[I].Get()){
        const FVector Origin=DockRest(I),N=Body.TransformVectorNoScale(DockAxis(I));
        const FVector Contact=Body.TransformPosition(DockLand(I));
        // Sphere versus actual tilted plane. Only compress on the final straight.
        const bool Aligned=N.X>.90 && FMath::Abs(Contact.Y-Origin.Y)<.15 && Body.GetLocation().X>2655.;
        const double Press=Aligned?FMath::Clamp((FVector::DotProduct(Contact-Origin,N)+.085+.285)/N.X,0.,.32):0.;
        Pin->SetWorldLocation(Origin+FVector(Press,0.,0.));
    }
}
static void InstallDock(AActor* Site,TWeakObjectPtr<UPrimitiveComponent>& Pads,TWeakObjectPtr<UPrimitiveComponent>* Pins)
{
    if(!Site || Pads.IsValid())return;
    auto* Finish=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_AirNickel.MI_AirNickel"));
    if(!Finish)return;
    FDockSkin Collars,Shoes;
    const FVector Hub(2675.10,336.5,3.125);
    for(int32 I=0;I<2;++I){
        Collars.Turn(FVector(0.,I==0?-5.5:5.5,0.),FVector::ForwardVector,
            {{-1.76,0.},{-1.76,.32},{-1.78,.35},{-1.78,.41},{-1.75,.435},{-.35,.435},
             {-.29,.47},{-.24,.52},{.26,.52},{.26,0.}});
        Shoes.Turn(DockLand(I),DockAxis(I),{{-.12,0.},{-.12,.51},{.03,.51},{.074,.48},{.085,.45},{.085,0.}});
        FDockSkin Head;
        TArray<FVector2D> Shape;
        for(int32 J=0;J<=10;++J){
            const double A=.15707963267948966*double(J);
            Shape.Emplace(-.285*FMath::Cos(A),.285*FMath::Sin(A));
        }
        Shape.Emplace(1.24,.285);
        Shape.Emplace(1.24,0.);
        Head.Turn(FVector::ZeroVector,FVector::ForwardVector,Shape);
        Pins[I]=Head.Submit(Site,Finish,DockRest(I));
    }
    Collars.Submit(Site,Finish,Hub);
    Pads=Shoes.Submit(Site,Finish,FVector::ZeroVector);
}
}
