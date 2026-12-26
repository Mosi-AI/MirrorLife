#pragma once
#include "CoreMinimal.h"
#include "QilanBaking.h"
#include "QilanOvenGuide.h"

class FQilanHands;
class UBoxComponent;
namespace QKitchen {struct FState;}

// One optional appliance. It is inert when an older geometry archive is loaded.
class FQilanBakery
{
public:
    explicit FQilanBakery(FQilanHands& Source);
    void Setup();
    void Reset();
    bool Enabled()const{return Rail>=0;}
    bool IsRail(int32 Joint)const{return Enabled() && Joint==Rail;}
    bool Slide(bool ForceOpen=false);
    bool GuideRail(bool Open);
    bool Permit(int32 Joint);
    void Obstruction(int32 Joint);
    bool CanTake(int32 Index);
    void Grab(int32 Index,const FVector& Raw);
    bool Passenger(const UBoxComponent* Candidate)const;
    void Guide(FVector& Grip,FRotator& Wrist,double Seconds);
    void Release(bool Thrown);
    void Sample();
    void Cook(double Step,QKitchen::FState& State);
    void Present(double Dt);
    FString Status()const;
    FString HandStatus(int32 Index)const;
    FString Hint(int32 Index,int32 Joint)const;
private:
    FQilanHands& Hands;
    QBaking::Rack Heat;
    QOvenGuide::Motion Motion;
    static constexpr int32 Count=1+QBaking::Rolls;
    int32 Map[Count]={-1,-1,-1,-1,-1};
    int32 Rail=-1,Leaf=-1,Carried=-1,Warning=0,Confirm=-1;
    double Message=0.,PaintTime=0.;
    bool Hot()const{return Heat.Sheet>=52.;}
    void Paint();
    void Warn(int32 Kind,int32 Token=-1);
    bool Safe(int32 Token);
    FTransform Seat()const;
    bool Landed()const;
    double Contact(int32 Body)const;
    FString One(int32 Slot)const;
    int32 Find(int32 Body)const;
};
