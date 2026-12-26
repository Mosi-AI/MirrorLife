#include "QilanSquall.h"
#include "QilanPawn.h"
#include "QilanWater.h"
#include "QilanStorm.h"
#include "QilanSaltation.h"
#include "QilanLeader.h"
#include "QilanPaneRain.h"
#include "Camera/CameraComponent.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"

namespace QGust
{
    static FVector World(const QStorm::Point& P){return FVector(P.X,P.Y,P.Z)*100.;}

    // The topology is immutable. Reserve a complete buffer on activation and
    // collapse unused quads without reallocating or recreating mesh sections.
    struct Batch
    {
        TArray<FVector> P;
        TArray<FVector> N;
        TArray<FVector2D> UV;
        TArray<FColor> C;
        TArray<FProcMeshTangent> T;
        TArray<int32> Tri;
        int32 Write=0,Used=0;
        bool Visible=false;
        void Init()
        {
            constexpr int32 Count=QStorm::MaxDrops+QStorm::MaxSplashes;
            P.Init(FVector::ZeroVector,Count*4);
            C.Init(FColor::Transparent,Count*4);
            N.Init(FVector::UpVector,Count*4);
            T.Init(FProcMeshTangent(FVector::ForwardVector,false),Count*4);
            Tri.Reserve(Count*6);
            UV.Reserve(Count*4);
            for(int32 I=0;I<Count*4;I+=4)
            {
                UV.Emplace(0.,0.);UV.Emplace(1.,0.);UV.Emplace(1.,1.);UV.Emplace(0.,1.);
                Tri.Add(I);Tri.Add(I+1);Tri.Add(I+2);
                Tri.Add(I);Tri.Add(I+2);Tri.Add(I+3);
            }
        }
        void Quad(const FVector& Center,const FVector& A,const FVector& B,const FColor& Tint)
        {
            P[Write]=Center-A-B;P[Write+1]=Center+A-B;
            P[Write+2]=Center+A+B;P[Write+3]=Center-A+B;
            for(int32 I=0;I<4;++I)C[Write+I]=Tint;
            Write+=4;
        }
        void End(UProceduralMeshComponent& Device)
        {
            for(int32 I=Write;I<Used;++I){C[I]=FColor::Transparent;P[I]=FVector::ZeroVector;}
            Used=Write;
            if(Write>0)
            {
                if(!Device.GetNumSections())Device.CreateMeshSection(0,P,Tri,N,UV,C,T,false);
                else Device.UpdateMeshSection(0,P,N,UV,C,T);
            }
            if(Visible!=(Write>0)){Visible=Write>0;Device.SetVisibility(Visible);}
            Write=0;
        }
    };
    static uint8 Unit(double T){return uint8(FMath::Clamp(FMath::RoundToInt(T*255.),0,255));}
}
struct FQilanSquall::FState
{
    TArray<uint8> Data;
    QStorm::Model Sim;
    QSnow::Saltation Blown;
    TWeakObjectPtr<UMaterialInstanceDynamic> Mist;
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    TWeakObjectPtr<UProceduralMeshComponent> Bolt;
    TWeakObjectPtr<UMaterialInstanceDynamic> Arc;
    QPaneRain::FFilm Panes;
    int32 StrokeRendered=0;
    float LastFrost=0.f;
    double SkyTimer=0.;
    FVector4 Optical{.36,0.,0.,0.};
    bool HadFront=false,HadFlash=false,StrokeVisible=false;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Targets;
    TSharedPtr<QGust::Batch> Batch;
    float LastFilm=-1.f,LastMist=-1.f,LastCloud=0.f;
    bool Ready=false,Prepared=false;
    int32 LastSeason=-1;
    float Outdoors=0.f;
};

FQilanSquall::FQilanSquall(AQilanPawn& InOwner):Owner(InOwner),State(MakeShared<FState>()){}

bool FQilanSquall::Setup()
{
    auto& S=*State;
    const FString Path=FPaths::ProjectContentDir()/TEXT("QilanData/rainroof.bin");
    if(!FFileHelper::LoadFileToArray(S.Data,*Path) || !S.Sim.Shield.Load(S.Data.GetData(),S.Data.Num()))return false;
    auto* Master=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_RainVeil.MI_RainVeil"));
    if(!Master)return false;
    auto* C=NewObject<UProceduralMeshComponent>(Owner.Site);
    Owner.Site->AddInstanceComponent(C);
    C->SetMobility(EComponentMobility::Movable);
    C->SetupAttachment(Owner.Site->GetRootComponent());
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetGenerateOverlapEvents(false);
    C->SetCanEverAffectNavigation(false);
    C->SetCastShadow(false);
    C->SetVisibleInRayTracing(false);
    C->SetAffectDynamicIndirectLighting(false);
    C->SetAffectDistanceFieldLighting(false);
    C->SetTranslucentSortPriority(-2);
    S.Mist=UMaterialInstanceDynamic::Create(Master,C);
    C->SetMaterial(0,S.Mist.Get());
    C->SetVisibility(false);
    C->RegisterComponent();S.Mesh=C;
    S.Ready=true;
    UE_LOG(LogTemp,Display,TEXT("QILAN_WEATHER roof=%d targets=%d"),S.Data.Num(),S.Targets.Num());
    return S.Targets.Num()>0;
}

void FQilanSquall::Bind(UMaterialInstanceDynamic* Target)
{
    if(Target)State->Targets.AddUnique(Target);
}

bool FQilanSquall::InitFilm()
{
    auto& S=*State;
    if(S.Prepared)return true;
    // Full resolution point-sampling keeps high roof boundaries sharp. This
    // texture is shared between precipitation, winter tracks and rime.
    auto* Roof=UTexture2D::CreateTransient(QStorm::Size,QStorm::Size,PF_R32_FLOAT);
    if(!Roof)return false;
    Roof->SRGB=false;Roof->NeverStream=true;Roof->Filter=TF_Nearest;
    Roof->AddressX=TA_Clamp;Roof->AddressY=TA_Clamp;
    auto& Mip=Roof->GetPlatformData()->Mips[0];
    float* Output=static_cast<float*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
    for(int32 I=0;I<QStorm::Size*QStorm::Size;++I)
        Output[I]=float(int32(S.Data[4*I])+int32(S.Data[4*I+1])*256-16384)*.001f;
    Mip.BulkData.Unlock();
    Roof->UpdateResource();
    // Point-sampled roofs stay precise. A second, bilinear, 4 MiB field
    // describes drainage. Retain the packed collision and surface bytes.
    auto* Catchment=UTexture2D::CreateTransient(QStorm::Size,QStorm::Size,PF_G8);
    if(!Catchment)return false;
    Catchment->SRGB=false;Catchment->NeverStream=true;Catchment->Filter=TF_Bilinear;
    Catchment->AddressX=TA_Clamp;Catchment->AddressY=TA_Clamp;
    auto& Hold=Catchment->GetPlatformData()->Mips[0];
    uint8* Retained=static_cast<uint8*>(Hold.BulkData.Lock(LOCK_READ_WRITE));
    int32 Wettable=0;
    for(int32 I=0;I<QStorm::Size*QStorm::Size;++I)
    {
        const auto Value=S.Data[4*I+3];
        Retained[I]=Value==255?0:Value;
        if(Retained[I]>=96)++Wettable;
    }
    Hold.BulkData.Unlock();
    Catchment->UpdateResource();
    for(const auto& Target:S.Targets)if(Target.IsValid())
    {
        Target->SetTextureParameterValue(TEXT("RainRoof"),Roof);
        Target->SetTextureParameterValue(TEXT("RainHold"),Catchment);
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_CATCHMENT lows=%d targets=%d"),Wettable,S.Targets.Num());
    S.Batch=MakeShared<QGust::Batch>();S.Batch->Init();
    S.Prepared=true;
    return true;
}

bool FQilanSquall::Request(int32 Mode)
{
    if(Mode<0 || Mode>2)return false;
    return Forecast(Mode==2?QClimate::Rainband:Mode==1?QClimate::Shower:QClimate::Seasonal);
}
int32 FQilanSquall::SurfaceAt(double X,double Y,float& Z)const
{
    const auto G=State->Sim.Shield.Read(float(X),float(Y));
    Z=G.Z;return int32(G.Type);
}
bool FQilanSquall::Forecast(int32 Preset)
{
    if(!State->Ready||Preset<QClimate::Seasonal||Preset>QClimate::Rainband)return false;
    if(Preset!=QClimate::Seasonal && !InitFilm())return false;
    auto& C=Owner.Climate;
    const auto Aim=Owner.Lens->GetForwardVector();
    if(!C.Select(Preset,float(FMath::Atan2(Aim.Y,Aim.X))))return false;
    State->Sim.Request(C.Drops());
    State->SkyTimer=0.;
    Owner.NextSignal=0.f;
    return true;
}
bool FQilanSquall::PermitFlash(bool Enabled)
{
    Owner.Climate.EnableBolt(Enabled);
    State->SkyTimer=0.;Owner.NextSignal=0.f;
    return true;
}
void FQilanSquall::Evolve(double Dt)
{
    auto& S=*State;
    if(!S.Ready)return;
    auto& C=Owner.Climate;
    const int32 Previous=C.Stroke;
    C.Advance(Dt,Owner.Season==3,Owner.Daylight,S.Sim.Strength);
    if(C.Drops()!=S.Sim.Setting){S.Sim.Request(C.Drops());Owner.NextSignal=0.f;}
    if(C.Stroke!=Previous){Owner.NextSignal=0.f;S.SkyTimer=0.;}
    S.Sim.Air=C.AirFactor();
}
void FQilanSquall::UpdateFront(double Dt)
{
    auto& S=*State;
    auto& C=Owner.Climate;
    S.SkyTimer-=Dt;
    if(C.Flash>0.f || S.HadFlash)Owner.LastSky=-1.f;
    S.HadFlash=C.Flash>0.f;
    if((C.Active&&S.SkyTimer<=0.)||C.Active!=S.HadFront)
    {
        // A moving cloud field should not rotate all brise-soleil, refresh
        // room lights or resample the alpenglow on every flash and wind gust.
        const FVector4 Patch(C.Cloud,C.Overcast,C.Fog,C.Rain+C.Snow);
        const bool Optical=S.HadFront!=C.Active||!S.Optical.Equals(Patch,.00036);
        if(Optical)
        {
            Owner.LastHour=-2.f;Owner.NextSky=0.f;
            S.Optical=Patch;
        }
        S.HadFront=C.Active;
        Owner.WeatherClouds();
        S.SkyTimer=.1;
    }
    // ExteriorLite already belongs to the facade. No raincoat registration
    // or global parameter collection for interior glass or drinking vessels.
    const float Liquid=Owner.Season==3 || S.Sim.Snow?0.f:S.Sim.Strength;
    if(Owner.ExteriorLite.IsValid() && S.Panes.Needed(Liquid,C.Frost))
    {
        const auto Wind=Liquid>0.f?DriftVector():FVector2D::ZeroVector;
        const int32 Dirty=S.Panes.Tick(Dt,Liquid,C.Frost,float(Wind.X),float(Wind.Y));
        if(Dirty&1)
        {
            const auto& Pane=S.Panes.Roof;
            Owner.ExteriorLite->SetVectorParameterValue(TEXT("PaneWeather"),FLinearColor(Pane.Film,Pane.Height,Pane.Ice,1.f));
        }
        if(Dirty&2)
        {
            const auto& Pane=S.Panes.West;
            Owner.ExteriorLite->SetVectorParameterValue(TEXT("PaneWestWeather"),FLinearColor(Pane.Film,Pane.Height,Pane.Ice,1.f));
        }
    }
    if(C.Flash>0.f || S.StrokeVisible)PaintArc();
    if(FMath::Abs(C.Frost-S.LastFrost)>.0025f || (C.Frost==0.f && S.LastFrost>0.f))
    {
        S.LastFrost=C.Frost;
        for(const auto& Target:S.Targets)if(Target.IsValid())
            Target->SetScalarParameterValue(TEXT("QilanFrost"),C.Frost);
    }
}
FString FQilanSquall::Atmosphere()const
{
    const auto& C=Owner.Climate;
    const auto Wind=DriftVector();
    const auto P=QLeader::Arc::Root(C);
    return FString::Printf(TEXT(",\"climate\":[%d,%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%d,%.3f,%.2f,%d],\"thunder\":[%.3f,%.3f,%d,%.3f,%.2f,%.2f,%.2f,%.3f]"),
        C.Key,C.Leg,int32(C.Active),C.Cloud,C.Overcast,C.Fog,C.Gust,C.Frost,C.Flash,int32(C.ShowFlash),Owner.WindGain,C.Age,
        State->StrokeRendered,Wind.X,Wind.Y,C.Stroke,C.Stroke?C.Since:-1.,P.X,P.Y,P.Z,C.Energy);
}
void FQilanSquall::PaintArc()
{
    auto& S=*State;
    const auto& C=Owner.Climate;
    if(C.Flash<=.002f)
    {
        if(S.Bolt.IsValid()&&S.StrokeVisible)S.Bolt->SetVisibility(false);
        S.StrokeVisible=false;
        return;
    }
    if(!S.Bolt.IsValid())
    {
        auto* Master=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_RainVeil.MI_RainVeil"));
        if(!Master)return;
        auto* Device=NewObject<UProceduralMeshComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(Device);
        Device->SetMobility(EComponentMobility::Movable);
        Device->SetupAttachment(Owner.Site->GetRootComponent());
        Device->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Device->SetGenerateOverlapEvents(false);
        Device->SetCanEverAffectNavigation(false);
        Device->SetCastShadow(false);
        Device->SetVisibleInRayTracing(false);
        Device->SetAffectDynamicIndirectLighting(false);
        Device->SetAffectDistanceFieldLighting(false);
        Device->SetTranslucentSortPriority(-3);
        S.Arc=UMaterialInstanceDynamic::Create(Master,Device);
        Device->SetMaterial(0,S.Arc.Get());
        Device->SetVisibility(false);
        Device->RegisterComponent();S.Bolt=Device;
    }
    if(!S.Arc.IsValid()||!S.Bolt.IsValid())return;
    if(S.StrokeRendered!=C.Stroke)
    {
        // Build once per strike. No view-space sprites: the envelope and
        // branches are occluded by the actual silhouette of the estate.
        TArray<FVector> P,N;
        TArray<FVector2D> UV;
        TArray<FColor> Tint;
        TArray<int32> Indices;
        TArray<FProcMeshTangent> T;
        auto World=[](QLeader::V V){return FVector(V.X,V.Y,V.Z)*100.;};
        QLeader::Arc Line;
        Line.Trace(C,[&](QLeader::V A,QLeader::V B,float Width,float Strength){
            const auto Start=World(A),End=World(B);
            const auto Along=(End-Start).GetSafeNormal();
            const auto Sight=((Start+End)*.5-FVector(2200.,2000.,163.)).GetSafeNormal();
            const auto Across=FVector::CrossProduct(Sight,Along).GetSafeNormal();
            if(Across.IsNearlyZero())return;
            const double Half=FMath::Clamp(.283*double(C.BoltDistanceM),365.,1320.)*Width;
            const FVector Offset=Across*Half,Tip=Along*FMath::Min(Half*.33,(End-Start).Size()*.18);
            const int32 I=P.Num();
            P.Add(Start-Tip-Offset);P.Add(Start-Tip+Offset);P.Add(End+Tip+Offset);P.Add(End+Tip-Offset);
            for(int32 J=0;J<4;++J)
            {
                Tint.Emplace(QGust::Unit(Strength),0,0,255);
                T.Emplace(Across,false);N.Add(-Sight);
            }
            UV.Emplace(2.,0.);UV.Emplace(3.,0.);UV.Emplace(3.,1.);UV.Emplace(2.,1.);
            Indices.Add(I);Indices.Add(I+1);Indices.Add(I+2);
            Indices.Add(I);Indices.Add(I+2);Indices.Add(I+3);
        });
        S.Bolt->CreateMeshSection(0,P,Indices,N,UV,Tint,T,false);
        S.StrokeRendered=C.Stroke;
    }
    const float Key=FMath::Max(Owner.Daylight*.61f,FMath::Min(1.f,Owner.SunLux/21000.f));
    const float Peak=(7.86f+Key*14128.f)*C.Energy;
    S.Arc->SetVectorParameterValue(TEXT("Glints"),FLinearColor(.708f*Peak,.841f*Peak,Peak,1.f));
    S.Arc->SetScalarParameterValue(TEXT("PulseGain"),C.Flash);
    if(!S.StrokeVisible){S.Bolt->SetVisibility(true);S.StrokeVisible=true;}
}

FVector2D FQilanSquall::DriftVector()const
{
    const auto& R=State->Sim;
    const auto V=R.Advection(float(std::fmod(R.Clock,21600.)),1.43f);
    return FVector2D(V.X,V.Y);
}
float FQilanSquall::Load()const{return State->LastCloud;}
// This demo assumes 10 mm of new powder per mm of snow water equivalent.
// The total never goes backwards on time scrubbing or a camera change.
float FQilanSquall::WetAt(const FVector& Boot)const
{
    const auto G=State->Sim.Shield.Read(float(Boot.X*.01),float(Boot.Y*.01));
    if(State->Sim.Snow || G.Type==QStorm::Surface::Empty || FMath::Abs(Boot.Z-double(G.Z)*100.)>7.5)return 0.f;
    return Soaked();
}
float FQilanSquall::Soaked()const{return State->Sim.Pavement.Weight();}
bool FQilanSquall::SetFastSnow(bool Fast)
{
    if(Fast && Owner.Season!=3)return false;
    bFastSnow=Fast;Owner.NextSignal=0.f;return true;
}
double FQilanSquall::SnowMM()const{return State->Sim.Pavement.FlakesMM*10.;}
double FQilanSquall::RainMM()const{return State->Sim.Pavement.RainMM;}
double FQilanSquall::OpenRim(double X,double Y,double Z,double R)const
{
    // Sample the same 31.25 mm shelter field as the falling rain, in metres.
    // A partial overhang admits just the exposed fraction of the aperture.
    int32 Seen=0,Count=0;
    for(int I=-5;I<=5;++I)for(int J=-5;J<=5;++J)
    {
        if(I*I+J*J>30)continue;
        const auto Height=State->Sim.Shield.Read(float((X+I*R/5.5)*.01),float((Y+J*R/5.5)*.01));
        Count++;if(Height.Z*100.<Z+1.35)Seen++;
    }
    return Count?double(Seen)/Count:0.;
}
bool FQilanSquall::ExposedLawn(double X,double Y)const
{
    const auto G=State->Sim.Shield.Read(float(X),float(Y));
    return G.Z<.16f && G.Type!=QStorm::Surface::Pool && G.Type!=QStorm::Surface::Pond;
}
bool FQilanSquall::Interlock()const{return State->Sim.Setting!=0 || State->Sim.Strength>.011f;}

void FQilanSquall::Paint()
{
    using namespace QGust;
    auto& S=*State;
    auto& R=S.Sim;
    auto* PM=S.Mesh.Get();
    if(!PM || !S.Batch)return;
    auto& B=*S.Batch;
    if(!R.Last && !S.Blown.Live){if(B.Used)B.End(*PM);return;}

    const FVector P=Owner.Lens->GetComponentLocation();
    const FVector X=Owner.Lens->GetRightVector(),Y=Owner.Lens->GetUpVector();
    const FVector Forward=Owner.Lens->GetForwardVector();
    const float Moment=float(FMath::Fmod(R.Clock,900.));
    const float Gain=.43f+.57f*FMath::Sqrt(R.Strength);
    // Real world sizes with a modest minimum screen footprint. Increasing
    // width at long range is compensated by lowering coverage.
    for(int32 I=0;I<R.Last;++I)
    {
        const auto& D=R.Drops[I];
        if(!D.Live || D.Alpha<.01f)continue;
        const FVector At=World(D.Position),From=At-P;
        const double D2=From.SizeSquared();
        if(D2<18.*18. || D2>=3200.*3200. || FVector::DotProduct(From,Forward)<-1600.)continue;
        const double Distance=FMath::Sqrt(D2);
        const float Near=FMath::Clamp(float((Distance-18.)/52.),0.f,1.f);
        const float Far=FMath::Clamp(float((3200.-Distance)/1000.),0.f,1.f);
        const float Fade=Near*Far*D.Alpha*Gain;
        if(R.Snow)
        {
            float CS,SN;FMath::SinCos(&SN,&CS,Moment*(.9f+D.Seed)+D.Wave);
            const double Radius=.166*D.SizeMM+.000638*Distance;
            const float Tilt=.59f+.41f*FMath::Abs(SN);
            B.Quad(At,(X*CS+Y*SN)*Radius,(Y*CS-X*SN)*(Radius*Tilt),
                FColor(Unit(Fade/(1.+.00037*Distance)),85,Unit(D.Seed),255));
        }
        else
        {
            const FVector Trail=FVector(-D.DriftX,-D.DriftY,D.Down)*(.691+.366*D.Seed);
            FVector Side=FVector::CrossProduct(Trail,From);
            if(!Side.Normalize())Side=X;
            const double HalfWidth=.105*D.SizeMM+Distance*.000622;
            B.Quad(At+Trail,Side*HalfWidth,Trail,
                FColor(Unit(Fade/(1.+.000655*Distance)),0,Unit(D.Seed),255));
        }
    }
    // The precipitation sheet draws its own rings, independently of the water grid.
    const double PoolIce=Owner.Water?Owner.Water->IceCover():0.;
    const double IceFront=.12+std::clamp((PoolIce-.4)/.6,0.,1.);
    const double IceOpacity=QSnow::Ramp(PoolIce/.4);
    for(const auto& F:R.Splashes)if(F.Live())
    {
        const float Age=F.Age/F.Duration;
        const bool Wave=F.Type==QStorm::Surface::Pond || F.Type==QStorm::Surface::Pool;
        const FVector At=World(F.Position);
        if(FVector::DistSquared(P,At)>2600.*2600.)continue;
        const double Width=Wave?(1.5+Age*12.2)*(.796+.191*F.SizeMM):.488+Age*1.62;
        float Fade=(1.f-Age)*Gain;
        if(F.Type==QStorm::Surface::Pool && PoolIce>0. && QLane::OverPool(At.X,At.Y))
        {
            if(PoolIce>=1.)continue;
            // PoolRim.ush uses a .075 half-band and up to .04 edge noise.
            // Test the closest extent of the expanding quad, not only its centre.
            const double Gap=std::min(std::min(At.X-QLane::IceX0,QLane::IceX1-At.X),
                                      std::min(At.Y-QLane::IceY0,QLane::IceY1-At.Y));
            constexpr double Half=.5*(QLane::IceX1-QLane::IceX0);
            const double Open=QSnow::Ramp(((Gap-Width)/Half-IceFront+.035)/.15);
            Fade*=float(1.-IceOpacity*(1.-Open));
            if(Fade<=.001f)continue;
        }
        if(Wave)
            B.Quad(At+FVector(0.,0.,.33),FVector(Width,0.,0.),FVector(0.,Width,0.),
                FColor(Unit(Fade),170,Unit(Age),255));
        else
        {
            const double Rise=.64+Age*1.84;
            B.Quad(At+FVector(0.,0.,Rise),X*Width,FVector(0.,0.,Rise),
                FColor(Unit(Fade),255,Unit(Age),255));
        }
    }
    // A dry gale lifts the existing cover. This shares the snow shader
    // and consumes only the remaining reserved quads after precipitation.
    if(S.Blown.Live)for(const auto& G:S.Blown.Grains)
    {
        if(B.Write+4>B.P.Num())break;
        if(!G.Alive())continue;
        const FVector At=FVector(G.X,G.Y,G.Z)*100.;
        const FVector From=At-P;
        const double Ahead=FVector::DotProduct(Forward,From);
        if(Ahead<14. || Ahead>2450.)continue;
        const double Distance=From.Size();
        const double Fade=QSnow::Ramp(G.Age/.039)*QSnow::Ramp((G.Life-G.Age)/.086)*
            QSnow::Ramp((2290.-Distance)/870.)*QSnow::Ramp((Distance-14.)/52.);
        if(Fade<.008)continue;
        const FVector Flight(G.U,G.V,G.W);
        const FVector Across=FVector::CrossProduct(Flight,From).GetSafeNormal();
        const double Radius=100.*G.Span+.00043*Distance;
        const FVector Long=Flight.GetSafeNormal()*Radius+Flight*.193;
        const uint8 Weight=Unit(G.Alpha*Fade/(1.+.00083*Distance));
        if(Weight>1)B.Quad(At,Across*(Radius*.77),Long,FColor(Weight,85,Unit(G.Seed),255));
    }
    B.End(*PM);
}

void FQilanSquall::Tick(double Dt)
{
    auto& S=*State;
    auto& R=S.Sim;
    if(!S.Ready)return;
    const FVector At=Owner.Lens->GetComponentLocation()*.01;
    const QStorm::Point Eye{float(At.X),float(At.Y),float(At.Z)};
    // The CPU shield is loaded at Setup, before the optional GPU
    // rain film. Track the eaves even in clear weather and on the first
    // frame of a shower, without allocating any precipitation resources.
    const bool Outside=R.Roof(Eye.X,Eye.Y)<Eye.Z-.04f;
    S.Outdoors+=FMath::Clamp((Outside?1.f:0.f)-S.Outdoors,-float(Dt)*2.f,float(Dt)*2.f);
    if(!S.Prepared && (Owner.Season==3||Owner.Climate.Frost>0.f))InitFilm();
    UpdateFront(Dt);
    const auto LastStep=R.Steps,LastCount=R.Last;
    // Only accumulation follows the daylight clock. Particle speeds and
    // interactive controls remain in real seconds. Manual clock changes
    // never dump hours of runoff into a frame.
    // Winter preview only scales the snow budget, never frame time. The
    // moving sun retains precedence over the optional fixed-light preview.
    if(Owner.Season!=3)bFastSnow=false;
    const double Scale=Owner.bAnimate?270.*double(Owner.Pace):(bFastSnow?60.:1.);
    R.Advance(Dt,Eye,Owner.Season==3,Owner.WindGain,Owner.Daylight,Scale);
    // Advect the dry wind before the first storm too. A quiet, clear day
    // still carries air through open windows without allocating rain meshes.
    // A short frame can still change season or remove all drops on a camera cut.
    if(!S.Prepared || (LastStep==R.Steps && LastCount==R.Last && S.LastSeason==Owner.Season))return;
    if(FMath::Abs(R.Strength-S.LastCloud)>.028f ||
       (R.Strength!=S.LastCloud && (R.Strength==0.f || R.Strength==1.f || R.Strength==.36f)))
    {
        S.LastCloud=R.Strength;
        if(!Owner.Climate.Active)
        {
            Owner.LastHour=-2.f;Owner.NextSky=0.f;
            Owner.WeatherClouds();
        }
    }
    const float Film=R.Snow?0.f:R.Pavement.Weight();
    if(FMath::Abs(Film-S.LastFilm)>.003f || (Film==0.f && S.LastFilm>0.f) ||
       S.LastMist!=S.LastCloud || S.LastSeason!=Owner.Season)
    {
        S.LastFilm=Film;S.LastMist=S.LastCloud;S.LastSeason=Owner.Season;
        for(const auto& T:S.Targets)if(T.IsValid())
            T->SetVectorParameterValue(TEXT("WeatherFilm"),FLinearColor(Film,R.Snow?0.f:S.LastCloud,
                R.Snow?S.LastCloud:0.f,1.f));
    }
    if(!R.Snow && (S.Blown.Live || S.Blown.Next || S.Blown.Swirls.front().Period>0.))
        S.Blown.Reset();
    if(R.Snow)
    {
        for(int32 K=LastStep;K<R.Steps;++K)
        {
            const double T=R.Clock-QStorm::Step*(R.Steps-K-1);
            const auto Flow=R.Advection(float(std::fmod(T,21600.)),1.43f);
            S.Blown.Tick(R.Shield,R.Snow,Flow.X,Flow.Y);
        }
    }
    if((R.Last || S.Blown.Live) && S.Mist.IsValid())
    {
        const float Lux=FMath::Max(0.f,Owner.SunLux);
        const float L=2.67f+695.f*Owner.Daylight+.0614f*Lux;
        S.Mist->SetVectorParameterValue(TEXT("Glints"),FLinearColor(.742f*L,.866f*L,L,1.f));
    }
    Paint();
}

FString FQilanSquall::Status()const
{
    const auto& S=*State;
    const auto& R=S.Sim;
    return FString::Printf(TEXT("[%d,%.3f,%d,%.3f,%.5f,%d,%d,%.3f,%.4f,%d,%d,%d]"),R.Setting,R.Strength,
        int32(Owner.Season==3),R.MassRate,R.Pavement.WetMM,R.Visible,R.Impacts,S.Outdoors,SnowMM(),
        S.Blown.Live,S.Blown.Started,S.Blown.Bounced);
}
