// Included from QilanGrill.cpp. A single translucent component, 260 quads
// maximum for the entire rooftop, only populated while a nearby viewer
// can see evaporation. A cold stove creates neither mesh nor render work.
#include "QilanGrillMist.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"

namespace QGrillMist
{
static FVector World(V p){return {p.X,p.Y,p.Z};}
static V Local(FVector p){return {p.X,p.Y,p.Z};}
struct FSheet
{
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    TArray<FVector> Positions,Normals;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Colours;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Indices;
    FEmitter Haze[N];
    double Interval=0.,Cover=0.;
    bool Visible=false,Failed=false;
    void Clear()
    {
        if(Visible && Mesh.IsValid())Mesh->SetVisibility(false);
        Visible=false;
        Interval=0.;
        for(auto& h:Haze)h.Hide();
    }
    void Install(AActor* site)
    {
        if(!site || Failed || Mesh.IsValid())return;
        auto* fog=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_HobMist.MI_HobMist"));
        if(!fog)
        {
            Failed=true;
            UE_LOG(LogTemp,Warning,TEXT("QILAN_GRILL MI_HobMist not available"));
            return;
        }
        auto* proc=NewObject<UProceduralMeshComponent>(site);
        site->AddInstanceComponent(proc);
        proc->SetMobility(EComponentMobility::Movable);
        proc->SetupAttachment(site->GetRootComponent());
        proc->SetRelativeLocation(FVector::ZeroVector);
        proc->SetGenerateOverlapEvents(false);
        proc->SetCanEverAffectNavigation(false);
        proc->SetCastShadow(false);proc->SetVisibleInRayTracing(false);
        proc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        proc->SetAffectDynamicIndirectLighting(false);proc->SetAffectDistanceFieldLighting(false);
        proc->SetMaterial(0,fog);proc->SetVisibility(false);proc->RegisterComponent();
        Mesh=proc;Indices.Reset();UV.Reset();
    }
    void Draw(AActor* site,const AActor& eye)
    {
        bool active=false;
        for(const auto& h:Haze)if(h.Cloud.Count>0){active=true;break;}
        if(!active)
        {
            if(Visible && Mesh.IsValid())Mesh->SetVisibility(false);
            Visible=false;
            return;
        }
        Install(site);
        auto* proc=Mesh.Get();
        if(!proc)return;
        const FVector right=eye.GetActorRightVector(),up=eye.GetActorUpVector(),front=eye.GetActorForwardVector();
        const bool create=Indices.IsEmpty();
        Positions.Reset();Normals.Reset();Tangents.Reset();Colours.Reset();
        for(const auto& h:Haze)for(const auto& drop:h.Cloud.Drop)
        {
            const double alpha=h.Opacity(drop);
            const bool shown=alpha>.0001;
            const FVector centre=shown?World(drop.P):FVector(1502.2,494.,840.);
            const double size=shown?drop.Scale*.849:.001;
            const double twist=.31*FMath::Sin(6.29*drop.Seed+.68*drop.Age);
            const FVector a=(right*FMath::Cos(twist)+up*FMath::Sin(twist))*size;
            const FVector b=(up*FMath::Cos(twist)-right*FMath::Sin(twist))*(size*drop.Aspect);
            const int32 i=Positions.Num();
            Positions.Add(centre-a-b);Positions.Add(centre+a-b);
            Positions.Add(centre+a+b);Positions.Add(centre-a+b);
            const FLinearColor c(float(drop.Seed),float(QBoil::Bound(drop.Age/drop.Life,0.,1.)),float(alpha),1.f);
            for(int32 j=0;j<4;++j)
            {
                Colours.Add(c);Normals.Add(-front);Tangents.Add(FProcMeshTangent(right,false));
            }
            if(create)
            {
                UV.Emplace(0.,0.);UV.Emplace(1.,0.);UV.Emplace(1.,1.);UV.Emplace(0.,1.);
                Indices.Add(i);Indices.Add(i+1);Indices.Add(i+2);
                Indices.Add(i);Indices.Add(i+2);Indices.Add(i+3);
            }
        }
        if(create)proc->CreateMeshSection_LinearColor(0,Positions,Indices,Normals,UV,Colours,Tangents,false,false);
        else proc->UpdateMeshSection_LinearColor(0,Positions,Normals,UV,Colours,Tangents,false);
        if(!Visible){Visible=true;proc->SetVisibility(true);}
    }
    template<class TSeat> void Tick(double dt,AActor* site,const AActor& eye,double wind,TSeat* seats)
    {
        const FVector view=eye.GetActorLocation();
        const double range=FVector::Distance(view,FVector(1502.2,494.,840.));
        if(!site || Failed || Cover>.245 || range>=630. || !FApp::CanEverRender())
        {
            Clear();
            return;
        }
        bool working=Visible;
        for(const auto& h:Haze)working|=(h.Strength>.0001 || h.Joules>.00001);
        if(!working){Clear();return;}
        Interval+=dt;
        if(Interval<(range<231.?1./27.:1./14.))return;
        const V facing=Local(eye.GetActorForwardVector());
        for(int32 k=0;k<N;++k)
        {
            const auto& d=seats[k];
            if(d.Body<0 || !d.Projected){Haze[k].Hide();continue;}
            const auto r=d.Previous.GetRotation();
            Haze[k].Step(k,d.Portion,
                {QGrill::Point(d.Previous.GetLocation()),QGrill::Point(r.GetAxisX()),
                 QGrill::Point(r.GetAxisY()),QGrill::Point(r.GetAxisZ())},Interval,Cover,Local(view),facing,wind);
        }
        Interval=0.;
        Draw(site,eye);
    }
};
} // namespace QGrillMist
