// Windows packaged game only. The browser owns its audio on every stream.
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
#include "QilanRallyMix.h"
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

struct FQilanRallyAudio
{
    struct FVoice {TWeakObjectPtr<UAudioComponent> Component;double Deadline=0.;};
    TArray<FVoice,TInlineAllocator<12>> Active;
    QRallyPcm::Mixer Mixer;
    FDelegateHandle Deactivate,Background;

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

    // No raw device, owner or wave pointer survives the game-thread call.
    // Active components are world-registered and own their own transient wave.
    static void Retire(FVoice& Entry)
    {
        if(auto* Sound=Entry.Component.Get())
        {
            Sound->Stop();
            if(IsValid(Sound))Sound->DestroyComponent();
        }
    }
    void Silence()
    {
        if(!IsInGameThread())return;
        for(auto& Entry:Active)Retire(Entry);
        Active.Reset();
    }
    ~FQilanRallyAudio()
    {
        if(!IsInGameThread())return;
        FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(Deactivate);
        FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(Background);
    }
    void Service(double Now)
    {
        for(int32 I=Active.Num()-1;I>=0;--I)
        {
            auto& Entry=Active[I];
            auto* Voice=Entry.Component.Get();
            if(Voice&&Voice->IsPlaying()&&Now<Entry.Deadline)continue;
            Retire(Entry);Active.RemoveAtSwap(I,1,EAllowShrinking::No);
        }
    }
    void Play(AQilanPawn& Pawn,const QRally::ImpactLog& Log,uint64 Before,double Now)
    {
        const auto P=Pawn.GetActorLocation()*.01;
        const double Yaw=FMath::DegreesToRadians(Pawn.GetActorRotation().Yaw);
        const int32 Frames=Mixer.render(Log,Before,{{P.X,P.Y,P.Z},Yaw});
        if(!Frames)return;
        if(Active.Num()>=12)
        {
            int32 Oldest=0;
            for(int32 I=1;I<Active.Num();++I)
                if(Active[I].Deadline<Active[Oldest].Deadline)Oldest=I;
            Retire(Active[Oldest]);Active.RemoveAtSwap(Oldest,1,EAllowShrinking::No);
        }
        auto* Wave=NewObject<USoundWaveProcedural>(GetTransientPackage(),NAME_None,RF_Transient);
        if(!Wave||Wave->GetGeneratedPCMDataFormat()!=Audio::EAudioMixerStreamDataFormat::Int16)return;
        Wave->NumChannels=2;
        Wave->SetSampleRate(QRallyPcm::Rate);
        Wave->bLooping=false;
        Wave->VirtualizationMode=EVirtualizationMode::Disabled;
        const float Length=float(Frames)/float(QRallyPcm::Rate);
        Wave->Duration=Length+.10f;
        // QueueAudio copies the signed little-endian stereo array before Play.
        // No underflow delegate, reset, concurrent writer or per-contact timer.
        Wave->QueueAudio(reinterpret_cast<const uint8*>(Mixer.pcm()),Frames*4);
        FAudioDevice::FCreateComponentParams Options(&Pawn);
        Options.bPlay=false;
        Options.bStopWhenOwnerDestroyed=true;
        auto* Sound=FAudioDevice::CreateComponent(Wave,Options);
        if(!IsValid(Sound))return;
        if(!Sound->IsRegistered()){Sound->DestroyComponent();return;}
        Sound->bAllowSpatialization=false;
        Sound->bIsUISound=false;
        Sound->bAutoDestroy=true;
        Sound->Play();
        if(!IsValid(Sound))return;
        if(!Sound->IsPlaying()){Sound->DestroyComponent();return;}
        // Empty procedural queues otherwise continue to generate silence.
        Sound->StopDelayed(Length+.08f);
        FVoice& Entry=Active.AddDefaulted_GetRef();
        Entry.Component=Sound;
        Entry.Deadline=Now+Length+.32;
    }
};
#endif

void FQilanRally::StopLocalSound()
{
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
    if(LocalSound){LocalSound->Silence();LocalSound.Reset();}
#endif
}

void FQilanRally::LocalContacts(uint64 Before,double Dt)
{
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
    // A persistent match is audible only within the room.
    // Change stops any old voices when switching sessions. Before is sampled
    // from the active session immediately before the solver advances.
    const bool Spectating = RobotDemo && Round.present && !Owner.bSeated &&
        RobotShown[0]==1 && RobotShown[1]==1 && (Spectator() || Nearby());
    if(!(Dt>0.&&Dt<=.65)||(!Player()&&!Spectating)||!Round.power||Round.paused||Owner.QueuedStation>=0||
       Owner.bStreaming||Owner.Stream||Owner.StreamFPS||Owner.bViewerConfirmed||Owner.bIdleStream||
       !Owner.ShotNames.IsEmpty()||Owner.SequenceLength>0)
    {
        StopLocalSound();return;
    }
    if(Before==Round.impactId&&(!LocalSound||LocalSound->Active.IsEmpty()))return;
    auto* Device=FQilanRallyAudio::LocalDevice(Owner);
    if(!Device){StopLocalSound();return;}
    const double Now=FPlatformTime::Seconds();
    if(LocalSound)LocalSound->Service(Now);
    if(Before==Round.impactId)return;
    // On Windows XAudio2 this reads UE's active endpoint cache. A running
    // null renderer can still have a non-null world audio-device pointer.
    TArray<FString> Endpoints;
    Device->GetAudioDeviceList(Endpoints);
    if(Endpoints.IsEmpty()){StopLocalSound();return;}
    if(!LocalSound)
    {
        LocalSound=MakeShared<FQilanRallyAudio>();
        LocalSound->Deactivate=FCoreDelegates::ApplicationWillDeactivateDelegate.AddSP(
            LocalSound.ToSharedRef(),&FQilanRallyAudio::Silence);
        LocalSound->Background=FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddSP(
            LocalSound.ToSharedRef(),&FQilanRallyAudio::Silence);
    }
    LocalSound->Play(Owner,Round,Before,Now);
#else
    (void)Before;(void)Dt;
#endif
}
