#pragma once
#include "CoreMinimal.h"
#include "QilanLidMath.h"
#include "QilanBottleFlow.h"

class UPrimitiveComponent;
class FJsonObject;

// A cover belongs to its vessel. It never becomes a second hand item or
// an independent source of mass, and all artwork follows the moving shell.
class FQilanLids
{
    struct FLayer
    {
        TWeakObjectPtr<UPrimitiveComponent> Part;
        FTransform Rest;
        int32 Joint=0;
    };
    QLid::Plan Motion;
    TArray<FString> Art;
    TArray<FLayer> Layers;
    TWeakObjectPtr<UPrimitiveComponent> Shell;
    FVector Origin=FVector::ZeroVector;
    void Present();
public:
    static TSharedPtr<FQilanLids> Read(const TSharedPtr<FJsonObject>& Data);
    bool Bind(UPrimitiveComponent* Body,const FVector& Pivot,
              const TMultiMap<FString,TWeakObjectPtr<UPrimitiveComponent>>& Artwork);
    void Toggle(){Motion.Toggle();}
    void Close(){Motion.Close();}
    void Reset(){Motion.Reset();Present();}
    bool Open()const{return Motion.Open();}
    bool Shut()const{return Motion.Shut();}
    double Limit(double Fraction)const
    {
        if(!Motion.CanTilt())return 0.;
        // At low fill a little more turn is needed to drain behind the shoulder.
        return Motion.Bottle()?111.+45.*(1.-QJet::S((Fraction-.024)/.101)):111.;
    }
    bool Sealed()const{return Motion.Sealed();}
    bool Bottle()const{return Motion.Bottle();}
    bool Raised()const{return Motion.Raised();}
    bool Advance(double Dt);
    bool Blocks(const FVector& A,const FVector& B)const;
    double Contact(const FVector& A,const FVector& B,double FallbackCm)const;
    FString Status()const;
};
