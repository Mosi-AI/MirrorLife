#pragma once
#include "CoreMinimal.h"
#include "QilanTartineModel.h"

class FJsonObject;
class FQilanHands;
class AQilanPawn;
class UProceduralMeshComponent;

class FQilanTartine
{
    enum class Target : uint8 { None,Pot,Plate,Water };
    enum class Step : uint8 { Hover,Over,Down,InJar,Back,Full,Touch,Paint,Clean,Depart };
    enum Note : int32 { Free,Seek,Align,Dip,Lift,Loaded,Dry,Contact,Glide,Covered,Running,
                        ForWash,Rising,Empty,TapOff,Wait,Transit,WrongSide,Done,Closed };
    struct Jet
    {
        FVector At;
        int32 Tap=INDEX_NONE;
    };
    struct Place
    {
        Target What=Target::None;
        FVector Press=FVector::ZeroVector;
        FTransform Table=FTransform::Identity;
        int32 Tap=INDEX_NONE;
    };
    FQilanHands& Hands;
    AQilanPawn& Owner;
    QTart::Meal Food;
    int32 Item[4]={-1,-1,-1,-1}; // west, east, pot, plate
    TWeakObjectPtr<UProceduralMeshComponent> Paint[4];
    TArray<Jet> Jets;
    double Original[4]{},PreviousMl[4]{};
    bool Ready=false,Enabled=false,Leaving=false,PreviousValid=false,Touched=false,RimLatch=false;
    double ContactTime=0.,Recent=0.,RenderIn=0.,Work=0.,Current=0.,Slide=0.,Passage=0.;
    int32 Cue=Free,Uses=0,Sweeps=0,Sequence=0,ActiveJet=INDEX_NONE;
    unsigned Drawn=0;
    Step Phase=Step::Hover;
    Target Intent=Target::None;
    FTransform LastPose=FTransform::Identity;
    FVector Exit=FVector::ZeroVector;
    FQuat Withdraw=FQuat::Identity;
    QTart::Frame Previous;
    FVector2D Path=FVector2D::ZeroVector;
    bool Visible(const FVector& At,int32 Ignore)const;
    bool Obstructed(const FTransform& Jar)const;
    Place Locate()const;
    void ClearIntent();
    void Stage(Step Next);
    void Render(bool Force=false);
    void Masses();
    void Mark(int32 Code);
public:
    explicit FQilanTartine(FQilanHands& InHands);
    void Setup(const TSharedPtr<FJsonObject>& World);
    void Reset();
    int32 Which(int32 Index)const;
    bool Knife(int32 Index)const{return Ready && Index>=0 && (Item[0]==Index || Item[1]==Index);}
    bool Assisting()const{return Enabled && KnifeHeld();}
    bool KnifeHeld()const;
    bool Toggle();
    void Release();
    void Guide(FVector& Point,FRotator& Angle,double Elapsed);
    void Tick(double Elapsed);
    void Rinse(int32 Index,FVector Hit,double Ml);
    void Wash(int32 Index,double Seconds,double HeatSeconds,double RinseSeconds);
    double Wipe(int32 Index,const FTransform& Pose,const FVector& Half,double Travel,double Water,double Gel,double Press);
    FString Status(int32 Observe)const;
};
