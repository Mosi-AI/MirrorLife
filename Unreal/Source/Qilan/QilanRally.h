#pragma once
#include "CoreMinimal.h"
#include "QilanRallyDesk.h"

class AQilanPawn;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

class FQilanRally
{
    friend class FMLDoor;
    AQilanPawn& Owner;
    QRally::Match Round,OtherSession;
    bool RobotDemo=false,RobotStopped=false;
    int32 RobotShown[2]={-1,-1};
    bool RobotGallery(int32 Index) const;
    bool Spectator() const;
    void SetLineup(bool Exhibition,bool Occupied);
    bool PoseRobot(int32 Side);
    int32 BrushSerial=-1,BrushType=0;
    int32 NativeStroke=0;
    double NativeCoverUntil=0.;
    TSharedPtr<struct FQilanRallyAudio> LocalSound;
    TSharedPtr<struct FQilanRallyGrip> Grip,Palm;
    void StopLocalSound();
    void LocalContacts(uint64 Before,double Dt);
    TWeakObjectPtr<UStaticMeshComponent> Parts[8],Pad[QRally::Pads];
    FTransform Origin[QRally::Pads];
    TWeakObjectPtr<UInstancedStaticMeshComponent> Digits[2];
    TArray<FTransform> Sockets[2];
    int32 View=INDEX_NONE,PriorScore=-1,Dim=2;
    double Pressure[QRally::Pads]{};
    double Recheck=0.;
    bool WeaveMoving=false;
    bool Fitted=false,NeedsPose=true,Watched=false,Blocked=false;
    bool Carrying() const;
    bool Load(int32 PlaceIndex) const;
    bool Line() const;
    void Controls();
    void Pose();
    void Counter();
    void Alert(int32 Reason);
    void Click(int32 ActionId,const QRally::Aimpoint& Choice,int32 Style=0);
public:
    explicit FQilanRally(AQilanPawn& Site):Owner(Site){}
    static bool Key(int32 Id){return Id>=QRally::Join && Id<QRally::Limit;}
    static FString Action(int32 Id);
    static FString Help(int32 Id);
    bool Add(const FString& Name,UStaticMeshComponent* Part,const TArray<FTransform>& Initial);
    bool Setup();
    bool Own(int32 Id) const{return Fitted && Id==View;}
    bool Player() const;
    bool Nearby() const;
    bool Accessible() const;
    bool Enter();
    bool Exit();
    void Change(int32 Next);
    void NewVisitor();
    void Tick(double Dt);
    int32 Select(const FVector& Eye,const FVector& Dir,double& Distance) const;
    void Press(int32 Id);
    void ChooseReturn(int32 Style);
    FString NativeScore() const;
    FString NativeChoice() const;
    bool Input(const FString& Op);
    float Gain() const{return Dim==2?1.f:Dim==1?.53f:0.f;}
    void Energize(){Dim=2;}
    FString Status() const;
};
