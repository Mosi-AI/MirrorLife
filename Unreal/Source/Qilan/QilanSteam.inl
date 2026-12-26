#pragma once
// Shared by the hob and cup renderers. A single translucent,
// scattering mesh per vessel replaces any per-particle actor work.
#include "QilanCondensate.h"
namespace QMistDraw
{
inline QMist::FPoint Local(FVector A){return {A.X,A.Y,A.Z};}
inline FVector Vec(QMist::FPoint A){return {A.X,A.Y,A.Z};}
inline const TCHAR* Vent(QBoil::EVent E)
{
    return E==QBoil::EVent::Spout?TEXT("spout"):E==QBoil::EVent::Rim?TEXT("rim"):TEXT("pan");
}
struct FHaze
{
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    TWeakObjectPtr<UMaterialInstanceDynamic> Surface;
    double LightWait=0.;
    template<class TFixtures>
    void Illuminate(const FVector& Port,const FVector& Eye,float Sky,float Elevation,
                    const TFixtures& Lamps,double Dt,bool Cup=false)
    {
        LightWait-=Dt;
        if(Visible && LightWait>0.)return;
        auto* Material=Surface.Get();
        if(!Material)return;
        LightWait=.072;
        // Proxy for a small water-droplet volume, in exposure-relative space.
        // Restrict the lamp gather to the side of the wall containing the hob.
        const FVector Center=Port+FVector(0.,0.,14.);
        const FVector Ray=(Center-Eye).GetSafeNormal();
        double Energy=0.,ColorSum=0.;
        for(const auto& F:Lamps)
        {
            if(F.IsFill || (Cup?(F.Zone!=TEXT("Salon") && F.Zone!=TEXT("Kitchen")):F.Zone!=TEXT("Kitchen")))continue;
            const auto* L=F.Light.Get();
            if(!L || !L->IsVisible() || L->Intensity<=0.f)continue;
            const FVector Delta=(L->GetComponentLocation()-Center)*.01;
            const double D2=Delta.SizeSquared();
            if(Delta.Z<-.72 || D2>26.)continue;
            const double Mu=FVector::DotProduct(Delta.GetSafeNormal(),Ray);
            const double Phase=.79+.66*FMath::Square(.5+.5*Mu);
            const double Share=FMath::Min(2000.,double(L->Intensity))*Phase/(.47+D2);
            Energy+=Share;
            ColorSum+=Share*double(L->Temperature);
        }
        const float Day=FMath::Clamp(Sky,0.f,1.f)*(.29f+.71f*FMath::SmoothStep(.012f,.54f,Elevation));
        const float Warm=float(-std::expm1(-Energy/147.));
        const float Kelvin=Energy>.01?FMath::Clamp(float(ColorSum/Energy),2350.f,5000.f):3100.f;
        const FLinearColor Lamp=FLinearColor::White*.776f+
            FLinearColor::MakeFromColorTemperature(Kelvin)*.224f;
        const FLinearColor Window(.924f,.978f,1.f,1.f);
        // The exposed under-cabinet strip backlights the droplets. Suppress
        // the local highlight as sunlight takes over the camera exposure.
        // When both the light and the sun are off, the scatter stays black.
        const float Shade=1.f-FMath::SmoothStep(.028f,.728f,Day);
        FLinearColor Bounce=Window*(1.092f*Day)+Lamp*(Warm*(.173f+3.095f*Shade));
        Bounce.A=1.f;
        Material->SetVectorParameterValue(TEXT("SteamBounce"),Bounce);
    }
    QMist::FCloud Air;
    QCondense::FTrain Copper;
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Color;
    TArray<FProcMeshTangent> T;
    TArray<int32> Index;
    double Wait=0.;
    bool Visible=false;
    void Clear()
    {
        if(Visible && Mesh.IsValid())Mesh->SetVisibility(false);
        if(Air.Valid)Air=QMist::FCloud{};
        if(Copper.Valid)Copper=QCondense::FTrain{};
        Wait=0.;
        Visible=false;
    }
    void Tick(int K,const FQilanDrinks::FSteamPort& Port,const QBoil::FPhase& Phase,
              double Dt,double Time,AActor& Viewer,double Breeze,double Hood)
    {
        auto* Body=Mesh.Get();
        const bool Emitting=Port.Show && Phase.Strength>.001;
        if(!Body || Phase.Submerged || (!Emitting && (K!=0 || !Copper.Count))){Clear();return;}
        const FVector ToVessel=Port.P-Viewer.GetActorLocation();
        const double Radius=ToVessel.Size();
        const FVector Forward=Viewer.GetActorForwardVector();
        if(Radius>=590. || FVector::DotProduct(ToVessel,Forward)<-38.){Clear();return;}
        Wait+=Dt;
        // The island cup is the third tea slot. All three cups share the
        // same fine, short-lived plume. Pan steam has a separate profile.
        const bool Infused56=K>=101 && K<=103;
        const double Frequency=Infused56?(Radius<248.?48.:22.):
            K==0?(Radius<248.?45.:20.):(Radius<248.?27.:14.);
        if(Wait<1./Frequency)return;
        const FVector Exhaust=K==0?FVector(2965.1,875.1,165.88):FVector(2965.1,892.6,162.1);
        const double Capture=Hood*(1.-QBoil::Smooth((FVector::Dist2D(Port.P,Exhaust)-30.)/78.))*
            QBoil::Smooth((Exhaust.Z-Port.P.Z)/21.)*
            (1.-QBoil::Smooth((Exhaust.Z-Port.P.Z-65.)/54.));
        QMist::FSource S;
        S.P=Local(Port.P);S.Out=Local(Port.Direction);S.Intake=Local(Exhaust);
        S.Strength=Phase.Strength;S.Width=Port.Width;S.Range=Radius;
        S.Vent=Phase.Vent;S.Enable=Emitting;S.Humidity=Phase.Humidity;
        S.Air={Breeze*(1.52+.73*FMath::Sin(Time*.742)),Breeze*(-.628+.53*FMath::Cos(Time*.593)),0.};
        S.Extractor=Capture;
        // Once detached the last condensate dissipates in room space, even
        // when the liquid has just run out or the user starts pouring.
        if(K==0)Copper.Step(S,Wait);
        else Air.Step(S,Wait,K);
        Wait=0.;
        if(!(K==0?Copper.Count:Air.Count))
        {
            if(Visible)Body->SetVisibility(false);
            Visible=false;
            return;
        }
        const FVector Right=Viewer.GetActorRightVector(),Up=Viewer.GetActorUpVector();
        const bool Create=Index.IsEmpty();
        V.Reset();N.Reset();T.Reset();Color.Reset();
        const int Slots=K==0?QCondense::Slots:QMist::Limit;
        for(int Slot=0;Slot<Slots;++Slot)
        {
            const auto& P=K==0?Copper.Drop[Slot]:Air.Drop[Slot];
            const bool Shown=P.Live() && P.Opacity>.0001;
            const FVector Center=Shown?Vec(P.P):Port.P;
            // Tea vapour is a narrow plume with a soft, quickly dissipating crown.
            // Use each live parcel's age and velocity, not independent frame noise.
            const double Age56=Shown?QBoil::Bound(P.Age/P.Life,0.,1.):0.;
            const double Spread56=.425+.068*P.Seed+.052*Age56;
            const double D=Shown?P.Scale*(Infused56?Spread56:1.):.001;
            const double Twist=.37*FMath::Sin(6.29*P.Seed+.51*P.Age);
            const double Width56=Infused56?.78+.15*P.Seed:1.;
            const FVector U=(Right*FMath::Cos(Twist)+Up*FMath::Sin(Twist))*(D*Width56);
            const FVector B=(Up*FMath::Cos(Twist)-Right*FMath::Sin(Twist))*(D*P.Aspect);
            const int32 I=V.Num();
            V.Add(Center-U-B);V.Add(Center+U-B);V.Add(Center+U+B);V.Add(Center-U+B);
            const float Alpha=!Shown?0.f:K==0?float(QCondense::Alpha(P)):
                FMath::Min(.943f,(Infused56?float((.53+.090*P.Seed)*(1.-.82*QBoil::Smooth((Age56-.34)/.56))):2.09f)*
                    FMath::Sqrt(float(P.Opacity)));
            // A steam parcel very close to the lens can fill the whole frame.
            // Fade only its rendered coverage. Leave the vapour simulation intact.
            const float Coverage=Infused56 && Shown?
                float(QBoil::Smooth((FVector::DotProduct(Center-Viewer.GetActorLocation(),Forward)-18.)/68.)):1.f;
            const FLinearColor Data(float(P.Seed),float(QBoil::Bound(P.Age/P.Life,0.,1.)),Alpha*Coverage,1.f);
            for(int J=0;J<4;++J){Color.Add(Data);N.Add(-Forward);T.Add(FProcMeshTangent(Right,false));}
            if(Create)
            {
                UV.Emplace(0.,0.);UV.Emplace(1.,0.);UV.Emplace(1.,1.);UV.Emplace(0.,1.);
                Index.Add(I);Index.Add(I+1);Index.Add(I+2);Index.Add(I);Index.Add(I+2);Index.Add(I+3);
            }
        }
        if(Create)Body->CreateMeshSection_LinearColor(0,V,Index,N,UV,Color,T,false,false);
        else Body->UpdateMeshSection_LinearColor(0,V,N,UV,Color,T,false);
        if(!Visible){Visible=true;Body->SetVisibility(true);}
    }
};
} // namespace QMistDraw
