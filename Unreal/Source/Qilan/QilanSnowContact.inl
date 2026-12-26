// Private extension of QilanContact.cpp. The live surface is only a Chaos
// support, never a visible proxy, a navigation shape or a walk collider.
struct FQilanHands::FSnowLoad
{
    QFreight::Deck Crust;
    QFreight::Writer Pen;
    QFreight::Report Report;
    TArray<QFreight::Track> Stamps;
    int32 Cursor=0;
    void Restart(int32 Count)
    {
        Stamps.Reset();Stamps.SetNum(Count);
        Report={};Cursor=0;
    }
    static QFreight::Point Meters(const FVector& V){return {V.X*.01,V.Y*.01,V.Z*.01};}
    static QFreight::Point Axis(const FVector& V){return {V.X,V.Y,V.Z};}
    template<class Callback>
    static void Hulls(UBoxComponent* Rigid,Callback Visit)
    {
        const auto* Body=Cast<UQilanEnvelope>(Rigid);
        UBodySetup* Setup=Rigid->GetBodySetup();
        if(!Body || !Setup)return;
        const FTransform Current=Rigid->GetComponentTransform();
        int32 Slot=0;
        for(const auto& Elem:Setup->AggGeom.ConvexElems)
        {
            const auto& Local=Body->CellPose(Slot++);
            Visit(Elem.VertexData.Num(),[&](int I)
            {
                return Meters(Current.TransformPosition(Local.TransformPosition(Elem.VertexData[I])));
            });
        }
    }
};

void FQilanHands::PrepareSnowBed()
{
    if(Freight)return;
    Freight=MakeShared<FSnowLoad>();
    Freight->Restart(Items.Num());
    TArray<FVector> Points;
    TArray<int32> Faces;
    constexpr int32 Count=QFreight::Deck::W*QFreight::Deck::H;
    Points.Reserve(2*Count);Faces.Reserve(9*Count);
    Freight->Crust.Fit(
        [&](double X,double Y,double Z){Points.Emplace(100.*X,100.*Y,100.*Z);},
        [&](int A,int B,int C){Faces.Add(A);Faces.Add(B);Faces.Add(C);});
    auto* Surface=NewObject<UProceduralMeshComponent>(Owner.Site);
    Owner.Site->AddInstanceComponent(Surface);
    Surface->SetMobility(EComponentMobility::Static);
    Surface->SetupAttachment(Owner.Site->GetRootComponent());
    Surface->SetVisibility(false);
    Surface->SetHiddenInGame(true);
    Surface->SetCastShadow(false);
    Surface->SetVisibleInRayTracing(false);
    Surface->SetAffectDynamicIndirectLighting(false);
    Surface->SetAffectDistanceFieldLighting(false);
    Surface->SetCanEverAffectNavigation(false);
    Surface->SetGenerateOverlapEvents(false);
    Surface->SetCollisionObjectType(ECC_WorldStatic);
    Surface->SetCollisionResponseToAllChannels(ECR_Ignore);
    Surface->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
    Surface->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Surface->SetCollisionEnabled(Owner.Season==3?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
    Surface->SetPhysMaterialOverride(Finish(5));
    Surface->bUseAsyncCooking=false;
    Surface->bUseComplexAsSimpleCollision=true;
    const TArray<FVector> Normals;
    const TArray<FVector2D> UV;
    const TArray<FColor> Colors;
    const TArray<FProcMeshTangent> Tangents;
    Surface->CreateMeshSection(0,Points,Faces,Normals,UV,Colors,Tangents,true);
    Surface->SetMeshSectionVisible(0,false);
    Surface->RegisterComponent();
    FContactSection& Entry=Contacts.AddDefaulted_GetRef();
    Entry.Surface=Surface;Entry.Seasons=8;Entry.Style=5;
    UE_LOG(LogTemp,Display,TEXT("QILAN_SNOWBED points=%d triangles=%d"),Points.Num(),Faces.Num()/3);
}

void FQilanHands::SwitchSnowBed(bool Winter)
{
    if(!Freight)return;
    auto& F=*Freight;
    F.Restart(Items.Num());
    TArray<UBoxComponent*,TInlineAllocator<8>> Bodies;
    std::vector<QFreight::Layer> Stack;
    for(const auto& V:Items)
    {
        auto* Rigid=V.Shape.Get();
        if(!V.Active || !Rigid || V.Wet>.001 || !Rigid->IsSimulatingPhysics() ||
           Rigid->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        const FVector P=Rigid->GetComponentLocation()*.01;
        if(P.X<12.77 || P.X>27.84 || P.Y<16.56 || P.Y>35.39 || P.Z<-.21 || P.Z>.88)continue;
        QFreight::Layer Patch;
        FSnowLoad::Hulls(Rigid,[&](int Count,const auto& World)
        {
            Patch.Cell(F.Crust,Count,World);
        });
        if(Patch.High.Z<Patch.Low.Z)continue;
        Bodies.Add(Rigid);Stack.push_back(Patch);
    }
    QFreight::Connect(Stack);
    for(int32 I=0;I<Bodies.Num();++I)
    {
        auto* Rigid=Bodies[I];
        const auto& Block=Stack[I];
        if(!Block.Near)continue;
        // Project only intersected articles out of the *new* layer before
        // it is made collidable. Respect a stack's existing separation.
        if(Winter && Block.Raise>.0001)
        {
            Rigid->SetWorldLocation(Rigid->GetComponentLocation()+FVector(0.,0.,Block.Raise*100.+.067),
                false,nullptr,ETeleportType::TeleportPhysics);
            ++F.Report.Shifted;
        }
        // On thaw remove the winter support, keep velocities and let gravity
        // settle the load onto the untouched spring/summer lawn.
        Rigid->WakeRigidBody();
    }
    if(F.Report.Shifted)
        UE_LOG(LogTemp,Display,TEXT("QILAN_SNOWBED raised=%d"),F.Report.Shifted);
}

void FQilanHands::MarkSnowLoads(QSnow::Field& Field,double Dt)
{
    if(Owner.Season!=3 || !Freight || !Owner.Weather || Items.IsEmpty())return;
    auto& F=*Freight;
    if(F.Stamps.Num()!=Items.Num())F.Restart(Items.Num());
    const auto At=[&](double X,double Y)
    {
        float Z=0.f;
        const int32 Kind=Owner.Weather->SurfaceAt(X,Y,Z);
        return F.Crust.Surface(X,Y,double(Z),Kind);
    };
    int32 Budget=6;
    const int32 Count=Items.Num();
    const auto Previous=F.Report.Starts;
    F.Report.Present=0;
    const auto Mark=[&](int32 I)
    {
        auto& Stamp=F.Stamps[I];
        const auto& V=Items[I];
        if(!V.Active || !V.Shape.IsValid() || V.Wet>.001 || Stowed==I){Stamp={};return;}
        auto* Rigid=V.Shape.Get();
        const auto P=FSnowLoad::Meters(Rigid->GetComponentLocation());
        if(!((P.Z>=-.28 && P.Z<=.44) || (P.Z>=7.22 && P.Z<=7.77)) ||
            !(P.X>0. && P.X<44. && P.Y>-2.7 && P.Y<40.) ||
            !Rigid->IsSimulatingPhysics() || Rigid->GetCollisionEnabled()==ECollisionEnabled::NoCollision)
        {Stamp={};return;}
        const auto Q=Rigid->GetComponentQuat();
        const QFreight::Pose Pose{P,FSnowLoad::Axis(Q.GetAxisZ()),FSnowLoad::Axis(Q.GetAxisX()),Rigid->GetMass()};
        Stamp.Since+=FMath::Max(0.,Dt);
        if(!Stamp.Needs(Pose,Field.Powder))Stamp.Since=0.;
        else if(Budget>0)
        {
            --Budget;
            F.Pen.Mark(Field,F.Report,I,Stamp,Pose,
                [Rigid](const auto& Op){FSnowLoad::Hulls(Rigid,Op);},At);
        }
        if(Stamp.Rest!=QSnow::Bed::None)++F.Report.Present;
    };
    if(Items.IsValidIndex(Holding))Mark(Holding);
    for(int32 K=0;K<Count;++K)
    {
        const int32 I=(F.Cursor+K)%Count;
        if(I!=Holding)Mark(I);
    }
    F.Cursor=(F.Cursor+1)%Count;
    if(F.Report.Starts!=Previous)Owner.NextSignal=0.f;
}

FString FQilanHands::FreightStatus()const
{
    if(Owner.Season!=3 || !Freight)return FString();
    const auto& R=Freight->Report;
    const TCHAR* ID=Items.IsValidIndex(R.Item)?*Items[R.Item].ID:TEXT("");
    return FString::Printf(TEXT(",\"freight\":[%d,%d,%d,\"%s\",%.4f,%.4f,%.3f,%d,%.5f,%.4f,%d]"),
        R.Starts,R.Writes,R.Present,ID,R.X,R.Y,R.Depth,int32(R.Last),R.Z,R.Length,R.Shifted);
}
