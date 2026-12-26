// Retain the original switched floor receptacle, strain relief and live cable.
// The relay housing closes just behind the gland in the existing LineRally
// circuit. Its fixed shell blocks loose props only. No former rail walk box.
#pragma once
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace QRallyRelay
{
struct FSkin
{
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<int32> Faces;
    void Add(const FVector& P,const FVector& Normal){
        V.Add(P);
        N.Add(Normal.GetSafeNormal());
        UV.Emplace((P.X+.73*P.Z)*.095,(P.Y+.46*P.Z)*.095);
    }
    void Case(double X,double Y,double Z,double HX,double HY,double H,double Radius,double Bevel){
        constexpr int32 Steps=6;
        constexpr int32 Count=Steps*4;
        const int32 Start=V.Num();
        const FVector Up=FVector::UpVector;
        for(int32 K=0;K<4;++K){
            const double R=Radius-((K==0||K==3)?Bevel:0.);
            const double Level=Z+(K==0?0.:K==1?Bevel:K==2?H-Bevel:H);
            for(int32 I=0;I<4;++I){
                const double A=I*1.5707963267948966;
                const double DX=(I==0||I==3)?HX-Radius:Radius-HX;
                const double DY=I<2?HY-Radius:Radius-HY;
                for(int32 J=0;J<Steps;++J){
                    const double Angle=A+J*(1.5707963267948966/(Steps-1));
                    const FVector Out(FMath::Cos(Angle),FMath::Sin(Angle),0.);
                    Add(FVector(X+DX,Y+DY,Level)+Out*R,K==0?-Up:K==3?Up:Out);
                }
            }
        }
        const int32 Bottom=V.Num();
        Add(FVector(X,Y,Z),-Up);Add(FVector(X,Y,Z+H),Up);
        for(int32 I=0;I<Count;++I){
            const int32 L=Start+I,R=Start+(I+1)%Count;
            Faces.Add(Bottom);Faces.Add(L);Faces.Add(R);
            Faces.Add(Bottom+1);Faces.Add(R+3*Count);Faces.Add(L+3*Count);
            for(int32 J=0;J<3;++J){
                const int32 A=L+J*Count,B=R+J*Count;
                Faces.Add(A);Faces.Add(A+Count);Faces.Add(B);
                Faces.Add(B);Faces.Add(A+Count);Faces.Add(B+Count);
            }
        }
    }
    void Send(UProceduralMeshComponent* Skin,int32 Slot,UMaterialInterface* Material,bool Solid=false){
        Skin->SetMaterial(Slot,Material);
        Skin->CreateMeshSection(Slot,V,Faces,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),Solid);
    }
};
static void Install(AActor* Site)
{
    if(!Site)return;
    auto* Coal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_RallyCoal.MI_RallyCoal"));
    auto* Seal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_RallySeal.MI_RallySeal"));
    auto* Trim=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_RallyGilt.MI_RallyGilt"));
    if(!Coal||!Seal||!Trim)return;
    auto* Skin=NewObject<UProceduralMeshComponent>(Site,TEXT("Q_RallyFloorRelay"));
    Site->AddInstanceComponent(Skin);
    Skin->SetupAttachment(Site->GetRootComponent());
    Skin->SetMobility(EComponentMobility::Static);
    Skin->SetRelativeLocation(FVector(2220.,-29.5,-703.));
    Skin->SetCanEverAffectNavigation(false);
    Skin->SetGenerateOverlapEvents(false);
    Skin->SetCollisionObjectType(ECC_WorldStatic);
    Skin->SetCollisionResponseToAllChannels(ECR_Ignore);
    Skin->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
    Skin->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Skin->bUseComplexAsSimpleCollision=true;
    FSkin Body,Rubber,Metal;
    Rubber.Case(0.,0.,0.,3.60,4.95,.44,.45,.07);
    Body.Case(0.,0.,.39,3.74,5.08,15.56,.54,.14);
    Rubber.Case(0.,0.,15.91,3.67,5.01,.21,.47,.04);
    Body.Case(0.,0.,16.08,3.74,5.08,.47,.54,.15);
    for(int32 J=-3;J<=3;++J)
        Rubber.Case(.46,.59*J,16.534,1.79,.109,.045,.101,.015);
    Metal.Case(.43,3.68,16.532,1.83,.09,.046,.076,.014);
    for(int32 I=0;I<4;++I)
        Rubber.Case(I&1?2.91:-2.91,I&2?4.23:-4.23,16.54,.174,.174,.056,.171,.023);
    Body.Send(Skin,0,Coal,true);
    Rubber.Send(Skin,1,Seal);
    Metal.Send(Skin,2,Trim);
    Skin->RegisterComponent();
}
}
