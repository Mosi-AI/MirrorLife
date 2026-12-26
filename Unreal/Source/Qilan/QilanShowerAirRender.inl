// Included only by QilanRain.cpp. No Niagara system, emitter per drop,
// collision channel, global fog setting or additional in-scene light.
#include "QilanShowerAir.h"
#include "QilanHome.h"
#include "Components/LocalLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace QShowerDraw
{
    inline FLinearColor Param(QShower::V3 A)
    {
        return FLinearColor(float(A.X),float(A.Y),float(A.Z),1.f);
    }
    struct FBathVolume
    {
        TWeakObjectPtr<UProceduralMeshComponent> Shell;
        TWeakObjectPtr<UMaterialInstanceDynamic> Medium;
        QShowerAir::Cloud Plume;
        bool Visible=false;
        double NextMeter=-1.,NextDraw=-1.;

        bool Mount(AActor* Site,UMaterialInterface* Parent,const FVector& Corner,const QShower::Rack& Bay)
        {
            if(!Parent || !Site)return false;
            auto* C=NewObject<UProceduralMeshComponent>(Site);
            auto* Surface=UMaterialInstanceDynamic::Create(Parent,C);
            if(!Surface)return false;
            Site->AddInstanceComponent(C);
            C->SetMobility(EComponentMobility::Movable);
            C->SetupAttachment(Site->GetRootComponent());
            C->SetRelativeLocation(Corner);
            C->SetGenerateOverlapEvents(false);
            C->SetCanEverAffectNavigation(false);
            C->SetCastShadow(false);
            C->SetVisibleInRayTracing(false);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetAffectDynamicIndirectLighting(false);
            C->SetAffectDistanceFieldLighting(false);
            C->SetTranslucentSortPriority(-3);
            C->SetVisibility(false);
            C->SetMaterial(0,Surface);
            const QShowerAir::Bounds Box(Bay);
            Surface->SetVectorParameterValue(TEXT("AirCornerCm"),FLinearColor(float(Corner.X),float(Corner.Y),float(Corner.Z),1.f));
            Surface->SetVectorParameterValue(TEXT("AirInlet"),Param(Box.Low));
            Surface->SetVectorParameterValue(TEXT("AirOutlet"),Param(Box.High));
            TArray<FVector> Vertices,Normals;
            TArray<FVector2D> UV;
            TArray<FLinearColor> Colors;
            TArray<FProcMeshTangent> Tangents;
            for(int32 J=0;J<8;++J)
            {
                Vertices.Emplace(100.*((J&1)?Box.High.X:Box.Low.X),100.*((J&2)?Box.High.Y:Box.Low.Y),
                                 100.*((J&4)?Box.High.Z:Box.Low.Z));
                Normals.Add(FVector::UpVector);UV.Add(FVector2D::ZeroVector);
                Tangents.Emplace(FVector::ForwardVector,false);Colors.Add(FLinearColor::White);
            }
            const TArray<int32> Faces={
                0,2,3,0,3,1,4,5,7,4,7,6,0,1,5,0,5,4,
                2,6,7,2,7,3,0,4,6,0,6,2,1,3,7,1,7,5};
            C->CreateMeshSection_LinearColor(0,Vertices,Faces,Normals,UV,Colors,Tangents,false,false);
            C->RegisterComponent();
            Medium=Surface;Shell=C;
            return true;
        }
        void Hide()
        {
            if(Visible && Shell.IsValid())Shell->SetVisibility(false);
            Visible=false;NextDraw=NextMeter=-1.;
        }
        void Reset()
        {
            Hide();Plume=QShowerAir::Cloud{};
        }
        template<class TFixtures>
        FLinearColor Scatter(const QShower::Rack& Bay,const FVector& Corner,float Sky,const TFixtures& Lamps)const
        {
            // Approximate the visible source function from the real wet-room
            // fixtures at their current intensities. Exclude the salon next
            // door and daylight from the underground changing room.
            const FVector Target(Bay.Plate.X,Bay.Plate.Y,Bay.Plate.Z-.59);
            double Light=0.,ColorSum=0.;
            for(const auto& F:Lamps)
            {
                const auto* L=F.Light.Get();
                if(!L || F.IsFill || !L->IsVisible() || L->Intensity<=0.f)continue;
                const FVector Q=(L->GetComponentLocation()-Corner)*.01;
                if(Q.X<-.063 || Q.X>Bay.Width+.07 || Q.Y<-.079 ||
                   Q.Y>Bay.Depth+.60 || Q.Z<.73 || Q.Z>3.32)continue;
                const double Share=FMath::Min(1500.,double(L->Intensity))/(.71+(Q-Target).SizeSquared());
                Light+=Share;
                ColorSum+=Share*double(L->Temperature);
            }
            const float White=Bay.Deep()?0.f:FMath::Clamp(Sky,0.f,1.f);
            const float Warm=float(-std::expm1(-Light/189.));
            const float K=Light>.001?FMath::Clamp(float(ColorSum/Light),2500.f,5000.f):3150.f;
            const FLinearColor Tungsten=FLinearColor::MakeFromColorTemperature(K);
            const FLinearColor Lamp=FLinearColor::White*.707f+Tungsten*.293f;
            const FLinearColor Window(.907f,.962f,1.f,1.f);
            FLinearColor ScatterColor=Window*(.416f*White)+Lamp*(Warm*(.484f-.322f*White));
            ScatterColor.A=1.f;
            return ScatterColor;
        }
        template<class TFixtures>
        void Update(const QShower::Stream& S,const FVector& Corner,double D2,
                    bool Vent,double AirC,double RH,float Day,const TFixtures& Lamps)
        {
            Plume.Observe(S,Vent,AirC,RH);
            auto* Surface=Medium.Get();
            auto* Component=Shell.Get();
            if(!Surface || !Component || !Plume.Active() || D2>=1060.*1060.)
            {
                if(Visible)Hide();
                return;
            }
            if(Visible && S.Now<NextDraw)return;
            NextDraw=S.Now+(D2>390.*390.?.045:.015);
            if(!Visible || S.Now>=NextMeter)
            {
                Surface->SetVectorParameterValue(TEXT("AirBounce"),Scatter(S.Bay,Corner,Day,Lamps));
                NextMeter=S.Now+.142;
            }
            const double Range=1.-QShower::Ease((std::sqrt(D2)-877.)/183.);
            Surface->SetVectorParameterValue(TEXT("AirStrength"),
                Param(QShower::V3{Plume.Cap,Plume.Core[0],Plume.Core[1]}*Range));
            Surface->SetVectorParameterValue(TEXT("AirHearth"),Param(Plume.Centre));
            Surface->SetVectorParameterValue(TEXT("AirRainHead"),Param(Plume.Trace[0].Head));
            Surface->SetVectorParameterValue(TEXT("AirRainFoot"),Param(Plume.Trace[0].Tail));
            Surface->SetVectorParameterValue(TEXT("AirHandHead"),Param(Plume.Trace[1].Head));
            Surface->SetVectorParameterValue(TEXT("AirHandFoot"),Param(Plume.Trace[1].Tail));
            Surface->SetVectorParameterValue(TEXT("AirDrift"),
                Param({Plume.Clock+7.13*S.Bay.Id,Plume.Fan,Plume.Drive}));
            if(!Visible)Component->SetVisibility(true);
            Visible=true;
        }
    };
}
