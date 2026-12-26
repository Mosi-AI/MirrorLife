#include "ResidenceKit.inl"
TSharedPtr<FQilanRoomLink> FQilanRoomLink::Start(AQilanPawn& Pawn){
    TSharedPtr<FQilanRoomLink> Session=MakeShareable(new FQilanRoomLink(Pawn));
    auto& R=*Session->Data;
    R.Master.Reset(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Masters/M_display.M_display")));
    if(!R.Master.IsValid()){
        UE_LOG(LogQilanRoom,Error,TEXT("ROOMLINK missing generic display master"));
        return {};
    }
    R.Lease.Configure();
    UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK RobotLife local adapter available=%d"),int(R.Lease.Available));
    return Session;
}

void FQilanRoomLink::Bind(const FString& Name,UMaterialInstanceDynamic* Source,UStaticMeshComponent* Body,int32 Slot){
    const int Jack=Name==TEXT("DeskView")?2:Name==TEXT("SalonImage")?1:0;
    if(!Jack || !Source || !Body || (Data->Bound&Jack))return;
    auto& S=Data->Screens[Jack];
    S.Original.Reset(Source);S.Body=Body;S.Slot=Slot;
    Data->Bound|=Jack;
    UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK slot=%s index=%d bound=%u"),*Name,Slot,Data->Bound);
}

bool FQilanRoomLink::CameraAllowed(const FString& View){
    return View==TEXT("StudioSeat") || View==TEXT("Desk") || View==TEXT("Heliodon") ||
           View==TEXT("Stereogram") || View==TEXT("SofaEast");
}

static bool RobotLifeDeviceView(const FString& View){
    return FQilanRoomLink::CameraAllowed(View) || View==TEXT("StudioKeys") || View==TEXT("StudioVideo") ||
        View==TEXT("StudioLAN") || View==TEXT("StudioPad") || View==TEXT("StudioBoard") ||
        View==TEXT("StudioMouse") || View==TEXT("StudioTop") || View==TEXT("StudioThumb") ||
        View==TEXT("StudioShoulder") || View==TEXT("StudioWheel") || View==TEXT("SalonDock") ||
        View==TEXT("SalonTV") || View==TEXT("SalonBox");
}
bool FQilanRoomLink::Here()const{
    if(!Owner.Stations.IsValidIndex(Owner.Station) || !Owner.Lens || Owner.QueuedStation>=0)return false;
    const auto& S=Owner.Stations[Owner.Station];
    return RobotLifeDeviceView(S.Name) && FVector::DistSquared(Owner.Lens->GetComponentLocation(),S.Eye)<=195.*195.;
}
bool FQilanRoomLink::Desktop()const{return Data->Active && (Data->Lease.Session&1);}
void FQilanRoomLink::Select(uint32 Mask){
    auto& D=*Data;
    if(Mask && (!Here() || (Owner.bStreaming && Owner.SoleViewer.IsEmpty())))return;
    const uint32 Power=(Owner.UtilityOn(0)?1u:0u)|(Owner.DeviceOn(0)?2u:0u)|(Owner.AVSupply(0)?4u:0u);
    if((Power&Mask)!=Mask)return;
    const double Now=FPlatformTime::Seconds();
    if(!Mask)D.Lease.CancelGrant(Now);
    if((Mask&1) && Owner.bStreaming && !(D.Lease.Calibration && Mask==1)){
        if(D.Lease.Pending || D.Lease.Session || D.Lease.Phase==4)return;
        if(!D.Lease.Consume(Mask,Now)){
            D.Lease.Fault=8;D.Lease.Phase=3;Owner.NextSignal=0.f;return;
        }
    }
    D.Select(Mask,Now);
    Owner.NextSignal=0.f;
}
void FQilanRoomLink::Advance(float Delta){
    auto& D=*Data;
    const double Now=FPlatformTime::Seconds();
    const float Dt=FMath::Clamp(Delta,0.f,.1f);
    const bool Connected=!Owner.bStreaming || (Owner.bViewerConfirmed && !Owner.bIdleStream && !Owner.SoleViewer.IsEmpty());
    const bool AtDevice=Here();
    const uint32 OldPhase=D.Lease.Phase, OldVisible=D.Visible,OldPower=D.Lease.Power;
    D.Lease.Power=(Owner.UtilityOn(0)?1u:0u)|(Owner.DeviceOn(0)?2u:0u)|(Owner.AVSupply(0)?4u:0u);
    if(!Connected || !AtDevice || (OldPower&~D.Lease.Power)){
        if(D.Focus || D.NativeMode || D.Sound)Blur();
    }
    TickKit(Dt);
    // The 136 ms camera fade is not an exit when its two ends are both
    // equipment views. Only retain an existing lease. Here() stays false,
    // so controls, audio, owner proofs and new sessions remain unavailable.
    bool Retain=false;
    if(Connected && D.Lease.Session && Owner.Lens && Owner.FadeWait>0.f && Owner.FadeWait<=.14f &&
       Owner.Stations.IsValidIndex(Owner.Station) && Owner.Stations.IsValidIndex(Owner.QueuedStation)){
        const auto& From=Owner.Stations[Owner.Station];
        if(RobotLifeDeviceView(From.Name) && RobotLifeDeviceView(Owner.Stations[Owner.QueuedStation].Name) &&
           FVector::DistSquared(Owner.Lens->GetComponentLocation(),From.Eye)<=195.*195.){
            if(D.FadeSince==0.)D.FadeSince=Now;
            Retain=Now-D.FadeSince<=.5;
        }
    }
    if(Owner.QueuedStation<0 || !Connected || !D.Lease.Session)D.FadeSince=0.;
    D.Poll(Now,AtDevice || Retain,Connected,Owner.bStreaming);
    D.Visible=0;
    for(int32 Jack=1;Jack<=2;++Jack){
        const bool On=Jack==2?Owner.UtilityOn(0):Owner.DeviceOn(0) &&
            (D.Link.source==0?Owner.UtilityOn(0):D.Link.source==1 || Owner.AVSupply(0));
        if(D.Screens[Jack].Shine(On && D.Active && (D.Seen&Jack)))D.Visible|=Jack;
    }
    if(D.Visible!=OldVisible || OldPhase!=D.Lease.Phase || OldPower!=D.Lease.Power){
        UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK state phase=%u bound=%u visible=%u actual=%u gen=%u power=%u"),
               D.Lease.Phase,D.Bound,D.Visible,D.Link.Actual(),D.Link.gen,D.Lease.Power);
        Owner.NextSignal=0.f;
    }
    if(D.Focus && (!(D.Visible&D.Focus) || (Owner.bStreaming && Now-D.LastInput>2.5)))D.ReleaseKeys();
    uint32 CameraJack=0;
    if(AtDevice){
        const FString& View=Owner.Stations[Owner.Station].Name;
        if(CameraAllowed(View))CameraJack=(View==TEXT("Stereogram") || View==TEXT("SofaEast"))?1u:2u;
    }
    D.Mix(Owner.bStreaming && Connected && AtDevice,CameraJack);
    if(AtDevice && Owner.bStreaming)Owner.NextSignal=FMath::Min(Owner.NextSignal,
        D.Sound?.022f:(D.Ports.Rack.Busy() || D.Dock.Rack.Busy() || D.Focus)?.045f:D.Active?.12f:.19f);
    const float Day=Owner.Daylight*(.33f+.67f*FMath::SmoothStep(.03f,.78f,Owner.Elevation));
    if(!D.PanelReturn.IsValid() && (D.Visible&2u)){
        // Create the display bounce only while actual pixels are available.
        auto* Return=NewObject<URectLightComponent>(Owner.Site,TEXT("Q_Studio_PanelReturn"));
    Owner.Site->AddInstanceComponent(Return);
    Return->SetupAttachment(Owner.Site->GetRootComponent());
    Return->SetMobility(EComponentMobility::Movable);
    Return->SetRelativeLocationAndRotation(FVector(2541.53,352.08,468.68),FRotator(3.2,91.6,0.));
    Return->SetSourceWidth(90.f);
    Return->SetSourceHeight(37.f);
    Return->SetAttenuationRadius(104.f);
    Return->SetIntensityUnits(ELightUnits::Lumens);
    Return->SetIntensity(0.f);
    Return->SetCastShadows(true);
    Return->SetCastRaytracedShadows(ECastRayTracedShadow::Enabled);
    Return->SetVisibility(false);
    Return->RegisterComponent();
    D.PanelReturn=Return;
    }
    if(auto* Light=D.PanelReturn.Get()){
        const bool Lit=(D.Visible&2u)!=0;
        const FLinearColor Sample=D.Screens[2].ReturnTint;
        const float Luma=Sample.GetLuminance();
        const FLinearColor Goal=Lit ? FMath::Lerp(Sample,FLinearColor(Luma,Luma,Luma),.28f) : FLinearColor::Black;
        const FLinearColor NewTint=Lit ? FMath::Lerp(D.PanelColor,Goal,1.f-FMath::Exp(-Dt*11.f)) : Goal;
        if(!D.PanelColor.Equals(NewTint,.00065f) || FMath::Abs(D.ReturnDay-Day)>.002f || (!Lit && Light->IsVisible())){
            D.PanelColor=NewTint;
            D.ReturnDay=Day;
            // FLinearColor::GetMax also includes alpha (always one here).
            const float Peak=FMath::Max3(NewTint.R,NewTint.G,NewTint.B);
            if(Peak>.001f)Light->SetLightColor(FLinearColor(NewTint.R/Peak,NewTint.G/Peak,NewTint.B/Peak),false);
            Light->SetIntensity((56.f+Day*279.f)*Peak);
            Light->SetVisibility(Peak>.001f);
        }
    }
}
void FQilanRoomLink::Blur(){
    auto& D=*Data;
    D.ReleaseKeys();D.PCM.Clear();D.Sound=false;
    if(D.NativeMode)if(auto* PC=Cast<APlayerController>(Owner.GetController()))
        PC->bShowMouseCursor=D.SavedCursor;
    D.NativeMode=false;
}
