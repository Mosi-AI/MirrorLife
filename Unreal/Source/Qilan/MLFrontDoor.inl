// MirrorLife Windows game menu. The local controller and the 3D world share a viewport.
// Menu art is a text atlas, the original project wordmark and the live viewport behind them.
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Input/Events.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameUserSettings.h"
#include "AudioDevice.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/ConfigCacheIni.h"
#include "MLType.inl"
namespace MLT = MLType;

class FMLDoor final : public IInputProcessor
{
    enum class Page : uint8 { World, Home, Visits, Directory, Help, Settings, Exit };
    struct Region { float x,y,w,h; int Id; };
    TWeakObjectPtr<AQilanPawn> Host;
    Page Screen=Page::Home, ReturnFromHelp=Page::Home;
    TArray<Region> Rows;
    bool Started=false,English=false,PausedHere=false,Blocked=false,AwaitCleanInput=false;
    int Focus=0,Quality=2,FPS=2,Volume=8,Display=0,Visits=0,At=0,PreviousAt=-2,LastVisit=0;
    double Since=0.,AtStart=0.,Notice=-1.,Clock=0.,MotionAt=0.;
    double RefreshAfter=0.;
    int StateLine=-1;
    float OldMouseX=-1,OldMouseY=-1,Ratio=1,ViewWidth=0,ViewHeight=0,Top=0,Left=0,OpenAnim=0;
    AHUD* Paint=nullptr;


    static constexpr const TCHAR* Section=TEXT("MirrorLife.Home");
    static constexpr int LangID=90;
    static float Smooth(double A){const float U=FMath::Clamp(float(A),0.f,1.f);return U*U*(3.f-2.f*U);}
    static FLinearColor Ink(float Alpha=1.f){return FLinearColor(.009f,.015f,.020f,Alpha);}
    static FLinearColor Paper(float Alpha=1.f){return FLinearColor(.975f,.957f,.893f,Alpha);}
    static FLinearColor Sun(float Alpha=1.f){return FLinearColor(1.f,.239f,.061f,Alpha);}
    static FLinearColor Mist(float Alpha=1.f){return FLinearColor(.765f,.811f,.807f,Alpha);}
    static void SetVariable(const TCHAR* K,float Value){
        if(auto* Var=IConsoleManager::Get().FindConsoleVariable(K))Var->Set(Value,ECVF_SetByConsole);
    }
    int Count() const{
        switch(Screen){
            case Page::Home:return 6;
            case Page::Directory:return 22;
            case Page::Settings:return 6;
            case Page::Visits:return 7;
            case Page::Exit:return 2;
            default:return 1;
        }
    }
    int Total()const{
        int N=0;for(int I=0;I<6;++I)N+=(Visits>>I)&1;return N;
    }
    void Persist(){
        if(!GConfig)return;
        GConfig->SetInt(Section,TEXT("Language"),English?1:0,GGameUserSettingsIni);
        GConfig->SetInt(Section,TEXT("Graphics"),Quality,GGameUserSettingsIni);
        GConfig->SetInt(Section,TEXT("FrameLimit"),FPS,GGameUserSettingsIni);
        GConfig->SetInt(Section,TEXT("Volume"),Volume,GGameUserSettingsIni);
        GConfig->SetInt(Section,TEXT("WindowMode"),Display,GGameUserSettingsIni);
        GConfig->SetInt(Section,TEXT("Visited"),Visits,GGameUserSettingsIni);
        GConfig->Flush(false,GGameUserSettingsIni);
    }
    void Apply(bool Window){
        auto* P=Host.Get();if(!P)return;
        static constexpr int Caps[]={30,45,60,90};
        static constexpr int Percent[]={65,85,100,126};
        SetVariable(TEXT("r.ScreenPercentage"),Percent[Quality]);
        SetVariable(TEXT("r.TSR.History.ScreenPercentage"),Quality==3?150:100);
        SetVariable(TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"),Quality==0?2:Quality==1?4:8);
        SetVariable(TEXT("r.Shadow.Virtual.SMRT.RayCountLocal"),Quality==0?2:Quality==1?4:8);
        SetVariable(TEXT("r.Lumen.Reflections.DownsampleFactor"),Quality<2?2:1);
        SetVariable(TEXT("t.MaxFPS"),Caps[FPS]);
        if(auto* Device=P->GetWorld()->GetAudioDeviceRaw())Device->SetTransientPrimaryVolume(Volume*.1f);
        if(Window && GEngine && GEngine->GetGameUserSettings()){
            auto* Options=GEngine->GetGameUserSettings();
            const auto Native=Options->GetDesktopResolution();
            const int W=Native.X>=1760&&Native.Y>=990?1600:Native.X>=1400&&Native.Y>=800?1280:1024;
            Options->SetFullscreenMode(Display?EWindowMode::WindowedFullscreen:EWindowMode::Windowed);
            Options->SetScreenResolution(Display?Native:FIntPoint(W,W*9/16));
            Options->ApplyResolutionSettings(false);Options->ConfirmVideoMode();Options->SaveSettings();
        }
    }
    void Show(Page New,int First=0){
        auto* P=Host.Get();if(!P)return;
        if(Screen==Page::Settings)Persist();
        if(New!=Page::World && Started && !PausedHere){
            PausedHere=UGameplayStatics::SetGamePaused(P,true);
            if(PausedHere && P->Remote)P->Remote->SilenceShows();
        }
        if(New==Page::World){
            if(!Started){Started=true;Notice=Clock;LastVisit=0;}
            if(PausedHere)UGameplayStatics::SetGamePaused(P,false);
            PausedHere=false;
        }
        if(auto* PC=Cast<APlayerController>(P->GetController())){
            PC->FlushPressedKeys();
            PC->SetShowMouseCursor(true);
        }
        P->bHelp=false; P->bDragged=false;
        Screen=New; Focus=First; Since=Clock; MotionAt=Clock; Rows.Reset(); Blocked=false;
    }
    void Back(){
        if(Screen==Page::Home){if(Started)Show(Page::World);else Show(Page::Exit);return;}
        if(Screen==Page::Help){Show(ReturnFromHelp,ReturnFromHelp==Page::Home?3:0);return;}
        const int I=Screen==Page::Visits?1:Screen==Page::Directory?2:Screen==Page::Settings?4:5;
        Show(Page::Home,I);
    }
    void Visit(int N){
        auto* P=Host.Get();if(!P||N<1||N>6)return;
        if(P->VisitResident(N)){Show(Page::World);LastVisit=-1;PreviousAt=-2;}
        else {Blocked=true;MotionAt=Clock;}
    }
    void Nudge(int Direction){
        if(Screen==Page::Directory && Focus<21){Focus=Focus/3*3+(Focus%3+Direction+3)%3;MotionAt=Clock;return;}
        if(Screen!=Page::Settings)return;
        switch(Focus){
            case 0:Quality=(Quality+4+Direction)%4;break;
            case 1:FPS=(FPS+4+Direction)%4;break;
            case 2:Display=1-Display;break;
            case 3:Volume=(Volume+11+Direction)%11;break;
            case 4:English=!English;break;
            default:return;
        }
        Apply(Focus==2);Persist();
    }
    void Click(int Id){
        if(Id==LangID){English=!English;Persist();return;}
        if(Id<0||Id>=Count())return;
        Focus=Id;
        if(Screen==Page::Home){
            if(Id==0)Show(Page::World);
            else if(Id==1)Show(Page::Visits);
            else if(Id==2)Show(Page::Directory,9);
            else if(Id==3){ReturnFromHelp=Screen;Show(Page::Help);}
            else if(Id==4)Show(Page::Settings);
            else if(Id==5)Show(Page::Exit);
        }else if(Screen==Page::Directory && Id<21){
            auto* P=Host.Get();
            if(!P||!P->bReady || P->QueuedStation>=0 || P->InsideCar()){Blocked=true;return;}
            const auto* Key=MLT::stopKeys[Id];
            const int Next=P->Stations.IndexOfByPredicate([Key](const auto& S){return S.Name==Key;});
            if(Next==INDEX_NONE){Blocked=true;return;}
            P->GoTo(Next);
            if(P->QueuedStation==Next || P->Station==Next){Show(Page::World);PreviousAt=-2;return;}
            Blocked=true;
        }else if(Screen==Page::Visits&&Id<6)Visit(Id+1);
        else if(Screen==Page::Settings&&Id<5)Nudge(1);
        else if(Screen==Page::Exit&&Id==1){
            auto* P=Host.Get();
            if(P && P->GetWorld() && P->GetWorld()->WorldType==EWorldType::Game){
                Persist();FPlatformMisc::RequestExit(false);
            }
        }
        else Back();
    }
    int Under(float X,float Y)const{
        if(Ratio<=0)return -1;
        X=(X-Left)/Ratio;Y=(Y-Top)/Ratio;
        for(const Region& A:Rows)if(X>=A.x&&X<A.x+A.w&&Y>=A.y&&Y<A.y+A.h)return A.Id;
        return -1;
    }
    int Point(bool Change){
        AQilanPawn* P=Host.Get();auto* PC=P?Cast<APlayerController>(P->GetController()):nullptr;
        float X=0,Y=0;
        if(!PC||!PC->GetMousePosition(X,Y))return -1;
        const int Id=Under(X,Y);
        if(Change && (FMath::Abs(X-OldMouseX)>1.2f||FMath::Abs(Y-OldMouseY)>1.2f)){
            if(Id>=0&&Id<Count()&&Focus!=Id){Focus=Id;MotionAt=Clock;}
            OldMouseX=X;OldMouseY=Y;
        }
        return Id;
    }
    void Watch(){
        const auto* P=Host.Get();
        if(!P||Screen!=Page::World || !P->Stations.IsValidIndex(P->Station))return;
        const auto& S=P->Stations[P->Station].Name;
        static const TCHAR* Places[]={TEXT("Go2Meadow"),TEXT("Recital"),TEXT("G1Kettle"),TEXT("CleanRun"),TEXT("RoofDrone"),TEXT("GalbotRally")};
        At=0;for(int I=0;I<6;++I)if(S==Places[I]){At=I+1;break;}
        if(S==TEXT("PlayPiano"))At=2;
        if(S==TEXT("RallyPlay"))At=6;
        if(At!=PreviousAt){PreviousAt=At;AtStart=Clock;StateLine=-1;RefreshAfter=0.;}
        if(Clock>=RefreshAfter && !P->bMoved && (At==3 || At==4)){
            RefreshAfter=Clock+.30;
            if(At==3 && P->Galley){
                const auto Kitchen=QSite::Parse(P->Galley->Status());
                if(Kitchen && Kitchen->HasTypedField<EJson::Object>(TEXT("brew"))){
                    const auto Brew=Kitchen->GetObjectField(TEXT("brew"));
                    const auto Step=QSite::String(Brew,TEXT("phase"));
                    StateLine=-1;
                    for(int I=0;I<11;++I)if(Step==MLT::brewKeys[I]){StateLine=I;break;}
                    if(QSite::Number(Brew,TEXT("ready"))==1.f)StateLine=11;
                }
            }
            if(At==4 && P->Facilities){
                const auto Devices=QSite::Parse(FString(TEXT("{\"home\":true"))+P->Facilities->Status()+TEXT("}"));
                const TArray<QSite::FValue>* UnitList=nullptr;
                if(Devices && Devices->TryGetArrayField(TEXT("units"),UnitList)&&UnitList && UnitList->Num()>8){
                    StateLine=0;
                    for(int I=5;I<=8;++I)if((*UnitList)[I]->AsNumber()>0.)StateLine=I-4;
                }
            }
        }
        if(At>0 && Clock-AtStart>.85 && !(Visits&(1<<(At-1)))){
            Visits|=1<<(At-1);Notice=Clock;LastVisit=At;Persist();
        }
    }
    void Panel(float X,float Y,float W,float H,FLinearColor Color){
        Paint->DrawRect(Color,Left+X*Ratio,Top+Y*Ratio,W*Ratio,H*Ratio);
    }
    void Edge(float AX,float AY,float BX,float BY,FLinearColor Color,float Weight=1.f){
        Paint->DrawLine(Left+AX*Ratio,Top+AY*Ratio,Left+BX*Ratio,Top+BY*Ratio,Color,FMath::Max(1.f,Weight*Ratio));
    }
    void Label(const MLT::Entry& E,float X,float CY,FLinearColor Color,float Scale=1.f,int Align=0){
        const auto& B=English?E.en:E.zh;
        float W=B.w*.5f*Scale,H=B.h*.5f*Scale;
        if(Align)X-=W*(Align==1?.5f:1.f);
        Paint->DrawTexture(Host->DoorLabels,Left+X*Ratio,Top+(CY-H*.5f)*Ratio,W*Ratio,H*Ratio,
            B.x/4096.f,B.y/MLT::TextureHeight,B.w/4096.f,B.h/MLT::TextureHeight,Color);
    }
    void Mark(float X,float CY,float W,float A=1.f){
        const float H=W*104.f/610.f;
        Paint->DrawTexture(Host->DoorLogo,Left+X*Ratio,Top+(CY-H*.5f)*Ratio,W*Ratio,H*Ratio,0.f,0.f,1.f,1.f,FLinearColor(1,1,1,A));
    }
    void CountBar(float X,float Y){
        for(int J=0;J<6;++J)Panel(X+J*23,Y,18,3,Visits&(1<<J)?Sun():Mist(.27f));
        Label(MLT::stepList[Total()],X+156,Y+1,Mist());
    }
    void Chevron(float X,float Y,int Dir,FLinearColor C){
        Edge(X-5*Dir,Y-6,X+Dir,Y,C,2);Edge(X+Dir,Y,X-5*Dir,Y+6,C,2);
    }
    void Fade(bool Wide){
        const float Extra=Left/Ratio,Above=Top/Ratio;
        const float W=ViewWidth/Ratio,Height=ViewHeight/Ratio;
        Panel(-Extra,-Above,W,Height,Ink(.055f));
        const float End=Wide?1280.f:953.f;
        const float Begin=Wide?568.f:208.f;
        if(Extra>0)Panel(-Extra,-Above,Extra,Height,Ink(.92f));
        for(int I=0;I<180;++I){
            const float X=End*I/180.f;
            const float A=.93f*(1.f-Smooth((X-Begin)/(End-Begin)));
            Panel(X,-Above,End/180.f,Height,Ink(A));
        }
        for(int I=0;I<46;++I)Panel(-Extra,720+Above-(I+1)*3.5f,W,3.5f,Ink(.63f*(1-Smooth(I/46.f))));
    }
    void Select(int I,float X,float Y,float W,float H,bool Arrow=true){
        Rows.Add(Region{X,Y-H*.5f,W,H,I});
        if(Focus==I){
            Panel(X,Y-H*.5f,W,H,Paper(.97f));
            Panel(X,Y-H*.5f,4,H,Sun());
            if(Arrow)Chevron(X+W-23+2*Smooth((Clock-MotionAt)*5.),Y,1,Ink());
        }
    }
    void Home(){
        Mark(76,135,351);
        Panel(80,194,24,2,Sun());Label(Started?MLT::pauseBig:MLT::homes,117,195,Paper(),Started?.53f:1.f);
        const MLT::Entry Labels[]={Started?MLT::resume:MLT::start,MLT::visits,MLT::tour,MLT::help,MLT::options,MLT::exit};
        for(int I=0;I<6;++I){
            float Y=274.f+58*I;
            Select(I,79,Y,348,52);
            Label(Labels[I],99,Y,Focus==I?Ink():Paper(),.90f);
            if(I==1)Label(MLT::stepList[Total()],378,Y,Focus==I?Ink(.75f):Mist(),.92f,2);
        }
        Label(MLT::mainHint,80,671,Mist());
        Label(MLT::version,1201,671,Paper(.92f),1.f,2);
        Rows.Add(Region{76,644,300,54,LangID});
    }
    bool Photograph(int Id,float X,float Y,float W){
        if(!Host->DoorPhotos.IsValidIndex(Id) || !Host->DoorPhotos[Id])return false;
        const float H=W*9.f/16.f;
        Paint->DrawTexture(Host->DoorPhotos[Id],Left+X*Ratio,Top+Y*Ratio,W*Ratio,H*Ratio,0.f,0.f,1.f,1.f,FLinearColor::White);
        return true;
    }
    void Directory(){
        Label(MLT::tourBig,79,98,Paper());Label(MLT::tourHint,79,148,Mist());
        for(int I=0;I<7;++I){
            const float Y=210.f+54*I;
            Label(MLT::levelList[I],79,Y,Focus/3==I?Sun():Mist());
            for(int J=0;J<3;++J){
                const int Id=I*3+J;
                const float X=188.f+163*J;
                Select(Id,X,Y,157,48,false);
                Label(MLT::siteList[Id],X+78.5f,Y,Id==Focus?Ink():Paper(),1.f,1);
            }
        }
        Select(21,79,601,174,43);Label(MLT::back,100,601,Focus==21?Ink():Paper(),.91f);
        if(Focus<21){
            Photograph(Focus,730,196,480);
            Panel(730,466,480,64,Ink(.90f));Panel(730,466,4,64,Sun());
            Label(MLT::siteList[Focus],751,498,Paper(),1.16f);
            Label(MLT::tourGo,1153,498,Paper(),.95f,2);Chevron(1183,498,1,Sun());
            Rows.Add(Region{730,196,480,334,Focus});
        }
        Label(Blocked?MLT::missing:MLT::tourKeys,79,671,Blocked?Sun():Mist());
    }
    void VisitsPage(){
        Label(MLT::visitBig,79,98,Paper());Label(MLT::pick,79,148,Mist());
        CountBar(497,98);
        for(int I=0;I<6;++I){
            float Y=220.f+60*I;
            Select(I,79,Y,622,52);
            const auto Fore=I==Focus?Ink():Paper();
            const auto Sub=I==Focus?Ink(.81f):Mist();
            Label(MLT::hotList[I],101,Y,Sub);
            Label(MLT::nameList[I],232,Y,Fore,.87f);
            Label(MLT::roomList[I],501,Y,Sub,.96f);
            if(Visits&(1<<I)){
                Edge(636,Y,640,Y+5,Focus==I?Ink():Sun(),2.6f);Edge(640,Y+5,649,Y-6,Focus==I?Ink():Sun(),2.6f);
            }
        }
        Select(6,79,591,174,43);Label(MLT::back,100,591,Focus==6?Ink():Paper(),.91f);
        if(Focus<6){
            Photograph(21+Focus,737,167,475);
            Panel(737,434,475,115,Ink(.88f));
            Panel(737,434,4,115,Sun());
            Label(MLT::tipList[Focus],765,470,Paper());
            Label(MLT::actionList[Focus],765,515,Mist(),.97f);
            Rows.Add(Region{737,167,475,382,Focus});
        }
        Label(Blocked?MLT::missing:MLT::menuHint,79,671,Blocked?Sun():Mist());
    }
    void Settings(){
        Label(MLT::settingsBig,79,98,Paper());
        const MLT::Entry QualityTags[]={MLT::low,MLT::mid,MLT::high,MLT::ultra};
        const MLT::Entry Tips[]={MLT::lowHint,MLT::midHint,MLT::highHint,MLT::ultraHint};
        const MLT::Entry Keys[]={MLT::picture,MLT::frame,MLT::display,MLT::sound,MLT::lang};
        const MLT::Entry Values[]={QualityTags[Quality],MLT::fpsList[FPS],Display?MLT::full:MLT::windowed,MLT::volList[Volume],MLT::langOpt};
        for(int I=0;I<5;++I){
            const float Y=199+60*I;
            Select(I,79,Y,550,52,false);
            const auto Fore=I==Focus?Ink():Paper();
            Label(Keys[I],101,Y,Fore);Label(Values[I],504,Y,Fore,1,1);
            Chevron(414,Y,-1,Fore);Chevron(600,Y,1,Fore);
        }
        Label(Tips[Quality],80,500,Mist());
        Select(5,79,582,283,48);Label(MLT::save,100,582,Focus==5?Ink():Paper(),.92f);
        Label(MLT::setHint,80,671,Mist());
    }
    void Help(){
        Label(MLT::controlsBig,79,98,Paper());
        for(int I=0;I<12;++I){
            const float Y=164+33.5f*I;
            if(I>0)Panel(82,Y-17,650,.9f,Mist(.15f));
            Label(MLT::keyList[I],84,Y,Paper());
            Label(MLT::guideList[I],307,Y,Mist());
        }
        Select(0,79,597,169,45);Label(MLT::back,99,597,Ink(),.90f);
        Label(MLT::menuHint,80,671,Mist());
    }
    void Exit(){
        Mark(76,131,262);Label(MLT::exitQ,80,268,Paper());Label(MLT::exitD,80,325,Mist());
        for(int I=0;I<2;++I){
            const float Y=420+63*I;
            Select(I,79,Y,304,52);Label(I?MLT::exitY:MLT::exitN,102,Y,I==Focus?Ink():Paper(),.93f);
        }
        Label(MLT::menuHint,79,671,Mist());
    }
    void Prompt(const MLT::Entry& E,bool Active=false){
        const auto& B=English?E.en:E.zh;
        const float W=B.w*.5f+46.f;
        Panel(44,632,W,43,Ink(.84f));
        Panel(44,632,4,43,Active?Sun():Mist(.62f));
        Label(E,66,653,Paper());
    }
    int ScreenDevice()const{return ScreenDeviceFor(Host.Get());}
    static int ScreenDeviceFor(const AQilanPawn* P){
        if(!P || !P->Stations.IsValidIndex(P->Station) || P->QueuedStation>=0 ||
           P->bMoved || P->InsideCar() || (P->Hands&&P->Hands->Busy()))return -1;
        const auto& Site=P->Stations[P->Station].Name;
        if(Site==TEXT("Scope")||Site==TEXT("Recliner")||Site==TEXT("Screening")||Site==TEXT("BoxSeat"))return 2;
        if(Site==TEXT("Ballad")||Site==TEXT("Duet")||Site==TEXT("Microphone")||Site==TEXT("Encore"))return 3;
        return -1;
    }
    void Points(int Value,float X,float Y){
        const FString Digits=FString::FromInt(FMath::Clamp(Value,0,999));
        for(int J=0;J<Digits.Len();++J)Label(MLT::digitList[Digits[J]-'0'],X+17*(J-(Digits.Len()-1)*.5f),Y,Paper(),1.f,1);
    }
    void Court(){
        const auto& R=*Host->Rally;
        const auto& M=R.Round;
        int Message=0;
        if(!M.power)Message=1;
        else if(R.Blocked||M.why==QRally::Occupied)Message=2;
        else if(M.why==QRally::FreeHands)Message=3;
        else if(M.reset>0.)Message=4;
        else if(M.paused)Message=5;
        else if(M.rematchQueued)Message=6;
        else if(M.phase==QRally::Game)Message=M.score.us>M.score.them?7:8;
        else if(M.phase==QRally::Ready)Message=M.score.service()==QRally::Home?9:10;
        else if(M.phase==QRally::Between)Message=M.provisional==0?11:M.provisional==QRally::Home?12:13;
        else if(M.canTap())Message=14;
        else if(M.why==QRally::Busy)Message=15;
        else if(M.phase==QRally::Rising)Message=16;
        else if(M.why==QRally::Late)Message=17;
        else if(M.impactTime<R.NativeCoverUntil)Message=19;
        else if(M.swing.armed && M.swing.side==QRally::Home && R.BrushSerial==M.serial)Message=20+FMath::Clamp(R.BrushType,0,2);
        else if(M.waiting()||M.why==QRally::Early)Message=18;
        Panel(40,38,269,103,Ink(.88f));Panel(40,38,4,103,Sun());
        Label(MLT::player,68,64,Paper());Points(M.score.us,153,64);
        Label(MLT::opponent,280,64,Paper(),1.f,2);Points(M.score.them,202,64);
        Panel(173,62,10,3,Sun());Panel(62,87,224,1,Mist(.34f));
        Label(MLT::callList[Message],174,113,Message==14||Message==7?Sun():Paper(),.92f,1);
        Panel(1120,38,120,36,Ink(.76f));Label(M.guided?MLT::guided:MLT::match,1180,56,Paper(),1.f,1);
        Panel(40,637,375,45,Ink(.86f));
        for(int J=0;J<3;++J){
            const bool Active=J==R.NativeStroke;
            if(Active)Panel(45+123*J,642,119,35,Paper());
            Label(MLT::strokeList[J],104+123*J,659,Active?Ink():Paper(),1.f,1);
        }
        const float MW=(English?MLT::rallyFooter.en.w:MLT::rallyFooter.zh.w)*.5f+36.f;
        Panel(1240-MW,637,MW,45,Ink(.86f));Label(MLT::rallyFooter,1222,659,Paper(),1.f,2);
    }
    void Billiards(const FQilanCue& Table){
        const auto& Console=Table.DesktopGame();
        const auto& G=Console.Game;
        using Phase=QSlate::Phase;
        const bool Done=G.State==Phase::End;
        const int Seat=Done?G.Rule.Winner:G.Rule.Turn;
        const auto& Name=Seat==0?MLT::cueP1:G.Rule.Mode==2?MLT::cueAI:MLT::cueP2;
        const auto& Group=Done?MLT::cueWin:G.Rule.Mode==0?MLT::cueFree:
            G.Rule.Goals(G.D.LiveMask())==QSlate::Black?MLT::cueEight:
            G.Rule.Group()==1?MLT::cueSolid:G.Rule.Group()==2?MLT::cueStripe:MLT::cueOpen;
        Panel(44,29,260,43,Ink(.87f));Panel(44,29,4,43,Sun());
        Label(Name,64,50,Paper());Label(Group,285,50,Done?Sun():Mist(),1.f,2);
        const float MW=(English?MLT::cueMode.en.w:MLT::cueMode.zh.w)*.5f+38.f;
        Panel(1236-MW,29,MW,43,Ink(.84f));Label(MLT::cueMode,1217,50,Paper(),1.f,2);
        const auto& Hint=Console.ArmReset>=0?MLT::cueReset:Done?MLT::cueEnd:G.Robot()?MLT::cueOther:
            G.State==Phase::Place?MLT::cuePlace:G.State==Phase::Draw?MLT::cueHold:
            G.Locked()?MLT::cueWatch:MLT::cuePlay;
        const float LeftW=(English?Hint.en.w:Hint.zh.w)*.5f+44.f;
        const float RightW=(English?MLT::cueTools.en.w:MLT::cueTools.zh.w)*.5f+38.f;
        Panel(44,648,LeftW,44,Ink(.86f));Label(Hint,66,670,Paper());
        Panel(44,648,4,44,Sun());
        Panel(1236-RightW,648,RightW,44,Ink(.83f));Label(MLT::cueTools,1217,670,Paper(),1.f,2);
        if(G.State==Phase::Draw && !G.Robot()){
            Panel(LeftW+54,648,286,44,Ink(.86f));
            Panel(LeftW+74,666,246,8,Mist(.32f));
            Panel(LeftW+74,666,246*FMath::Clamp(float(G.Charge),0.f,1.f),8,Sun());
        }
    }
    void World(){
        const auto* P=Host.Get();
        if(P->Rally && P->Rally->Player()){
            if(!P->Hands || !P->Hands->Busy())Court();
            return;
        }
        if(P->CueTable && P->CueTable->Playing()){Billiards(*P->CueTable);return;}
        if(P->Residents && P->Residents->Cockpit()){Prompt(MLT::fpvKeys,true);return;}
        if(P->InsideCar()){Prompt(MLT::liftKeys);return;}
        if(P->MusicRoom && P->MusicRoom->Playing() && !P->MusicRoom->Demonstrating()){
            if(At==2)Prompt(MLT::pianoKeys,true);
            return;
        }
        if(At && Clock-AtStart<9.5){
            const float A=1-Smooth(Clock-AtStart-8.5);
            Panel(44,44,414,97,Ink(.82f*A));Panel(44,44,4,97,Sun(A));
            Label(MLT::nameList[At-1],65,72,Paper(A),.84f);Label(MLT::roomList[At-1],434,72,Mist(A),1.f,2);
            Label(MLT::actionList[At-1],65,113,Paper(A),.97f);
        }
        if(Clock-Notice<5.5 && LastVisit>=0){
            const float A=1-Smooth(Clock-Notice-4.5);
            if(!LastVisit){
                Panel(44,543,546,132,Ink(.84f*A));Panel(44,543,4,132,Sun(A));
                Label(MLT::welcome,66,572,Paper(A));Label(MLT::arrival,66,613,Mist(A));
                Label(MLT::roamTip,66,649,Paper(A));
            }else{
                Panel(903,49,331,69,Ink(.8f*A));Panel(903,49,4,69,Sun(A));
                Label(Total()==6?MLT::complete:MLT::newVisit,924,83,Paper(A),.98f);
                Label(MLT::stepList[Total()],1208,83,Paper(A),1,2);
            }
        }
        if(!(LastVisit==0 && Clock-Notice<5.5) && !(P->Hands&&P->Hands->Busy())){
            if(P->AtLift()>=0)Prompt(MLT::liftCall);
            else if(ScreenDevice()>=0)Prompt(P->DeviceOn(ScreenDevice())?MLT::mediaKeys:MLT::mediaPower,true);
            else if(P->Stations.IsValidIndex(P->Station)&&P->Stations[P->Station].Name==TEXT("CueBreak")&&!P->bMoved)Prompt(MLT::cueStart);
            else if(At==3 && !P->bMoved){
                if(StateLine==11)Prompt(MLT::teaReady,true);
                else Prompt(StateLine>=0&&StateLine<11?MLT::teaStepList[StateLine]:MLT::teaBrew);
            }else if(At==4 && !P->bMoved && StateLine>=0&&StateLine<5)Prompt(MLT::sweepStepList[StateLine]);
            else if(At==6 && !P->bMoved && Clock-AtStart>=9.5)Prompt(MLT::rallyStart);
            else if((At==1||At==2||At==5) && !P->bMoved && Clock-AtStart>=9.5)Prompt(MLT::actionList[At-1]);
        }
        if(Clock-Since<9.5){
            const auto A=1.f-Smooth(Clock-Since-8.5);
            Panel(976,632,258,43,Ink(.76f*A));Label(MLT::openMenu,1105,653,Paper(A),1.f,1);
        }
    }
public:
    // Standalone Slate input and the local PIE controller use the same station checks.
    static bool ActAtStation(AQilanPawn* P){
        if(!P)return false;
        if(P->CueTable && !P->CueTable->Playing() &&
           P->Stations.IsValidIndex(P->Station) && P->Stations[P->Station].Name==TEXT("CueBreak") &&
           !P->bMoved && !P->InsideCar() && !(P->Hands&&P->Hands->Busy())){
            return P->CueTable->StartAtMark();
        }
        const int D=ScreenDeviceFor(P);
        if(D<0)return false;
        if(!P->DeviceOn(D))P->UseCommand(FString::Printf(TEXT("media%d"),D));
        else P->UseCommand(FString::Printf(TEXT("remote_%d_toggle"),D));
        return true;
    }
    bool IsOpen()const{return Screen!=Page::World;}
    bool HandlesHint()const{
        const auto* P=Host.Get();
        return P && ((P->Residents&&P->Residents->Cockpit()) || (P->CueTable&&P->CueTable->Playing()) ||
            (At>=1 && At<=6 && !(P->Hands&&P->Hands->Busy()) && !(P->CueTable&&P->CueTable->Playing())));
    }
    explicit FMLDoor(AQilanPawn* P):Host(P){
        Clock=Since=FPlatformTime::Seconds();MotionAt=Since;
        Notice=-100;
        auto setting=[](const TCHAR* K,int Default,int Max){
            int Val=Default;if(GConfig)GConfig->GetInt(Section,K,Val,GGameUserSettingsIni);
            return FMath::Clamp(Val,0,Max);
        };
        English=setting(TEXT("Language"),0,1)!=0;
        Quality=setting(TEXT("Graphics"),2,3);
        FPS=setting(TEXT("FrameLimit"),2,3);
        Volume=setting(TEXT("Volume"),8,10);
        Display=setting(TEXT("WindowMode"),0,1);
        Visits=setting(TEXT("Visited"),0,63);
        if(auto* Viewport=P->GetWorld()->GetGameViewport())if(auto Window=Viewport->GetWindow())Window->SetTitle(FText::FromString(TEXT("MirrorLife")));
        Apply(false);
        const TCHAR* Args=FCommandLine::Get();
        if(FParse::Param(Args,TEXT("MLQuick"))){Screen=Page::World;Started=true;}

    }
    virtual void Tick(const float,FSlateApplication&,TSharedRef<ICursor>)override{}
    virtual bool HandleKeyDownEvent(FSlateApplication&,const FKeyEvent& K) override{
        auto* P=Host.Get();if(!P)return false;
        const auto Key=K.GetKey();
        if(K.IsAltDown())return false;
        if(Screen==Page::World){
            if(K.IsRepeat())return false;
            const auto* PC=Cast<APlayerController>(P->GetController());
            const bool HoldingX=PC && PC->IsInputKeyDown(EKeys::X);
            if(K.IsShiftDown() && !HoldingX && !P->InsideCar()){
                const FKey Shortcuts[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six};
                const FKey Numpad[]={EKeys::NumPadOne,EKeys::NumPadTwo,EKeys::NumPadThree,EKeys::NumPadFour,EKeys::NumPadFive,EKeys::NumPadSix};
                for(int J=0;J<6;++J)if(Key==Shortcuts[J] || Key==Numpad[J]){Visit(J+1);return true;}
            }
            if(Key==EKeys::Escape){
                if(P->LeaveResident())return true;
                if((P->CueTable&&P->CueTable->Playing()) || (P->MusicRoom && P->MusicRoom->Playing()))return false;
                Show(Page::Home);return true;
            }
            if(Key==EKeys::N && !HoldingX)return ActAtStation(P);
            if(Key==EKeys::H && !HoldingX && !(P->MusicRoom&&P->MusicRoom->Playing()) && !(P->CueTable&&P->CueTable->Playing())){
                ReturnFromHelp=Page::World;Show(Page::Help);return true;
            }
            return false;
        }
        if(Key==EKeys::F11)return false;
        if(K.IsRepeat() && Key!=EKeys::Down && Key!=EKeys::Up)return true;
        if(Key==EKeys::Escape || Key==EKeys::BackSpace){Back();return true;}
        if(Key==EKeys::L){Click(LangID);return true;}
        if(Key==EKeys::Up||Key==EKeys::Down||Key==EKeys::Tab){
            const int Step=Key==EKeys::Up||(Key==EKeys::Tab&&K.IsShiftDown())?-1:1;
            if(Screen==Page::Directory && Key!=EKeys::Tab){
                if(Focus==21)Focus=Step==1?0:18;
                else{Focus+=Step*3;if(Focus<0||Focus>=21)Focus=21;}
            }else Focus=(Focus+Count()+Step)%Count();
            MotionAt=Clock;
        }else if(Key==EKeys::Left||Key==EKeys::Right)Nudge(Key==EKeys::Right?1:-1);
        else if(Key==EKeys::Enter||Key==EKeys::SpaceBar)Click(Focus);
        else if(K.IsShiftDown()){
            const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six};
            for(int I=0;I<6;++I)if(Key==Keys[I]){Visit(I+1);break;}
        }
        return true;
    }
    virtual bool HandleMouseButtonDownEvent(FSlateApplication&,const FPointerEvent& Event) override{
        if(!Host.IsValid()||!IsOpen())return false;
        if(Event.GetEffectingButton()==EKeys::RightMouseButton){Back();return true;}
        if(Event.GetEffectingButton()!=EKeys::LeftMouseButton)return false;
        const int Id=Point(true);
        if(Id<0)return false;
        if(Screen==Page::Settings&&Id<5&&(OldMouseX-Left)/Ratio<502.f){Focus=Id;Nudge(-1);}
        else Click(Id);
        return true;
    }
    virtual bool HandleMouseButtonUpEvent(FSlateApplication&,const FPointerEvent&) override{return false;}
    bool Render(AHUD& Hud,int W,int H){
        if(!Host.IsValid() || W<1 || H<1)return false;
        Paint=&Hud;ViewWidth=float(W);ViewHeight=float(H);Clock=FPlatformTime::Seconds();
        Ratio=FMath::Min(ViewWidth/1280.f,ViewHeight/720.f);
        Left=(ViewWidth-1280.f*Ratio)*.5f;Top=(ViewHeight-720.f*Ratio)*.5f;

        if(!Paint)return true;
        if(Screen==Page::World){Watch();World();Paint=nullptr;return false;}
        Point(true); Rows.Reset();OpenAnim=Smooth((Clock-Since)/.26);
        Fade(Screen==Page::Visits||Screen==Page::Directory||Screen==Page::Settings||Screen==Page::Help);
        const float Offset=12.f*(1-OpenAnim)*Ratio;
        Left-=Offset;
        if(Screen==Page::Home)Home();
        if(Screen==Page::Visits)VisitsPage();
        if(Screen==Page::Directory)Directory();
        if(Screen==Page::Help)Help();
        if(Screen==Page::Settings)Settings();
        if(Screen==Page::Exit)Exit();
        Left+=Offset;Paint=nullptr;
        return true;
    }
};
