#pragma once
#include "CoreMinimal.h"
#include "QilanCistern.h"
class AQilanPawn;
class UPrimitiveComponent;
class USpotLightComponent;
class FJsonObject;
class AHUD;

// One switch state can own several meshes (e.g. flex, parked tail and plug).
// Only the actual grip contributes a moving hand target.
class FQilanGrid
{
    enum class EType : uint8 { Port, Valve, Branch, Main, Cartridge, Flush };
    enum class EPart : uint8 { Plug, Valve, Breaker, Live, In, Out, Gauge, Trip, Working, Counter, Plunger, Shutter, Guard };
    struct FTerminal
    {
        FString Key;
        EType Type=EType::Port;
        int32 Slot=0;
    };
    struct FPiece
    {
        TWeakObjectPtr<UPrimitiveComponent> Mesh;
        FTerminal Terminal;
        EPart Role=EPart::Plug;
        FTransform Home;
        FVector Move=FVector::ZeroVector,Axis=FVector::ZeroVector;
        FVector Grip=FVector::ZeroVector,Half=FVector::ZeroVector,Center=FVector::ZeroVector;
        FRotator Turn=FRotator::ZeroRotator;
        double State=0.,Shown=-1.,Slide=0.,Lift=0.;
        double Step=0.;
        int32 Digit=-1;
        bool Touch=false;
    };
    enum class ERun : uint8 { Power, Cold, Hot, RO, Gas, Waste, Control };
    struct FRoute
    {
        TArray<FVector> Nodes;
        ERun Kind=ERun::Power;
        FString Zone;
        int32 Port=-1;
        bool Hidden=false;
    };
    TArray<FRoute> Routes;
    QSupply::Cistern Tanks[4];
    QSupply::Lead Leads[QSupply::Ports];
    bool Outlet(int32 I)const;
    FString TraceID;
    FVector LastEye=FVector::ZeroVector,LastAim=FVector::ZeroVector;
    double Idle=0.;
    bool Include(const FRoute& Path) const;
    bool Wet(const FRoute& Path) const;
    AQilanPawn& Owner;
    struct FFlex;
    TArray<TSharedPtr<FFlex>> Cords;
    TArray<FPiece> Parts,Shields;
    int32 GripCode=INDEX_NONE,GripSlot=INDEX_NONE;
    FVector GripEye=FVector::ZeroVector,GripAim=FVector::ZeroVector;
    double FeedbackLeft=0.;
    bool ConfigureJack(const FPiece& P,FFlex& Cable,const TSharedPtr<FJsonObject>& D);
    void StepJack(const FPiece& P,const FFlex& Cable,double Dt);
    void ShowShields();
    FString GripStatus()const;
    double AutoSeat=0.;
    TWeakObjectPtr<USpotLightComponent> TaskLight;
    int32 Metered=INDEX_NONE;
    bool AllowInspection=true;
    float InspectionCd=0.f,TaskLux=0.f;
    void Inspection(double Dt);
    static bool Decode(const FString& ID,FTerminal& Terminal);
    bool On(const FTerminal& T) const;
    bool Powered(const FTerminal& T) const;
    enum class EAccess : uint8 { Allowed, GoToGallery, GalleryOrKitchen };
    EAccess Access(const FTerminal& T) const;
    bool Set(const FTerminal& T,bool Closed);
    void Present(double Dt,bool Reset);
    const FPiece* Target(int32 Button) const;
    enum { First=4100, Limit=First+768 };
public:
    explicit FQilanGrid(AQilanPawn& Pawn):Owner(Pawn){}
    bool Attach(UPrimitiveComponent* Mesh,const TSharedPtr<FJsonObject>& D);
    bool Setup(const TSharedPtr<FJsonObject>& World);
    void Overlay(AHUD& Hud,float Width,float Height) const;
    void Tick(double Dt);
    int32 FuelRoom() const;
    bool Input(const FString& Op);
    FString Status() const;
    static bool Key(int32 Code){return Code>=First&&Code<Limit;}
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance) const;
    FString Label(int32 Code) const;
    FString Hint(int32 Code) const;
    void Press(int32 Code);
    int32 Captured()const{return GripCode;}
    void Take(int32 Code,const FVector2D& Pointer);
    void Drag(const FVector2D& Pointer);
    void LetGo(bool Accept);
    void Actuate(double Dt);
};
