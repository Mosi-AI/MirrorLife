#pragma once
#include "CoreMinimal.h"
#include "QilanDeskRay.h"

class AQilanPawn;
class USceneCaptureComponent2D;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;
class UPrimitiveComponent;

// In-world controls only. This desk has no file, shell or network surface.
class FQilanDesk
{
    AQilanPawn& Owner;
    TWeakObjectPtr<UMaterialInstanceDynamic> Screen,Gauge;
    TWeakObjectPtr<USceneCaptureComponent2D> Survey;
    TWeakObjectPtr<UTextureRenderTarget2D> Display;
    TWeakObjectPtr<UPrimitiveComponent> GlassMesh;
    QDrawing::Loop WaterLoop;
    bool Scrub=false,Live=false,Dirty=false,LastActive=false;
    int32 View=0,Hue=1,Step=3,FrameNo=0,LastMonth=-1;
    double Aim=0.,Age=0.,Pulse=0.,LastHour=-1.,LastDegree=-1.,LastRev=-1.;
    FLinearColor SentSun{-99.f,-99.f,-99.f},SentDial{-99.f,-99.f,-99.f};
    int32 LastKey=-1;
    bool MonitorHit(const FVector& Eye,const FVector& Direction,double& Distance,double& U,double& V) const;
    bool EnsureCapture();
    void Acquire();
    void SetTime(double U);
public:
    explicit FQilanDesk(AQilanPawn& Office):Owner(Office){}
    static bool Key(int32 K){return K>=850 && K<859;}
    void Bind(FString Name,UMaterialInstanceDynamic* Material,UPrimitiveComponent* Body);
    bool OwnGuard(int32 Code,const FVector& Center,const FVector& Half)const;
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance);
    void Track(const FVector& Eye,const FVector& Direction);
    void Release(){Scrub=false;}
    void Press(int32 K);
    void Advance(double Dt);
    FString Identifier(int32 K) const;
    FString Status() const;
    FLinearColor Tint() const;
    float Gain() const{return .25f*Step;}
    bool Command(const FString& Op);
};

