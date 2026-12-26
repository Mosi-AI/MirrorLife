// One local mixer, a bounded single-producer FIFO and one short block per audio callback.
// Never open a local device for Pixel Streaming, QA captures or a headless server.
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
#include "QilanScoreSampler.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "HAL/IConsoleManager.h"
#include "Slate/SceneViewport.h"
#include "Misc/CoreDelegates.h"
#include <atomic>

struct FQilanScoreSound
{
    static constexpr unsigned int Capacity=1024u;
    QScore::FMessage Mail[Capacity]{};
    std::atomic<unsigned int> Put{0},Get{0};
    std::atomic<bool> Drop{false},Active{false};
    std::atomic<std::uint64_t> Heading[QScore::Desks]{};
    std::uint64_t Applied[QScore::Desks]{};
    QScore::FArrivalPair Aperture;
    std::atomic<std::uint64_t> Opening{QScore::FPassage{}.Pack()};
    QScore::FPassageDSP RoomFilter;
    void Locate(const QScore::FAcoustics& Mix,const AQilanPawn& Listener)
    {
        for(int I=0;I<QScore::Desks;++I)
        {
            const std::uint64_t Packed=std::uint64_t(Mix.Pan[I]+10000)|(std::uint64_t(Mix.Level[I])<<16)|
                (std::uint64_t(QilanRearShade(Listener,I))<<32)|(std::uint64_t(Mix.Air.Focus)<<48);
            Heading[I].store(Packed,std::memory_order_relaxed);
        }
        Opening.store(Mix.Air.Pack(),std::memory_order_release);
    }
    FDelegateHandle Hidden,Background;
    TWeakObjectPtr<UAudioComponent> Player;
    TArray<uint8> Package;
    QScore::FSampler Mixer;
    int16 Block[8192]{};
    static bool CommandAllows()
    {
        const TCHAR* Cmd=FCommandLine::Get();
        for(const TCHAR* Key:{TEXT("NoSound"),TEXT("NoAudio"),TEXT("NoAudioMixer"),TEXT("MuteAudio"),
            TEXT("Mute"),TEXT("Silent"),TEXT("QMute"),TEXT("QNoSound"),TEXT("NoSFX"),
            TEXT("NullAudio"),TEXT("DisableAudio"),TEXT("AudioMixerNoDevice"),
            TEXT("RenderOffscreen"),TEXT("NullRHI"),TEXT("Unattended"),TEXT("Benchmark"),
            TEXT("QDropTrace"),TEXT("QSeatProbe"),TEXT("QilanMilkTrace")})
            if(FParse::Param(Cmd,Key))return false;
        for(const TCHAR* Token:{TEXT("PixelStreaming"),TEXT("Automation"),TEXT("Gauntlet"),
            TEXT("QShots="),TEXT("QSequence="),TEXT("QTrialFinish="),TEXT("QDropTest="),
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

    void Push(const QScore::FMessage& M)
    {
        if(!Active.load(std::memory_order_acquire))return;
        const unsigned int Head=Put.load(std::memory_order_relaxed);
        if(Head-Get.load(std::memory_order_acquire)>=Capacity)
        {
            Drop.store(true,std::memory_order_release);
            return;
        }
        Mail[Head%Capacity]=M;
        Put.store(Head+1,std::memory_order_release);
    }
    void Fill(USoundWaveProcedural* Wave,int32 Need)
    {
        if(!Wave||Need<1||Need>262144||!Active.load(std::memory_order_acquire))return;
        const std::uint64_t Passage=Opening.load(std::memory_order_acquire);
        for(int I=0;I<QScore::Desks;++I)
        {
            const std::uint64_t Packed=Heading[I].load(std::memory_order_relaxed);
            if(Packed!=Applied[I]&&Packed!=0)
            {
                Mixer.Ears(I,int(Packed&65535u)-10000,int((Packed>>16)&65535u),int((Packed>>32)&65535u),int(Packed>>48));
                Applied[I]=Packed;
            }
        }
        const unsigned int End=Put.load(std::memory_order_acquire);
        unsigned int Begin=Get.load(std::memory_order_relaxed);
        auto Clear=[this](){Mixer.Reset();RoomFilter=QScore::FPassageDSP{};Aperture.Clear();};
        if(Drop.exchange(false,std::memory_order_acq_rel)){Clear();Begin=End;}
        for(;Begin!=End;++Begin)
        {
            const auto& E=Mail[Begin%Capacity];
            using QScore::ETouch;
            if(E.Op==ETouch::Note)Mixer.On(E.Id,E.Slot,.01*E.Cents,E.Force,.01f*E.Tint);
            if(E.Op==ETouch::Pitch)Mixer.Pitch(E.Id,E.Slot,.01*E.Cents);
            if(E.Op==ETouch::Off)Mixer.Off(E.Id,E.Slot,.001f*E.TailMs);
            if(E.Op==ETouch::Clear)Clear();
        }
        Get.store(End,std::memory_order_release);
        // Need counts interleaved samples, whereas Render takes stereo frames.
        int Frames=(Need+1)/2;
        while(Frames>0)
        {
            const int N=FMath::Min(Frames,4096);
            Mixer.Render(Block,N);
            const int QuietBefore=RoomFilter.Quiet;
            RoomFilter.Apply(Block,N,Passage);
            Aperture.AtDoor(Block,N,Passage,QuietBefore);
            Wave->QueueAudio(reinterpret_cast<const uint8*>(Block),N*4);
            Frames-=N;
        }
    }
    void Silence()
    {
        Active.store(false,std::memory_order_release);
        if(auto* P=Player.Get()){P->Stop();Player.Reset();}
    }
};
void FQilanScore::Sound(const QScore::FMessage& E)
{
    if(Audio)Audio->Push(E);
}
void FQilanScore::Listen()
{
    const bool Audible=InRoom()||Demonstrating();
    if(!Audio&&!Audible)return;
    FAudioDevice* Device=FQilanScoreSound::LocalDevice(Owner);
    if(Audio)
    {
        if(Device&&Audible&&Audio->Active.load(std::memory_order_acquire)&&Audio->Player.IsValid()){Audio->Locate(Acoustics(),Owner);return;}
        Audio->Silence();
        FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(Audio->Hidden);
        FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(Audio->Background);
        Audio.Reset();
    }
    if(!Device||!Audible||Once)return;
    Once=true;
    auto New=MakeShared<FQilanScoreSound>();
    const FString Path=FPaths::ProjectContentDir()/TEXT("QilanData/score.bin");
    if(!FFileHelper::LoadFileToArray(New->Package,*Path)||!New->Mixer.Load(New->Package.GetData(),New->Package.Num()))
    {
        UE_LOG(LogTemp,Error,TEXT("QILAN_SCORE missing or invalid PCM bank"));
        return;
    }
    auto* Wave=NewObject<USoundWaveProcedural>(GetTransientPackage(),NAME_None,RF_Transient);
    if(!Wave||Wave->GetGeneratedPCMDataFormat()!=Audio::EAudioMixerStreamDataFormat::Int16)return;
    Wave->NumChannels=2;Wave->SetSampleRate(44100);
    Wave->bLooping=false;Wave->Duration=INDEFINITELY_LOOPING_DURATION;
    Wave->VirtualizationMode=EVirtualizationMode::Disabled;
    Wave->OnSoundWaveProceduralUnderflow.BindSP(New,&FQilanScoreSound::Fill);
    FAudioDevice::FCreateComponentParams Options(&Owner);
    Options.bPlay=false;Options.bStopWhenOwnerDestroyed=true;
    auto* Component=FAudioDevice::CreateComponent(Wave,Options);
    if(!IsValid(Component))return;
    if(!Component->IsRegistered()){Component->DestroyComponent();return;}
    Component->bAllowSpatialization=false;
    Component->bIsUISound=false;
    Component->bAutoDestroy=true;
    New->Player=Component;
    New->Locate(Acoustics(),Owner);
    New->Active.store(true,std::memory_order_release);
    New->Hidden=FCoreDelegates::ApplicationWillDeactivateDelegate.AddSP(New,&FQilanScoreSound::Silence);
    New->Background=FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddSP(New,&FQilanScoreSound::Silence);
    Audio=New;
    Component->Play();
    Once=false;
}
#else
struct FQilanScoreSound {};
void FQilanScore::Sound(const QScore::FMessage&){}
void FQilanScore::Listen(){}
#endif
