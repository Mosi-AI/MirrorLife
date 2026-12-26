// In-world utility controls. Only a plug with an authored lead captures
// the pointer. Static disconnects, valves and meters keep their old actions.
namespace QServiceView
{
    static QPin::XYZ AsMM(const FVector& P){return {P.X*10.,P.Y*10.,P.Z*10.};}
}

bool FQilanGrid::ConfigureJack(const FPiece& P,FFlex& Cable,const TSharedPtr<FJsonObject>& D)
{
    using QServiceView::AsMM;
    const int32 Slot=P.Terminal.Slot;
    auto& L=Leads[Slot];
    const FVector At=P.Home.GetLocation();
    if(!P.Touch||P.Axis.IsNearlyZero()||!P.Turn.IsZero()||
       FMath::Abs(FVector::DotProduct(P.Axis,P.Move))>.01||!Cable.Plugged[0].Equals(Cable.Parked[0]-P.Move,.025))return false;
    QPin::Hull Shell;
    const double Span=P.Move.Size()*10.;
    if(D->HasField(TEXT("fit")))
    {
        double V[10]={},Box[6]={},Amp=0.,Aux=0.;
        if(!D->HasField(TEXT("shell"))||!QServiceView::Read(D,TEXT("shell"),6,Box)||
           !QServiceView::Read(D,TEXT("fit"),10,V)||!D->TryGetNumberField(TEXT("amp"),Amp)||
           !D->TryGetNumberField(TEXT("aux"),Aux)||(Amp!=10.&&Amp!=16.)||(Aux!=0.&&Aux!=2.&&Aux!=3.)||
           !L.Fit(V,int(Amp),int(Aux),Span))return false;
        const FVector Center=FVector(Box[0],Box[1],Box[2])*100.;
        const FVector Half=FVector(Box[3],Box[4],Box[5])*50.;
        if(Half.GetMin()<.45||Half.GetMax()>4.||!At.Equals(Center,3.))return false;
        Shell={AsMM(Center),AsMM(Half)};
    }
    else
    {
        // Previously cooked levels do not contain type or shell metadata.
        const double Legacy[]={3.,18.,21.,7.5,10.5,25.,9.,37.,24.,37.};
        if(!L.Fit(Legacy,10,0,Span))return false;
        Shell={AsMM(At+P.Axis*1.2),AsMM(FVector(1.85)-P.Axis.GetAbs()*.65)};
    }
    using EMount=QPin::Envelope::Mount;
    const auto Mount=Slot==QSupply::PRice||Slot==QSupply::PAir?EMount::Counter:
        Slot==QSupply::PRally?EMount::Track:Slot==QSupply::PKtvLamp?EMount::Lamp:EMount::Ordinary;
    auto& Form=Cable.Body;
    Form.Configure(L,AsMM(At),{P.Axis.X,P.Axis.Y,P.Axis.Z},AsMM(P.Move),Shell,AsMM(Cable.Plugged[0]),Mount);
    // The fixed geometry is read before utility meshes. Keep only the
    // small local broad phase. Door panels and items are sampled per frame.
    auto Backing=[&](const auto& B)
    {
        const double C=FMath::Abs(B.C),S=FMath::Abs(B.S);
        const FVector Extent(B.Half.X*C+B.Half.Y*S,B.Half.X*S+B.Half.Y*C,B.Half.Z);
        const QPin::Hull H{AsMM(B.Center),AsMM(Extent)};
        if(Form.Bounds.Touches(H.At,H.Half)&&!Form.MountingVoid(H))Cable.Fixed.Add(H);
    };
    for(int32 I=0;I<Owner.Solids.Num();++I)if(!Owner.WalkOnly.Contains(I))Backing(Owner.Solids[I]);
    for(const auto& B:Owner.HandSupports)Backing(B);
    for(const auto& B:Owner.BathSupports)Backing(B);
    return true;
}

void FQilanGrid::ShowShields()
{
    for(auto& P:Shields)
    {
        auto* Mesh=P.Mesh.Get();
        if(!Mesh)continue;
        const auto& L=Leads[P.Terminal.Slot];
        if(P.Role==EPart::Guard||P.Move.IsNearlyZero())
        {
            const bool Visible=P.Role==EPart::Guard?L.Guard():L.Shutter()<=0.;
            if(Mesh->IsVisible()!=Visible)Mesh->SetVisibility(Visible);
            continue;
        }
        const double U=L.Shutter();
        if(P.Shown==U)continue;
        P.Shown=U;
        Mesh->SetWorldLocation(P.Home.GetLocation()+P.Move*U,false,nullptr,ETeleportType::None);
    }
}

void FQilanGrid::Take(int32 Code,const FVector2D& Pointer)
{
    const auto* P=Target(Code);
    if(!P||GripCode>=0)return;
    const auto& T=P->Terminal;
    if(P->Role!=EPart::Plug||T.Type!=EType::Port||!Leads[T.Slot].Installed)
    {
        Press(Code);return;
    }
    auto& L=Leads[T.Slot];
    if(!Owner.Lens||!L.Grab(Pointer.X,Pointer.Y))return;
    GripCode=Code;GripSlot=T.Slot;
    GripEye=Owner.Lens->GetComponentLocation();
    GripAim=Owner.Lens->GetForwardVector();
    FeedbackLeft=1.45;Owner.NextSignal=0.f;
}
void FQilanGrid::Drag(const FVector2D& Pointer)
{
    if(GripCode<0||GripSlot<0)return;
    if(!Owner.Lens||FVector::DistSquared(GripEye,Owner.Lens->GetComponentLocation())>22.*22.||
       FVector::DotProduct(GripAim,Owner.Lens->GetForwardVector())<.93)
    {
        LetGo(false);return;
    }
    Leads[GripSlot].Drag(Pointer.X,Pointer.Y);
}
void FQilanGrid::LetGo(bool Accept)
{
    if(GripCode<0||GripSlot<0)return;
    auto& L=Leads[GripSlot];
    L.LetGo(Accept);GripCode=INDEX_NONE;FeedbackLeft=1.45;
    Owner.NextSignal=0.f;
    UE_LOG(LogTemp,Display,TEXT("QILAN_GRIP %s manual=%d request=%d blocked=%d x=%.2f peak=%.2f"),
        ANSI_TO_TCHAR(QSupply::PortName[GripSlot]),int32(L.Manual),int32(L.Wanted),L.Blocked,L.X,L.Peak);
}

void FQilanGrid::StepJack(const FPiece& P,const FFlex& Cable,double Dt)
{
    using QServiceView::AsMM;
    const int32 Slot=P.Terminal.Slot;
    auto& L=Leads[Slot];
    const auto& Form=Cable.Body;
    TArray<QPin::Hull,TInlineAllocator<24>> Stops;
    if(!Cable.Fixed.IsEmpty())Stops.Append(Cable.Fixed.GetData(),Cable.Fixed.Num());
    auto Obstacle=[&](const QPin::Hull& H)
    {
        if(Form.Bounds.Touches(H.At,H.Half))Stops.Add(H);
    };
    if(Owner.Hands)
    {
        const auto& Hands=*Owner.Hands;
        auto Component=[&](const UBoxComponent* B)
        {
            if(B&&B->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)
                Obstacle({AsMM(B->Bounds.Origin),AsMM(B->Bounds.BoxExtent)});
        };
        for(int32 I=0;I<Hands.Items.Num();++I)
        {
            const auto& V=Hands.Items[I];
            if(I!=Hands.Stowed&&!V.Broken)Component(V.Shape.Get());
        }
        for(const auto& J:Hands.Joints)
        {
            Component(J.Proxy.Get());
            for(const auto& Cell:J.Tray)Component(Cell.Panel.Get());
        }
    }
    for(const auto& Other:Cords)
    {
        if(Other.Get()==&Cable)continue;
        const auto& B=Other->Body;
        if(!Form.Bounds.Touches(B.Bounds.At,B.Bounds.Half))continue;
        const auto& Lead=Leads[Parts[Other->Control].Terminal.Slot];
        const auto At=B.Translation(Lead,Lead.X);
        for(const auto& H:B.Parts)Obstacle({H.At+At,H.Half});
    }
    const bool Connected=L.Connected;
    const int32 Blocked=L.Blocked;
    const bool Lost=L.Step(Dt,[&](double A,double B)
    {
        return Form.Free(L,Stops.GetData(),Stops.Num(),A,B);
    });
    auto& M=Owner.MEP;
    if(Lost)M.Plug(Slot,false);
    if(L.Connected!=M.In(Slot))M.Plug(Slot,L.Connected);
    if(Lost||Connected!=L.Connected||Blocked!=L.Blocked||!L.Moving())
    {
        Owner.bAdjusting=true;Owner.NextLamps=Owner.NextSignal=0.f;
        if(!L.Moving()||Blocked!=L.Blocked)
            UE_LOG(LogTemp,Display,TEXT("QILAN_CONTACT %s seat=%d pe=%d ln=%d load=%d blocked=%d peak=%.2f"),
                *P.Terminal.Key,int32(L.Seated()),L.PE(),int32(L.LN()),int32(M.Live(Slot)),L.Blocked,L.Peak);
    }
    else Owner.NextSignal=FMath::Min(Owner.NextSignal,.038f);
}

void FQilanGrid::Actuate(double Dt)
{
    if(GripCode>=0&&Owner.StreamFPS>0&&(Owner.bIdleStream||!Owner.bViewerConfirmed))LetGo(false);
    for(const auto& Cord:Cords)
    {
        const auto& P=Parts[Cord->Control];
        const int32 Slot=P.Terminal.Slot;
        if(!Leads[Slot].Moving())continue;
        if(GripSlot<0||GripSlot==Slot){GripSlot=Slot;FeedbackLeft=1.45;}
        StepJack(P,*Cord,Dt);
    }
    if(GripSlot>=0&&!Leads[GripSlot].Moving())
    {
        FeedbackLeft-=FMath::Min(.20,Dt);
        if(FeedbackLeft<=0.){GripSlot=INDEX_NONE;Owner.NextSignal=0.f;}
    }
}
FString FQilanGrid::GripStatus() const
{
    if(GripSlot<0)return TEXT("null");
    const auto& L=Leads[GripSlot];
    return FString::Printf(TEXT("{\"id\":\"%s\",\"held\":%d,\"dir\":%d,\"phase\":\"%s\",\"mm\":%.2f,\"total\":%.2f,\"n\":%.2f,\"peak\":%.2f,\"threshold\":%.2f,\"offset\":%.2f,\"poles\":%d,\"pe\":%d,\"ln\":%d,\"live\":%d,\"blocked\":%d,\"manual\":%d,\"maxN\":%d,\"seat\":%d,\"amp\":%d,\"aux\":%d}"),
        ANSI_TO_TCHAR(QSupply::PortName[GripSlot]),int32(L.Held),L.Direction,ANSI_TO_TCHAR(L.Phase()),
        L.X,L.Total(),L.Force,L.Peak,L.Threshold,L.Offset,L.Poles,L.PE(),int32(L.LN()),
        int32(Owner.MEP.Live(GripSlot)),L.Blocked,int32(L.Manual),L.GaugeN(),int32(L.Seated()),L.Amp,L.Aux);
}
