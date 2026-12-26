#pragma once
#include "CoreMinimal.h"
#include "QilanProgramme.h"

class AQilanPawn;
class APlayerController;
class FJsonObject;
class UMaterialInstanceDynamic;

struct FQilanPanelSet;
struct FRobotLifeShows;
class FQilanRemote
{
    TSharedPtr<FQilanPanelSet> PanelAV;
    void BindAV();
    void TickAV(double Dt);
    TSharedPtr<FRobotLifeShows> Shows;
    void TickShows();
    bool ShowInput(int32 Id,const FString& Key);
    bool Transport(int32 Id,QProgramme::Op Op);
    void AppendDisplay(FString& S,int32 Id)const;
    struct FCap
    {
        QProgramme::Op What=QProgramme::Op::None;
        int32 Id=-1,Actuator=-1;
        FVector At=FVector::ZeroVector,Normal=FVector::UpVector,U=FVector::ForwardVector;
        double A=0.,B=0.,Travel=0.;
    };
    struct FPad
    {
        int32 Body=INDEX_NONE,Moving=INDEX_NONE;
        TArray<FCap> Tops;
        TArray<FVector4> Guards;
        double Age=1.;
        float LastPilot=-1.f;
        bool Dirty=true,Started=false;
    };
    struct FPanel
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Surface;
        QProgramme::Track Reel;
        bool Dirty=true;
    };
    AQilanPawn& Owner;
    FPad Pads[3];
    FPanel Panels[4];
    int32 Last=INDEX_NONE,SourceMask=0;
    double Repeat=0.;
    QProgramme::Op Prior=QProgramme::Op::None;
    int32 Pad(int32 Body)const;
    int32 Current()const;
    int32 Held()const;
    bool Visible(int32 Index)const;
    const FCap* Find(int32 Code)const;
    void Emit(int32 Slot);
    void ReportPress(int32 Index,QProgramme::Op Request,int32 Exact);
    bool Send(int32 Device,QProgramme::Op Request,int32 PadIndex,int32 Exact=INDEX_NONE);
    void Animate(int32 Index,double Dt);
public:
    explicit FQilanRemote(AQilanPawn& InOwner):Owner(InOwner){}
    static bool IsKey(int32 Code){return Code>=700 && Code<760;}
    void Setup(const TSharedPtr<FJsonObject>& World);
    void Restore();
    void SilenceShows();
    // Game thread. 2 cinema 1920x804, 3 karaoke 1536x864, 4 tablet 768x300.
    // Packed sRGB BGRA, top-left first. True transfers ownership.
    bool PresentAV(int32 Target,TArray<uint8>&& BGRA,int32 Frame);
    int32 AVFrame(int32 Target)const;
    bool AVSettled(int32 Target,int32 Frame)const;
    void RestoreAV(int32 Target=INDEX_NONE);
    bool AVReady(int32 Target)const;
    bool AVLive(int32 Target)const;
    void Tick(double Dt);
    bool Hardware(APlayerController* PC,double Dt);
    bool Input(const FString& Message);
    bool Handles(int32 Body)const{return Pad(Body)!=INDEX_NONE;}
    int32 Select(int32 Body,const FVector& Eye,const FVector& Aim,double& Distance)const;
    void Press(int32 Code);
    FString Action(int32 Code)const;
    FString Hint(int32 Code)const;
    FString Status()const;
};
