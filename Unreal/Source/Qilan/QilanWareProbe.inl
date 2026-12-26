// Offline controls only. The streamed interface exposes neither a test file
// nor a command to create a body, teleport a prop or override an impulse.
#if !UE_BUILD_SHIPPING
void FQilanFracture::Measure(double Dt)
{
    if(!Probe.Enabled||Probe.Finished)return;
    if(++Probe.Frame<12)return;
    const int32 Quantity=Sources.Num();
    const bool Demo=!Probe.Object.IsEmpty();
    if(Probe.Row>=(Demo?1:Quantity*2+3))
    {
        Probe.Finished=true;
        UE_LOG(LogTemp,Display,TEXT("QILAN_WARE_END probes=%d broke=%d failures=%d"),
            Probe.Row,Set,Probe.Fail);
        if(!Demo)FPlatformMisc::RequestExit(false);
        return;
    }
    // Each article gets a low set-down and a separate fall from counter
    // height onto stone. A small selection is repeated over dense carpet.
    const bool Soft=!Demo&&Probe.Row>=Quantity*2;
    const bool Low=!Demo&&!Soft&&Probe.Row%2==0;
    const int32 Source=Demo?Sources.IndexOfByPredicate([&](const FSource& S){return Hands.Items[S.Index].ID==Probe.Object;}):
        Soft?Sources.IndexOfByPredicate([&](const FSource& S){return S.Kind==Probe.Row-Quantity*2;}):Probe.Row/2;
    if(!Sources.IsValidIndex(Source))
    {
        Probe.Finished=true;
        UE_LOG(LogTemp,Error,TEXT("QILAN_WARE no matching source %s"),*Probe.Object);
        FPlatformMisc::RequestExitWithStatus(false,2);
        return;
    }
    auto& S=Sources[Source];
    auto& V=Hands.Items[S.Index];
    auto* C=V.Shape.Get();
    auto* Cup=Hands.Drinks?Hands.Drinks->Cup(S.Index):nullptr;
    const FVector Base=Soft?FVector(1855.0775,977.97613,2.25):FVector(3148.5,1049.5,0.);
    if(!Probe.Running)
    {
        Probe.Running=true;Probe.T=0.;
        Probe.Start=Set;Probe.Ratio=0.;Probe.Depth=0.;Probe.Mass=0.;
        Probe.SoleDepth=0.;Probe.SoleEnd=0.;
        Probe.Floor=-1;Probe.Joules=0.;Probe.Free=0.;Probe.Hits=0;
        Probe.Lost=Hands.Drinks?Hands.Drinks->Dumped:0.;
        Probe.Ml=Cup?Cup->Drink.Ml:0.;
        const double Z=Low?1.94:Soft?68.:120.;
        const FRotator Ask(0.,-17.,0.);
        const FVector Seat=Base+FVector(0.,0.,Z+V.Half.Z);
        C->SetWorldLocationAndRotation(Seat,Ask,false,nullptr,ETeleportType::TeleportPhysics);
        Hands.Simulate(V);
        C->SetPhysicsLinearVelocity(Low?FVector::ZeroVector:FVector(6.,-2.,-14.));
        C->SetPhysicsAngularVelocityInRadians(Low?FVector::ZeroVector:FVector(.142,.23,.148));
        S.Gather=.16;
        return;
    }
    Probe.T+=Dt;
    int32 Alive=0,Airborne=0;
    double Max=0.,Mass=0.;
    Probe.SoleEnd=0.;
    for(const auto& Chip:Chips)
    {
        auto* Shard=Chip.Body.Get();
        if(!Shard||!Chip.Mesh.IsValid()||!Shard->IsSimulatingPhysics()||Chip.Parent!=S.Index)continue;
        ++Alive;
        const FVector Q=Shard->GetComponentLocation();
        if(!Q.ContainsNaN())
        {
            Probe.Depth=FMath::Max(Probe.Depth,Base.Z-Q.Z);
            if(const auto* Piece=Cast<UQilanEnvelope>(Shard))
            {
                const double Sink=Base.Z+Piece->LowerExtent()-Q.Z;
                Probe.SoleEnd=FMath::Max(Probe.SoleEnd,Sink);
                Probe.SoleDepth=FMath::Max(Probe.SoleDepth,Sink);
            }
            Max=FMath::Max(Max,Shard->GetPhysicsLinearVelocity().Size());
            if(Q.Z>Base.Z+19.)++Airborne;
        }
        else ++Probe.Fail;
        Mass+=Shard->GetMass();
    }
    Probe.Mass=FMath::Max(Probe.Mass,Mass);
    Probe.Free=FMath::Max(Probe.Free,Max);
    const double Window=Low?.497:Soft?1.04:1.66;
    if(Probe.T<Window)return;
    const bool Expected=!Low&&!Soft;
    const bool Broke=V.Broken&&(Set>Probe.Start);
    const bool ClearedShell=!V.Broken||(C->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&
        !Hands.Colliders.Contains(V.Shape)&&!V.Active&&!C->IsSimulatingPhysics());
    const double Released=(Hands.Drinks?Hands.Drinks->Dumped:0.)-Probe.Lost;
    const double Left=Cup?Cup->Drink.Ml:0.;
    const int32 Count=Chips.Num();
    const bool Valid=(Broke==Expected)&&ClearedShell&&Probe.Depth<3.2&&
        (Broke?(Alive==Count&&Count>=4&&Left<.0005&&Airborne==0&&FMath::Abs(Probe.Mass-V.Kg)<.00004):(Count==0&&Probe.Hits>0));
    if(!Valid)++Probe.Fail;
    UE_LOG(LogTemp,Display,TEXT("QILAN_WARE_OBS id=%s drop=%s broke=%d hits=%d energy=%.4f ratio=%.4f floor=%d pieces=%d alive=%d high=%d depth=%.3f cmps=%.2f kg=%.5f mass=%.5f before=%.4f pour=%.4f left=%.4f sole=%.4f settled=%.4f result=%d"),
        *V.ID,Low?TEXT("low"):Soft?TEXT("rug"):TEXT("counter"),int32(Broke),Probe.Hits,Probe.Joules,Probe.Ratio,
        Probe.Floor,Count,Alive,Airborne,Probe.Depth,Probe.Free,V.Kg,Probe.Mass,Probe.Ml,Released,Left,Probe.SoleDepth,Probe.SoleEnd,int32(Valid));
    if(!Demo)
    {
        if(Broke)
        {
            Input(TEXT("frag_sweep"));
            if(!Chips.IsEmpty()||!V.Broken||Hands.Colliders.Contains(V.Shape))++Probe.Fail;
            Input(TEXT("frag_home"));
            if(V.Broken||!Hands.Colliders.Contains(V.Shape)||C->GetCollisionEnabled()==ECollisionEnabled::NoCollision||
                !Hands.ReturnPose(V).GetLocation().Equals(C->GetComponentLocation(),.05)||(Cup&&Cup->Drink.Ml>.0001))
            {
                UE_LOG(LogTemp,Warning,TEXT("QILAN_WARE_REPLACE failed %s conflict=%d"),*V.ID,Conflict);
                ++Probe.Fail;
                Reset();
            }
        }
        else Hands.Reset(V);
        S.Sampled=false;S.Next={};S.Gather=0.;
    }
    Probe.Running=false;++Probe.Row;
}
#endif
