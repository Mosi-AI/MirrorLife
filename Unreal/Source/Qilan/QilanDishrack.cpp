#include "QilanGalley.h"
#include "QilanDrinks.h"
#include "QilanLids.h"
#include "QilanHandling.h"
#include "QilanPawn.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"

// Apply the authored upside-down parking pose after all glass sections have
// attached to their physics body, before HomeTray registration and cup reset.
void FQilanGalley::LoadRack(const TSharedPtr<FJsonObject>& World)
{
    if(bRackReady || !Owner.Hands || !World || !World->HasField(TEXT("dishrack")))return;
    const auto& Row=World->GetArrayField(TEXT("dishrack"));
    if(Row.Num()!=5 || Row[0]->AsNumber()!=1.)return;
    RackGlass=Row[1]->AsString();
    for(int32 K=0;K<3;++K)
    {
        const auto& A=Row[K+2]->AsArray();
        if(A.Num()!=3)return;
        RackSeats[K]=FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber())*100.;
        if(RackSeats[K].ContainsNaN() || RackSeats[K].Size()>65.)return;
    }
    for(auto& Item:Owner.Hands->Items)
    {
        if(Item.ID!=RackGlass || !Item.Shape.IsValid())continue;
        FTransform Pose=Item.Home;
        Pose.SetRotation((Pose.GetRotation()*FQuat(FVector::ForwardVector,UE_DOUBLE_PI)).GetNormalized());
        Item.Home=Pose;
        Item.Shape->SetWorldTransform(Pose,false,nullptr,ETeleportType::TeleportPhysics);
        bRackReady=true;
        return;
    }
}

void FQilanGalley::RackGrab(int32 Index)
{
    RackGuide={};RackSlot=INDEX_NONE;
    for(auto& Log:TrayLog)Log.Remove(Index);
    if(!bRackReady || !Owner.Hands || !Owner.Hands->Items.IsValidIndex(Index))return;
    const FString& Key=Owner.Hands->Items[Index].ID;
    if(Key==RackGlass || Key==TEXT("KitchenGlass"))RackSlot=0;
    else if(Key==TEXT("CaddyBowl"))RackSlot=1;
    else if(Key==TEXT("CaddyPlate"))RackSlot=2;
}

bool FQilanGalley::RackAim(FVector& Point,FRotator& Wrist,double Dt)
{
    if(RackSlot<0 || !Ready || !Owner.Hands)return false;
    auto& Hands=*Owner.Hands;
    if(!Hands.Items.IsValidIndex(Hands.Holding))return false;
    const int32 Unit=RackSlot==0?QKitchen::Wash1:QKitchen::Wash0;
    if(!Hands.Joints.IsValidIndex(Pivots[Unit]))return false;
    const auto& J=Hands.Joints[Pivots[Unit]];
    const auto& Item=Hands.Items[Hands.Holding];
    if(!Item.Shape.IsValid())return false;
    const FTransform Face=J.Pose(J.U);
    const FQuat Up=Face.GetRotation();
    const FQuat Down=Up*FQuat(FVector::ForwardVector,RackSlot==2?-.5*UE_DOUBLE_PI:UE_DOUBLE_PI);
    const FVector Rest=Face.TransformPosition(RackSeats[RackSlot]);
    const FVector Low=Rest+FVector::UpVector*(RackSlot==2?Item.Half.Y:Item.Half.Z);
    const FVector High(Low.X,Low.Y,Face.GetLocation().Z+J.Half.Z+Item.Half.Size()+5.5);
    const FVector Current=Item.Shape->GetComponentLocation();
    const FQuat Rotation=Item.Shape->GetComponentQuat();
    QRack::Input State;
    State.Open=J.U>.992 && J.Target>.999 && (RackSlot==0 || Progress(Pivots[QKitchen::Wash1],true)<.004);
    if(State.Open && RackSlot!=2)
    {
        FTransform Base;double Dry=0.,Capacity=0.;
        if(!Hands.Drinks->Sample(Hands.Holding,Base,Dry,State.Ml,Capacity))return false;
        State.Pour=Hands.Drinks->Tip;
    }
    if(State.Open)
    {
        for(const auto& Other:Hands.Items)
        {
            if(&Item==&Other || Other.Broken || !Other.Shape.IsValid())continue;
            const FVector Delta=Other.Shape->GetComponentLocation()-Low;
            if(FMath::Abs(Delta.Z)>Item.Half.Size()+Other.Half.Size())continue;
            // A second cup may occupy the holder after its original one left.
            // Only same-bay contents are relevant, not the neighbouring seats.
            const FVector Axis=Up.UnrotateVector(Delta).GetAbs();
            const FVector Radius=RackSlot==2?FVector(Item.Half.X,1.9,0.):FVector(Item.Half.X,Item.Half.Y,0.);
            if(Axis.X<Radius.X+Other.Half.X && Axis.Y<Radius.Y+Other.Half.Y)
            {State.Busy=true;break;}
        }
    }
    const FVector Origin=Owner.GetActorLocation();
    const double Depth=QRack::Project(Hands.Length,-Hands.Direction.Z,Origin.Z-Low.Z);
    const FVector Aim=Depth>0.?Origin+Hands.Direction*Depth:Point;
    State.AimRadius=FVector::Dist2D(Aim,Low);State.AimHeight=Aim.Z-Low.Z;
    State.Radius=FVector::Dist2D(Current,Low);State.Height=Current.Z-Low.Z;
    State.Clear=High.Z-Low.Z;
    State.Upright=FMath::RadiansToDegrees(Rotation.AngularDistance(Up));
    State.Stowed=FMath::RadiansToDegrees(Rotation.AngularDistance(Down));
    const auto Before=RackGuide.Stage;
    const QRack::Goal Action=RackGuide.Step(State,Dt);
    if(Before!=RackGuide.Stage)
        UE_LOG(LogTemp,Display,TEXT("QILAN_RACK %s %d to %d r=%.2f z=%.2f clear=%.2f up=%.2f down=%.2f"),
            *Item.ID,int(Before),int(RackGuide.Stage),State.Radius,State.Height,State.Clear,State.Upright,State.Stowed);
    if(Action==QRack::Goal::Free)return false;
    FQuat Target=Rotation;
    Point=High;
    if(Action==QRack::Goal::TurnUp)
    {
        Target=Up;
        if(RackGuide.Stage==QRack::Mode::Depart)
        {
            // Continue with the level cup above the opening, not at the old
            // depth inside the rack, even when the view has not moved.
            Hands.Initial=Up.Rotator();Hands.ViewYaw=Owner.GetActorRotation().Yaw;
            const FVector Eye=Owner.GetActorLocation();
            const double Reach=Hands.Direction.Z<-.12?(Eye.Z-High.Z)/-Hands.Direction.Z:FVector::Distance(Eye,High);
            Hands.Length=FMath::Clamp(Reach,26.,218.);
        }
    }
    if(Action==QRack::Goal::TurnDown || Action==QRack::Goal::Settle)Target=Down;
    if(Action==QRack::Goal::Settle)Point=Low+FVector(0.,0.,.112);
    // Limit the requested pivot increment. MoveGrip still checks the entire
    // linear and angular sweep and the normal Chaos handle does the moving.
    // At a half-turn, either arc is equally short. Even a very small
    // inertial roll during horizontal travel can reverse the chosen arc
    // between frames. Aim via the same side until the target is unambiguous.
    if(RackSlot!=2 && (Action==QRack::Goal::TurnDown || Action==QRack::Goal::TurnUp) &&
        Rotation.AngularDistance(Target)>2.51)
        Target=Up*FQuat(FVector::ForwardVector,.5*UE_DOUBLE_PI);
    const double Angle=Rotation.AngularDistance(Target);
    if(Angle>.60)Target=FQuat::Slerp(Rotation,Target,.60/Angle);
    Wrist=Target.Rotator();
    return true;
}

FString FQilanGalley::RackHint()const
{
    if(RackSlot<0)return FString();
    using M=QRack::Mode;
    if(RackGuide.Stage==M::Seat)return TEXT("Release to set on rack");
    if(RackGuide.Stage==M::Approach || RackGuide.Stage==M::Turn || RackGuide.Stage==M::Lower)
        return TEXT("Hold to seat on rack");
    if(RackGuide.Stage==M::Lift || RackGuide.Stage==M::Right)return TEXT("Hold to lift clear");
    return FString();
}

namespace QRackRead
{
    template<class TItems,class TFace,class TVisit>
    static void Each(const TItems& Items,int32 Held,const TFace& J,TVisit&& Visit)
    {
        const auto Pose=J.Pose(J.U);
        for(int32 I=0;I<Items.Num();++I)
        {
            const auto& Item=Items[I];
            if(Item.Broken || !Item.Shape.IsValid() || Held==I)continue;
            const auto T=Item.Shape->GetComponentTransform();
            const auto L=Pose.InverseTransformPosition(T.GetLocation());
            if(L.SizeSquared()>70.*70.)continue;
            const auto Q=Pose.InverseTransformRotation(T.GetRotation());
            const auto H=Q.GetAxisX().GetAbs()*Item.Half.X+Q.GetAxisY().GetAbs()*Item.Half.Y+
                         Q.GetAxisZ().GetAbs()*Item.Half.Z;
            if(QRack::Inside(L.X,L.Y+31.05,L.Z+J.Half.Z,H.X,H.Y,H.Z,2.*J.Half.Z))
                Visit(I,Item,T,Q.GetAxisZ().Z);
        }
    }
}

FString FQilanGalley::RackStatus()const
{
    if(!bRackReady || !Owner.Hands || !Owner.Hands->Drinks || Owner.Hands->TestingDrops)return {};
    const auto& Hands=*Owner.Hands;
    const auto& Drinks=*Hands.Drinks;
    FString Out=TEXT(",\"racks\":[");
    for(int32 Side=0;Side<2;++Side)
    {
        const int32 Slot=QKitchen::Wash0+Side;
        Out+=Side?TEXT(",["):TEXT("[");
        bool First=true;
        if(Hands.Joints.IsValidIndex(Pivots[Slot]))
            QRackRead::Each(Hands.Items,Hands.Holding,Hands.Joints[Pivots[Slot]],
                [&](int32 I,const auto& Item,const FTransform&,double Up)
            {
                // Every real body is listed. Only an instrumented dish has
                // a surface reading. No result while washing or after pickup.
                const auto* Row=Drinks.Table.Find(I);
                const auto* Cup=Row && Drinks.Cups.IsValidIndex(Row->CupIndex)?&Drinks.Cups[Row->CupIndex]:nullptr;
                const int32 Kind=Row?Row->Kind:0;
                int32 Bits=Kind>1 && Up>-.40?1:0;
                if(Cup && Cup->Drink.Ml>.015)Bits|=2;
                if(Cup && Cup->Lid && !Cup->Lid->Open())Bits|=4;
                if(const auto* Spot=Drinks.Spots.Find(I);Spot && Spot->Wet>.01)Bits|=8;
                int32 Score=-1;
                if(Row && Sim.U[Slot].Phase==QKitchen::EStage::Ready)
                {
                    Score=TrayLog[Side].Result(I,Row->Film.Clean());
                    if(Score>=0 && Row->Film.Stock()>.0003)Bits|=16;
                    if(Score>=0 && Row->Film.Oil()>.008)Bits|=32;
                }
                if(!First)Out.AppendChar(',');
                First=false;
                Out+=FString::Printf(TEXT("[\"%s\",%d,%d,%d]"),*Item.ID,Kind,Bits,Score);
            });
        Out.AppendChar(']');
    }
    Out.AppendChar(']');
    if(Hands.Holding>=0 && RackSlot>=0)
    {
        using M=QRack::Mode;
        const M Step=RackGuide.Stage;
        const int32 Advice=Step==M::Lift || Step==M::Right?1:
            Step==M::Approach || Step==M::Turn || Step==M::Lower?2:Step==M::Seat?3:0;
        if(Advice)Out+=FString::Printf(TEXT(",\"rackGrip\":[%d,%d]"),RackSlot,Advice);
    }
    return Out;
}

void FQilanGalley::WashContents(double Seconds)
{
    if(!bRackReady || !Owner.Hands || !FMath::IsFinite(Seconds) || Seconds<=0. || Seconds>1.)return;
    auto& Hands=*Owner.Hands;
    if(!Hands.Drinks || Hands.TestingDrops)return;
    for(int32 Unit=QKitchen::Wash0;Unit<=QKitchen::Wash1;++Unit)
    {
        const auto& A=Sim.U[Unit];
        auto& Log=TrayLog[Unit-QKitchen::Wash0];
        Log.StartFrame(A);
        const bool Spraying=A.SprayMain>0. || A.SprayClear>0.;
        if(!A.On() || !A.Closed() || (!Spraying && A.FanDry<=0.) ||
           !Hands.Joints.IsValidIndex(Pivots[Unit]))continue;
        const auto& J=Hands.Joints[Pivots[Unit]];
        if(J.U>.003 || J.Target>.001)continue;
        QRackRead::Each(Hands.Items,Hands.Holding,J,
            [&](int32 I,const auto& Item,const FTransform& T,double Up)
        {
            // Recycled upward spray exits through the inverted mouths.
            // Wet the exterior and bearing, never credit the fresh tap ledger
            // or duplicate the appliance's metered reservoir volume.
            auto& D=*Hands.Drinks;
            D.WashTable(I,1+Unit-QKitchen::Wash0,Up,
                        A.SprayMain,A.SprayHeat,A.SprayClear,A.FanDry);
            if(!Spraying)return;
            if(const auto* Row=D.Table.Find(I))
            {
                const auto* Cup=D.Cups.IsValidIndex(Row->CupIndex)?&D.Cups[Row->CupIndex]:nullptr;
                if(!Cup || ((!Cup->Lid || Cup->Lid->Open()) &&
                   (Cup->Drink.Ml<=2. || Cup->Drink.Ratio()<=.08)))Log.Spray(I);
            }
            D.Dampen(I,T.GetLocation(),FMath::Min(Seconds,.1)*1.41);
            if(auto* Film=D.Spots.Find(I))
                Film->Radius=FMath::Max(Film->Radius,Item.Half.Size()*1.32);
            D.Recently=D.Now+1.4;
        });
    }
}
