// Included after QTennis and the existing grip, in QilanRally.cpp.
#include "RobotLifeRig.h"

bool FQilanRally::RobotGallery(int32 Index) const
{
    if(!Owner.Stations.IsValidIndex(Index))return false;
    const auto& Name=Owner.Stations[Index].Name;
    return (Name==TEXT("GalbotRally") || Name==TEXT("Rally")) &&
        Owner.TableRobot(0)!=nullptr && Owner.TableRobot(1)!=nullptr;
}

bool FQilanRally::Spectator() const
{
    return RobotGallery(Owner.Station) && !Owner.bSeated &&
        FVector::DistSquared(Owner.GetActorLocation(),Owner.Stations[Owner.Station].Eye)<FMath::Square(115.);
}

void FQilanRally::NewVisitor()
{
    if(!Fitted)return;
    // One machine match persists in the house. Never lend a previous guest's
    // position, points, pending stroke or practice mode to the next player.
    if(!RobotDemo)Change(INDEX_NONE);
    if(RobotDemo){
        OtherSession=QRally::Match{};
        if(!RobotStopped)Round.paused=false;
    }
    NativeStroke=0;NativeCoverUntil=0.;BrushSerial=-1;
    StopLocalSound();
}

void FQilanRally::SetLineup(bool Exhibition,bool Occupied)
{
    if(Exhibition!=RobotDemo)
    {
        // Keep the player's points, service order and chosen difficulty.
        // A comparison view may enter or leave halfway through a rally.
        Round.occupy(false);
        Swap(Round,OtherSession);
        RobotDemo=Exhibition;
        PriorScore=-1;
        BrushSerial=-1;
        RobotStopped=false;
    }
    Round.robots[0].enabled=Owner.TableRobot(0)!=nullptr;
    Round.robots[1].enabled=RobotDemo && Owner.TableRobot(1)!=nullptr;
    Round.occupy(Occupied);
    Round.supply(Line());
    Round.robotStep(0.);
}

bool FQilanRally::PoseRobot(int32 Side)
{
    auto* Rig=Owner.TableRobot(Side);
    if(!Rig)return false;
    const bool On=Round.robots[Side].enabled && (Side==0 || (RobotDemo && Round.present && Round.power));
    if(!On)
    {
        if(RobotShown[Side]!=0)Rig->Show(false);
        RobotShown[Side]=0;
        return false;
    }
    const auto& Bat=Side==0?Round.other:Round.home;
    auto& State=Round.robots[Side];
    if(!State.primed || (!RobotDemo && !Round.live()))State.follow(Bat,Round.ball,Side!=0,0.);
    const QRally::RobotPose Body(Bat,State,Side!=0);
    for(int32 I=0;I<int32(UE_ARRAY_COUNT(QRally::GalbotParts));++I)
    {
        const auto Link=Body.part(I);
        const FQuat Rotation=FRotationMatrix::MakeFromXZ(QTennis::Axis(Link.x),QTennis::Axis(Link.z)).ToQuat();
        Rig->Apply(I,FTransform(Rotation,QTennis::Site(Link.p)));
    }
    if(RobotShown[Side]!=1)Rig->Show(true);
    RobotShown[Side]=1;
    return true;
}
