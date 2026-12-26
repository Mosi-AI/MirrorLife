// Development-only unattended, non-streaming acceptance. Run at normal speed
// against the ordinary simulation. Read back the same reports as the client.
static int32 LastSecond=-1;
static int32 Failures=0,Drinks=0,Cups=0;
static FVector LaunchSpot=FVector::ZeroVector;
static bool bCanDrink=false;
static const bool bDrawProof=!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"));
static const bool bExpectMusic=!FParse::Param(FCommandLine::Get(),TEXT("QNoPianist"));
const int32 AtSecond=FMath::FloorToInt(Phase);
if(AtSecond>=25 && AtSecond<28 && Residents->Cockpit()){
    RemoteMotion=FVector(.72,.11,.58);RemoteAge=0.f;
}
if(AtSecond!=LastSecond){
    LastSecond=AtSecond;
    const auto Expect=[AtSecond](bool Good,const TCHAR* What){
        UE_LOG(LogQilan,Display,TEXT("VISIT58_CHECK sec=%d %s ok=%d"),AtSecond,What,int(Good));
        if(!Good)++Failures;
    };
    auto Here=[this](const TCHAR* Name){
        return QueuedStation<0 && Stations.IsValidIndex(Station) && Stations[Station].Name==Name;
    };
    const auto CaptureProof=[AtSecond](const TCHAR* Label){
        FString Folder;
        if(bDrawProof && FParse::Value(FCommandLine::Get(),TEXT("QFolder="),Folder)
           && !FScreenshotRequest::IsScreenshotRequested()){
            const FString File=Folder/FString::Printf(TEXT("%03d-%s.png"),AtSecond,Label);
            FScreenshotRequest::RequestScreenshot(File,false,false);
        }
    };
    const FString Message=FString::Printf(TEXT("{\"s\":%d,\"view\":\"%s\""),AtSecond,*Stations[Station].Name)+
        Residents->Status()+MusicRoom->Status()+Rally->Status()+Facilities->Status()+TEXT(",\"kitchen\":")+Galley->Status()+TEXT("}");
    const auto Snapshot=QSite::Parse(Message);
    if(!Snapshot || !Snapshot->HasTypedField<EJson::Object>(TEXT("kitchen")) ||
       !Snapshot->GetObjectField(TEXT("kitchen"))->HasTypedField<EJson::Object>(TEXT("brew"))){
        UE_LOG(LogQilan,Error,TEXT("QILAN_VISIT_FAIL invalid state at %d"),AtSecond);
        FPlatformMisc::RequestExitWithStatus(false,4);return;
    }
    const auto Brew=Snapshot->GetObjectField(TEXT("kitchen"))->GetObjectField(TEXT("brew"));
    const auto House=Snapshot->GetObjectField(TEXT("robots"));
    const auto Table=Snapshot->GetObjectField(TEXT("rally"));
    const auto Keys58=Snapshot->GetObjectField(TEXT("score"));
    const float Hits58=QSite::Number(Table,TEXT("spectatorHits"),-1.f);
    Cups=int32(QSite::Number(Brew,TEXT("cups")));
    bCanDrink=QSite::Number(Brew,TEXT("ready"))==1.f;
    UE_LOG(LogQilan,Display,TEXT("VISIT58_TRACE s=%d view=%s hits=%.0f cups=%d ready=%d cup=%.1f drank=%.1f score=%d take=%.0f%s"),
        AtSecond,*Stations[Station].Name,Hits58,Cups,int(bCanDrink),QSite::Number(Brew,TEXT("cup")),QSite::Number(Brew,TEXT("drank")),
        int(MusicRoom->Demonstrating()),QSite::Number(Keys58,TEXT("take"),-1.f),*Residents->Status());
    switch(AtSecond){
    case 1:Expect(VisitResident(1),TEXT("route-1"));break;
    case 3:Expect(Here(TEXT("Go2Meadow")),TEXT("lawn"));CaptureProof(TEXT("walk"));break;
    case 4:Expect(VisitResident(2),TEXT("route-2"));break;
    case 6:
        Expect(Here(TEXT("Recital")),TEXT("recital"));CaptureProof(TEXT("recital"));
        if(bExpectMusic)Expect(MusicRoom->Demonstrating() && QSite::Number(Keys58,TEXT("pianist"))==1.f,TEXT("pianist"));
        break;
    case 7:Expect(UseCommand(TEXT("music_v0_0"))&&MusicRoom->Playing(),TEXT("piano-enter"));break;
    case 8:Expect(UseCommand(TEXT("music_n0_39_84_0_100")),TEXT("piano-press"));break;
    case 9:Expect(UseCommand(TEXT("music_u0_39"))&&LeaveResident(),TEXT("piano-release"));break;
    case 11:
        Expect(!MusicRoom->Playing() && (!bExpectMusic || MusicRoom->Demonstrating()),TEXT("resume"));
        Expect(VisitResident(4),TEXT("route-4"));break;
    case 13:Expect(Here(TEXT("CleanRun")),TEXT("sweep"));CaptureProof(TEXT("sweep"));break;
    case 14:Expect(UseCommand(TEXT("unit3")),TEXT("cleaner-return"));break;
    case 15:Expect(UseCommand(TEXT("sweep_auto")),TEXT("cleaner-auto"));break;
    case 16:Expect(VisitResident(6),TEXT("route-6"));break;
    case 18:Expect(Here(TEXT("GalbotRally")),TEXT("watch"));CaptureProof(TEXT("rally"));break;
    case 19:Rally->Press(QRally::Join);break;
    case 20:Expect(Rally->Player() && LeaveResident(),TEXT("play-and-leave"));break;
    case 21:Expect(Here(TEXT("GalbotRally")) && !Rally->Player(),TEXT("spectator"));break;
    case 22:Expect(VisitResident(5),TEXT("route-5"));break;
    case 24:Expect(Here(TEXT("RoofDrone"))&&UseCommand(TEXT("drone_on"))&&Residents->Cockpit(),TEXT("takeoff"));
        LaunchSpot=GetActorLocation();break;
    case 27:CaptureProof(TEXT("fpv"));break;
    case 28:Expect(FVector::Dist(LaunchSpot,GetActorLocation())>140.,TEXT("flight-distance"));
        Expect(LeaveResident()&&!Residents->Cockpit(),TEXT("disengage"));break;
    case 30:Expect(VisitResident(3),TEXT("route-3"));break;
    case 33:Expect(Here(TEXT("G1Kettle")),TEXT("kitchen"));CaptureProof(TEXT("heat"));break;
    case 45:Expect(!QSite::Number(House,TEXT("returning")),TEXT("return-finished"));break;
    case 56:CaptureProof(TEXT("pour"));break;
    case 71:CaptureProof(TEXT("drink"));break;
    case 78:CaptureProof(TEXT("refill"));break;
    case 155:Expect(VisitResident(1),TEXT("back-to-dog"));break;
    case 160:Expect(Here(TEXT("Go2Meadow")) && QSite::Number(House,TEXT("roam"))>3,TEXT("wander"));
        Expect(Hits58>2.f,TEXT("unattended-rally"));CaptureProof(TEXT("rest"));break;
    case 188:Expect(VisitResident(2),TEXT("listen-again"));break;
    case 209:
        Expect(Here(TEXT("Recital")),TEXT("return-recital"));
        if(bExpectMusic)Expect(MusicRoom->Demonstrating() && QSite::Number(Keys58,TEXT("take"))>=3.f,TEXT("full-loop"));
        Expect(Cups>=2 && Drinks>=3,TEXT("empty-and-refill"));
        Expect(!VisitResident(0)&&!VisitResident(7),TEXT("invalid-index"));
        if(!Failures){UE_LOG(LogQilan,Display,TEXT("QILAN_VISIT_PASS cups=%d drinks=%d"),Cups,Drinks);}
        else{UE_LOG(LogQilan,Error,TEXT("QILAN_VISIT_FAIL errors=%d"),Failures);}
        FPlatformMisc::RequestExitWithStatus(false,Failures?4:0);return;
    default:break;
    }
    if(Here(TEXT("G1Kettle")) && AtSecond>=65 && AtSecond%2!=0 && bCanDrink && Drinks<3){
        const bool Drunk=UseCommand(TEXT("brew_drink"));
        Expect(Drunk,TEXT("sip"));if(Drunk)++Drinks;
    }
}
