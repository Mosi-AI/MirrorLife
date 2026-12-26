// At the end of FQilanGrid::Tick, after appliances, accounting and Present.
// Compiled only for local QA. No network command can arm this probe. All
// picking, actual force input and releases use the normal hand parser.
#if !UE_BUILD_SHIPPING
    static const bool PinProbe=FParse::Param(FCommandLine::Get(),TEXT("QPinProbe"))&&
        FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))&&FParse::Param(FCommandLine::Get(),TEXT("unattended"))&&
        FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))&&
        !FParse::Param(FCommandLine::Get(),TEXT("QServiceProbe"))&&
        !FParse::Param(FCommandLine::Get(),TEXT("QClothReach"))&&
        !FCString::Strifind(FCommandLine::Get(),TEXT("URL="));
    if(PinProbe&&Owner.Hands&&Owner.Lens&&Owner.StreamFPS==0)
    {
        struct FPinAddress {const TCHAR* View;int32 Port;};
        static const FPinAddress StationsToVisit[]={
            {TEXT("FeedCoffee"),QSupply::PEspresso},{TEXT("FeedGrinder"),QSupply::PGrinder},
            {TEXT("FeedRice"),QSupply::PRice},{TEXT("FeedWash"),QSupply::PWasher},
            {TEXT("FeedDryer"),QSupply::PDryer},{TEXT("FeedPure"),QSupply::PPure},
            {TEXT("FeedRack"),QSupply::PRack},{TEXT("FeedJade"),QSupply::PJade},
            {TEXT("FeedDesk"),QSupply::PDesk},{TEXT("FeedCold"),QSupply::PCold},
            {TEXT("FeedDock"),QSupply::PDock},{TEXT("FeedMedia"),QSupply::PMedia0},
            {TEXT("FeedAir"),QSupply::PAir},{TEXT("FeedWine"),QSupply::PWine},
            {TEXT("FeedDish"),QSupply::PDish},{TEXT("FeedOskar"),QSupply::POskar},
            {TEXT("FeedNural"),QSupply::PNural},{TEXT("FeedVent"),QSupply::PVent},
            {TEXT("FeedStride"),QSupply::PStride},{TEXT("FeedRally"),QSupply::PRally},
            {TEXT("FeedRead"),QSupply::PRead},{TEXT("FeedPleat"),QSupply::PPleat},
            {TEXT("FeedNook"),QSupply::PNook},{TEXT("FeedKtv"),QSupply::PKtvLamp}
        };
        enum class EPinPass { Arrive, Aim, ShortPull, Out, Skew, Cancel, Recoil, In, Check, Isolated, Powered };
        struct FPinRow
        {
            EPinPass Pass=EPinPass::Arrive;
            int32 Station=-1,Part=-1,Cord=-1,Blade=-1,Cap=-1;
            int32 X=0,Y=0,Clicks=0,Frames=0,Steps=0,Dynamic=0,Lost=0,Made=0;
            int32 PEOut=0,PEIn=0,BeforeBreak=0,BeforeMake=0,OutMask=0,InMask=0;
            bool Prior=true;
            double MaxGap=0.,MaxSlack=0.,MaxForce=0.,PullN=0.,PushN=0.;
            double ShortN=0.,ClipN=0.,BaseW=0.,ReturnW=0.,PrevX=0.,Ms=0.;
            void Next(EPinPass P){Pass=P;Steps=0;Ms=0.;}
        };
        static FPinRow Trial;
        static int32 PinWarm=12,PinCursor=0,PinPassed=0,PinFailed=0,PinHard=0,PinOff=0;
        constexpr int32 PinCount=int32(UE_ARRAY_COUNT(StationsToVisit));
        if(PinWarm-->0)return;
        if(PinCursor==PinCount)
        {
            ++PinCursor;
            int32 Changed=0;
            for(int32 I=0;I<QSupply::Ports;++I)if(!Leads[I].Installed)
            {
                ++PinHard;
                if(!M.In(I))++Changed;
            }
            const bool All=PinPassed==PinCount&&PinFailed==0&&PinHard==15&&!Changed&&PinOff==1;
            UE_LOG(LogTemp,Display,TEXT("QILAN_PIN_END attempted=%d pass=%d failed=%d hard=%d changed=%d isolated=%d ok=%d"),
                PinCount,PinPassed,PinFailed,PinHard,Changed,PinOff,int32(All));
            if(All)FPlatformMisc::RequestExit(false);else FPlatformMisc::RequestExitWithStatus(false,3);
            return;
        }
        if(PinCursor>PinCount)return;
        auto& Hand=*Owner.Hands;
        const auto& Addr=StationsToVisit[PinCursor];
        const int32 Port=Addr.Port;
        const FString ID=ANSI_TO_TCHAR(QSupply::PortName[Port]);
        const auto& L=Leads[Port];
        auto Fail=[&](const TCHAR* Why)
        {
            UE_LOG(LogTemp,Error,TEXT("QILAN_PIN_FAIL id=%s view=%s reason=%s pass=%d frame=%d selected=%d item=%d panel=%d mm=%.3f live=%d grip=%s"),
                *ID,Addr.View,Why,int32(Trial.Pass),Trial.Frames,Hand.Button,Hand.Picked,Hand.Panel,L.X,int32(M.Live(Port)),*GripStatus());
            Hand.Input(TEXT("withdraw"));
            if(Trial.Pass==EPinPass::Isolated)Input(FString::Printf(TEXT("net_b%d_1"),QSupply::Branch[Port]));
            ++PinCursor;++PinFailed;Trial=FPinRow{};
        };
        if(Trial.Pass==EPinPass::Arrive)
        {
            Trial.Station=Owner.Stations.IndexOfByPredicate([&](const auto& V){return V.Name==Addr.View;});
            Trial.Part=Parts.IndexOfByPredicate([&](const auto& P)
            {return P.Touch&&P.Role==EPart::Plug&&P.Terminal.Type==EType::Port&&P.Terminal.Slot==Port;});
            Trial.Cord=Cords.IndexOfByPredicate([&](const auto& C){return C->Control==Trial.Part;});
            Trial.Blade=Shields.IndexOfByPredicate([&](const auto& P){return P.Terminal.Slot==Port&&P.Role==EPart::Shutter;});
            Trial.Cap=Shields.IndexOfByPredicate([&](const auto& P){return P.Terminal.Slot==Port&&P.Role==EPart::Guard;});
            if(Trial.Station<0||Trial.Part<0||Trial.Cord<0||Trial.Blade<0||Trial.Cap<0||!L.Installed)
            {Fail(TEXT("missing_asset"));return;}
            Owner.GoTo(Trial.Station,true);
            const auto& View=Owner.Stations[Trial.Station];
            Owner.Lens->SetFieldOfView(View.Fov);
            if(Owner.Station!=Trial.Station||!Owner.Lens->GetComponentLocation().Equals(View.Eye,1.))
            {Fail(TEXT("camera"));return;}
            Trial.Next(EPinPass::Aim);
            UE_LOG(LogTemp,Display,TEXT("QILAN_PIN_BEGIN id=%s view=%s poles=%d amp=%d aux=%d travel=%.3f dt=%.6f"),
                *ID,Addr.View,L.Poles,L.Amp,L.Aux,L.Total(),Dt);
            return;
        }
        ++Trial.Frames;++Trial.Steps;Trial.Ms+=1000.*Dt;
        if(Trial.Frames>720||Trial.Ms>1550.){Fail(TEXT("timeout"));return;}
        if(Owner.Station!=Trial.Station){Fail(TEXT("station_change"));return;}
        const auto& Jack=Parts[Trial.Part];
        const auto& Cable=*Cords[Trial.Cord];
        const auto& Blade=Shields[Trial.Blade];
        const auto& Cap=Shields[Trial.Cap];
        if(!Jack.Mesh.IsValid()||!Cable.A.IsValid()||!Cable.B.IsValid()||!Cable.Sleeve.IsValid()||
           !Blade.Mesh.IsValid()||!Cap.Mesh.IsValid()||Blade.Move.IsNearlyZero())
        {Fail(TEXT("component"));return;}
        const bool Flexible=!L.Seated()&&!L.Parked();
        const FVector Delta=Jack.Move*L.Travel(L.X)+Jack.Axis*(.1*L.Rise(L.X));
        if(!Jack.Mesh->GetComponentLocation().Equals(Jack.Home.GetLocation()+Delta,.003)||
           !Jack.Center.Equals(Jack.Grip+Delta,.003)||
           !Blade.Mesh->GetComponentLocation().Equals(Blade.Home.GetLocation()+Blade.Move*L.Shutter(),.003)||
           Cap.Mesh->IsVisible()!=L.Guard()||Cable.A->IsVisible()!=L.Seated()||Cable.B->IsVisible()!=L.Parked()||
           Cable.Sleeve->IsVisible()!=Flexible)
        {Fail(TEXT("pose_or_visibility"));return;}
        for(int32 I=0;I<3;++I)
        {
            const auto* Hit=Cable.Contact[I].Get();
            const auto& At=Cable.Body.Parts[I].At;
            if(!Hit||Hit->GetCollisionEnabled()!=ECollisionEnabled::PhysicsOnly||
               Hit->GetCollisionResponseToChannel(ECC_PhysicsBody)!=ECR_Block||
               !Hit->GetComponentLocation().Equals(FVector(At.X,At.Y,At.Z)*.1+Delta,.003))
            {Fail(TEXT("contact_proxy"));return;}
        }
        if(Flexible)
        {
            ++Trial.Dynamic;
            if(Cable.Curve.Num()!=Cable.Plugged.Num()||Cable.Vertices.Num()!=11*Cable.Curve.Num()||
               Cable.Sleeve->GetNumSections()<1){Fail(TEXT("sleeve_mesh"));return;}
            const FVector Origin=Cable.Sleeve->GetComponentLocation();
            const double Gap=10.*FMath::Max(FVector::Distance(Origin+Cable.Curve[0],Cable.Plugged[0]+Delta),
                                              FVector::Distance(Origin+Cable.Curve.Last(),Cable.Plugged.Last()));
            double Want=0.,Have=0.;
            for(int32 I=1;I<Cable.Curve.Num();++I)
            {
                Want+=FMath::Lerp(FVector::Dist(Cable.Plugged[I],Cable.Plugged[I-1]),
                                  FVector::Dist(Cable.Parked[I],Cable.Parked[I-1]),Jack.Slide);
                Have+=FVector::Dist(Cable.Curve[I],Cable.Curve[I-1]);
            }
            const double Slack=FMath::Abs(Have/FMath::Max(Want,.001)-1.);
            if(!FMath::IsFinite(Gap+Slack)||Gap>.04||Slack>.008){Fail(TEXT("sleeve_length"));return;}
            Trial.MaxGap=FMath::Max(Trial.MaxGap,Gap);Trial.MaxSlack=FMath::Max(Trial.MaxSlack,Slack);
        }
        const bool Isolated=Trial.Pass==EPinPass::Isolated;
        const bool Live=M.Live(Port);
        if(L.Connected!=M.In(Port)||Live!=(L.Connected&&!Isolated)||
           (!Live&&M.Watts[Port]>.001)||(L.Connected&&(!L.LN()||L.PE()==0))||
           (L.Seated()&&!L.Connected)||(!L.Connected&&M.Fault(Port)!=QSupply::SupplyMissing)||
           (Isolated&&M.Upstream(Port)!=QSupply::BranchOpen)||(!Isolated&&M.Upstream(Port)!=0))
        {Fail(TEXT("power_chain"));return;}
        if(L.PE()==0&&L.LN()){Fail(TEXT("earth_order"));return;}
        if(Trial.Prior!=L.Connected)
        {
            if(L.Connected)++Trial.Made;else ++Trial.Lost;
            Trial.Prior=L.Connected;
            if((L.Connected&&(!L.Seated()||Trial.Pass!=EPinPass::In))||
               (!L.Connected&&(L.LN()||Trial.Pass!=EPinPass::Out)))
            {Fail(TEXT("contact_edge"));return;}
            UE_LOG(LogTemp,Display,TEXT("QILAN_PIN_EDGE id=%s make=%d mm=%.3f pe=%d ln=%d seat=%d watts=%.2f live=%d"),
                *ID,int32(L.Connected),L.X,L.PE(),int32(L.LN()),int32(L.Seated()),M.Watts[Port],int32(Live));
        }
        if(L.Blocked==QPin::Lead::Obstacle){Fail(TEXT("obstruction"));return;}
        // Derive the pick ray from the real lens. Only cast alternate rays
        // within a small neighbourhood of a partly occluded contact.
        auto PickAtJack=[&]()->bool
        {
            const auto Camera=Owner.Lens->GetComponentTransform();
            const FVector Q=Camera.InverseTransformPositionNoScale(Jack.Center);
            const double F=Q.X*FMath::Tan(FMath::DegreesToRadians(double(Owner.Lens->FieldOfView)*.5));
            if(F<=.00001||Hand.Holding>=0||Captured()>=0)return false;
            const auto* Client=Owner.GetWorld()->GetGameViewport();
            const auto Size=Client&&Client->Viewport?Client->Viewport->GetSizeXY():FIntPoint(16,9);
            const double Aspect=Size.X>0&&Size.Y>0?double(Size.Y)/double(Size.X):9./16.;
            const int32 U=FMath::RoundToInt(500.+500.*Q.Y/F),V=FMath::RoundToInt(500.-500.*Q.Z/(F*Aspect));
            static constexpr int32 Offsets[][2]={{0,0},{-12,0},{12,0},{0,-19},{0,19},{-24,-20},{24,-20},
                {-24,20},{24,20},{-40,-32},{40,-32},{-40,32},{40,32},{0,-46},{0,46}};
            for(int32 I=0;I<int32(UE_ARRAY_COUNT(Offsets));++I)
            {
                const int32 X=U+Offsets[I][0],Y=V+Offsets[I][1];
                if(X<0||X>910||Y<265||Y>735)continue;
                if(!Hand.Input(FString::Printf(TEXT("hand_%d_%d"),X,Y)))return false;
                if(Hand.Button!=First+Trial.Part)continue;
                if(!Hand.Input(FString::Printf(TEXT("pick_%d_%d"),X,Y)))return false;
                if(Captured()!=First+Trial.Part||!L.Held||GripSlot!=Port)return false;
                Trial.X=X;Trial.Y=Y;++Trial.Clicks;
                UE_LOG(LogTemp,Display,TEXT("QILAN_PIN_RAY id=%s n=%d park=%d xy=%d,%d fallback=%d got=%d target=%d"),
                    *ID,Trial.Clicks,int32(L.Parked()),X,Y,I,Hand.Button,First+Trial.Part);
                return true;
            }
            return false;
        };
        auto DragPin=[&](int32 X,int32 Y)
        {
            return Hand.Input(FString::Printf(TEXT("hand_%d_%d"),Trial.X+X,Trial.Y+Y))&&
                L.Held&&Captured()==First+Trial.Part&&GripSlot==Port;
        };
        auto DropPin=[&](bool Accept)
        {
            return Hand.Input(Accept?TEXT("drop"):TEXT("withdraw"))&&!L.Held&&Captured()<0;
        };
        auto SamplePin=[&](const TCHAR* Stage)
        {
            UE_LOG(LogTemp,Display,TEXT("QILAN_PIN_SAMPLE id=%s stage=%s t=%.3f grip=%s"),*ID,Stage,Trial.Ms,*GripStatus());
        };
        if(Trial.Pass==EPinPass::Aim)
        {
            if(Trial.Steps<2)return;
            Trial.BaseW=M.Watts[Port];
            if(!L.Seated()||!PickAtJack()||!DragPin(0,28)){Fail(TEXT("ray_seated"));return;}
            Trial.Next(EPinPass::ShortPull);return;
        }
        if(Trial.Pass==EPinPass::ShortPull)
        {
            if(Trial.Steps<3)return;
            SamplePin(TEXT("preload"));Trial.ShortN=L.Force;
            if(!(L.Held&&L.Manual&&L.Blocked==QPin::Lead::Short&&L.Force>0.&&L.Force<L.Threshold&&L.Seated()&&Live))
            {Fail(TEXT("static_friction"));return;}
            if(!DropPin(true)||L.Moving()||!L.Seated()||!PickAtJack()||!DragPin(0,38))
            {Fail(TEXT("release_short"));return;}
            Trial.Next(EPinPass::Out);return;
        }
        if(Trial.Pass==EPinPass::Out||Trial.Pass==EPinPass::In)
        {
            const bool Push=Trial.Pass==EPinPass::In;
            if(!L.Held||!L.Manual||L.Direction!=(Push?-1:1)||Captured()!=First+Trial.Part||GripSlot!=Port)
            {Fail(TEXT("lost_capture"));return;}
            if(!FMath::IsFinite(L.Force+L.Peak)||L.Force>L.MaxHandN()+.001||L.Peak>L.MaxHandN()+.001)
            {Fail(TEXT("force_limit"));return;}
            const double Travel=Push?L.Total()-L.X:L.X;
            const int32 Region=Travel<=0.?1:Travel<QPin::Lead::Stroke?2:Travel<=QPin::Lead::Stroke+L.SpanMM?4:Travel<L.Total()?8:16;
            int32& Mask=Push?Trial.InMask:Trial.OutMask;
            if(!(Mask&Region))
            {
                Mask|=Region;
                SamplePin(Push?TEXT("push"):TEXT("pull"));
            }
            if(Travel<Trial.PrevX-.12||Travel-Trial.PrevX>305.*Dt+.1){Fail(TEXT("motion_step"));return;}
            Trial.PrevX=Travel;
            if(L.PE()==1&&!L.LN())
            {
                int32& Count=Push?Trial.PEIn:Trial.PEOut;
                if(!Count)SamplePin(Push?TEXT("earth_first"):TEXT("earth_last"));
                ++Count;
            }
            if(!Push&&L.X>0.&&L.LN()&&Live)++Trial.BeforeBreak;
            if(Push&&!L.Seated()&&L.LN()&&!Live)++Trial.BeforeMake;
            Trial.MaxForce=FMath::Max(Trial.MaxForce,L.Force);
            if(Trial.Steps==2)
            {
                if(Travel!=0.||!(L.Force>0.&&L.Force<L.Threshold)){Fail(TEXT("early_release"));return;}
                if(Push)Trial.ClipN=L.Force;
            }
            if(Trial.Steps>=3&&Trial.Ms<590.)
            {
                const double Begin=Push?16.:38.;
                const int32 Y=FMath::Clamp(FMath::RoundToInt(Begin+(Trial.Ms-16.)*(260.-Begin)/530.),16,260);
                if(!DragPin(0,Push?-Y:Y)){Fail(TEXT("hand"));return;}
            }
            if(Trial.Steps<3||Travel<L.Total())return;
            if(Mask!=31||L.Peak<=0.){Fail(TEXT("missing_phase"));return;}
            if(Push)Trial.PushN=L.Peak;else Trial.PullN=L.Peak;
            if(!DropPin(true)||L.Moving()||L.Connected!=Push){Fail(TEXT("release_end"));return;}
            Trial.PrevX=0.;
            if(Push)
            {
                Trial.Next(EPinPass::Check);
            }
            else
            {
                if(!PickAtJack()||!DragPin(82,-260)){Fail(TEXT("ray_parked"));return;}
                Trial.Next(EPinPass::Skew);
            }
            return;
        }
        if(Trial.Pass==EPinPass::Skew)
        {
            if(Trial.Steps<3)return;
            SamplePin(TEXT("offset"));
            if(!L.Held||!L.Parked()||L.Blocked!=QPin::Lead::Skew||L.Offset<=2.4||!DropPin(true)||L.Moving())
            {Fail(TEXT("alignment"));return;}
            if(!PickAtJack()||!DragPin(0,-116)){Fail(TEXT("ray_partial"));return;}
            Trial.Next(EPinPass::Cancel);return;
        }
        if(Trial.Pass==EPinPass::Cancel)
        {
            if(Trial.Ms<85.)return;
            SamplePin(TEXT("partial"));
            if(!L.Held||L.Total()-L.X<3.||L.LN()||!DropPin(false)||L.Blocked!=QPin::Lead::Cancelled||!L.Returning)
            {Fail(TEXT("cancel"));return;}
            Trial.Next(EPinPass::Recoil);return;
        }
        if(Trial.Pass==EPinPass::Recoil)
        {
            if(Live||L.Held){Fail(TEXT("rebound_live"));return;}
            if(L.Moving())return;
            SamplePin(TEXT("return"));
            if(!L.Parked()||!PickAtJack()||!DragPin(0,-16)){Fail(TEXT("ray_reinsert"));return;}
            Trial.Next(EPinPass::In);return;
        }
        if(Trial.Pass==EPinPass::Check)
        {
            if(Trial.Steps<3)return;
            Trial.ReturnW=M.Watts[Port];
            if(!L.Seated()||L.Moving()||Captured()>=0||!Live||Trial.Lost!=1||Trial.Made!=1||Trial.Clicks!=5||
               !Trial.BeforeBreak||!Trial.BeforeMake||!Trial.Dynamic||
               (L.Poles==3?(!Trial.PEIn||!Trial.PEOut):(Trial.PEIn>0||Trial.PEOut>0)))
            {Fail(TEXT("final_order"));return;}
            if(PinCursor==0)
            {
                if(!Input(FString::Printf(TEXT("net_b%d_0"),QSupply::Branch[Port])))
                {Fail(TEXT("isolate_command"));return;}
                Trial.Next(EPinPass::Isolated);return;
            }
        }
        else if(Trial.Pass==EPinPass::Isolated)
        {
            if(Trial.Steps<3)return;
            if(!L.Seated()||Live||!M.In(Port)||M.Watts[Port]!=0.)
            {Fail(TEXT("isolated_load"));return;}
            SamplePin(TEXT("isolated"));
            if(!Input(FString::Printf(TEXT("net_b%d_1"),QSupply::Branch[Port])))
            {Fail(TEXT("restore_command"));return;}
            Trial.Next(EPinPass::Powered);return;
        }
        else if(Trial.Pass==EPinPass::Powered)
        {
            if(Trial.Steps<3)return;
            if(!Live||!L.Seated()||!M.In(Port)){Fail(TEXT("power_restore"));return;}
            ++PinOff;
        }
        else {Fail(TEXT("unknown_pass"));return;}
        UE_LOG(LogTemp,Display,TEXT("QILAN_PIN_PASS id=%s view=%s rays=%d frames=%d dynamic=%d beforeBreak=%d beforeMake=%d peOut=%d peIn=%d lost=%d made=%d preload=%.3f clip=%.3f pull=%.3f push=%.3f peak=%.3f maxGapMM=%.5f maxSlack=%.6f baseW=%.3f returnW=%.3f"),
            *ID,Addr.View,Trial.Clicks,Trial.Frames,Trial.Dynamic,Trial.BeforeBreak,Trial.BeforeMake,Trial.PEOut,Trial.PEIn,
            Trial.Lost,Trial.Made,Trial.ShortN,Trial.ClipN,Trial.PullN,Trial.PushN,Trial.MaxForce,
            Trial.MaxGap,Trial.MaxSlack,Trial.BaseW,Trial.ReturnW);
        Hand.Input(TEXT("end"));
        ++PinCursor;++PinPassed;Trial=FPinRow{};
    }
#endif
