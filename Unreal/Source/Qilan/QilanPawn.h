#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "QilanClimate.h"
#include "QilanGridModel.h"
#include "QilanPawn.generated.h"

class UCameraComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UExponentialHeightFogComponent;
class ULocalLightComponent;
class FQilanClothSystem;
class FQilanLaundry;
class FQilanHands;
class FQilanGrid;
class FQilanPlumbing;
class FQilanDew;
class FQilanRain;
class FQilanDesk;
class FQilanRoomLink;
class FRobotResidents;
class FRobotRig;
class FQilanFinder;
class FQilanSprig;
class FQilanSquall;
class FQilanIrrigation;
class FQilanPortal;
class FQilanHome;
class FQilanGalley;
class FQilanWater;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UActorComponent;
class UPrimitiveComponent;
class UInstancedStaticMeshComponent;
class FJsonObject;

UCLASS()
class QILAN_API AQilanGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AQilanGameMode();
};

UCLASS()
class QILAN_API AQilanHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

UCLASS()
class QILAN_API AQilanPawn : public APawn
{
    GENERATED_BODY()
public:
    AQilanPawn();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    FString StatusLine() const;
    bool VisitResident(int32 Number);
    bool LeaveResident();
    void BindResidentSky(AActor* Carrier);
    bool ManualHint() const;
    bool bHelp=false;
    TSharedPtr<class FMLDoor> FrontDoor;
    friend class FMLDoor;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> DoorLabels;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> DoorLogo;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> DoorPhotos;
    bool AcceptBeans(const FVector& From,const FVector& To,double Grams,double& TakenGrams);
    double BeanHatch()const;
private:
    struct FStation
    {
        FString Name;
        FVector Eye;
        FRotator Aim;
        float Fov, PreferredHour, FStop, FocusCm;
        float Hours[4]={};
        FVector Walk=FVector::ZeroVector;
        bool HasLanding=false, FreeLens=false, Seat=false;
        FString Caption{};
        int32 SeatDevice=INDEX_NONE;
        float LightMark(int32 Month) const
        {
            return Month>=0 && Month<4 ? Hours[Month] : PreferredHour;
        }
    };
    struct FFootprint
    {
        FVector Center, Half;
        double C,S;
        bool Overlaps(const FVector& Location,double Radius) const;
    };
    struct FFixture
    {
        TWeakObjectPtr<ULocalLightComponent> Light;
        float Power;
        bool Constant;
        bool Shadow;
        float AdaptedGain;
        bool IsFill;
        float Importance;
        FName Zone;
        FName Role;
        float Kelvin;
        float Warmth;
        int32 Circuit=-1,Layer=0,Device=-1,LampSlot=-1;
        int32 OpticSlot=-1;
        bool bDesk=false;
        bool bMatchRibbon=false;
        int32 GTSlot=-1;
    };
    struct FSeasonGroup
    {
        TWeakObjectPtr<UPrimitiveComponent> Primitive;
        FString Months;
    };
    struct FDisplayMaterial
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Item;
        FString Name,Family;
        bool Luminous;
        bool Windy;
        bool Transfer;
        FName Zone,Mode;
        int32 Circuit=-1,Layer=0,Device=-1,LampSlot=-1;
        bool Screen=false;
    };
    struct FDrive
    {
        TWeakObjectPtr<UPrimitiveComponent> Model;
        FTransform Home;
        int32 Channel=-1;
        bool LowerBar=false;
        double Stroke=0.;
    };
    // Commands use the plate order in the B1 service gallery. Master is downstream
    // of circuits 0..11 only. The lift, panel pilot, AV and pump are independent.
    TArray<FDrive> WallSwitches,Blind;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Spouts;
    friend class FQilanGrid;
    friend class FQilanFracture;
    UFUNCTION()
    void VesselContact(UPrimitiveComponent* Vessel,AActor* Counterparty,UPrimitiveComponent* Opposite,FVector NormalImpulse,const FHitResult& Hit);
    UFUNCTION()
    void ScoreContact(UPrimitiveComponent* Keybed,AActor* OtherActor,UPrimitiveComponent* Striker,FVector NormalImpulse,const FHitResult& Hit);
    TSharedPtr<FQilanGrid> Utilities;
    QSupply::Model MEP;
    bool AVSupply(int32 Device) const;
    int32 Circuits=0x7fff,Media=29,Mood=0,MediaOverride=0;
    float LightLevel=1.f,TrimLevel=1.f,Extension=0.f,Flow=1.f;
    float Presets[5]={1.f,0.f,0.f,0.f,0.f};
    float EnabledLines[15]={1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
    bool bAdjusting=false;
    bool SystemCommand(const FString& Op);
    bool Powered(int32 Line) const;
    bool DeviceOn(int32 Device) const;
    bool UtilityOn(int32 Id) const;
    friend class FQilanHome;
    friend class FRobotResidents;
    TSharedPtr<FRobotResidents> Residents;
    TMap<FName,TWeakObjectPtr<UMaterialInstanceDynamic>> ResidentSkySkins;
    FLinearColor ResidentSkyFlux=FLinearColor::Black;
    FRobotRig* TableRobot(int32 Side)const;
    TSharedPtr<FQilanHome> Facilities;
    friend class FQilanStudySeat;
    friend class FQilanGalley;
    friend class FQilanIce;
    friend class FQilanTartine;
    friend class FQilanEspresso;
    friend class FQilanRiver;
    friend class FQilanJade;
    friend class FQilanCue;
    friend class FQilanRemote;
    TSharedPtr<FQilanGalley> Galley;
    TSharedPtr<class FQilanEspresso> Espresso;
    TSharedPtr<class FQilanIce> Ice;
    TSharedPtr<class FQilanRiver> River;
    TSharedPtr<class FQilanJade> Jade;
    TSharedPtr<class FQilanCue> CueTable;
    TSharedPtr<class FQilanRemote> Remote;
    friend class FQilanLamplight;
    TSharedPtr<class FQilanLamplight> LocalLamps;
    void TickSystems(float Dt,bool Reset=false);
    void UpdateSurfaces(float Blend);
    void SelectMedia(const FString& View);
    float Gain(int32 Line,int32 Layer,const FName& Zone,bool Always,float Night) const;
    float TintOffset(int32 Line,int32 Layer) const;
    FString SystemsStatus() const;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Lens;
    UPROPERTY() TObjectPtr<UActorComponent> Stream;
    UPROPERTY() TObjectPtr<AActor> Site;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> Moon;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> StormBeam;
    UPROPERTY() TObjectPtr<USkyLightComponent> Sky;
    UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Mist;
    TSharedPtr<FQilanClothSystem> Cloth;
    friend class FQilanTaskOptics;
    TSharedPtr<class FQilanTaskOptics> TaskOptics;
    friend class FQilanLaundry;
    TSharedPtr<FQilanLaundry> LaundryRoom;
    int32 LaundryHit(const FVector& Eye,const FVector& Direction,double& Distance) const;
    bool LaundryPress(int32 Id);
    FString LaundryHint(int32 Id) const;
    bool LaundryCommand(const FString& Op);
    FString LaundryStatus() const;
    friend class FQilanHands;
    friend class FQilanGouache;
    friend class FQilanPlumbing;
    friend class FQilanDew;
    friend class FQilanRain;
    friend class FQilanDesk;
    friend class FQilanRoomLink;
    TSharedPtr<FQilanRoomLink> RoomLink;
    friend class FQilanFinder;
    friend class AQilanHUD;
    friend class FQilanGT;
    friend class FQilanFeeder;
    friend class FQilanSprig;
    friend class FQilanSquall;
    friend class FQilanIrrigation;
    friend class FQilanPortal;
    friend class FQilanRally;
    friend class FQilanScore;
    friend class FQilanStride;
    friend class FQilanDrinks;
    friend class FQilanGranary;
    friend class FQilanReader;
    bool CatchWater(const FVector& RimSource,const FVector& BowlImpact,double RateMlPerSec,double Seconds,FVector& HitPoint);
    bool DrinkDrain(const FVector& ImpactCm)const;
    TSharedPtr<class FQilanStudySeat> Office;
    TSharedPtr<FQilanHands> Hands;
    TSharedPtr<FQilanPlumbing> Plumbing;
    TSharedPtr<FQilanRain> Showers;
    TSharedPtr<FQilanDew> Dew;
    TSharedPtr<FQilanPortal> Portals;
    TSharedPtr<FQilanDesk> StudyDesk;
    TSharedPtr<FQilanFinder> Finder;
    TSharedPtr<class FQilanGT> GrandTour;
    TSharedPtr<class FQilanFeeder> Feeder;
    TSharedPtr<FQilanSprig> Pots;
    QClimate::FState Climate;
    TSharedPtr<FQilanSquall> Weather;
    TSharedPtr<FQilanIrrigation> Irrigation;
    TSharedPtr<class FQilanRally> Rally;
    TSharedPtr<class FQilanScore> MusicRoom;
    TSharedPtr<class FQilanStride> Stride;
    TSharedPtr<FQilanWater> Water;
    struct FGardenMotion
    {
        TWeakObjectPtr<UPrimitiveComponent> Model;
        TWeakObjectPtr<UMaterialInstanceDynamic> Scales;
        FTransform Rest;
        float Type,Rx,Ry,Speed,Start,Seed;
    };
    TArray<FGardenMotion> GardenMotion;
    struct FSlider
    {
        FString Name;
        TWeakObjectPtr<UPrimitiveComponent> Panel;
        FTransform Closed;
        double Travel=0, HalfWidth=0, Height=0;
        float Alpha=0, Hold=0;
    };
    TArray<FSlider> Sliders;
    struct FCarPart
    {
        TWeakObjectPtr<UPrimitiveComponent> Model;
        FTransform Home;
        int32 Kind=0, Floor=-1;
        double Stroke=0;
    };
    TArray<FCarPart> CarParts;
    double KeyTravel[12]{},KeyLight[12]{};
    int32 LiftSelection=-1;
    float LiftFeedback(int32 Key,float WindowLight)const;
    TWeakObjectPtr<ULocalLightComponent> CarLamp;
    FVector CarLampHome=FVector::ZeroVector;
    int32 Landing=1, Destination=1, CarState=0;
    double CarHeight=0., CarStart=0., CarTime=0., CarDuration=0., CarDoor=0., CarHold=0.;
    bool bInCar=false;
    bool InsideCar() const;
    int32 AtLift() const;
    bool AtThreshold() const;
    void LiftRequest(int32 Request);
    void UpdateCar(double Dt);
    bool CarFloor(const FVector& From,const FVector& To,double Base,double& Deck) const;
    double Leap=0., LeapSpeed=0.;
    int32 WetLane=0;
    float Submerge=0.f,Underwater=0.f;
    double SurfaceDepth=0.,LaneDepth=0.;
    bool bDiving=false,bShore=false;
    FVector WakeOrigin=FVector::ZeroVector;
    void PoolSeason(float DeltaSeconds);
    void EnterLane();
    void WetMotion(float Dt);
    FVector SwimRoute(FVector Input,float Dt);
    void SwimExposure(float Dt,bool Reset);
    void JumpUp();
    void IntegrateJump(double Dt);
    bool UseCommand(const FString& Op);
    FString TransitStatus() const;
    struct FSolarScreen
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Blades;
        TArray<FTransform> Pivots;
        int32 Bay=0;
        float Yaw=180.f;
    };
    TArray<FSolarScreen> SolarScreens;
    struct FWorkRotorBank
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Instances;
        TArray<FTransform> Mounts, Poses;
        TArray<double> Angles, Speeds;
        FVector Axis=FVector::RightVector;
        int32 Blades=0;
        bool bDirty=true;
    };
    TArray<FWorkRotorBank> WorkRotorBanks;
    double WorkRotorSpeed=-1.;
    bool InstallWorkFans(UInstancedStaticMeshComponent* Instances,
        const TArray<FTransform>& Mounts, const TSharedPtr<FJsonObject>& Wheel);
    void TickWorkFans(float DeltaSeconds);
    void SlideDoors(float Seconds, bool bInstant=false);
    // Two shared liquid interfaces. Keep one lighting frame for the taps,
    // dishwasher, moving cups, airborne streams, droplets and surface films.
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FluidSkin;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FilmSkin;
    UMaterialInterface* FlowSurface(bool Film);
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Refracted,LaneBed;
    TWeakObjectPtr<UPrimitiveComponent> PoolReturnFace,LaneReturnFace;
    TWeakObjectPtr<UMaterialInstanceDynamic> PondSurface;
    TWeakObjectPtr<USkyAtmosphereComponent> Atmosphere;
    TWeakObjectPtr<UMaterialInstanceDynamic> Vapour;
    bool bAlpineClouds=false;
    TWeakObjectPtr<UMaterialInstanceDynamic> ExteriorLite;
    void SetCloudStudy(float Coverage, float Size, float Density, float Radiance, float Coating, float OriginX, float OriginY);
    float RiverTime=0;
    void MoveGarden(float Seconds);
    TArray<FStation> Stations;
    float WindGain=1.0f,WindTarget=1.0f;
    float Daylight=1.0f;
    bool bBounce=true;
    void UpdateWind();
    void SetBounce(bool bNew);
    TArray<FFootprint> Solids;
    TArray<FFootprint> HandSupports;
    TArray<FFootprint> BathSupports;
    TArray<FFootprint> LensRails;
    TSet<int32> WalkOnly;
    TArray<FFixture> Lamps;
    double InstalledLightingW=0.;
    TArray<FSeasonGroup> Seasonal;
    TArray<FDisplayMaterial> Skins;
    float Hour=15.65f;
    float SiteNorth=58.0f;
    float GardenGain=.78f;
    float LightRatio=.84f;
    float SoffitGain=.972f;
    float TestGain=.972f;
    int32 Season=1;
    int32 Station=0;
    int32 QueuedStation=-1;
    float FadeWait=0;
    float Phase=0;
    float NextSky=0;
    float NextSignal=0;
    float NextLamps=0;
    float RemoteAge=0;
    float LastDim=-1;
    TArray<uint8> DaylightMeter;
    float Adaptation=0.f;
    float Indoor=0;
    float WalkEye=152;
    float Elevation=0;
    float LensTarget=76;
    float IrisMix=0;
    float Pace=1.f;
    float LastHour=-3.f;
    float SkyLevel=1.f,SunLux=0.f,LunarLux=0.f,AirDensity=0.f,LastSky=-1.f,LastAir=-1.f;
    float ExposureTrim=0;
    double FootZ=0;
    bool bFly=false;
    bool bAnimate=false;
    bool bReady=false;
    bool bMuted=false;
    bool bDragged=false;
    bool bMoved=false;
    bool bSeated=false;
    int32 GalleryCount=0;
    int32 NearSeat() const;
    int32 ActiveAV() const;
    bool StandUp();
    bool bStreaming=false;
    int32 StreamFPS=0;
    double NextPeerPoll=0, LastViewer=0;
    bool bIdleStream=false;
    bool bViewerConfirmed=false;
    int32 VisitSerial=0;
    FString SoleViewer;
    void ManageStreamRate();
    void UpdateStreamSize(double Now);
    int32 StreamDefaultHeight=1080;
    int32 StreamHeight=1080;
    int32 RequestedHeight=1080;
    double NextResize=0, LastSizeRequest=0;
    bool bRateDirty=false;
    FVector RemoteMotion=FVector::ZeroVector;
    FVector VelocityInput=FVector::ZeroVector;
    FVector2D IceVelocity=FVector2D::ZeroVector; // world cm/s, never local camera input
    double LastIceTick=0.;
    double DoorFacing=0.;
    FRotator FaceFrom=FRotator::ZeroRotator;
    FVector2D PendingLook=FVector2D::ZeroVector;
    FVector2D DragAnchor=FVector2D::ZeroVector;
    TArray<FString> ShotNames;
    FString ShotFolder;
    int32 SettleFrames=0;
    int32 ShotFrame=-1;
    int32 ShotIndex=-1;
    int32 ShotDelay=54;
    int32 SequenceLength=0,SequenceIndex=0;
    bool bGustTake=false,bDipTake=false;
    float DipX=.5f,DipY=.5f;
    void CaptureTick();
    bool ReadSite();
    void BuildLight(const TSharedPtr<FJsonObject>& Light);
    void BuildWeather();
    void WeatherClouds();
    void ApplySeason();
    void Clock(float Dt,bool Force=false);
    void UpdateFixtures(float Blend,bool Force);
    float DaylightAllowance(const FVector& Metres) const;
    void UpdateExposure(float Dt,bool Reset);
    void GoTo(int32 Index,bool Jump=false);
    void UpdateCamera(float Dt);
    void LocalInput(float Dt,FVector& Axis);
    void Pan(float Horizontal,float Vertical);
    void Walk(FVector Displacement,bool StopAtBank=false);
    bool TryStep(const FVector& Origin,FVector& To,double& Base) const;
    void SetFlight(bool Enable);
    void Report();
    UFUNCTION() void FromBrowser(const FString& Descriptor);
};

