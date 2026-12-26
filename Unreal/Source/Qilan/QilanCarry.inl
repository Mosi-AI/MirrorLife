// One carried item across stairs, lift trips and viewpoint changes. Store the
// existing rigid component rather than spawning a copy or reviving its home.
int32 FQilanHands::CarryReason(int32 Index) const
{
    if(!Items.IsValidIndex(Index) || !Items[Index].Shape.IsValid())return 0;
    if(Stowed>=0)return 7;
    const auto& V=Items[Index];
    if(!IsStorageSealed(Index))return 4;
    if(V.Kg>2.6 || V.Half.GetMax()>18.5 || V.Half.Size()>24.3 ||
       V.ID==TEXT("KitchenKnife") || V.ID==TEXT("KitchenKettle") || V.ID==TEXT("CaddyPan") ||
       V.ID.StartsWith(TEXT("Ember")) || V.ID.StartsWith(TEXT("Bake")))return 5;
    if(V.Wet>.13)return 9;
    if(Drinks)
    {
        const int32 Closed=Drinks->CarryCheck(Index);
        if(Closed)return Closed;
    }
    return 0;
}

void FQilanHands::RestoreCarry()
{
    if(!Items.IsValidIndex(Stowed))return;
    FRigid& V=Items[Stowed];
    if(auto* C=V.Shape.Get())
    {
        C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        C->SetUseCCD(true);
    }
    for(auto& Weak:CoveredCarry)if(auto* Part=Weak.Get())Part->SetHiddenInGame(false,false);
    CoveredCarry.Reset();
    Stowed=INDEX_NONE;FetchNext=false;
}

void FQilanHands::CarryAction()
{
    if(Reader->Defer(QQuire::Stow))return;
    if(!Mode || TestingDrops)return;
    ++CarrySeq;
    if(Holding<0)
    {
        FetchNext=Items.IsValidIndex(Stowed) && !FetchNext;
        CarryResult=FetchNext?2:Stowed>=0?1:0;
        Owner.NextSignal=0.;return;
    }
    CarryResult=CarryReason(Holding);
    Owner.NextSignal=0.;
    if(CarryResult)return;
    const int32 Item=Holding;
    auto& V=Items[Item];
    auto* C=V.Shape.Get();
    if(!C || !V.Active){CarryResult=3;return;}
    const FVector Eye=Owner.Lens->GetComponentLocation();
    if(FVector::Dist(Eye,C->GetComponentLocation())>245.){CarryResult=3;return;}
    // Preserve the upright yaw relative to the carrier. On retrieval the
    // hand can approach an object from the same side as it was picked up.
    const auto Rotation=C->GetComponentRotation();
    CarryYaw=FRotator::NormalizeAxis(Rotation.Yaw-Owner.GetActorRotation().Yaw);
    if(V.ID==TEXT("StudyCamera"))CarryYaw=-90.;
    Release(false);
    Stowed=Item;FetchNext=false;
    C->SetPhysicsLinearVelocity(FVector::ZeroVector);
    C->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    C->SetSimulatePhysics(false);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    V.Active=false;
    TArray<USceneComponent*> Children;
    C->GetChildrenComponents(true,Children);
    CoveredCarry.Reset();
    for(auto* Child:Children)
    {
        if(!Child || Child->bHiddenInGame)continue;
        CoveredCarry.Add(Child);
        Child->SetHiddenInGame(true,false);
    }
    // Keep the attachment hierarchy intact. The carrier's single slot sits
    // clear of ray picks, the drawer volumes, the water layer and the lift.
    C->SetWorldTransform(FTransform(V.Home.GetRotation(),FVector(-2420.,-2580.,-1810.)),false,nullptr,ETeleportType::TeleportPhysics);
    if(LastBody==Item)LastBody=INDEX_NONE;
    Finding=false;Markers.Reset();
    CarryResult=1;
    UE_LOG(LogTemp,Display,TEXT("QILAN_CARRY stored %s %.3fkg"),*V.ID,V.Kg);
}

// A retrieval needs the volume of the entire object, including its glass,
// handle or rim. Reject a line through wall cladding even if the end is free.
bool FQilanHands::ClearFetch(const FRigid& V,const FQuat& R,double& Range) const
{
    using namespace QHandling;
    const auto* WorldScene=Owner.GetWorld();
    if(!WorldScene || BehindLiftDoor(Owner.Lens->GetComponentLocation(),Direction,28.))return false;
    const FVector Eye=Owner.Lens->GetComponentLocation();
    const FVector Half=V.Half+FVector(.27);
    const double Radius=Half.Size();
    const double First=FMath::Max(7.,Radius+1.);
    const FVector From=Eye+Direction*First;
    const auto BoxShape=Shape(FTransform(R,From),Half);
    const auto End=Eye+Direction*Range;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanUnpack),true);
    Params.bFindInitialOverlaps=true;
    if(V.Shape.IsValid())Params.AddIgnoredComponent(V.Shape.Get());
    FHitResult Surface;
    if(WorldScene->LineTraceSingleByChannel(Surface,Eye,From,ECC_Visibility,Params))return false;
    double Free=Range;
    if(WorldScene->SweepSingleByChannel(Surface,From,End,R,ECC_Visibility,FCollisionShape::MakeBox(Half),Params))
    {
        if(Surface.bStartPenetrating)return false;
        Free=FMath::Min(Free,First+Surface.Time*(Range-First)-.67);
    }
    // Physical blockers include static physics-only boxes, other loose goods,
    // the car, doors and all moving parts of deep drawers.
    QClear::Hit FirstHit;
    const auto Delta=Vec(End-From);
    for(const auto& Weak:Colliders)
    {
        UBoxComponent* B=Weak.Get();
        if(!B || B==V.Shape.Get() || B->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        const FTransform M=B->GetComponentTransform();
        const FVector H=B->GetScaledBoxExtent();
        if(FVector::DistSquared(Eye,M.GetLocation())>FMath::Square(Range+Radius+H.Size()+2.))continue;
        if(QHandling::Trace(M,Eye,Direction,H)<First)return false;
        const auto Other=Shape(B);
        if(QClear::clearance(BoxShape,Other)<.07)return false;
        QClear::sweep(BoxShape,Delta,Other,.07,FirstHit);
    }
    if(FirstHit.blocked)Free=FMath::Min(Free,First+FirstHit.t*(Range-First)-.65);
    Range=Free;
    return Free>FMath::Max(26.4,Radius+9.);
}

void FQilanHands::FetchCarry()
{
    if(!FetchNext || Holding>=0 || !Items.IsValidIndex(Stowed) || !Hand.IsValid())return;
    Owner.NextSignal=0.;
    ++CarrySeq;
    auto& V=Items[Stowed];
    auto* C=V.Shape.Get();
    if(!C){CarryResult=3;return;}
    FRotator Upright=V.Home.Rotator();
    Upright.Yaw=FRotator::NormalizeAxis(Owner.GetActorRotation().Yaw+CarryYaw);
    const auto R=Upright.Quaternion();
    double Range=FMath::Clamp(Distance*.66,48.,79.);
    if(!ClearFetch(V,R,Range)){CarryResult=3;return;}
    const int32 Index=Stowed;
    const FVector Aim=Owner.Lens->GetComponentLocation()+Direction*Range;
    C->SetWorldTransform(FTransform(R,Aim),false,nullptr,ETeleportType::TeleportPhysics);
    RestoreCarry();
    Picked=Index;Panel=INDEX_NONE;Liquid=FWaterPick();Button=-4;
    Grab(Index);
    if(Holding!=Index){Simulate(V);CarryResult=3;return;}
    Length=Range;CarryResult=8;
    UE_LOG(LogTemp,Display,TEXT("QILAN_CARRY retrieved %s %.3fkg at %s"),*V.ID,V.Kg,*Aim.ToString());
}
FString FQilanHands::CarryReadout()const
{
    const FString Id=Items.IsValidIndex(Stowed)?Items[Stowed].ID:FString();
    const int32 Status=Holding>=0?CarryReason(Holding):0;
    return FString::Printf(TEXT(",\"bag\":[\"%s\",%d,%d,%d,%d]"),*Id,int32(FetchNext),Status,CarryResult,CarrySeq);
}

