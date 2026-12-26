#pragma once
#include "CoreMinimal.h"
#include "QilanFeedModel.h"

class AQilanPawn;
class UPrimitiveComponent;

class FQilanFeeder
{
    struct FPart
    {
        TWeakObjectPtr<UPrimitiveComponent> Mesh;
        FTransform Origin;
        FTransform Last;
        bool Shown=true;
        void Set(const FTransform& Transform,bool Show=true);
    };
    static constexpr int32 FirstGrain=3;
    static constexpr int32 Total=FirstGrain+QFeed::Grains;
    FPart Parts[Total];
    AQilanPawn& Owner;
    QFeed::Pantry Unit;
    bool Installed=false;
    int32 Count=0;
    bool NearDeck() const;
    bool Held() const;
    void Present();
public:
    explicit FQilanFeeder(AQilanPawn& InOwner):Owner(InOwner){}
    static bool Key(int32 K){return K==QFeed::Dose || K==QFeed::Prime;}
    bool Add(const FString& Role,UPrimitiveComponent* Mesh,const FTransform& At);
    bool Setup();
    bool Advance(double Seconds);
    bool Active() const;
    bool Input(const FString& Op);
    int32 Select(const FVector& Eye,const FVector& Ray,double& Distance) const;
    void Press(int32 K);
    FString Hint(int32 K) const;
    static FString Label(int32 K){return K==QFeed::Prime?TEXT("koi_prime"):TEXT("koi_feed");}
    FString Status() const;
};
