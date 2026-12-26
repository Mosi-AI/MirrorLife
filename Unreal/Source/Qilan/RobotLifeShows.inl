// Private cinema and song transport. File identifiers are fixed at build time.
// The viewer sends actions only. The show clock, contact and power live here.
#include "RobotLifeReel.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "HAL/PlatformProcess.h"
#include "RobotLifeShowSound.inl"

namespace RLShows
{
    constexpr double Lengths[2]={13.8,67.2};
    constexpr int32 Covers[2]={258,27};
    constexpr int32 LastFrames[2]={331,1612};
    constexpr double SongIn=24.,SongOut=43.2,EdgeTolerance=1.e-7;
    static FString Library()
    {
        return FPaths::ProjectContentDir()/TEXT("Programs");
    }
    struct FProjector
    {
        FRobotLifeReel Reel;
        // Displayed is the decoder high-water mark. AVFrame reports the
        // texture actually retired and mounted by the game thread.
        int32 Submitted=INDEX_NONE,Displayed=INDEX_NONE;
        int32 W=0,H=0,Rate=0,Count=0;
        bool Opened=false,Fault=false;
        void Clear()
        {
            Reel.Close();Opened=Fault=false;Submitted=Displayed=INDEX_NONE;
        }
        bool Open(const FString& Path,int32 Width,int32 Height,int32 Fps,int32 Frames)
        {
            Clear();W=Width;H=Height;Rate=Fps;Count=Frames;
            Opened=Reel.Open(Path);Fault=!Opened;
            return Opened;
        }
        // Exact during seeking and photography. While rolling, allow the newest
        // completed frame behind the playhead even on an overloaded render host.
        bool Transfer(FQilanRemote& Adapter,int32 Id,int32 Want,bool Exact,int32 First=0)
        {
            if(!Opened || Fault)return false;
            if(Reel.Failed() || (Reel.Ready() &&
                (Reel.Width()!=W || Reel.Height()!=H || Reel.Count()!=Count || Reel.Fps()!=Rate)))
            {
                Fault=true;
                UE_LOG(LogTemp,Warning,TEXT("RL_SHOW source=%d unavailable or wrong dimensions"),Id);
                return false;
            }
            if(Submitted!=Want){Reel.Request(Want);Submitted=Want;}
            int32 N=INDEX_NONE;TArray<uint8> Pixels;
            if(Reel.Poll(N,Pixels) && (N==Want || (!Exact && N>=First && N>Displayed && N<Want)))
            {
                if(!Adapter.PresentAV(Id,MoveTemp(Pixels),N)){Fault=true;return false;}
                Displayed=N;
            }
            return Displayed==Want && (!Exact || Adapter.AVSettled(Id,Want));
        }
    };
    struct FChannel
    {
        FRobotLifeShowSound Speaker;
        FProjector Screen,Pad;
        bool Selected=false,Intent=false,Run=false,Cover=true,Hold=true;
        bool Loop=false,Legacy=false,Fault=false;
        double T=0.,LastTime=0.;
        int32 LastMounted=INDEX_NONE;
        double LastChange=0.;
        int32 Serial=0;
        void Disarm(){Speaker.Stop();Run=Intent=false;LastTime=0.;}
        void Reset()
        {
            Disarm();Speaker.Reset();Screen.Clear();Pad.Clear();Selected=Legacy=Loop=Fault=false;
            T=0.;Hold=Cover=true;Serial=0;
        }
        bool Choose(int32 Id)
        {
            if(Selected)return true;
            const FString Root=Library();
            bool Ok=Id==2?Screen.Open(Root/TEXT("Aurum.rlv"),1920,804,24,332):
                          Screen.Open(Root/TEXT("Paws.rlv"),1536,864,24,1613);
            if(Id==3)Pad.Open(Root/TEXT("Board.rlv"),768,300,4,269);
            Legacy=Fault=!Ok;Selected=Ok;Cover=Hold=true;Loop=false;T=0.;Disarm();
            return Ok;
        }
        void Seek(double Value,bool Play)
        {
            Speaker.Stop();T=Value;LastTime=0.;Intent=Play;Run=false;Hold=true;Cover=false;
            Serial=Serial==MAX_int32?1:Serial+1;
        }
        void Update(FQilanRemote& Adapter,int32 Id,double Now,bool Powered,bool Attended)
        {
            if(!Selected)return;
            if(!Powered || !Attended)Disarm();
            if(!Powered)return;
            const double Duration=Lengths[Id-2];
            if(Run)
            {
                // A long suspension is a pause, never an excuse for a jump.
                const double Delta=Now-LastTime;
                if(Delta>2.5 || Delta<0.)Disarm();
                else T+=Delta;
                LastTime=Now;
                // Round only sub-microsecond subtraction error at transport edges.
                if(Loop && T+EdgeTolerance>=SongOut)
                {
                    // This is a continuous loop, not an operator seek. Don't
                    // consume one render tick at the top of every chorus.
                    T=SongIn+FMath::Fmod(T<SongOut?0.:T-SongOut,SongOut-SongIn);
                    Serial=Serial==MAX_int32?1:Serial+1;
                    Screen.Submitted=Screen.Displayed=INDEX_NONE;
                    Pad.Submitted=Pad.Displayed=INDEX_NONE;
                }
                if(T+EdgeTolerance>=Duration){T=Duration;Disarm();Hold=Cover=true;}
            }
            const int32 Want=Cover?Covers[Id-2]:FMath::Clamp(FMath::FloorToInt(24.*(T+EdgeTolerance)),0,LastFrames[Id-2]);
            // Poll the decoder first. At low rendering rates the previous tick's
            // requested frame can be ready even when the old display lagged.
            const int32 Previous=Screen.Displayed;
            const int32 First=Loop?int32(24.*SongIn):0;
            const bool Outstanding=Screen.Submitted!=Previous;
            const bool UploadDue=Run && Previous>=0 && !Adapter.AVSettled(Id,Previous);
            if(Screen.Transfer(Adapter,Id,Want,Hold || !Run,First))
            {
                Hold=false;
                if(Intent && !Run){Run=true;LastTime=Now;}
            }
            else if(Run && Outstanding && Screen.Displayed==Previous && Want>(Previous<0?First:Previous)+6)
            {
                // The decoder has genuinely stopped advancing. Keep the user's
                // intent through the exact-frame wait, including a seek.
                Run=false;Hold=true;LastTime=0.;
            }
            // Decoder progress is insufficient if both upload slots are busy.
            // Pause on a sustained lack of presented frames, never on one late
            // upload or a low but advancing frame rate. Resume via the exact path.
            const int32 BoundFrame=Adapter.AVFrame(Id);
            if(!Run || !UploadDue || BoundFrame!=LastMounted)
            {
                LastMounted=BoundFrame;
                LastChange=Now;
            }
            else if(Now-LastChange>.30)
            {
                Run=false;Hold=true;LastTime=0.;
            }
            if(Screen.Fault)
            {
                Reset();Legacy=Fault=true;Adapter.RestoreAV(Id);
                if(Id==3)Adapter.RestoreAV(4);
                return;
            }
            if(Id==3 && Adapter.AVReady(4) && !Pad.Fault)
            {
                Pad.Transfer(Adapter,4,FMath::Clamp(FMath::FloorToInt(4.*(T+EdgeTolerance)),0,268),Hold || !Run,Loop?int32(4.*SongIn):0);
                // The touch display is independent. A bad page must not leave
                // a stale, interactive album on the desk or stop the main show.
                if(Pad.Fault)Adapter.RestoreAV(4);
            }
        }
    };
}

struct FRobotLifeShows
{
    RLShows::FChannel Channels[2];
    void Reset(){for(auto& C:Channels)C.Reset();}
    void Pause(){for(auto& C:Channels)C.Disarm();}
#if !UE_BUILD_SHIPPING
    RLShows::FProjector Take,Touch;
    int32 Fixture=0,First=0,Received=INDEX_NONE,Age=0;
    bool TakeEnabled=false;
#endif
};

void FQilanRemote::SilenceShows()
{
    if(Shows)Shows->Pause();
}
void FQilanRemote::TickShows()
{
    if(!Shows)return;
#if !UE_BUILD_SHIPPING
    if(Shows->TakeEnabled){Shows->Pause();return;}
#endif
    const double Now=FPlatformTime::Seconds();
    const bool Present=Owner.StreamFPS==0 || (Owner.bViewerConfirmed && !Owner.bIdleStream);
    const FVector Eye=Owner.GetActorLocation();
    for(int32 Id=2;Id<=3;++Id)
    {
        const bool Cinema=Id==2;
        const bool Near=Eye.Z>-765. && Eye.Z<-335. && Eye.X>380. && Eye.X<1370. &&
            (Cinema?(Eye.Y>765. && Eye.Y<1870.):(Eye.Y>220. && Eye.Y<825.));
        auto& C=Shows->Channels[Id-2];
        if(!C.Selected && !C.Legacy && Near && Visible(Id) && AVReady(Id))C.Choose(Id);
        if(!C.Selected)continue;
        // Allow natural spill into the adjacent hall, never run a decoder at
        // the other end of the house after the viewer has moved on.
        const bool Close=Near || (Eye.Z>-765. && Eye.Z<-335. && Eye.X>260. && Eye.X<1550. &&
            (Cinema?(Eye.Y>650. && Eye.Y<2100.):(Eye.Y>120. && Eye.Y<990.)));
        C.Update(*this,Id,Now,Visible(Id),Present && Close);
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
        // Browser audio belongs exclusively to Stage. Never arm a native track
        // for a capture, an unconfirmed stream or a station transition.
        if(Owner.bStreaming||Owner.Stream||Owner.StreamFPS||Owner.bViewerConfirmed||
           Owner.bIdleStream||!Owner.SoleViewer.IsEmpty()||!Owner.ShotNames.IsEmpty()||
           !Owner.ShotFolder.IsEmpty()||Owner.SequenceLength||Owner.ShotFrame>=0||
           Owner.QueuedStation>=0||!C.Selected||C.Legacy||C.Fault||!Close||!Visible(Id))
        {
            C.Speaker.Reset();
            continue;
        }
        const double Duration=RLShows::Lengths[Id-2];
        const bool bRepeatChorus=Id==3&&C.Loop;
        C.Speaker.Tick(Owner,Owner.Portals.Get(),RLShows::Library(),Id,C.Serial,C.T,
                       C.Run&&!C.Cover&&!C.Hold,AVFrame(Id)>=0,Duration,
                       bRepeatChorus?RLShows::SongIn:-1.,bRepeatChorus?RLShows::SongOut:Duration,Now);
#endif
    }
}
bool FQilanRemote::ShowInput(int32 Id,const FString& Key)
{
    if(!Shows || Id<2 || Id>3 || !Visible(Id) || !AVReady(Id))return false;
    auto& C=Shows->Channels[Id-2];
    // The browser sends only a bounded millisecond timestamp when the user
    // releases the scrubber. A seek while paused remains paused.
    if(Key.StartsWith(TEXT("seek"),ESearchCase::CaseSensitive))
    {
        if(!C.Selected || Key.Len()<5 || Key.Len()>9)return false;
        int32 Millis=0;
        for(int32 I=4;I<Key.Len();++I)
        {
            if(Key[I]<'0' || Key[I]>'9')return false;
            Millis=Millis*10+int32(Key[I]-'0');
        }
        const double End=RLShows::Lengths[Id-2];
        if(Millis>FMath::RoundToInt32(End*1000.))return false;
        const double Next=double(Millis)/1000.;
        C.Loop=false;C.Seek(Next,C.Intent && Next<End);
        C.Cover=Next>=End;
        Owner.NextSignal=0.;
        return true;
    }
    const bool Again=Key==TEXT("again"),Start=Key==TEXT("premiere");
    const bool Hook=Key==TEXT("chorus") && Id==3,RepeatHook=Key==TEXT("repeat") && Id==3;
    if(!Again && !Start && !Hook && !RepeatHook)return false;
    if(!C.Choose(Id))return false;
    Owner.NextSignal=0.;
    if(Hook || RepeatHook)
    {
        C.Loop=RepeatHook && !C.Loop;
        if(RepeatHook && !C.Loop)return true;
        C.Seek(RLShows::SongIn,true);
    }
    else if(Again || C.Cover || C.T>=RLShows::Lengths[Id-2])
    {C.Loop=false;C.Seek(0.,true);}
    else if(!C.Intent)C.Seek(C.T,true);
    return true;
}
bool FQilanRemote::Transport(int32 Id,QProgramme::Op Op)
{
    using Act=QProgramme::Op;
    if(!Shows || Id<2 || Id>3 || !Visible(Id) || !AVReady(Id))return false;
    auto& C=Shows->Channels[Id-2];
    if(!C.Selected)
    {
        if((!C.Legacy || Panels[Id].Reel.Source==0) && (Op==Act::Play || Op==Act::Toggle))
            return ShowInput(Id,TEXT("premiere"));
        if((Op==Act::Next && Panels[Id].Reel.Source==3) || (Op==Act::Prev && Panels[Id].Reel.Source==1))
            return ShowInput(Id,TEXT("again"));
        return false;
    }
    if(Op==Act::Power)
    {
        C.Reset();RestoreAV(Id);if(Id==3)RestoreAV(4);
        // Let Send pass the physical power request to the household circuit.
        return false;
    }
    if(Op==Act::Pause || (Op==Act::Toggle && C.Intent)){C.Disarm();C.Hold=true;return true;}
    if(Op==Act::Play || Op==Act::Toggle)return ShowInput(Id,TEXT("premiere"));
    if(Op==Act::Brighter || Op==Act::Dimmer)return false;
    if(Op==Act::Back || Op==Act::Ahead)
    {
        const double D=RLShows::Lengths[Id-2];
        const double Pos=FMath::Clamp(C.T+(Op==Act::Ahead?8.:-8.),0.,D);
        C.Loop=false;C.Seek(Pos,C.Intent && Pos<D);C.Cover=Pos>=D;
        return true;
    }
    if(QProgramme::Direction(Op))return true;
    C.Reset();C.Legacy=true;
    RestoreAV(Id);if(Id==3)RestoreAV(4);
    if(Op==Act::Next || Op==Act::Prev || Op==Act::Cycle)
    {
        Panels[Id].Reel.Load(Op==Act::Prev?3:1);Panels[Id].Dirty=true;return true;
    }
    return false;
}
void FQilanRemote::AppendDisplay(FString& S,int32 Id)const
{
    const auto& P=Panels[Id].Reel;
    const auto* C=Shows && Id>=2 && Id<=3?&Shows->Channels[Id-2]:nullptr;
    const bool Active=C && C->Selected;
    S+=FString::Printf(TEXT("[%d,%d,%d,%d,%.3f,%d,%.3f,%.3f,%.3f,%.3f"),
        int32(Owner.DeviceOn(Id)),int32(Visible(Id)),int32(Active?C->Run:P.Run),
        Active?0:P.Source,Active?C->T:P.Position,P.Exposure,P.AimX,P.AimY,P.X,P.Y);
    if(C)S+=FString::Printf(TEXT(",%d,%.3f,%d,%d,%d,%d,%d"),Active?1:0,Active?RLShows::Lengths[Id-2]:96.,
        C->Serial,int32(C->Loop),int32(C->Fault),int32(C->Intent),Active?AVFrame(Id):-1);
    S+=TEXT("]");
}
