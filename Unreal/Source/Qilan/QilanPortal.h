#pragma once
#include "CoreMinimal.h"

namespace QVent {struct Schedule;}
class AQilanPawn;
class UPrimitiveComponent;

// Operating a door does not consume a furniture joint or an elevator slot.
class FQilanPortal
{
    struct FLeaf;
    AQilanPawn& Owner;
    TArray<TSharedPtr<FLeaf>> Rows;
    TArray<TSharedPtr<FLeaf>> Annex;
    void Set(int32 Slot,int32 Mode);
public:
    explicit FQilanPortal(AQilanPawn& Source):Owner(Source){}
    static constexpr int32 FirstKey=900;
    static bool Key(int32 Id){return Id>=FirstKey && Id<FirstKey+40;}
    bool Add(const FString& Key,UPrimitiveComponent* Component,const FTransform& Rest,
             const FString& Mechanism,double Width,double Height,double Travel);
    bool Setup();
    void ReadOpenings(QVent::Schedule& Result)const;
    void Advance(float Seconds,bool Instant);
    bool Active()const;
    bool CanPass(const FVector& From,const FVector& To,double Floor);
    FVector Reach(const FVector& Eye,const FVector& Requested,bool& Blocked)const;
    FVector Fly(const FVector& A,const FVector& B)const;
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance)const;
    void Press(int32 Id);
    bool Input(const FString& Op);
    void Reset();
    FString Status()const;
    FString Focus(int32 Id)const;
    FString Hint(int32 Id)const;
};
