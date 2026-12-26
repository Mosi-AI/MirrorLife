#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "QilanScoreCore.h"
#include "QilanScorePick.h"
#include "QilanScoreMotion.h"
#include "QilanScoreLoad.h"
class AQilanPawn;
class APlayerController;
class UStaticMeshComponent;
class UPrimitiveComponent;
class UQilanEnvelope;
class UBoxComponent;
class FQilanPianist;
struct FQilanScoreSound;
namespace QScore { struct FAcoustics; }

// Metres and ISO reference pitch inside the rig, centimetres at the UE boundary.
class FQilanScore
{
public:
    explicit FQilanScore(AQilanPawn& Resident);
    ~FQilanScore();
    bool Load(const TSharedPtr<FJsonObject>& Site);
    bool Add(const TSharedPtr<FJsonObject>& Data,UStaticMeshComponent* Comp,const FTransform& Rest);
    bool Setup();
    void Tick(double Dt);
    void Leave();
    bool InRoom()const;
#if !UE_BUILD_SHIPPING
    void Film();
#endif
    bool Playing()const{return Desk>=0;}
    bool Demonstrating()const{return PieceMs>=0;}
    bool Reporting()const{return (Demonstrating()&&!Accompanying)||(InRoom()&&(Playing()||Accompanying||RestTime>0.||ActiveContacts>0));}
    bool Input(const FString& Op);
    bool Native(APlayerController* PC);
    FString Status()const;
    FString Line()const;
    bool Probe();
    void Contact(UPrimitiveComponent* Keybed,UPrimitiveComponent* Striker,const FVector& NormalImpulse,const FHitResult& Hit);
private:
    struct FAngle
    {
        FString Name;
        FVector Eye;
        FRotator Aim;
        float Fov{};
        bool Touchable{};
    };
    struct FMember
    {
        UStaticMeshComponent* Mesh=nullptr;
        FTransform Rest;
        FString Group;
        FVector Axis,Travel;
        float Angle{},Previous=-2.f;
        QScore::Load::FTravel Bearing;
        int Desk=-1,Slot=-1;
        bool IsBend{};
    };
    struct FPose
    {
        FVector At,Axis,Normal;
        double Stroke{},Angle{};
        int Slot=-1,Surface=-1;
        FString Group;
    };
    struct FHand
    {
        UQilanEnvelope* Body=nullptr;
        UStaticMeshComponent* Mesh=nullptr;
        TArray<FPose> Poses;
        FVector Pivot=FVector::ZeroVector;
        FPose Rest{};
        double BowRack=0.,BowLane=1.,BowTouch=0.,BowPhase=0.;
        int Id=-1,Index=-1,Selected=-1;
        double Strength{},Elapsed=20.;
        bool Bow{},Shown{},Holding{};
        FVector SkinShift=FVector::ZeroVector;
        double SkinTurn=0.;
    };
    struct FWeight
    {
        UBoxComponent* Keybed=nullptr;
        UBoxComponent* Mate=nullptr; // same string, other rigid half
        int StringTarget=-1;
        double WirePeak=-1.,WireRadiusM=0.,WireEndM=0.;
        double SwayDrive=QScore::Sway::None;
        TWeakObjectPtr<UPrimitiveComponent> Load;
        FVector ContactPoint=FVector::ZeroVector;
        FVector SurfacePoint=FVector::ZeroVector;
        double Threshold{},Work{},Onset=-1.,Until=-1.,Cooldown=-1.;
        int Index=-1,Intensity=0,Voice=-1;
        bool Struck=false,Down=false;
        double Lever=0.,Landed=-1.,Seen=-1.,Strongest=0.;
        int SkinTint=7; // Timbre of the selected physical attack.
    };
    struct FTip
    {
        int Id=-1,Slot=-1;
        bool Pressing{};
        // Negative = bow or picking hand. Zero = nut. Positive = stopped note.
        int StopCents=-1;
    };
    struct FStringStops
    {
        int Highest=0;
        bool Fingered=false,Stroked=false;
    };
    FStringStops Stops(int Id,int Slot,int Except)const;
    struct FEcho
    {
        int Code{},Id{},Slot{},Velocity{},Offset{},Color{};
        unsigned int Serial{};
    };
    AQilanPawn& Owner;
    TArray<FAngle> Views[QScore::Desks];
    FString Marks[QScore::Desks];
    TArray<QScore::Region> Targets;
    TArray<FMember> Members;
    TMap<UPrimitiveComponent*,FWeight> Contacts;
    TMap<FString,class UPhysicalMaterial*> Surfaces;
    unsigned int PhysicalAttacks=0;
    int ActiveContacts=0,CellCount=0;
    double ContactTime=0.;
    bool HaveContact=false,Watching=false;
    TArray<int> Obstructions;
    bool Blocked(int Id,int Slot)const{return Obstructions.Contains(128*Id+Slot);}
    bool FitBody(const TSharedPtr<FJsonObject>& Spec,UStaticMeshComponent* Comp,bool Tool);
    void ContactTick(double Dt);
    void ResetContacts();
    TArray<FHand> Tools;
    QScore::FConcert Concert;
    QScore::FMotion Mechanics;
    FTip Touch[12]{},Physical[20]{};
    FEcho Echos[24]{};
    unsigned int Serial=0;
    int Desk=-1,Angle=-1,KeyShift=0,LastCurve=-1;
    int Expected=0;
    int PieceMs=-1,IndexInPiece=0;
    unsigned int Take=0;
    double PieceOrigin=0.;
    QScore::FAcoustics Acoustics()const;
#if !UE_BUILD_SHIPPING
    bool OnFilm=false;
    int FilmRule=-1;
#endif
    bool CanonActive=false;
    FTransform PianoAnchor=FTransform::Identity;
    TUniquePtr<FQilanPianist> Pianist;
    bool AutoPiano=false,Accompanying=false;
    double ResumesAt=0.;
    bool StartPiece(bool PlayCanon=false,bool Automatic=false);
    int PieceLength()const;
    bool StepPiece(int TimeMs);
    double RestTime=0.,AmpLevel[2]{},LastFinger=0.;
    bool Once=false,PreviousStream=false,NativeMouse=false,NativeEnabled=false,Enabled=false;
    TSharedPtr<FQilanScoreSound> Audio;
    void Notice(const QScore::FMessage& Message);
    void Post(int Code,int Id,int Slot,int V=0,int Offset=0,int Tint=0);
    bool Play(int Id,int View);
    bool CanPlay()const;
    bool Perform(int Code,int Id,int Slot,int Velocity,int Cents,int Color,bool Relay=false);
    void Flush();
    void Animate(double Dt);
    void Stick(FHand& Tool,double Dt);
    void RefreshLine();
    void Raise(int Finger,bool Mute=false);
    bool Point(int Finger,int X,int Y,int Velocity,bool Drag);
    bool ReadTools(const TSharedPtr<FJsonObject>& Spec,UStaticMeshComponent* Comp,bool Bow);
    int AtMark()const;
    int WithinReach()const;
    FVector SavedEye=FVector::ZeroVector;
    FRotator SavedAim=FRotator::ZeroRotator;
    float SavedFov=76.f;
    bool SavedFly=false;
    void Sound(const QScore::FMessage& Message);
    void Listen();
};
