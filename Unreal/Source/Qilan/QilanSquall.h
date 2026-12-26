#pragma once
#include "CoreMinimal.h"

class AQilanPawn;
class UMaterialInstanceDynamic;

// A shared shelter map drives droplets, wet surfaces, and ambient sound.
// Weather is explicit and local to this residence. No network forecast.
class FQilanSquall
{
    struct FState;
    AQilanPawn& Owner;
    TSharedPtr<FState> State;
    bool InitFilm();
    void Paint();
    void PaintArc();
    void UpdateFront(double Dt);
    bool bFastSnow=false;
public:
    explicit FQilanSquall(AQilanPawn& InOwner);
    bool Setup();
    void Bind(UMaterialInstanceDynamic* Target);
    bool Request(int32 Mode);
    int32 SurfaceAt(double X,double Y,float& Z)const;
    bool Forecast(int32 Preset);
    bool PermitFlash(bool Enabled);
    void Evolve(double Dt);
    FString Atmosphere()const;
    float Load() const;
    double RainMM() const;
    double OpenRim(double X,double Y,double Z,double R) const;
    FVector2D DriftVector()const;
    double SnowMM() const;
    bool FastSnow() const{return bFastSnow;}
    bool SetFastSnow(bool Fast);
    float Soaked() const;
    float WetAt(const FVector& Boot)const;
    bool ExposedLawn(double X,double Y) const;
    bool Interlock() const;
    void Tick(double Dt);
    FString Status() const;
};
