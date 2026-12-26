#pragma once

#include "CoreMinimal.h"
#include "QilanOpticDrive.h"

class AQilanPawn;

// Owner handles scene timing, metering and actual light allocation. This
// adapter binds a local switch to its emitter, diffuser and pilot lights.
class FQilanTaskOptics
{
    AQilanPawn& Owner;
    QOptic::Channel Drives[QOptic::Count]={
        QOptic::Channel(QOptic::Lit),QOptic::Channel(),QOptic::Channel()};
    bool Fed(int32 Index) const;
    bool Set(int32 Index,int32 Setting);
public:
    explicit FQilanTaskOptics(AQilanPawn& InOwner):Owner(InOwner){}
    static bool IsKey(int32 Key){return QOptic::IsKey(Key);}
    void Bind(int32 Index);
    void Restore();
    bool Advance(float Seconds,bool Reset);
    int32 Select(const FVector& Eye,const FVector& Direction,double& Distance) const;
    void Press(int32 Key);
    bool Input(const FString& Op);
    FString Action(int32 Key) const;
    FString Hint(int32 Key) const;
    FString Status() const;
    float Level(int32 Index,float Distance) const;
    float Emission(const FString& Name,float Day) const;
};
