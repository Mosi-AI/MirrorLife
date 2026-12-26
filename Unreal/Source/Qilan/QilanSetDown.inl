// Assist a vertical set-down of the existing rigid body. cm, s, degrees.
// Neither the pose nor the support is teleported. The regular sweep,
// physics handle, moving surfaces and all Chaos contacts remain effective.
bool FQilanHands::CanLower()const
{
    if(!Mode || TestingDrops || Breakfast->Assisting() || !Items.IsValidIndex(Holding))return false;
    const auto& V=Items[Holding];
    if(!V.Shape.IsValid() || !V.Active || V.Wet>.1)return false;
    // The hot-food guides and their tray have their own two-hand motions.
    if(V.ID.StartsWith(TEXT("Bake")) || V.ID.StartsWith(TEXT("Ember")))return false;
    return V.Half.GetMax()<=35.;
}
void FQilanHands::SetDownNotice(int32 Code)
{
    Lower.Code=Code;
    ++Lower.Serial;
    Owner.NextSignal=0.f;
}
void FQilanHands::CancelSetDown(int32 Code)
{
    const bool Drop=Lower.Run && Lower.Unlatched;
    Lower.Run=Lower.Unlatched=false;
    if(Code)SetDownNotice(Code);
    if(Drop)Release(false);
}
void FQilanHands::Unclasp()
{
    if(Owner.Utilities)Owner.Utilities->LetGo(true);
    if(Owner.Cloth)Owner.Cloth->LetGo(true);
    if(Reader->Defer(QQuire::LetGo))return;
    if(Gouache->WaitForLevel())return;
    if(Lower.Run)Lower.Unlatched=true;
    else Release(false);
}

bool FQilanHands::CheckTable(double& Top)const
{
    if(!CanLower())return false;
    const auto* C=Items[Holding].Shape.Get();
    const auto* Envelope=Cast<UQilanEnvelope>(C);
    const auto Half=C->GetScaledBoxExtent();
    const FVector Foot=Envelope?Envelope->Sole():C->GetComponentLocation()-FVector(0.,0.,Half.Z);
    const auto COM=C->GetCenterOfMass();
    const double R=FMath::Clamp(.39*FMath::Min(Half.X,Half.Y),.30,3.15);
    // Five rays around the weight line reject a shelf edge or a slot.
    // Starting near the feet avoids a false support on the shelf above.
    const FVector2D Offsets[]={{0.,0.},{R,0.},{-R,0.},{0.,R},{0.,-R}};
    FCollisionQueryParams Query(SCENE_QUERY_STAT(QilanSetDown),true);
    Query.bFindInitialOverlaps=false;
    Query.AddIgnoredComponent(C);
    bool First=true;
    Top=0.;
    for(const auto& O:Offsets)
    {
        const FVector A(COM.X+O.X,COM.Y+O.Y,Foot.Z+.83);
        FHitResult Hit;
        if(!Owner.GetWorld()->LineTraceSingleByChannel(Hit,A,A-FVector(0.,0.,49.),
            ECC_PhysicsBody,Query) || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.977 ||
            !Hit.Component.IsValid() || Hit.Component->GetOwner()!=Owner.Site ||
            Hit.Component->IsSimulatingPhysics())return false;
        if(First){Top=Hit.ImpactPoint.Z;First=false;}
        if(FMath::Abs(Top-Hit.ImpactPoint.Z)>.29)return false;
    }
    return Foot.Z-Top>-.29 && Foot.Z-Top<=48.;
}

void FQilanHands::AskSetDown()
{
    if(Reader->Defer(QQuire::Gently))return;
    if(Gouache->SetDown())return;
    if(Lower.Run){CancelSetDown(6);return;}
    if(!CanLower()){SetDownNotice(3);return;}
    auto* C=Items[Holding].Shape.Get();
    FVector Dummy;
    FRotator Orientation;
    if((Owner.Finder && Owner.Finder->Guide(Dummy,Orientation)) ||
        C->GetUpVector().Z<.982 || C->GetPhysicsLinearVelocity().Size()>38. ||
        C->GetPhysicsAngularVelocityInDegrees().Size()>54.)
    {
        SetDownNotice(4);return;
    }
    if(!CheckTable(Lower.Table)){SetDownNotice(5);return;}
    const auto* Shape=Cast<UQilanEnvelope>(C);
    const double Radius=Shape?Shape->LowerExtent():C->GetScaledBoxExtent().Z;
    Lower.Z0=C->GetComponentLocation().Z;
    Lower.XY=C->GetComponentLocation();
    Lower.Dist=FMath::Max(0.,Lower.Z0-Radius-Lower.Table);
    Lower.Wrist=FRotator(0.,C->GetComponentRotation().Yaw,0.);
    Lower.Start=Owner.GetActorLocation();
    Lower.Time=Lower.Rest=0.;
    Lower.Duration=FMath::Clamp(.28+Lower.Dist/34.,.28,1.7);
    Lower.Run=true;
    Lower.Unlatched=false;
    Drinks->SetTilt(false);
    Granary->Tilt(false);
    SetDownNotice(1);
    UE_LOG(LogTemp,Display,TEXT("QILAN_PLACE begin %s table=%.3f span=%.3f"),
        *Items[Holding].ID,Lower.Table,Lower.Dist);
}

void FQilanHands::LowerStep(double Delta)
{
    if(!CanLower() || FVector::DistSquared(Owner.GetActorLocation(),Lower.Start)>FMath::Square(21.))
    {
        CancelSetDown(6);return;
    }
    auto& V=Items[Holding];
    auto* C=V.Shape.Get();
    double NewZ=0.;
    if(!CheckTable(NewZ) || FMath::Abs(Lower.Table-NewZ)>.4 ||
       FVector::DistSquared2D(Lower.XY,C->GetComponentLocation())>FMath::Square(1.78))
    {
        CancelSetDown(5);return;
    }
    Lower.Time+=FMath::Clamp(Delta,0.,.1);
    const double U=FMath::Clamp(Lower.Time/Lower.Duration,0.,1.);
    const double Ramp=U*U*U*(10.+U*(-15.+6.*U));
    const auto* Shape=Cast<UQilanEnvelope>(C);
    const double Radius=Shape?Shape->LowerExtent():C->GetScaledBoxExtent().Z;
    const double Z=NewZ+Radius;
    const double Clearance=C->GetComponentLocation().Z-Z;
    const double Speed=C->GetPhysicsLinearVelocity().Size();
    const double Spin=C->GetPhysicsAngularVelocityInDegrees().Size();
    const double Rise=FMath::Clamp(QGrip::LiftAllowance(V.Kg,Owner.GetWorld()->GetGravityZ())-.65,.15,1.);
    FVector Dest=Lower.XY;
    Dest.Z=FMath::Lerp(Lower.Z0,Z+Rise,Ramp);
    // Request only vertical progress. A shutter passing through the path
    // can arrest or cancel it, never trigger a sideways snap.
    MoveGrip(Dest,Lower.Wrist);
    if(U>=1. && Clearance<=.19 && Clearance>=-.16 && Speed<3.5 && Spin<12.)
        Lower.Rest+=FMath::Clamp(Delta,0.,.065);
    else Lower.Rest=0.;
    if(Lower.Rest>=.132)
    {
        UE_LOG(LogTemp,Display,TEXT("QILAN_PLACE done %s gap=%.4f speed=%.4f spin=%.3f"),
            *V.ID,Clearance,Speed,Spin);
        Lower.Run=Lower.Unlatched=false;
        SetDownNotice(2);
        Release(false);
        return;
    }
    if(Lower.Time>Lower.Duration+1.21)CancelSetDown(7);
}
FString FQilanHands::SetDownReadout()const
{
    return FString::Printf(TEXT(",\"place\":[%d,%d,%d,%d]"),
        int32(CanLower()),int32(Lower.Run),Lower.Code,Lower.Serial);
}
