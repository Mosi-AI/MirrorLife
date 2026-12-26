// Guided carry between the front-left trivet and the kitchen sink.
// The authored waypoints request poses from the same constrained handle as
// pointer grabs. Filling, thermal contact and discharge are always sensed.
#include "QilanLids.h"

namespace QRollingDetail
{
    // Only the close-up needs this receipt. A build with the camera alone
    // still operates the lid and never reports synthetic bubble counts.
    template<class TCup>
    static FString Surface(const TCup& C)
    {
        if constexpr(requires{C.HeatView.Active;C.HeatView.Domes;C.HeatView.Draws;})
        {
            const auto& Q=C.HeatView;
            return FString::Printf(TEXT(",\"surface\":[%d,%d,%u]"),int32(Q.Active),Q.Active?Q.Domes:0,Q.Draws);
        }
        else return FString();
    }
    template<class TStations>
    static bool At(const TStations& Stations,int32 Index,const FVector& Eye)
    {
        return Stations.IsValidIndex(Index) && Stations[Index].Name==TEXT("TeaRolling") &&
               FVector::DistSquared(Stations[Index].Eye,Eye)<FMath::Square(24.);
    }
    template<class TItem>
    static bool Stationary(const TItem& V,const FVector& Eye,const FVector& Forward)
    {
        auto* Body=V.Shape.Get();
        if(!Body)return false;
        const FVector P=Body->GetComponentLocation();
        return FVector::DistSquared(P,V.Home.GetLocation())<FMath::Square(3.9) &&
               Body->GetUpVector().Z>.985 && Body->GetPhysicsLinearVelocity().Size()<6. &&
               FVector::DotProduct((P-Eye).GetSafeNormal(),Forward)>.932;
    }
}

bool FQilanHands::BailHere()const
{
    if(!Owner.Stations.IsValidIndex(Owner.Station))return false;
    const auto& View=Owner.Stations[Owner.Station];
    return (View.Name==TEXT("CopperPour") || View.Name==TEXT("TeaSink")) &&
        FVector::DistSquared(View.Eye,Owner.GetActorLocation())<FMath::Square(48.);
}

int32 FQilanHands::BailBody()const
{
    if(Items.IsValidIndex(Bail.Index))return Bail.Index;
    return Items.IndexOfByPredicate([](const FRigid& V){return V.ID==TEXT("KitchenKettle");});
}

void FQilanHands::BailClose()
{
    if(Bail.Valve && Owner.Plumbing && Owner.Plumbing->IsOpen(0))Owner.Plumbing->Toggle(0);
    Bail.Valve=false;
}

void FQilanHands::BailReturn(int32 Reason)
{
    BailClose();
    if(!Bail.Phase || Bail.Phase>=7)return;
    auto* C=Drinks->Cup(Bail.Index);
    if(C && C->Lid)C->Lid->Close();
    if(Items.IsValidIndex(Bail.Index) && Items[Bail.Index].Shape.IsValid())
        Bail.From=Items[Bail.Index].Shape->GetComponentLocation();
    Bail.Phase=Bail.Phase<=4?12-Bail.Phase:7;
    if(Bail.Phase==10 && C)Bail.Loaded=C->Drink.Ml/FMath::Max(.01,C->Shape.Capacity);
    Bail.Code=Reason;
    Bail.Still=Bail.Age=0.;
    Owner.NextSignal=0.f;
}

bool FQilanHands::BailAction(const FString& Op)
{
    if(Op==TEXT("bail_cover"))
    {
        const FVector Eye=Owner.GetActorLocation();
        if(TestingDrops || !Drinks || Mode || Bail.Phase || Holding>=0 || Lower.Run || Pull.Active() ||
           !QRollingDetail::At(Owner.Stations,Owner.Station,Eye))return false;
        const int32 K=BailBody();
        if(!Items.IsValidIndex(K) || !QRollingDetail::Stationary(Items[K],Eye,Owner.GetActorForwardVector()))return false;
        if(!Drinks->ToggleLid(K))return false;
        Owner.NextSignal=0.f;
        return true;
    }
    if(TestingDrops || !BailHere() || !Owner.Plumbing || !Drinks || !Owner.Galley)return false;
    if(Op==TEXT("bail_here"))
    {
        if(Bail.Phase)Bail.Silence=0.;
        return true;
    }
    const int32 Index=BailBody();
    if(!Items.IsValidIndex(Index))return false;
    auto& V=Items[Index];
    auto* Body=V.Shape.Get();
    auto* C=Drinks->Cup(Index);
    if(!C || !Body || !C->Lid)return false;
    auto Result=[&](int32 Code){Bail.Code=Code;Owner.NextSignal=0.f;return true;};
    if(Op==TEXT("bail_valve"))
    {
        if(Bail.Valve)BailClose();
        if(Owner.Plumbing->IsOpen(0))Owner.Plumbing->Toggle(0);
        return Result(0);
    }
    if(Op==TEXT("bail_fetch"))
    {
        if(Bail.Phase)return true;
        if(Holding>=0 || Lower.Run || Pull.Active() || !Hand.IsValid())return Result(1);
        const FVector P=Body->GetComponentLocation();
        if(FVector::DistSquared(P,V.Home.GetLocation())>FMath::Square(3.9) ||
           Body->GetUpVector().Z<.985 || Body->GetPhysicsLinearVelocity().Size()>6.)return Result(2);
        if(Owner.Plumbing->IsOpen(0))return Result(3);
        Owner.Galley->Input(TEXT("kitchen:hob1:stop"));
        const bool WasMode=Mode;
        Mode=true;Picked=Index;LastInput=0.;Grab(Index);
        if(Holding!=Index){Mode=WasMode;return Result(1);}
        Bail={};Bail.Index=Index;Bail.Phase=1;Bail.From=P;
        Drinks->SetTilt(false);
        Pickup.Start(FVector::ZeroVector,0.);
        UE_LOG(LogTemp,Display,TEXT("QILAN_BAIL lift ml=%.2f"),C->Drink.Ml);
        return Result(0);
    }
    if(!Bail.Phase || Holding!=Index)return false;
    Bail.Silence=0.;
    if(Op==TEXT("bail_home")){BailReturn(0);return true;}
    if(Op==TEXT("bail_stop"))
    {
        BailClose();
        if(Bail.Phase==6){Bail.Phase=5;Bail.Age=0.;return Result(8);}
        return true;
    }
    if(Op!=TEXT("bail_fill") && Op!=TEXT("bail_half"))return false;
    if(Bail.Phase!=5)return true;
    if(!C->Lid->Open() || NearbyTap()!=0)return Result(4);
    if(Owner.Plumbing->IsOpen(0))return Result(3);
    if(Owner.MEP.Tap(0)<.01)return Result(5);
    // Leave headroom for slosh, valve deceleration and stream flight.
    Bail.Goal=C->Shape.Capacity*(Op==TEXT("bail_half")?.48:.89);
    if(C->Drink.Ml>=Bail.Goal)return Result(9);
    Bail.Measured=C->Drink.Ml;Bail.Check=0.;
    Owner.Plumbing->Toggle(0);
    Bail.Valve=true;Bail.Phase=6;Bail.Age=0.;
    return Result(0);
}

void FQilanHands::BailStep(double Dt)
{
    LastInput=0.;
    if(!Items.IsValidIndex(Bail.Index) || Holding!=Bail.Index || !Hand.IsValid())
    {
        BailClose();Bail.Phase=0;Bail.Code=1;return;
    }
    auto& V=Items[Bail.Index];
    auto* Body=V.Shape.Get();
    auto* C=Drinks->Cup(Bail.Index);
    if(!C || !Body || !C->Lid || !Owner.Plumbing){Bail.Code=1;Release(false);return;}
    const FVector P=Body->GetComponentLocation();
    const FVector Home=V.Home.GetLocation();
    const FVector High(Home.X,Home.Y,144.);
    const FVector Above(2964.3,1048.5,144.);
    const FVector Basin(2964.3,1048.5,95.4);
    // Centre the stream in the free arc between the lid and bail.
    // Includes the kingpin offset of the handle, in site centimetres.
    const FVector Tap(2960.485,1059.59,95.3);
    const double DtGrip=FMath::Clamp(Dt,0.,.080);
    const double Support=QGrip::LiftAllowance(V.Kg,Owner.GetWorld()->GetGravityZ())-.58;
    Bail.Silence+=FMath::Clamp(Dt,0.,.5);
    if(Bail.Phase<7 && (!BailHere() || Bail.Silence>4.2))BailReturn(7);
    Bail.Age+=DtGrip;
    auto Next=[&](int32 Phase)
    {
        UE_LOG(LogTemp,Display,TEXT("QILAN_BAIL step=%d to=%d xyz=%.2f/%.2f/%.2f ml=%.2f code=%d"),
            Bail.Phase,Phase,P.X,P.Y,P.Z,C->Drink.Ml,Bail.Code);
        Bail.From=P;Bail.Phase=Phase;Bail.Age=Bail.Still=0.;
        // Latch once: a spill must never accelerate a transfer in flight.
        if(Phase==10)Bail.Loaded=C->Drink.Ml/FMath::Max(.01,C->Shape.Capacity);
        Owner.NextSignal=0.f;
    };
    if(Bail.Phase==5 || Bail.Phase==6)
    {
        MoveGrip(Tap+FVector(0.,0.,Support),Initial);
        if(Bail.Phase==5)return;
        const bool Aligned=NearbyTap()==0 && FVector::DistSquared(P,Tap)<FMath::Square(2.1)
            && C->Lid->Open() && Body->GetUpVector().Z>.978;
        Bail.Check+=DtGrip;
        if(C->Drink.Ml>Bail.Measured+.5){Bail.Measured=C->Drink.Ml;Bail.Check=0.;}
        if(!Aligned || Bail.Check>1.55 || !Owner.Plumbing->IsOpen(0) ||
            C->Drink.Ml>=Bail.Goal || Bail.Age>30.)
        {
            BailClose();Bail.Code=!Aligned?4:Bail.Check>1.55?5:8;Next(5);
        }
        return;
    }
    if(Bail.Phase==7)
    {
        // Allow the tap stem to wind shut and the last jet to clear the rim.
        MoveGrip(Tap+FVector(0.,0.,Support),Initial);
        if(Bail.Age>.38 && C->Lid->Shut())Next(8);
        else if(Bail.Age>1.65){Bail.Code=4;Next(8);}
        return;
    }
    const int32 Leg=FMath::Min(Bail.Phase,12-Bail.Phase);
    FVector End;
    switch(Bail.Phase)
    {
        case 1:case 10: End=High;break;
        case 2:case 9: End=Above;break;
        case 3:case 8: End=Basin;break;
        case 4: End=Tap;break;
        default: End=Home+FVector(0.,0.,.24);break;
    }
    if(Bail.Phase==3 && Bail.Age<=DtGrip && C->Lid->Shut())Drinks->ToggleLid(Bail.Index);
    // At the start of the long return leg the inertial wave climbs the
    // open spout. Ease the acceleration when the freeboard is small.
    const double LoadDelay=Bail.Phase==10?.29*FMath::SmoothStep(.74,.89,Bail.Loaded):0.;
    const double Span=Leg==1?.66:Leg==2?1.43+LoadDelay:Leg==3?.82:.49;
    const double T=FMath::Clamp(Bail.Age/Span,0.,1.);
    const double U=T*T*T*(10.+T*(-15.+T*6.));
    const FVector Request=FMath::Lerp(Bail.From,End,U)+FVector(0.,0.,Support);
    MoveGrip(Request,Initial);
    const bool Last=Bail.Phase==11;
    const bool Reached=T>=1. && FVector::DistSquared(P,End)<FMath::Square(Last?.83:1.24) &&
        Body->GetPhysicsLinearVelocity().Size()<(Last?4.:11.) && Body->GetUpVector().Z>.986;
    Bail.Still=Reached?Bail.Still+DtGrip:0.;
    if(Bail.Still>(Last?.125:.046) && (Bail.Phase!=4 || C->Lid->Open()))
    {
        if(Last)
        {
            if(!Bail.Code)Bail.Code=10;
            Next(0);Release(false);Mode=false;Picked=Panel=-1;
        }
        else Next(Bail.Phase+1);
    }
    else if(Bail.Age>Span+1.92)
    {
        // Never snap through a new obstacle. Retry in reverse and put the
        // load down at its actual position if the return is also blocked.
        if(Bail.Phase<7)BailReturn(6);
        else {Bail.Code=6;Next(0);Release(false);Mode=false;Picked=Panel=-1;}
    }
}

FString FQilanHands::BailReadout()const
{
    if(!Bail.Phase && !TestingDrops && Drinks &&
       QRollingDetail::At(Owner.Stations,Owner.Station,Owner.GetActorLocation()))
    {
        const int32 K=BailBody();
        const auto* Pot=Items.IsValidIndex(K)?Drinks->Cup(K):nullptr;
        if(!Pot || !Pot->Lid)return FString();
        const bool Stable=!Mode && Holding<0 && !Lower.Run && !Pull.Active() &&
            QRollingDetail::Stationary(Items[K],Owner.GetActorLocation(),Owner.GetActorForwardVector());
        return FString::Printf(TEXT(",\"teaCover\":{\"stable\":%d%s%s}"),int32(Stable),*Pot->Lid->Status(),*QRollingDetail::Surface(*Pot));
    }
    if(!Bail.Phase && !BailHere())return FString();
    const int32 Index=BailBody();
    const auto* C=Index>=0?Drinks->Cup(Index):nullptr;
    if(!C)return FString();
    const bool Ready=Bail.Phase==5 && C->Lid && C->Lid->Open() && NearbyTap()==0;
    return FString::Printf(TEXT(",\"bail\":[%d,%d,%d,%.1f,%.1f]"),
        Bail.Phase,Bail.Code,int32(Ready),C->Drink.Ml,C->Shape.Capacity);
}
