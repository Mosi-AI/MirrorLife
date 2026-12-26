#pragma once
#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
class AQilanPawn;
class AQilanHUD;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class UTextureRenderTarget2D;
class USceneCaptureComponent2D;

// A self-contained camera in the house. Its photographs are volatile UE render
// targets. No readback, file, HTTP, OS devices or external capture API.
class FQilanFinder
{
    AQilanPawn& Owner;
    struct FControl
    {
        TWeakObjectPtr<UPrimitiveComponent> Part;
        int32 Key=-1;
    };
    struct FFrame
    {
        TStrongObjectPtr<UTextureRenderTarget2D> Image;
        int32 Id=0, Focal=0, Iris=0;
        double Plane=0.;
    };
    TArray<FControl> Controls;
    TWeakObjectPtr<UMaterialInstanceDynamic> Screen;
    TWeakObjectPtr<USceneCaptureComponent2D> Glass;
    TStrongObjectPtr<UTextureRenderTarget2D> View;
    TArray<FFrame> Film;
    int32 Body=-1,Crop=0,Iris=0,Frame=0,CaptureNo=0,Selected=-1,Frames=0;
    double Plane=240.,Time=.0,Travel=0.,Ring=0.,Stop=0.,Show=0.,Reveal=0.,Pause=0.;
    bool Awakened=false,Exposing=false,Framing=false,Fixed=false;
    bool Held()const;
    bool Capture(bool Still);
    bool Ready();
    void Refresh();
    void Animate(double Dt);
    UTextureRenderTarget2D* Display() const;
public:
    explicit FQilanFinder(AQilanPawn& Pawn);
    ~FQilanFinder();
    bool Part(UPrimitiveComponent* C,const FString& Tag);
    void Bind(UMaterialInstanceDynamic* M);
    void Attach();
    static bool Key(int32 K){return K>=880 && K<888;}
    int32 Select(int32 Picked,const FVector& Eye,const FVector& Dir)const;
    bool Press(int32 Keycode);
    bool Command(const FString& Op);
    bool Guide(FVector& P,FRotator& R)const;
    void PutDown();
    void Reset();
    void NewVisitor();
    void Tick(double Dt);
    bool Overlay(AQilanHUD& Hud,int32 W,int32 H)const;
    FString Status()const;
};
