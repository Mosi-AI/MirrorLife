#pragma once
#include "CoreMinimal.h"
#include "QilanQuire.h"

class FQilanHands;
class UBoxComponent;
class UPrimitiveComponent;
class UProceduralMeshComponent;

class FQilanReader
{
    FQilanHands& Hands;
    QQuire::Motion Book;
    TWeakObjectPtr<UProceduralMeshComponent> Paper[2];
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Covered;
    FTransform LastPose=FTransform::Identity;
    int32 Visible=-1,Serial=-1;
    bool Arrived=false,Issued=false;

    int32 Volume()const;
    UBoxComponent* Body()const;
    FTransform Target(double Retreat=-1.)const;
    bool Sight()const;
    bool Room(const FTransform& Pose,const FTransform& Destination)const;
    bool Prepare();
    void Show();
    void Hide();
    void Draw();
    void Return();
    void Deny(QQuire::Notice Reason);
public:
    explicit FQilanReader(FQilanHands& In):Hands(In){}
    bool Held()const{return Volume()>=0;}
    bool Defer(QQuire::Event Action);
    bool Request(int32 Button);
    bool Active()const{return Book.InUse();}
    void Guide(FVector& Aim,FRotator& Wrist);
    void Tick(double Dt);
    void Release();
    void Reset();
    FString Status()const;
    FString Hint()const;
};
