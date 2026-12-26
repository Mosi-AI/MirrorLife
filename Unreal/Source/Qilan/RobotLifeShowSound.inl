// Existing Aurum and Paws stereo masters only. No native stream output.
// Only used by RobotLifeShows.inl. No UObject or world access on the file thread.
#pragma once
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
#include "Async/Async.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformFile.h"
#include "QilanPortal.h"
#include "UnrealClient.h"
#include <atomic>
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "Slate/SceneViewport.h"
#include "Sound/SoundWaveProcedural.h"

struct FRobotLifeShowSound
{
    static constexpr int32 Rate=48000,MaxPoints=6;
    static bool CommandAllows()
    {
        const TCHAR* Cmd=FCommandLine::Get();
        for(const TCHAR* Key:{TEXT("NoSound"),TEXT("NoAudio"),TEXT("NoAudioMixer"),TEXT("MuteAudio"),
            TEXT("Mute"),TEXT("Silent"),TEXT("QMute"),TEXT("QNoSound"),TEXT("NoSFX"),
            TEXT("NullAudio"),TEXT("DisableAudio"),TEXT("AudioMixerNoDevice"),
            TEXT("RenderOffscreen"),TEXT("NullRHI"),TEXT("Unattended"),TEXT("Benchmark"),
            TEXT("RLFilmOnly"),TEXT("QTraverse60"),TEXT("QDropTrace"),TEXT("QSeatProbe"),TEXT("QilanMilkTrace")})
            if(FParse::Param(Cmd,Key))return false;
        for(const TCHAR* Token:{TEXT("PixelStreaming"),TEXT("Automation"),TEXT("Gauntlet"),
            TEXT("RLPlaylist="),TEXT("QFolder="),TEXT("MoviePipeline"),TEXT("MovieSceneCapture"),
            TEXT("SignallingServer"),TEXT("SignalingServer"),TEXT("QShots="),TEXT("QSequence="),TEXT("QTrialFinish="),TEXT("QDropTest="),
            TEXT("QTestSite="),TEXT("AudioMixerNull"),TEXT("AudioMixerNonRealtime"),
            TEXT("AudioMixer=Null"),TEXT("AudioMixerModule=Null"),TEXT("AudioMixerPlatform=Null")})
            if(FCString::Stristr(Cmd,Token))return false;
        return true;
    }

    static FAudioDevice* LocalDevice(AQilanPawn& Pawn)
    {
        static const bool Eligible=CommandAllows();
        if(!Eligible||!FApp::IsGame()||!FApp::CanEverRender()||!FApp::CanEverRenderAudio()||
           FApp::IsAudioMuted()||FApp::IsUnattended()||FApp::IsBenchmarking()||
           FApp::UseFixedTimeStep()||FScreenshotRequest::IsScreenshotRequested()||
           GIsAutomationTesting||GIsRunningUnattendedScript||IsRunningCommandlet()||IsRunningDedicatedServer()||
           !GEngine||!GEngine->UseSound()||!FApp::HasFocus()||!(FApp::GetVolumeMultiplier()>0.f))return nullptr;
        UWorld* World=Pawn.GetWorld();
        if(!IsValid(World)||World->WorldType!=EWorldType::Game||World->bIsTearingDown||
           !World->bAllowAudioPlayback||World->IsPaused()||World->GetNetMode()!=NM_Standalone)return nullptr;
        const auto* PC=Cast<APlayerController>(Pawn.GetController());
        if(!IsValid(PC)||!PC->IsLocalPlayerController()||!PC->GetLocalPlayer()||PC->GetPawn()!=&Pawn)return nullptr;
        const auto* View=World->GetGameViewport();
        if(!View||!View->Viewport||!View->Viewport->IsForegroundWindow())return nullptr;
        if(auto* Muted=IConsoleManager::Get().FindConsoleVariable(TEXT("au.MuteAudio"),false))
            if(Muted->GetInt()!=0)return nullptr;
        auto* Device=World->GetAudioDeviceRaw();
        if(!Device||Device->IsAudioDeviceMuted()||Device->GetRenderMode()!=Audio::EDeviceRenderMode::Realtime||
           !(Device->GetSampleRate()>0.f))return nullptr;
        return Device;
    }

    // Accept only the declared PCM layout and the exact programme duration.
    // LIST/metadata chunks may occur before the audio; honor RIFF word padding.
    struct FTrack
    {
        TArray<int16> PCM;
        std::atomic<int32> State{0}; // loading, +1 immutable, -1 unavailable
        static uint32 LE32(const uint8* P)
        {
            return uint32(P[0])|(uint32(P[1])<<8)|(uint32(P[2])<<16)|(uint32(P[3])<<24);
        }
        bool Read(const FString& Path,int32 Frames)
        {
            TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path));
            if(!File)return false;
            const int64 Bytes=int64(Frames)*4,Size=File->Size();
            uint8 H[16]={};
            if(Size<Bytes+44||Size>Bytes+65536||!File->Read(H,12)||
               FMemory::Memcmp(H,"RIFF",4)||int64(LE32(H+4))+8!=Size||FMemory::Memcmp(H+8,"WAVE",4))return false;
            bool Format=false;
            int64 Data=0;
            for(int64 Pos=12;Pos<Size;)
            {
                if(Pos+8>Size||!File->Seek(Pos)||!File->Read(H,8))return false;
                const int64 Count=LE32(H+4);
                const int64 Next=Pos+8+Count+(Count&1);
                if(Next>Size)return false;
                if(!FMemory::Memcmp(H,"fmt ",4))
                {
                    if(Format||Count<16||!File->Read(H,16)||LE32(H)!=0x00020001u||
                       LE32(H+4)!=Rate||LE32(H+8)!=Rate*4||LE32(H+12)!=0x00100004u)return false;
                    Format=true;
                }
                else if(!FMemory::Memcmp(H,"data",4))
                {
                    if(Data||Count!=Bytes)return false;
                    Data=Pos+8;
                }
                Pos=Next;
            }
            if(!Format||!Data||!File->Seek(Data))return false;
            PCM.SetNumUninitialized(Frames*2);
            if(File->Read(reinterpret_cast<uint8*>(PCM.GetData()),Bytes))return true;
            PCM.Empty();
            return false;
        }
    };
    using FTrackPtr=TSharedPtr<FTrack,ESPMode::ThreadSafe>;
    FTrackPtr Track;
    void Prepare(const FString& Root,int32 Id,int32 Frames)
    {
        if(Track)return;
        Track=MakeShared<FTrack,ESPMode::ThreadSafe>();
        const FString Path=Root/(Id==2?TEXT("Aurum.wav"):TEXT("Paws.wav"));
        // Never capture this, the remote, the player or the component. A pending
        // read that outlives a room change simply drops its own final reference.
        (void)Async(EAsyncExecution::ThreadPool,[Asset=Track,Path,Frames,Id]()
        {
            const bool Ready=Asset->Read(Path,Frames);
            Asset->State.store(Ready?1:-1,std::memory_order_release);
            if(!Ready)UE_LOG(LogTemp,Warning,TEXT("RL_SHOW native audio unavailable or invalid on device %d"),Id);
        });
    }

    struct FPoint {double X,Y,Z;int32 Channel;double Gain;int32 Delay;};
    static const FPoint* Points(int32 Id)
    {
        // Match Stage/stage.js. Units are metres and delay is in stereo frames.
        static constexpr FPoint Cinema[]={
            {10.300,17.728,-5.316,0,.358,0}, {7.200,17.728,-5.316,1,.358,0},
            {12.247,13.600,-4.946,0,.058,384},{5.253,13.600,-4.946,1,.058,384},
            {11.553,9.453,-5.036,0,.040,768},{7.613,9.453,-5.036,1,.040,768}};
        static constexpr FPoint Song[]={
            {5.677,6.60,-6.018,0,.373,0},{5.677,3.50,-6.018,1,.373,0},
            {5.541,5.05,-6.434,-1,.182,0}};
        return Id==2?Cinema:Song;
    }
    static double Opening(const FQilanPortal* Doors,bool Cinema)
    {
        if(!Doors)return 0.;
        // Portal::Status gives [name, rule, physical travel, request, stop, ...].
        // Refuse unknown row shapes. No spill from merely *requesting* a door.
        const FString Status=Doors->Status();
        const TCHAR* Key=Cinema?TEXT("[\"Screening\","):TEXT("[\"Karaoke\",");
        const TCHAR* Row=FCString::Strstr(*Status,Key);
        if(!Row)return 0.;
        const TCHAR* P=Row+FCString::Strlen(Key);
        if(*P==TEXT('-'))++P;
        if(!FChar::IsDigit(*P))return 0.;
        while(FChar::IsDigit(*P))++P;
        if(*P!=TEXT(','))return 0.;
        ++P;
        if((*P!=TEXT('0')&&*P!=TEXT('1'))||P[1]!=TEXT('.')||!FChar::IsDigit(P[2])||
           !FChar::IsDigit(P[3])||!FChar::IsDigit(P[4])||P[5]!=TEXT(','))return 0.;
        const double Value=FCString::Atod(P);
        return Value>.004&&Value<=1.?Value:0.;
    }
    static int32 Routes(const AQilanPawn& Pawn,const FQilanPortal* Doors,int32 Id,uint64* Output)
    {
        const FVector Ear=Pawn.GetActorLocation()*.01;
        const double Yaw=FMath::DegreesToRadians(Pawn.GetActorRotation().Yaw);
        if(Ear.ContainsNaN()||!FMath::IsFinite(Yaw)||Ear.Z<=-7.03||Ear.Z>=-3.78)return 0;
        const bool Cinema=Id==2;
        const FVector Entry=Cinema?FVector(6.345,9.20,-5.65):FVector(10.57,7.10,-5.65);
        const FVector Seat=Cinema?FVector(8.75,13.485,-5.87):FVector(11.204,4.496,-5.875);
        const bool Inside=Ear.X>=5.09&&(Cinema?(Ear.X<=12.41&&Ear.Y>=9.29&&Ear.Y<=17.91):
                                                (Ear.X<=11.81&&Ear.Y>=3.09&&Ear.Y<=7.01));
        double Travel=1.,Level=1.;
        if(!Inside)
        {
            const double D=(Entry-Ear).Size();
            if(Ear.Y<7.01||Ear.Y>9.29||Ear.X<5.09||D>=5.5)return 0;
            Travel=Opening(Doors,Cinema);
            if(Travel<=0.)return 0;
            Level=.34*FMath::Pow(Travel,1.23)*FMath::Square(1.-D/5.5);
        }
        const double C=FMath::Cos(Yaw),S=FMath::Sin(Yaw);
        const int32 N=Cinema?6:3;
        auto Pack=[](double U){return uint64(FMath::RoundToInt32(65535.*FMath::Clamp(U,0.,1.)));};
        for(int32 I=0;I<N;++I)
        {
            const FPoint& At=Points(Id)[I];
            const FVector Pt(At.X,At.Y,At.Z);
            const FVector Delta=(Inside?Pt:Entry)-Ear;
            const double D=Delta.Size();
            const double Pan=.79*(Delta.Y*C-Delta.X*S)/(.21+D);
            const double Front=FMath::Clamp((Delta.X*C+Delta.Y*S)/(.21+D),-1.,1.);
            const double Edge=Inside?FMath::Min(1.06,FMath::Sqrt((1.+.238*(Pt-Seat).SizeSquared())/(1.+.238*D*D))):1.;
            const double Hertz=Inside?17600.*FMath::Exp(-.043*D)*(.86+.14*Front):600.+4800.*Travel/(1.+.13*D*D);
            const double Warp=FMath::Tan(UE_DOUBLE_PI*Hertz/Rate);
            const double Angle=(Pan+1.)*(.25*UE_DOUBLE_PI),Gain=.65*At.Gain*Edge*Level;
            Output[I]=Pack(Gain*FMath::Cos(Angle))|(Pack(Gain*FMath::Sin(Angle))<<16)|(Pack(Warp/(1.+Warp))<<32);
        }
        return N;
    }

    struct FVoice
    {
        // Underflow delegate holds a weak pointer and pins only for this callback.
        // Immutable asset and layout, atomic game-thread snapshots. Filter state
        // and writes to Cursor after startup belong only to the mixer callback.
        FTrackPtr Asset;
        const FPoint* Layout=nullptr;
        int32 Num=0,Serial=0; // Serial belongs only to Tick.
        int32 RepeatFrom=INDEX_NONE,RepeatTo=INDEX_NONE; // immutable, half-open
        int64 Delivered=0; // mixer only, never rewound at a natural loop
        std::atomic<int32> Cursor{0},Limit{0};
        std::atomic<double> Heartbeat{0.};
        std::atomic<bool> Active{false};
        std::atomic<uint64> Paths[MaxPoints]{};
        TWeakObjectPtr<UAudioComponent> Player;
        FDelegateHandle Hidden,Background;
        struct FFilter
        {
            float L=0.f,R=0.f,K=0.f,Z1=0.f,Z2=0.f;
            float Feed(float In)
            {
                // Two identical bilinear poles implement the stage's Q=.5.
                const float V1=(In-Z1)*K,Y1=V1+Z1;
                Z1=Y1+V1;
                const float V2=(Y1-Z2)*K,Y2=V2+Z2;
                Z2=Y2+V2;
                return Y2;
            }
        } Lines[MaxPoints];
        void Update(const uint64* Values,int32 End,double Now)
        {
            for(int32 I=0;I<Num;++I)Paths[I].store(Values[I],std::memory_order_relaxed);
            Limit.store(End,std::memory_order_release);
            Heartbeat.store(Now,std::memory_order_release);
        }
        void Silence()
        {
            Active.store(false,std::memory_order_release);
            if(!IsInGameThread())return;
            if(auto* Component=Player.Get())
            {
                Player.Reset();
                Component->Stop();
                if(IsValid(Component))Component->DestroyComponent();
            }
        }
        void Fill(USoundWaveProcedural* Wave,int32 Need)
        {
            if(!Wave||Need<1||Need>262144||!Active.load(std::memory_order_acquire))return;
            // Lose permission on a frozen/suspended world even without another tick.
            const double Age=FPlatformTime::Seconds()-Heartbeat.load(std::memory_order_acquire);
            if(Age<0.||Age>.55){Active.store(false,std::memory_order_release);return;}
            int32 Pos=Cursor.load(std::memory_order_relaxed);
            const int32 End=FMath::Min(Limit.load(std::memory_order_acquire),Asset->PCM.Num()/2);
            const bool Repeat=RepeatFrom>=0&&End==RepeatTo;
            if(Pos<0||Pos>=End)return;
            int32 Leftover=(Need+1)/2;
            // At an ordinary end, stop supplying data. A chorus must satisfy
            // this entire request, including any frames *after* its boundary.
            if(!Repeat)Leftover=FMath::Min(Leftover,End-Pos);
            const int16* Src=Asset->PCM.GetData();
            FFilter Goal[MaxPoints];
            for(int32 I=0;I<Num;++I)
            {
                const uint64 A=Paths[I].load(std::memory_order_relaxed);
                Goal[I].L=float(A&65535u)/65535.f;
                Goal[I].R=float((A>>16)&65535u)/65535.f;
                Goal[I].K=float((A>>32)&65535u)/65535.f;
                if(Delivered==0)Lines[I].K=Goal[I].K;
            }
            int16 Block[2048];
            while(Leftover>0&&Active.load(std::memory_order_acquire))
            {
                const int32 Count=FMath::Min(Leftover,FMath::Min(1024,End-Pos));
                for(int32 J=0;J<Count;++J,++Pos)
                {
                    float L=0.f,R=0.f;
                    for(int32 I=0;I<Num;++I)
                    {
                        const FPoint& Box=Layout[I];
                        auto& Line=Lines[I];
                        const auto& To=Goal[I];
                        Line.L+=.002f*(To.L-Line.L);
                        Line.R+=.002f*(To.R-Line.R);
                        Line.K+=.002f*(To.K-Line.K);
                        // No pre-seek history, even when starting just before
                        // RepeatTo. A warm delayed path reads the previous lap
                        // until its own read head crosses the same boundary.
                        if(Delivered+J<Box.Delay)continue;
                        int32 Frame=Pos-Box.Delay;
                        if(RepeatFrom>=0&&Frame<RepeatFrom)Frame+=RepeatTo-RepeatFrom;
                        const int16* Pair=Src+Frame*2;
                        const float Input=Box.Channel<0?.5f*(Pair[0]+Pair[1]):float(Pair[Box.Channel]);
                        const float Sample=Line.Feed(Input);
                        L+=Sample*Line.L;
                        R+=Sample*Line.R;
                    }
                    Block[2*J]=int16(FMath::Clamp(FMath::RoundToInt32(L),-32768,32767));
                    Block[2*J+1]=int16(FMath::Clamp(FMath::RoundToInt32(R),-32768,32767));
                }
                if(!Active.load(std::memory_order_acquire))return;
                Wave->QueueAudio(reinterpret_cast<const uint8*>(Block),Count*4);
                Delivered+=Count;
                if(Repeat&&Pos==End)Pos=RepeatFrom;
                Cursor.store(Pos,std::memory_order_release);
                Leftover-=Count;
            }
        }
    };
    TSharedPtr<FVoice,ESPMode::ThreadSafe> Voice;
    double Retry=0.;
    void Stop()
    {
        if(!Voice)return;
        Voice->Silence();
        if(IsInGameThread())
        {
            FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(Voice->Hidden);
            FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(Voice->Background);
        }
        Voice.Reset();
    }
    void Reset(){Stop();Track.Reset();Retry=0.;}
    ~FRobotLifeShowSound(){Reset();}

    void Tick(AQilanPawn& Pawn,const FQilanPortal* Doors,const FString& Root,int32 Id,int32 Serial,
              double Time,bool Running,bool HasFrame,double Duration,double Start,double Cap,double Now)
    {
        if(!IsInGameThread())return;
        auto* Device=LocalDevice(Pawn);
        if(!Device||!(Id==2||Id==3)||!FMath::IsFinite(Time)||Time<0.){Reset();return;}
        uint64 Values[MaxPoints]={};
        const int32 Num=Routes(Pawn,Doors,Id,Values);
        if(!Num){Stop();return;}
        const int32 Frames=FMath::RoundToInt32(Duration*Rate);
        Prepare(Root,Id,Frames);
        const bool Repeat=Id==3&&Start>=0.;
        const int32 Begin=Repeat?FMath::RoundToInt32(Start*Rate):INDEX_NONE;
        const int32 End=FMath::Min(Frames,FMath::RoundToInt32(Cap*Rate));
        int32 At=FMath::RoundToInt32(Time*Rate);
        if(Repeat&&At==End)At=Begin; // last half-sample rounds onto the next lap
        if(!Running||At<0||At>=End||Track->State.load(std::memory_order_acquire)!=1||
           (Repeat&&(At<Begin||End>=Frames||End<=Begin))){Stop();return;}
        if(Voice)
        {
            // Audio reads ahead of the display. Compare on the chorus circle
            // whether the mixer or the display crosses the seam first. Manual
            // seeks and pauses already retire the voice in Seek and Disarm.
            const int32 Next=Voice->Cursor.load(std::memory_order_acquire);
            int32 Drift=Next-At;
            if(Repeat)
            {
                const int32 Span=End-Begin;
                if(Drift>Span/2)Drift-=Span;
                else if(Drift<-Span/2)Drift+=Span;
            }
            const bool SameRange=!Repeat||(Voice->RepeatFrom==Begin&&Voice->RepeatTo==End);
            const bool Lap=Repeat&&Serial==(Voice->Serial==MAX_int32?1:Voice->Serial+1);
            if((HasFrame||Repeat)&&SameRange&&(Voice->Serial==Serial||Lap)&&
               Voice->Active.load(std::memory_order_acquire)&&Voice->Player.IsValid()&&
               Drift>=-Rate/8&&Drift<=Rate/4)
            {
                Voice->Serial=Serial;
                Voice->Update(Values,End,Now);
                return;
            }
            Stop();
        }
        // Only a previously authorized voice may bridge an empty display.
        // Initial playback, re-entry and operator seeks need a real frame.
        if(!HasFrame||Now<Retry)return;
        Retry=Now+1.;
        TArray<FString> Endpoints;
        Device->GetAudioDeviceList(Endpoints);
        if(Endpoints.IsEmpty())return;
        auto New=MakeShared<FVoice,ESPMode::ThreadSafe>();
        New->Asset=Track;
        New->Layout=Points(Id);
        New->Num=Num;
        if(Repeat)
        {
            // At most one prior lap can contribute to a delayed speaker.
            for(int32 I=0;I<Num;++I)if(New->Layout[I].Delay>=End-Begin)return;
            New->RepeatFrom=Begin;
            New->RepeatTo=End;
        }
        New->Serial=Serial;
        New->Cursor.store(At,std::memory_order_relaxed);
        New->Update(Values,End,Now);
        auto* Wave=NewObject<USoundWaveProcedural>(GetTransientPackage(),NAME_None,RF_Transient);
        if(!Wave||Wave->GetGeneratedPCMDataFormat()!=Audio::EAudioMixerStreamDataFormat::Int16)return;
        Wave->NumChannels=2;
        Wave->SetSampleRate(Rate);
        Wave->bLooping=false;
        Wave->Duration=INDEFINITELY_LOOPING_DURATION;
        Wave->VirtualizationMode=EVirtualizationMode::Disabled;
        Wave->OnSoundWaveProceduralUnderflow.BindSP(New,&FVoice::Fill);
        FAudioDevice::FCreateComponentParams Options(&Pawn);
        Options.bPlay=false;
        Options.bStopWhenOwnerDestroyed=true;
        auto* Component=FAudioDevice::CreateComponent(Wave,Options);
        if(!IsValid(Component))return;
        if(!Component->IsRegistered()){Component->DestroyComponent();return;}
        Component->bAllowSpatialization=false; // already spatialized per speaker
        Component->bIsUISound=false;
        Component->bAutoDestroy=true;
        New->Player=Component;
        New->Active.store(true,std::memory_order_release);
        New->Hidden=FCoreDelegates::ApplicationWillDeactivateDelegate.AddSP(New,&FVoice::Silence);
        New->Background=FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddSP(New,&FVoice::Silence);
        Voice=New;
        Component->Play();
        Retry=0.;
    }
};
#else
struct FRobotLifeShowSound {void Stop(){} void Reset(){}};
#endif
