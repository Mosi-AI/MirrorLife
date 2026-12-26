    QResidence::FLease Lease;
    QResidence::FAudio PCM;
    double Detached=0., FadeSince=0.;
    bool SavedCursor=false;
    void Mix(bool Streaming,uint32 CameraJack){
        if(!Link.page)return;
        auto* S=Link.page->words;
        // Output selection is independent of the machine's preferred display.
        const uint32 Selected=Focus?Focus:CameraJack;
        const uint32 Audible=(Streaming && Active && Sound && Lease.AudioReady && (Visible&Selected))?Selected:0;
        if(S[28]!=Audible){PCM.Clear();S[31]=S[30];S[28]=Audible;}
        if(!Audible){S[31]=S[30];return;}
        for(int32 I=0;I<QRoom::Slots && S[31]!=S[30];++I){
            float Block[QRoom::Samples];
            if(Link.Audio(Block,Audible)){PCM.Append(Block);++Played;}
        }
    }
    bool Attach(){
        if(!Lease.Valid() || Bound!=3 || !Link.Open(*Lease.Key()))return false;
        if(!Link.AliveNow() || !Link.Mux() || uint32(Link.DpWidth)!=Lease.State[13] ||
           Link.source!=Lease.State[11])return false;
        for(int32 Jack=1;Jack<=2;++Jack){
            auto& Face=Screens[Jack];
            if(Jack==2 && !(Lease.Session&1))continue;
            if(!Face.Create(Jack,Master.Get(),Face.Original.Get(),Face.Body.Get(),Face.Slot,Link.DpWidth))return false;
        }
        Lease.AudioReady=Lease.State[12]==1;
        Dock.PreviousOutputs=7;
        const uint32 M=(Lease.Session&1)?Dock.Rack.PC(Ports.Rack.Contacts())&3u:0u;
        const uint32 Out=Link.Expected(M);
        const uint32 Select=(Lease.Session==6 || (Preferred==1 && (Out&1)))?1:(Out&2)?2:Out;
        Active=Route(M,0,Select);
        Ports.DesiredJack=Select;
        if(Active)Lease.Phase=2;
        return Active;
    }
    void Shutdown(uint32 Error=0){
        ReleaseKeys();
        Active=Sound=MustRelease=false;
        Seen=Visible=0;WaitingSince=0.;FadeSince=0.;PCM.Clear();
        if(Link.page)Link.page->words[28]=0;
        for(auto& Face:Screens)Face.Restore();
        Lease.Stopping=FPlatformTime::Seconds();
        Lease.Signal();
        Link.Close();
        Lease.Session=0;
        Lease.AudioReady=false;Lease.Fault=Error;
        Lease.Phase=Lease.State?4:Error?3:0;
        UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK release fault=%u"),Error);
    }
    void Select(uint32 Desired,double Now){
        Lease.CheckIn=Now;Detached=0.;
        if(Desired && Lease.Session==Desired && (Lease.Phase==1 || Lease.Phase==2))return;
        if(Lease.Phase!=4)Shutdown();
        Lease.Pending=Desired;
        if(!Desired)Lease.Fault=0;
    }
    void Poll(double Now,bool Here,bool Connected,bool Streaming){
        if(Now-Lease.Issued>84. && (Lease.Chunks.IsEmpty() || Now-Lease.Began>6.))Lease.Refresh(Now);
        if(Lease.Phase==4){
            if(Lease.Worker.IsValid() && FPlatformProcess::IsProcRunning(Lease.Worker)){
                if(Lease.Stopping>0. && Now-Lease.Stopping>90.){
                    Lease.Stopping=0.;
                    UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK waiting for isolated device shutdown"));
                }
                return;
            }
            Lease.Drop();Lease.Closed=Now;
            Lease.Phase=Lease.Fault?3u:0u;
        }
        if(!Connected || (Streaming && Now-Lease.CheckIn>7.5)){
            Lease.Pending=0;
            if(Lease.Session)Shutdown();
            return;
        }
        if(Here)Detached=0.;
        else{
            Lease.Pending=0;
            if(!Detached)Detached=Now;
            if(Lease.Session && ((Streaming && (Lease.Session&1)) || Now-Detached>4.)){Shutdown();return;}
        }
        if(Lease.Pending && !Lease.Session && Now-Lease.Closed>.75){
            if(!Lease.Launch(Lease.Pending,Now,Streaming)){
                Lease.Pending=0;if(!Lease.Fault)Lease.Fault=1;Lease.Phase=3;return;
            }
            UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK opening profile=%s"),QResidence::Label(Lease.Session));
        }
        if(!Lease.State || !Lease.Session)return;
        const bool On=(Lease.Session&Lease.Power&3u)!=0;
        if(On)Lease.WithoutPower=0.;
        else if(!Lease.WithoutPower)Lease.WithoutPower=Now;
        else if(Now-Lease.WithoutPower>2.){Shutdown();return;}
        Lease.State[3]=QResidence::FLease::Tick();
        const uint32 Phase=Lease.Poll();
        if(Phase==3){
            const uint32 Fault=Lease.State[6];
            Shutdown(Fault>0 && Fault<=8?Fault:1);return;
        }
        if(Phase==5 || Phase==4 || (Now-Lease.Launched>((Lease.Session&6)?540.:70.) && Phase!=2) ||
           (Now-Lease.Launched>15. && uint32(QResidence::FLease::Tick()-Lease.State[7])>12500u)){
            Shutdown(Active?4:1);return;
        }
        if(Phase!=2)return;
        if(!Active && !Attach()){Shutdown(4);return;}
        Link.Pulse();
        if(!Link.AliveNow()){Shutdown(4);return;}
        if(MustRelease)ReleaseKeys();
        Contacts();
        if(Link.page->words[23]==Link.gen){
            const uint32 Pending=Link.Mux()?Link.page->words[37]&3u:0u;
            Seen&=Link.Actual()|Pending;
        }
        Frame(Now);
    }
