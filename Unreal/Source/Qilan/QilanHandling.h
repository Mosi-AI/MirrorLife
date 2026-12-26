#pragma once
#include "CoreMinimal.h"
#include "QilanWater.h"
#include "QilanCradle.h"
#include "QilanPull.h"

class UBoxComponent;
class UPhysicsHandleComponent;
class UPhysicalMaterial;
class UPrimitiveComponent;
class AQilanPawn;
namespace QSnow {struct Field;}
class FJsonObject;
class APlayerController;

class FQilanDrinks;
class FQilanGrill;
class FQilanBakery;
class FQilanGranary;
class FQilanReader;
class FQilanTartine;
class FQilanHands
{
    friend class FQilanGouache;
    TSharedPtr<class FQilanGouache> Gouache;
    friend class FQilanLaundry;
    friend class FQilanRally;
    friend class FQilanStride;
    friend class FQilanDrinks;
    friend class FQilanHome;
    friend class FQilanPlumbing;
    friend class FQilanStudySeat;
    friend class FQilanGalley;
    friend class FQilanIce;
    friend class FQilanTartine;
    friend class FQilanEspresso;
    friend class FQilanRiver;
    friend class FQilanJade;
    friend class FQilanCue;
    friend class FQilanRain;
    friend class FQilanPortal;
    friend class FQilanGT;
    friend class FQilanFeeder;
    friend class FQilanRemote;
    friend class FQilanFinder;
    friend class AQilanPawn;
    friend class FQilanGrid;
    friend class FQilanFracture;
    TSharedPtr<class FQilanFracture> Fracture;
    friend class FQilanGrill;
    friend class FQilanBakery;
    friend class FQilanGranary;
    friend class FQilanReader;
    TSharedPtr<FQilanReader> Reader;
    TSharedPtr<FQilanTartine> Breakfast;
    TSharedPtr<FQilanGranary> Granary;
    TSharedPtr<FQilanBakery> Bakery;
    TSharedPtr<FQilanGrill> Grill;
    TSharedPtr<FQilanDrinks> Drinks;
    struct FRigid
    {
        FString ID;
        TWeakObjectPtr<UBoxComponent> Shape;
        FTransform Home;
        double Kg=0.,Volume=1.,HomeLift=0.;
        FVector Half;
        FVector MassShift=FVector::ZeroVector,NaturalCentre=FVector::ZeroVector;
        FVector ShelfSpace=FVector::ZeroVector;
        double Wet=0.;
        int32 FinishId=6;
        int32 HomeTray=INDEX_NONE;
        float DrySpin=1.5f;
        TArray<TWeakObjectPtr<UPrimitiveComponent>> Coatings;
        bool Active=false,Broken=false;
    };
    struct FDialHand
    {
        FString Body;
        int32 Slot=INDEX_NONE;
        FVector Axis=FVector::UpVector;
        FVector Pin=FVector::ZeroVector;
        TWeakObjectPtr<UPrimitiveComponent> Blade;
    };
    TArray<FDialHand> DialHands;
    double LastDialHour=-1.;
    void AttachDials();
    void SetDials(double Hours);
    FString DialReading(int32 Index) const;
    struct FTrayMember
    {
        int32 Role=0;
        FVector Center,Half;
        FQuat LocalOrientation=FQuat::Identity;
        TWeakObjectPtr<UBoxComponent> Panel;
        FTransform At(const FTransform& Face) const {return FTransform(LocalOrientation,Center)*Face;}
    };
    struct FJoinery
    {
        FString ID,Track;
        TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;
        TWeakObjectPtr<UBoxComponent> Proxy;
        TArray<FTrayMember> Tray;
        FVector Pivot,Slide,Center,Half;
        FVector Axis=FVector::UpVector;
        double Angle=0.,Yaw=0.,U=0.,Target=0.;
        QPull::Motor Glide;
        FTransform Turn(double Time) const;
        FTransform Pose(double Time) const;
    };
    struct FCarHull
    {
        TWeakObjectPtr<UBoxComponent> Panel;
        FVector Offset;
        double Slide=0.;
        int32 Stop=INDEX_NONE;
    };
    bool LiftBeam(double Height) const;
    bool BehindLiftDoor(const FVector& Eye,const FVector& Ray,double Reach) const;
    struct FContactSection
    {
        TWeakObjectPtr<UPrimitiveComponent> Surface;
        uint32 Seasons=15;
        int32 Style=-1;
    };
    TArray<FContactSection> Contacts;
    TMap<int32,int32> BearingFinish;
    TArray<TWeakObjectPtr<UBoxComponent>> PocketBoxes;
    TWeakObjectPtr<UPhysicalMaterial> Materials[16];
    int32 ContactSeason=-1;
    void LoadContacts(const TSharedPtr<FJsonObject>& World);
    void ContactsForSeason();
    struct FSnowLoad;
    TSharedPtr<FSnowLoad> Freight;
    void PrepareSnowBed();
    void SwitchSnowBed(bool Winter);
    UPhysicalMaterial* Finish(int32 Style);
    void Simulate(FRigid& V);
    struct FDrop
    {
        int32 Index=INDEX_NONE;
        FString Zone;
        FVector Start,Target;
        double Yaw=0.,Floor=0.,Lowest=1.e6,First=-1.,MaxSpeed=0.;
    };
    TArray<FDrop> Drops,Checks;
    int32 DropFrame=0,DropStep=-1;
    double DropTime=0.;
    bool TestingDrops=false;
#if !UE_BUILD_SHIPPING
    TArray<int32> ProbeLifts;
    int32 ProbeFrame=0;
    double ProbeTime=0.,ProbeStart=0.,LastMs=0.,PeakMs=0.,PeakSweep=0.,MotionAt=-1.;
    bool MeasureLifts();
    TArray<int32> TraySamples;
    int32 TrayStep=0;
    double TraySeconds=0.,TraySlip=0.,TrayTilt=0.,TrayRest=0.;
    void MeasureTray(double Dt);
#endif
    static FString ContactDirectory();
    void SetupDrops();
    void MeasureDrops(double Dt);
    TArray<FCarHull> Hull;
    TArray<TWeakObjectPtr<UBoxComponent>> Colliders;
    TArray<FRigid> Items;
    TArray<FJoinery> Joints;
    AQilanPawn& Owner;
    TWeakObjectPtr<UPhysicsHandleComponent> Hand;
    int32 Holding=-1,Picked=-1,Panel=-1,Recent=-1,LastBody=-1;
    bool Mode=false,Blocked=false,JoineryMoving=false;
    double LastInput=0.,Length=0.,ViewYaw=0.,Distance=0.,PrevLift=-1.e5,PrevDoor=-1.e5;
    FVector2D Pointer=FVector2D(.5,.5);
    FVector Direction=FVector::ForwardVector;
    QCradle::TGuide<FVector> Pickup;
    FVector TouchArm=FVector::ZeroVector,TouchBias=FVector::ZeroVector;
    FVector GripArm=FVector::ZeroVector;
    FQuat PickupWrist=FQuat::Identity;
    FRotator Initial;
    FWaterPick Liquid;
    int32 Button=-4;
    UBoxComponent* Box(const FVector& Half,const FTransform& Transform,bool Moves,bool Rigid=false,const TArray<TArray<FVector>>* Cells=nullptr);
    int32 Stowed=INDEX_NONE,CarryResult=0,CarrySeq=0;
    bool FetchNext=false;
    double CarryYaw=0.;
    TArray<TWeakObjectPtr<USceneComponent>> CoveredCarry;
    void CarryAction();
    int32 CarryReason(int32 Index)const;
    bool ClearFetch(const FRigid& V,const FQuat& R,double& Range)const;
    void FetchCarry();
    void RestoreCarry();
    FString CarryReadout()const;
    struct FBail
    {
        // 1..4 approach, 5 under spout, 6 drawing, 7 lid, 8..11 return.
        int32 Phase=0,Code=0,Index=-1;
        FVector From=FVector::ZeroVector;
        double Age=0.,Still=0.,Silence=0.,Goal=0.,Check=0.,Measured=0.,Loaded=0.;
        bool Valve=false;
    } Bail;
    bool BailHere()const;
    int32 BailBody()const;
    bool BailAction(const FString& Op);
    void BailClose();
    void BailReturn(int32 Reason);
    void BailStep(double Dt);
    FString BailReadout()const;
    struct FLower
    {
        int32 Serial=0,Code=0;
        bool Run=false,Unlatched=false;
        double Dist=0.,Time=0.,Rest=0.,Duration=0.,Z0=0.,Table=0.;
        FVector XY=FVector::ZeroVector,Start=FVector::ZeroVector;
        FRotator Wrist=FRotator::ZeroRotator;
    } Lower;
    bool CanLower()const;
    bool CheckTable(double& Top)const;
    void SetDownNotice(int32 Code);
    void CancelSetDown(int32 Code);
    void AskSetDown();
    void Unclasp();
    void LowerStep(double Dt);
    FString SetDownReadout()const;
    void MoveGrip(const FVector& Destination,const FRotator& Wrist);
    bool TryMoveTray(FJoinery& J,double T);
    void Advance(FJoinery& J,double Dt);
    QPull::Drag Pull;
    FVector PullEye=FVector::ZeroVector,PullForward=FVector::ForwardVector;
    QPull::Rail PanelGuide(const FJoinery& J,double& Ratio)const;
    void StartPanel();
    bool AimPanel();
    void ClearRail(FJoinery& J);
    void RequestPanel();
    void FinishPanel(bool Cancel);
    void StopPanel(FJoinery& J);
    FString PanelReadout()const;
    FTransform ReturnPose(const FRigid& Item)const;
    int32 ReturnConflict(int32 Index)const;
    void Reset(FRigid& Item);
    void Grab(int32 Index);
    void Release(bool Throw);
    bool Finding=false;
    double RefreshMarkers=0.;
    FString Markers;
    void LocateObjects();
    void Select();
    void Press();
public:
    explicit FQilanHands(AQilanPawn& Pawn);
    void MarkSnowLoads(QSnow::Field& Field,double Dt);
    FString FreightStatus()const;
    int32 Footing(const FVector& Sole,const FVector& Along,double& Damp)const;
    bool IsStorageSealed(int32 Body)const;
    void Add(UPrimitiveComponent* Object,const TSharedPtr<FJsonObject>& Data);
    void Setup(const TSharedPtr<FJsonObject>& World);
    void Leave();
    void Tick(double Dt,double WallSeconds);
    bool Input(const FString& Op);
    int32 NearbyTap()const;
    bool Native(APlayerController* PC);
    bool TableOwnsKeys(bool UsingHands) const;
    bool CheckPocket(int32 Index,const FVector& Destination);
    bool Busy() const {return Mode || Holding>=0 || JoineryMoving;}
    bool HoldingRemote() const
    {
        if(!Items.IsValidIndex(Holding))return false;
        const auto& Key=Items[Holding].ID;
        return Key==TEXT("SalonRemote") || Key==TEXT("SalonGamepad") || Key==TEXT("SalonGamepadGuest");
    }
    bool CanPass(const FVector& From,const FVector& To,double Z) const;
    FString Status() const;
    FString Hint() const;
};
