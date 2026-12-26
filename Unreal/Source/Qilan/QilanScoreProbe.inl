// Test only an isolated, offline packaged instance. No browser or console command
// reaches this path; no process, file, service, desktop or audio output is touched.
#if !UE_BUILD_SHIPPING
#include "QilanScoreScaleObserve.h"
#include "Components/SphereComponent.h"
#include "PhysicsEngine/PhysicsSettings.h"
bool FQilanScore::Probe()
{
    static const bool Requested=FParse::Param(FCommandLine::Get(),TEXT("QScoreProbe"))&&
        FParse::Param(FCommandLine::Get(),TEXT("NullRHI"))&&FParse::Param(FCommandLine::Get(),TEXT("Unattended"))&&
        FParse::Param(FCommandLine::Get(),TEXT("NoSound"))&&!FCString::Strifind(FCommandLine::Get(),TEXT("PixelStreamingURL="));
    if(!Requested)return false;
    static int Frame=-12,Errors=0,Points=0,Acts=0,Bends=0,ViewsTested=0;
    ++Frame;
    if(Frame<0)return false;
    auto Expect=[](bool Ok,const TCHAR* Kind,int Id,int Slot)
    {
        ++Acts;
        if(!Ok)
        {
            UE_LOG(LogTemp,Error,TEXT("QILAN_RECITAL_FAIL test=%s id=%d slot=%d"),Kind,Id,Slot);
            ++Errors;
        }
    };
    // UE 5.9 FPhysInterface_Chaos::Sweep_Geom uses BuildOverlapAll().
    // It returns a hit but intentionally does not flag it as blocking.
    // Test the component's actual physical collision channel separately.
    auto PhysicalFace=[](const UPrimitiveComponent* Body,const FHitResult& H)
    {
        return Body&&Body->IsPhysicsStateCreated()&&Body->GetCollisionEnabled()==ECollisionEnabled::QueryAndPhysics&&
            Body->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block&&
            H.Time>0.f&&H.Time<1.f&&!H.bStartPenetrating&&!H.ImpactPoint.ContainsNaN()&&
            H.ImpactNormal.IsNormalized();
    };
    if(Frame==0)
    {
        // Sweep a finite fingertip, mallet or small pick against the actual
        // Chaos convexes in their starting poses. Exclude the wider UI targets.
        auto Point=[](QScore::V3 V){return FVector(V.x,V.y,V.z)*100.;};
        // Check both loaded endpoints and the analytical tension model.
        // This measures the pitch table and the reversible small-deflection
        // approximation. The sound pressure of the real instrument is separate.
        int StringsChecked=0,StopsChecked=0,KeyTorques=0;
        for(const auto& R:Targets)
        {
            const auto* Spec=QScore::Scale::Reference(R.id,R.slot);
            if(!Spec)continue;
            const auto P=QMusic::ToMetres(.01*FMath::Lerp(Point(R.start),Point(R.end),.5));
            const auto At=QScore::Scale::ObservePoint(R,0,P);
            Expect(At.Valid()&&FMath::Abs(At.Fraction-.5)<1.e-6,TEXT("measuredWire"),R.id,R.slot);
            const auto Pull=QScore::Scale::Displace(At.Point,.0005);
            const auto Check=QScore::Scale::ForForceN(At.Point,Pull.HoldN);
            Expect(Pull.HoldN>.1&&Pull.HoldN<.55&&FMath::Abs(Check.TravelM-.0005)<1.e-8,TEXT("pluckForce"),R.id,R.slot);
            for(int C=0;C<=Spec->TopCents;C+=R.id==QScore::Violin?1:100)
            {
                const auto Span=QScore::Scale::Note(R.id,R.slot,C);
                const double Hz=QScore::Hertz(QScore::OpenNote(R.id,R.slot)+.01*C);
                Expect(Span.Valid()&&FMath::Abs(Span.Hz-Hz)<Hz*.000001,TEXT("lengthPitch"),R.id,R.slot);
                ++StopsChecked;
            }
            ++StringsChecked;
        }
        for(const auto& Pair:Contacts)
        {
            const auto& P=Pair.Value;
            const auto& M=Members[P.Index];
            if(M.Desk!=0||M.Slot>=QScore::Soft)continue;
            const double Arm=P.Threshold/(.001*QScore::KeyBed::DownG(M.Slot)*QScore::KeyBed::Gravity);
            Expect(Arm>9.&&Arm<30.,TEXT("keyArm"),0,M.Slot);
            ++KeyTorques;
        }
        Expect(KeyTorques==88&&StringsChecked==14&&StopsChecked==9826,TEXT("scaleSize"),KeyTorques,StopsChecked);
        UE_LOG(LogTemp,Display,TEXT("QILAN_LENGTHS keys=%d strings=%d notes=%d"),KeyTorques,StringsChecked,StopsChecked);
        // Two convex members per electric string. A transverse load may
        // excite the string. The same impulse along its axis must not.
        int WireMembers=0,NormalUsed=0,AxisQuiet=0;
        double LargestErrorUm=0.;
        for(const auto& Pair:Contacts)
        {
            const auto& W=Pair.Value;
            const auto& PartMesh=Members[W.Index];
            if(!QScore::Amplified(PartMesh.Desk))continue;
            ++WireMembers;
            const auto* Mate=W.Mate?Contacts.Find(W.Mate):nullptr;
            const bool Couple=Mate&&Mate->Mate==W.Keybed&&Mate->StringTarget==W.StringTarget&&
                Targets.IsValidIndex(W.StringTarget)&&W.WireRadiusM>W.WireEndM&&W.WireEndM>=0.;
            Expect(Couple,TEXT("wirePair"),PartMesh.Desk,PartMesh.Slot);
            if(!Couple)continue;
            const auto& R=Targets[W.StringTarget];
            const FVector A=Point(R.start),B=Point(R.end),Axis=(B-A).GetSafeNormal();
            const FVector Normal=FVector::CrossProduct(Axis,FMath::Abs(Axis.Z)<.9?FVector::UpVector:FVector::ForwardVector).GetSafeNormal();
            const double Near=FVector::DistSquared(PartMesh.Rest.GetLocation(),A)<FVector::DistSquared(PartMesh.Rest.GetLocation(),B)?.24:.76;
            const FVector HitCenter=FMath::Lerp(A,B,Near);
            FHitResult WireHit;
            const bool Reached=W.Keybed->SweepComponent(WireHit,HitCenter+Normal*1.2,HitCenter-Normal*1.2,
                FQuat::Identity,FCollisionShape::MakeSphere(.085f),false);
            Expect(Reached&&PhysicalFace(W.Keybed,WireHit),TEXT("wireSurface"),R.id,R.slot);
            if(!Reached)continue;
            const FVector RestHit=PartMesh.Rest.TransformPosition(W.Keybed->GetComponentTransform().InverseTransformPosition(WireHit.ImpactPoint));
            const auto P=QMusic::ToMetres(RestHit*.01);
            const auto Surface=QScore::Scale::ObservePoint(R,0,P);
            const double Error=(Surface.AxisGapM-W.WireRadiusM)*1.e6;
            LargestErrorUm=FMath::Max(LargestErrorUm,Error);
            auto Invoke=[&](const FVector& Direction)
            {
                return QScore::Pluck::Resolve(&R,P,QMusic::ToMetres(.031*Direction),
                    .031,.050,W.Work,PartMesh.Angle,W.WireRadiusM,0,W.WireEndM);
            };
            const auto Across=Invoke(Normal),Along=Invoke(Axis);
            const bool NormalOK=Across.Attack.V>0&&Across.Motion.Peak>0.&&Across.Motion.Peak<=1.&&
                Across.AvailableJ>0.&&Across.Motion.WorkJ<=Across.AvailableJ*1.0000001;
            UE_LOG(LogTemp,Display,TEXT("QILAN_PLUCK_LOAD id=%d slot=%d fraction=%.5f excess_um=%.4f depth_mm=%.6f stored_uj=%.6f projected=%.7f velocity=%d axial=%d"),
                R.id,R.slot,Surface.Fraction,Error,Across.Motion.PeakM*1000.,Across.Motion.WorkJ*1.e6,Across.Motion.Peak,Across.Attack.V,Along.Attack.V);
            Expect(NormalOK,TEXT("wireTransverse"),R.id,R.slot);
            Expect(Along.Attack.V==0,TEXT("wireAxial"),R.id,R.slot);
            NormalUsed+=int(NormalOK);AxisQuiet+=int(!Along.Attack.V);
        }
        Expect(WireMembers==20,TEXT("wireTotal"),WireMembers,0);
        Expect(LargestErrorUm<1.,TEXT("wireBounds"),WireMembers,0);
        UE_LOG(LogTemp,Display,TEXT("QILAN_PLUCK_QA members=%d transverse=%d axialQuiet=%d outside_um=%.6f"),WireMembers,NormalUsed,AxisQuiet,LargestErrorUm);
        int Measured=0,Planes=0;
        for(const auto& Pair:Contacts)
        {
            const auto& M=Members[Pair.Value.Index];
            if(M.Desk!=QScore::Piano||M.Slot>=QScore::Soft)continue;
            const auto* Boxes=Pair.Key->GetBodySetup();
            const int Num=Boxes?Boxes->AggGeom.BoxElems.Num():0;
            Expect((Num==2||Num==3)&&Pair.Key->IsA<UQilanScoreCap>(),TEXT("planarKey"),M.Desk,M.Slot);
            Planes+=Num;++Measured;
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_KEYCAPS keys=%d seats=%d"),Measured,Planes);
        Expect(Planes==228&&Measured==88,TEXT("caps"),Measured,Planes);
        int Tried=0,Found=0;
        auto Inspect=[&](const QScore::Region& T,FVector Aim,FVector N,double Radius,bool Left)
        {
            N.Normalize();
            ++Tried;
            FHitResult Hit;
            const auto Sphere=FCollisionShape::MakeSphere(float(Radius));
            bool Any=false;
            for(auto& It:Contacts)
            {
                const auto& M=Members[It.Value.Index];
                if(M.Desk!=T.id||M.Slot!=T.slot||M.IsBend!=Left)continue;
                if(It.Key->SweepComponent(Hit,Aim+N*5.,Aim-N*4.,FQuat::Identity,Sphere,false))
                {
                    if(PhysicalFace(It.Key,Hit)){Any=true;break;}
                }
            }
            if(Any)++Found;
            else UE_LOG(LogTemp,Warning,TEXT("QILAN_SURFACE_MISS id=%d slot=%d left=%d x=%.3f y=%.3f z=%.3f"),T.id,T.slot,int(Left),Aim.X,Aim.Y,Aim.Z);
            Expect(Any,TEXT("physicalSurface"),T.id,T.slot);
        };
        bool Kick=false;
        for(const auto& T:Targets)
        {
            if(T.role==QScore::Role::String)
            {
                for(double Spot:{.24,.76})
                {
                    Inspect(T,FMath::Lerp(Point(T.start),Point(T.end),Spot),FVector::UpVector,.14,false);
                    if(T.hasLeft)Inspect(T,FMath::Lerp(Point(T.start),Point(T.left),Spot),FVector::UpVector,.14,true);
                }
            }
            else if(T.role==QScore::Role::Key||T.role==QScore::Role::Bar||
                    (T.role==QScore::Role::Drum&&T.slot>=1&&T.slot<=4)||
                    (T.role==QScore::Role::Kick&&!Kick))
            {
                if(T.role==QScore::Role::Kick)Kick=true;
                Inspect(T,Point(T.center),Point(T.normal),T.role==QScore::Role::Key?.41:.61,false);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_CONTACT_FIT total=%d ok=%d"),Tried,Found);
    }
    if(Frame<QScore::Desks)
    {
        const int Id=Frame;
        const int Index=Owner.Stations.IndexOfByPredicate([&](const auto& V){return V.Name==Marks[Id];});
        if(Index<0){Expect(false,TEXT("mark"),Id,-1);return true;}
        Owner.GoTo(Index,true);
        const auto Act=[&](FString V){return Owner.UseCommand(TEXT("music_")+V);};
        Expect(Act(FString::Printf(TEXT("v%d_0"),Id))&&Playing()&&Desk==Id,TEXT("enter"),Id,-1);
        for(int K=0;K<Views[Id].Num();++K)
        {
            Expect(Act(FString::Printf(TEXT("v%d_%d"),Id,K)),TEXT("lens"),Id,K);
            Expect(Owner.GetActorLocation().Equals(Views[Id][K].Eye,.001),TEXT("lensLocation"),Id,K);
            ++ViewsTested;
        }
        Act(FString::Printf(TEXT("v%d_0"),Id));
        const auto& V=Views[Id][0];
        const auto Rot=V.Aim.Quaternion();
        const double Half=FMath::Tan(.5*FMath::DegreesToRadians(V.Fov));
        for(int K=0;K<QScore::Keys[Id];++K)
        {
            for(int Side=0;Side<(Id==QScore::Zither?2:1);++Side)
            {
                bool Found=false;
                for(const auto& Target:Targets)
                {
                    if(Target.id!=Id||Target.slot!=K)continue;
                    auto To=[](QScore::V3 P){return FVector(P.x,P.y,P.z)*100.;};
                    const auto Aim=Target.role==QScore::Role::String?
                        FMath::Lerp(To(Target.start),To(Side?Target.left:Target.end),Side?.52:.837):To(Target.center);
                    const auto Delta=Rot.UnrotateVector(Aim-V.Eye);
                    if(Delta.X<=0.)continue;
                    const int X=FMath::RoundToInt(5000.*(1.+Delta.Y/(Delta.X*Half)));
                    const int Y=FMath::RoundToInt(5000.*(1.-Delta.Z/(Delta.X*Half*.5625)));
                    if(!Act(FString::Printf(TEXT("t0_%d_%d_92"),X,Y)))continue;
                    Found=Touch[0].Id==Id&&Touch[0].Slot==K&&Touch[0].Pressing==(Side==1);
                    if(Found)
                    {
                        UE_LOG(LogTemp,Display,TEXT("QILAN_RECITAL_TOUCH id=%d slot=%d left=%d x=%d y=%d pitch=%d cue=%d"),
                            Id,K,Side,X,Y,Concert.PitchCents(Id,K),Concert.Level);
                        ++Points;
                    }
                    Animate(.01);
                    Act(TEXT("r0"));
                    if(Found)break;
                }
                Expect(Found,TEXT("surface"),Id,K);
            }
            const bool Down=Act(FString::Printf(TEXT("n%d_%d_92_0_100"),Id,K));
            Expect(Down&&Concert.Held(Id,K),TEXT("down"),Id,K);
            const int Note=(Id==QScore::Kit&&K==QScore::Hat)?46:QScore::OpenNote(Id,K);
            if(Note>=0)Expect(Concert.Cents==Note*100,TEXT("tuning"),Id,K);
            const int Stops=QScore::RangeCents(Id)/100;
            for(int S=1;S<=Stops;++S)
            {
                const bool Ok=Act(FString::Printf(TEXT("p%d_%d_%d"),Id,K,S*100));
                Expect(Ok&&Concert.Cents==(S+Note)*100,TEXT("shift"),Id,K);
                ++Bends;
            }
            if(Stops)Act(FString::Printf(TEXT("p%d_%d_0"),Id,K));
            Animate(.034);
            Expect(Act(FString::Printf(TEXT("u%d_%d"),Id,K))&&!Concert.Held(Id,K),TEXT("lift"),Id,K);
            Animate(.047);
        }
        if(Id==QScore::Piano)
        {
            Act(TEXT("n0_48_95_0_100"));Act(TEXT("n0_89_124_0_100"));
            Act(TEXT("n0_39_92_0_100"));Act(TEXT("u0_39"));Act(TEXT("u0_48"));
            Expect(Concert.Nodes[0][48].Ringing&&!Concert.Nodes[0][39].Ringing,TEXT("sostenuto"),Id,89);
            Act(TEXT("n0_90_127_0_100"));Act(TEXT("u0_89"));
            Expect(Concert.Nodes[0][48].Ringing,TEXT("sustain"),Id,90);
            Act(TEXT("u0_90"));Expect(!Concert.Nodes[0][48].Ringing,TEXT("release"),Id,90);
            Act(TEXT("n0_88_127_0_100"));Act(TEXT("n0_39_100_0_100"));
            Expect(Concert.Level==72,TEXT("soft"),Id,88);
        }
        if(Id==QScore::Violin)
        {
            const unsigned int Hits=Concert.Count;
            auto* Carrier=Tools.FindByPredicate([](const FHand& Hand){return Hand.Bow;});
            Expect(Carrier!=nullptr,TEXT("manualBow"),Id,-1);
            // Left hand stops C4 on G then E4 on D. Lifting D must place the bow
            // on G again, keeping its original bow force, pitch and gate.
            Expect(Act(TEXT("n3_0_71_500_100"))&&Concert.Cents==6000,TEXT("bowG"),Id,0);
            Animate(.73);
            Expect(Act(TEXT("n3_1_103_200_100"))&&Concert.Cents==6400,TEXT("bowD"),Id,1);
            Animate(.17);
            Expect(Act(TEXT("u3_1"))&&Concert.Held(Id,0)&&!Concert.Held(Id,1)&&
                   Concert.ActiveBow()==0&&Concert.Last==0&&Concert.Level==71&&Concert.Cents==6000,
                   TEXT("bowResume"),Id,0);
            Animate(.17);
            const bool Returns=Carrier&&Carrier->Selected==0&&Carrier->BowLane==0.&&Carrier->BowTouch>.9999&&
                Carrier->Holding&&FMath::Abs(Carrier->Strength-71./127.)<1.e-6;
            Expect(Returns,TEXT("bowContactAgain"),Id,0);
            Expect(Act(TEXT("p3_0_700"))&&Concert.Cents==6200&&Concert.Count==Hits+2&&
                Concert.Nodes[3][0].Ringing&&!Concert.Nodes[3][1].Ringing,TEXT("slurD"),Id,0);
            UE_LOG(LogTemp,Display,TEXT("QILAN_BOW_RETURN lane=%d cents=%d force=%d attacks=%u seated=%d"),
                Concert.ActiveBow(),Concert.Cents,Concert.Level,Concert.Count-Hits,int(Returns));
            Expect(Act(TEXT("u3_0"))&&Concert.ActiveBow()<0&&Carrier&&!Carrier->Holding,TEXT("bowRest"),Id,0);
        }
        if(Id==QScore::Kit)
        {
            // Two neighbouring screen rays cross a proxy boundary inside a
            // single physical crash. Do not jump between velocity layers.
            int L[2]{};
            for(int k=0;k<2;++k)
            {
                Expect(Act(FString::Printf(TEXT("t0_%d_2912_96"),2680+5*k))&&Touch[0].Slot==7&&
                    Concert.Current==Id&&Concert.Last==7,TEXT("sameCrash"),Id,k);
                L[k]=Concert.Level;
                Act(TEXT("r0"));
            }
            UE_LOG(LogTemp,Display,TEXT("QILAN_CYMBAL_EDGE id=1 slot=7 a=%d b=%d"),L[0],L[1]);
            Expect(L[0]==93&&L[1]==93,TEXT("crashContinuity"),Id,7);
            const unsigned int Hats=Concert.Count;
            Expect(Act(TEXT("h1_80"))&&Concert.Held(1,6)&&Concert.Count==Hats,TEXT("quietPedal"),Id,6);
            Act(TEXT("n1_5_94_0_100"));
            Expect(Concert.Cents==4200&&Concert.Count==Hats+1,TEXT("closedOnly"),Id,5);
            Expect(Act(TEXT("h1_35_1"))&&Act(TEXT("h1_82_1"))&&Act(TEXT("h1_124_1"))&&
                Concert.Count==Hats+4&&Concert.Level==124&&Concert.Cents==4400&&Concert.Held(1,6),TEXT("footChicks"),Id,6);
            Expect(Act(TEXT("h1_0_1"))&&!Concert.Nodes[1][6].Ringing&&Concert.Nodes[1][5].Ringing&&
                Concert.Held(1,6)&&Concert.Held(1,5),TEXT("chickMute"),Id,6);
            Act(TEXT("u1_5"));Act(TEXT("u1_6"));
            Expect(!Input(TEXT("music_h1_74_1"))&&Concert.Count==Hats+4,TEXT("footLift"),Id,6);
            Act(TEXT("n1_5_94_0_100"));Expect(Concert.Cents==4600,TEXT("open"),Id,5);
            Act(TEXT("n1_6_105_0_100"));
            Expect(Concert.Cents==4400&&!Concert.Nodes[1][5].Ringing,TEXT("choke"),Id,6);
            Act(TEXT("n1_5_94_0_100"));Expect(Concert.Cents==4200,TEXT("closed"),Id,5);
        }
        if(QScore::Amplified(Id))
        {
            // Test a real Point action at every fret in the playable view.
            // Project the wire centre; no pick radius can substitute for
            // a fret's width or inflate the bridge-facing boundary.
            int FretTests=0;
            for(const auto& Lane:Targets)
            {
                if(Lane.id!=Id||Lane.role!=QScore::Role::String)continue;
                const int Cap=QScore::RangeCents(Id)/100;
                const auto* ScaleSpec=QScore::Scale::Reference(Id,Lane.slot);
                if(!ScaleSpec){Expect(false,TEXT("fretData"),Id,Lane.slot);continue;}
                const FVector Nut(Lane.start.x*100.,Lane.start.y*100.,Lane.start.z*100.);
                const FVector Tail(Lane.end.x*100.,Lane.end.y*100.,Lane.end.z*100.);
                for(int J=1;J<=Cap;++J)
                {
                    const double Fraction=1.-std::exp2(-double(J)/12.);
                    const auto D=Rot.UnrotateVector(FMath::Lerp(Nut,Tail,Fraction)-V.Eye);
                    const int U=FMath::RoundToInt(5000.*(1.+D.Y/(D.X*Half)));
                    const int W=FMath::RoundToInt(5000.*(1.-D.Z/(D.X*Half*.5625)));
                    const bool OK=Point(0,U,W,78,false);
                    const bool Matches=OK&&Touch[0].Id==Id&&Touch[0].Slot==Lane.slot&&Touch[0].StopCents==J*100;
                    if(!Matches)
                        UE_LOG(LogTemp,Warning,TEXT("QILAN_FRET_MISS id=%d string=%d fret=%d x=%d y=%d read=%d at=%d"),
                            Id,Lane.slot,J,U,W,Touch[0].Slot,Touch[0].StopCents);
                    Expect(Matches,TEXT("fretCrown"),Id,J);
                    Raise(0);++FretTests;
                }
            }
            Expect(FretTests==(Id==QScore::Guitar?132:80),TEXT("frets"),Id,FretTests);
            UE_LOG(LogTemp,Display,TEXT("QILAN_FRET_TEST id=%d total=%d"),Id,FretTests);
            const auto Old=Owner.MEP.Isolated;
            Owner.MEP.Isolated|=QSupply::Bit(7);
            const unsigned int Before=Concert.Count;
            Act(FString::Printf(TEXT("n%d_0_93_0_100"),Id));
            Expect(Concert.Count==Before&&!Concert.Line,TEXT("blackout"),Id,0);
            Owner.MEP.Isolated=Old;
            RefreshLine();Expect(Concert.Count==Before,TEXT("quietRestore"),Id,0);
            Act(FString::Printf(TEXT("n%d_0_93_0_100"),Id));
            Expect(Concert.Count==Before+1,TEXT("restored"),Id,0);
        }
        Act(TEXT("s"));Animate(.11);
        Expect(Concert.Pedals()==0,TEXT("clear"),Id,0);
        Expect(!Input(TEXT("music_n0_999_127_0_100"))&&!Input(TEXT("music_t0_10001_0_127"))&&
            !Input(TEXT("music_n9_9_127_0_100"))&&!Input(TEXT("music_v7_0"))&&!Input(TEXT("music_p1_2_7__")),TEXT("bounds"),Id,0);
        Expect(Act(TEXT("q"))&&!Playing(),TEXT("leave"),Id,0);
        return true;
    }
    if(Frame==QScore::Desks)
    {
        const int HallSeat=Owner.Stations.IndexOfByPredicate([](const auto& V){return V.Name==TEXT("Hearing");});
        if(HallSeat>=0)Owner.GoTo(HallSeat,true);
        Expect(Input(TEXT("music_b"))&&Demonstrating(),TEXT("perform"),-1,0);
        Expect(!Input(TEXT("music_b"))&&!Input(TEXT("music_n0_31_120_0_100")),TEXT("isolate"),-1,0);
        const unsigned int PriorCount=Concert.Count;
        bool Ok=true;
        int StringChanges=0,Prepared=0,EarlyMoves=0,Missed=0,Seated=0,Longest=0;
        int PendingLane=-1,WrittenMs=-1,LastLane=-1;
        auto* TestBow=Tools.FindByPredicate([](const FHand& T){return T.Bow;});
        Expect(TestBow!=nullptr,TEXT("bowCarrier"),3,-1);
        for(int Ms=0;Ms<QProgramme::Length;Ms+=17)
        {
            const int First=IndexInPiece;
            Ok=StepPiece(Ms)&&Ok;
            if(!TestBow||!Ok)continue;
            auto& T=*TestBow;
            for(int j=First;j<IndexInPiece;++j)
            {
                const auto& E=QProgramme::Events[j];
                if(E.Inst!=QScore::Violin||E.Kind!=0)continue;
                if(LastLane>=0&&E.Key!=LastLane)
                {
                    if(PendingLane!=-1)++Missed;
                    ++StringChanges;
                    if(T.BowLane==double(E.Key)&&T.BowTouch==0.)++Prepared;
                    PendingLane=E.Key;WrittenMs=E.Millis;
                }
                LastLane=E.Key;
            }
            const double FromLane=T.BowLane;
            const unsigned int BeforeMotion=Concert.Count;
            Stick(T,Ms?.017:0.);
            Expect(BeforeMotion==Concert.Count,TEXT("bowSilentMotion"),3,Ms);
            if(!T.Holding&&T.BowLane!=FromLane)
            {
                ++EarlyMoves;
                Expect(T.BowTouch==0.,TEXT("bowClear"),3,Ms);
            }
            if(PendingLane>=0&&T.Holding&&T.BowLane==double(PendingLane)&&T.BowTouch>.9999)
            {
                UE_LOG(LogTemp,Display,TEXT("QILAN_BOW_CHANGE slot=%d score_ms=%d full_ms=%d lag=%d"),PendingLane,WrittenMs,Ms,Ms-WrittenMs);
                Longest=FMath::Max(Longest,Ms-WrittenMs);
                PendingLane=-1;++Seated;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_BOW_QA step_ms=17 changes=%d prepared=%d early_steps=%d seated=%d missing=%d lag_ms=%d"),
            StringChanges,Prepared,EarlyMoves,Seated,Missed,Longest);
        Expect(StringChanges==10&&EarlyMoves>=StringChanges&&Seated==StringChanges&&Missed==0&&PendingLane==-1,
            TEXT("bowAllChanges"),3,Seated);
        Expect(Longest<=35,TEXT("bowTimed"),3,Longest);
        Expect(Ok&&StepPiece(QProgramme::Length)&&!Demonstrating()&&!Concert.Pedals(),TEXT("playback"),-1,0);
        Expect(Concert.Count-PriorCount==QProgramme::SoundCount,TEXT("ensemble"),-1,int(Concert.Count-PriorCount));
        Expect(Input(TEXT("music_b"))&&StepPiece(2500)&&Input(TEXT("music_q"))&&!Demonstrating()&&!Concert.Pedals(),TEXT("interrupt"),-1,0);
        UE_LOG(LogTemp,Display,TEXT("QILAN_PIECE steps=%d notes=%d length=%d"),int(UE_ARRAY_COUNT(QProgramme::Events)),QProgramme::SoundCount,QProgramme::Length);
        // Exercise every hammer on the packaged command path. This clock is
        // advanced in the isolated NullRHI probe only. The viewer uses real time.
        {
            const unsigned int BeforeCanon=Concert.Count;
            const bool Began=Input(TEXT("music_c"));
            Expect(Began&&CanonActive&&Demonstrating(),TEXT("canonStart"),0,0);
            Expect(!Input(TEXT("music_c"))&&!Input(TEXT("music_b"))&&!Input(TEXT("music_n0_40_80_0_100")),TEXT("canonExclusive"),0,0);
            int Verified=0,Heard=0,PeakDown=0;
            int NextKey[88]={};
            bool EndsClean=true;
            // Inspect one step before each group of contacts, and after the
            // travel time of every new hammer, including 32nd-note repetitions.
            for(const auto& C:QProgramme::Canon1919)
            {
                if(!Began||!Demonstrating())break;
                if(C.Kind!=0)continue;
                const bool Advanced=StepPiece(C.Millis+45);
                const double Bed=Mechanics.Amount(0,C.Key,false);
                if(Advanced&&Concert.Held(0,C.Key)&&Bed>.996)++Verified;
                ++Heard;
                NextKey[C.Key]=1;
                int Down=0;
                for(int K=0;K<88;++K)Down+=int(Concert.Held(0,K));
                PeakDown=FMath::Max(PeakDown,Down);
            }
            int Played=0;
            for(const auto K:NextKey)Played+=K;
            const int Attacks=int(Concert.Count-BeforeCanon);
            Expect(Attacks==QProgramme::CanonSounds&&Heard==Attacks&&Verified==Attacks,TEXT("canonNotes"),0,Verified);
            Expect(PeakDown==4&&Played==27,TEXT("canonVoices"),0,PeakDown);
            Expect(StepPiece(QProgramme::CanonEnd-1)&&Demonstrating(),TEXT("canonRest"),0,0);
            for(int K=0;K<88;++K)if(Concert.Held(0,K)||FMath::Abs(Mechanics.Amount(0,K,false))>.001)EndsClean=false;
            Expect(EndsClean&&!Concert.Pedals()&&StepPiece(QProgramme::CanonEnd)&&!Demonstrating()&&!CanonActive,TEXT("canonEnd"),0,0);
            Expect(Input(TEXT("music_c"))&&StepPiece(4000)&&Input(TEXT("music_s"))&&!CanonActive&&!Demonstrating()&&!Concert.Pedals(),TEXT("canonStop"),0,0);
            Expect(Input(TEXT("music_b"))&&!CanonActive&&StepPiece(500)&&Input(TEXT("music_q"))&&!Demonstrating(),TEXT("ensembleReturn"),0,0);
            UE_LOG(LogTemp,Display,TEXT("QILAN_CANON steps=%d notes=%d length=%d travel=%d keys=%d simultaneous=%d clean=%d"),
                int(UE_ARRAY_COUNT(QProgramme::Canon1919)),Attacks,QProgramme::CanonEnd,Verified,Played,PeakDown,int(EndsClean));
        }
        // Test real slider state, a passage with one closed leaf, blockage by
        // the observer, and clock continuity across the music suite.
        {
            const int FoyerVisit=Owner.Stations.IndexOfByPredicate([](const auto& V){return V.Name==TEXT("FoyerMusic");});
            const int OuterVisit=Owner.Stations.IndexOfByPredicate([](const auto& V){return V.Name==TEXT("Prelude");});
            Expect(FoyerVisit>=0&&OuterVisit>=0&&Owner.Portals.IsValid(),TEXT("acousticMarks"),0,0);
            int HeardSeats=0,QuietSeats=0;
            if(FoyerVisit>=0&&OuterVisit>=0&&HallSeat>=0&&Owner.Portals.IsValid())
            {
                const bool Ready=Input(TEXT("music_c"))&&StepPiece(700);
                const unsigned int OriginalTake=Take;
                Expect(Ready,TEXT("acousticStart"),0,0);
                int CursorMs=700;
                auto CheckDoor=[&](int Visit,int Zone,bool FirstOpen,bool SecondOpen,bool Hear)
                {
                    Owner.GoTo(Visit,true);
                    const bool ReqA=Owner.Portals->Input(FirstOpen?TEXT("portal_Recital_open"):TEXT("portal_Recital_shut"));
                    const bool ReqB=Owner.Portals->Input(SecondOpen?TEXT("portal_Prelude_open"):TEXT("portal_Prelude_shut"));
                    Owner.Portals->Advance(0.f,true);
                    CursorMs+=380;
                    const bool Ongoing=StepPiece(CursorMs)&&CanonActive&&Take==OriginalTake&&Reporting()&&PieceMs==CursorMs;
                    const auto Air=Acoustics().Air;
                    Expect(ReqA&&ReqB&&Ongoing&&Air.Zone==Zone,TEXT("acousticZone"),Zone,Air.Zone);
                    Expect(Air.Inner==(FirstOpen?10000:0)&&Air.Outer==(SecondOpen?10000:0),TEXT("acousticLeaves"),Zone,Air.Inner);
                    Expect((Air.Gain>0)==Hear&&(!Zone||!InRoom()),TEXT("acousticLevel"),Zone,Air.Gain);
                    if(Zone)Expect(Status().Contains(TEXT("\"room\":0,\"air\":["))&&!Input(TEXT("music_c")),TEXT("acousticRemote"),Zone,Air.Gain);
                    if(Air.Gain>0)++HeardSeats;else ++QuietSeats;
                };
                CheckDoor(HallSeat,0,false,false,true);
                CheckDoor(FoyerVisit,1,false,false,false);
                CheckDoor(FoyerVisit,1,true,false,true);
                CheckDoor(FoyerVisit,1,false,true,false);
                CheckDoor(OuterVisit,2,false,true,false);
                CheckDoor(OuterVisit,2,true,false,false);
                CheckDoor(OuterVisit,2,true,true,true);
                CheckDoor(OuterVisit,2,false,false,false);
                CheckDoor(FoyerVisit,1,true,true,true);
                // A closed command cannot mute the sound before the jamb is clear.
                Owner.SetActorLocation(FVector(4175.,920.8,-551.));
                Owner.Portals->Input(TEXT("portal_Recital_shut"));
                for(int K=0;K<85;++K)Owner.Portals->Advance(1.f/60.f,false);
                const int BlockedWidth=Acoustics().Air.Inner;
                Expect(BlockedWidth>0,TEXT("acousticBlock"),1,BlockedWidth);
                Owner.GoTo(FoyerVisit,true);
                Owner.Portals->Advance(0.f,true);
                Expect(Acoustics().Air.Gain==0,TEXT("acousticSeal"),1,0);
                CheckDoor(HallSeat,0,false,false,true);
                Owner.Portals->Input(TEXT("portal_Recital_auto"));
                Owner.Portals->Input(TEXT("portal_Prelude_auto"));
                Owner.Portals->Advance(0.f,true);
                Expect(Input(TEXT("music_s"))&&!Demonstrating(),TEXT("acousticFinish"),0,0);
                UE_LOG(LogTemp,Display,TEXT("QILAN_PASSAGE heard=%d muted=%d until=%d block=%d"),HeardSeats,QuietSeats,CursorMs,BlockedWidth);
            }
        }
        const int Outside=Owner.Stations.IndexOfByPredicate([](const auto& V){return V.Name==TEXT("Board");});
        if(Outside>=0)Owner.GoTo(Outside,true);
        Expect(!Input(TEXT("music_b"))&&!Input(TEXT("music_c"))&&!Input(TEXT("music_v0_0"))&&!Input(TEXT("music_n0_0_99_0_100")),TEXT("outside"),-1,-1);
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
        TArray<uint8> Data;
        auto Mixer=MakeUnique<QScore::FSampler>();
        const FString Pack=FPaths::ProjectContentDir()/TEXT("QilanData/score.bin");
        const bool Loaded=FFileHelper::LoadFileToArray(Data,*Pack)&&Mixer->Load(Data.GetData(),Data.Num());
        Expect(Loaded,TEXT("bank"),-1,Data.Num());
        if(Loaded)
        {
            int16 Pcm[2048]{};
            for(int Id=0;Id<7;Id++)
            {
                Mixer->Reset();
                const int Key=Id==QScore::Piano?48:0;
                Mixer->On(Id,Key,QScore::OpenNote(Id,Key),94);
                int Max=0;
                for(int Block=0;Block<30;Block++)
                {
                    Mixer->Render(Pcm,1024);
                    for(int16 S:Pcm)Max=FMath::Max(Max,FMath::Abs(int(S)));
                }
                Expect(Max>32&&Max<32767,TEXT("sample"),Id,Max);
                UE_LOG(LogTemp,Display,TEXT("QILAN_TIMBRE id=%d key=%d peak=%d"),Id,Key,Max);
            }
        }
#endif
        return true;
    }
    // Free release from 33 mm above an actual cap, in the cooked level.
    // No mock callback, injected contact or note command in this test.
    static TWeakObjectPtr<UBoxComponent> Block;
    static unsigned int Baseline=0;
    static int Lowest=-1;
    static const bool MeasureLoads=FParse::Param(FCommandLine::Get(),TEXT("QScoreLoads"));
    static int Samples=0;
    static double MinGap=1.e6,MaxGap=-1.e6,MaxSpeed=0.;
    static int Attempts=1;
    static int TrialIndex=0;
    const int Phase=Frame-QScore::Desks-1;
    if(Phase==0)
    {
        const auto* Settings=UPhysicsSettings::Get();
        if(!TrialIndex)
        {
            int Wanted=1;
            if(FParse::Value(FCommandLine::Get(),TEXT("QTrials="),Wanted))
                Attempts=FMath::Clamp(Wanted,1,32);
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_REPEAT index=%d count=%d step_us=%.6f sub=%d max=%d"),
            TrialIndex,Attempts,1.e6*Settings->MaxSubstepDeltaTime,int(Settings->bSubstepping),Settings->MaxSubsteps);
    }
    int Part=Phase/90,Local=Phase%90;
    // The load-bearing comparison used to test the fast run after 0.40 s
    // and the slow run after 1.60 s. Preserve raw frames and instead bound
    // the ENTIRE period from 0.80 through 2.10 seconds of simulated time.
    // Only this separate static-load experiment uses the extended clock.
    static int PadRate=0;
    constexpr int PadPhase=5*90;
    if(MeasureLoads&&Phase>=PadPhase)
    {
        if(Phase==PadPhase)
            PadRate=FMath::Clamp(int(FMath::RoundToInt(1./FMath::Max(1.e-5,double(Owner.GetWorld()->GetDeltaSeconds())))),30,240);
        const int Span=PadRate*3;
        const int Since=Phase-PadPhase;
        if(Since<3*Span)
        {
            Part=5+Since/Span;
            Local=Since%Span;
        }
        else
        {
            const int EndPlates=Since-3*Span-2*90;
            if(EndPlates<0)
            {
                Part=8+(Since-3*Span)/90;
                Local=(Since-3*Span)%90;
            }
            else
            {
                Part=10+EndPlates/Span;
                Local=EndPlates%Span;
            }
        }
    }
    // Observe the actual world timestep, moving key and rigid load. Analysis
    // must not use the command-line frame target as a measured frequency.
    if(MeasureLoads&&Phase>=0&&Part<5)
    {
        const int DeskId=Part==1?QScore::Bars:QScore::Piano;
        const int Voice=Part==1?14:39;
        auto* TrialBody=Block.Get();
        const bool Present=IsValid(TrialBody);
        double Dip=0.;int Loaded=0,TrialOnCap=0;
        for(const auto& Pair:Contacts)
        {
            const auto& Member=Members[Pair.Value.Index];
            if(Member.Desk!=DeskId||Member.Slot!=Voice)continue;
            Dip=Member.Bearing.Position;Loaded=int(Pair.Value.Down);
            TrialOnCap=int(Present&&Pair.Value.Load.Get()==TrialBody);
            break;
        }
        const FVector TrialVelocity=Present?TrialBody->GetPhysicsLinearVelocity():FVector::ZeroVector;
        auto Quantized=[](double Number)->int32{return int32(FMath::RoundToInt(Number));};
        UE_LOG(LogTemp,Display,TEXT("QILAN_KEYPATH part=%d frame=%d tick_ns=%d valid=%d center_um=%d vz_mms=%d key_ppm=%d lever_ppm=%d load=%d contact=%d events=%d blocked=%d"),
            Part,Local,Quantized(double(Owner.GetWorld()->GetDeltaSeconds())*1.e9),
            int(Present),Present?Quantized(10000.*TrialBody->GetComponentLocation().Z):0,
            Quantized(10.*TrialVelocity.Z),Quantized(Dip*1.e6),
            Quantized(Mechanics.Amount(DeskId,Voice,false)*1.e6),
            Loaded,TrialOnCap,Local?int(PhysicalAttacks-Baseline):0,int(Blocked(DeskId,Voice)));
    }
    if(Part<2)
    {
        const int Id=Part==0?QScore::Piano:QScore::Bars;
        const int Slot=Part==0?39:14;
        const auto* T=Targets.FindByPredicate([&](const auto& A){return A.id==Id&&A.slot==Slot;});
        if(!T){Expect(false,TEXT("target"),Id,Slot);return true;}
        const FVector Center=FVector(T->center.x,T->center.y,T->center.z)*100.;
        if(!Local)
        {
            const int Camera=Owner.Stations.IndexOfByPredicate([&](const auto& S){return S.Name==Marks[Id];});
            if(Camera>=0)Owner.GoTo(Camera,true);
            Baseline=PhysicalAttacks;
            Lowest=100000;Samples=0;MinGap=1.e6;MaxGap=-1.e6;MaxSpeed=0.;
            UBoxComponent* B=NewObject<UBoxComponent>(Owner.Site);
            Owner.Site->AddInstanceComponent(B);
            B->SetMobility(EComponentMobility::Movable);
            B->SetWorldLocationAndRotation(Center+FVector(0,0,T->dims.z*50.+4.3),FRotator(0.,T->yaw,0.));
            B->InitBoxExtent(FVector(.69,1.06,1.0));
            B->SetCanEverAffectNavigation(false);
            B->SetGenerateOverlapEvents(false);
            B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            B->SetCollisionObjectType(ECC_PhysicsBody);
            B->SetCollisionResponseToAllChannels(ECR_Ignore);
            B->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
            B->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            B->SetNotifyRigidBodyCollision(true);
            B->RegisterComponent();
            B->SetUseCCD(true);B->SetMassOverrideInKg(NAME_None,.086f,true);
            B->SetEnableGravity(true);B->SetSimulatePhysics(true);
            Block=B;
        }
        if(Local<63&&Tools.ContainsByPredicate([](const FHand& T){return !T.Bow&&T.Shown;}))
            Expect(false,TEXT("doubleStriker"),Id,Slot);
        if(Local<=63&&Block.IsValid())Lowest=FMath::Min(Lowest,FMath::RoundToInt((Block->GetComponentLocation().Z-Center.Z)*100.));
        if(MeasureLoads&&Local>=48&&Local<=63&&Block.IsValid())
        {
            auto* ProbeBody=Block.Get();
            const auto Tform=ProbeBody->GetComponentTransform();
            const auto Extent=ProbeBody->GetScaledBoxExtent();
            const FVector P=Tform.GetLocation();
            const FVector Vel=ProbeBody->GetPhysicsLinearVelocity();
            for(const auto& Pair:Contacts)
            {
                const auto& M=Members[Pair.Value.Index];
                if(M.Desk!=Id||M.Slot!=Slot)continue;
                // Query the cooked surface, not the authored UI slab.
                FHitResult Face;
                if(!Pair.Key->SweepComponent(Face,P+FVector(0,0,6.),P-FVector(0,0,6.),
                    FQuat::Identity,FCollisionShape::MakeSphere(.085f),false)||
                    !PhysicalFace(Pair.Key,Face)||Face.Normal.Z<.8)continue;
                const FVector N=Face.Normal.GetSafeNormal();
                const double Foot=FVector::DotProduct(Extent,Tform.GetRotation().UnrotateVector(N).GetAbs());
                const double GapMM=10.*(FVector::DotProduct(P-Face.ImpactPoint,N)-Foot);
                ++Samples;
                MinGap=FMath::Min(MinGap,GapMM);MaxGap=FMath::Max(MaxGap,GapMM);
                MaxSpeed=FMath::Max(MaxSpeed,Vel.Size());
                break;
            }
        }
        if(Local==63)
        {
            UE_LOG(LogTemp,Display,TEXT("QILAN_STRIKER id=%d slot=%d hits=%d current=%d last=%d low=%d active=%d"),Id,Slot,int(PhysicalAttacks-Baseline),Concert.Current,Concert.Last,Lowest,int(Concert.Held(Id,Slot)));
            Expect(PhysicalAttacks>Baseline&&Concert.Current==Id&&Concert.Last==Slot,TEXT("impact"),Id,Slot);
            Expect(Lowest> -240&&Lowest<240,TEXT("bearing"),Id,Lowest);
            if(!Part)Expect(Concert.Held(Id,Slot),TEXT("downweight"),Id,Slot);
            if(MeasureLoads)
            {
                const auto& State=Concert.Nodes[Id][Slot];
                UE_LOG(LogTemp,Display,TEXT("QILAN_LOAD_QA id=%d slot=%d samples=%d min_mm=%.5f max_mm=%.5f max_cms=%.5f attacks=%d held=%d ringing=%d motion=%.6f"),
                    Id,Slot,Samples,MinGap,MaxGap,MaxSpeed,int(PhysicalAttacks-Baseline),int(State.Held),int(State.Ringing),Mechanics.Amount(Id,Slot,false));
                Expect(Samples==16&&MinGap> -1.50&&MaxGap<2.50,TEXT("actualSupport"),Id,Slot);
                Expect(MaxSpeed<5.,TEXT("restVelocity"),Id,Slot);
                Expect(PhysicalAttacks==Baseline+1,TEXT("oneFreeDrop"),Id,Slot);
                if(!Part)Expect(Mechanics.Amount(Id,Slot,false)>.98,TEXT("fullDip"),Id,Slot);
                else Expect(!State.Held&&FMath::Abs(Mechanics.Amount(Id,Slot,false))<.02,TEXT("barRecovered"),Id,Slot);
            }
            if(Block.IsValid())Block->DestroyComponent();
            Block.Reset();
        }
        if(Local==89)
        {
            Expect(!Concert.Held(Id,Slot)&&ActiveContacts==0,TEXT("free"),Id,Slot);
            if(MeasureLoads)
            {
                const auto& State=Concert.Nodes[Id][Slot];
                UE_LOG(LogTemp,Display,TEXT("QILAN_LOAD_FREE id=%d slot=%d ringing=%d motion=%.6f"),
                    Id,Slot,int(State.Ringing),Mechanics.Amount(Id,Slot,false));
                if(!Part)Expect(!State.Ringing,TEXT("damperReturned"),Id,Slot);
                Expect(FMath::Abs(Mechanics.Amount(Id,Slot,false))<.02,TEXT("returnStroke"),Id,Slot);
            }
        }
        return true;
    }
    if(MeasureLoads&&Part>=2&&Part<5)
    {
        const bool Span=Part==3;
        const auto* A=Targets.FindByPredicate([](const auto& R){return R.id==0&&R.slot==39;});
        const auto* Adjacent=Targets.FindByPredicate([](const auto& R){return R.id==0&&R.slot==41;});
        if(!A||!Adjacent){Expect(false,TEXT("testKey"),0,39);return true;}
        auto Element=[this](int Slot)->FWeight*
        {
            for(auto& Pair:Contacts)
            {
                const auto& M=Members[Pair.Value.Index];
                if(M.Desk==0&&M.Slot==Slot)return &Pair.Value;
            }
            return nullptr;
        };
        auto* First=Element(39);
        auto* Second=Element(41);
        if(!First||!Second){Expect(false,TEXT("loadFixture"),0,39);return true;}
        static int QuietMin,QuietMax,TouchMin;
        static double Z0;
        if(Local==0)
        {
            const int Camera=Owner.Stations.IndexOfByPredicate([&](const auto& V){return V.Name==Marks[0];});
            if(Camera>=0)Owner.GoTo(Camera,true);
            Baseline=PhysicalAttacks;QuietMin=1000;QuietMax=0;TouchMin=10;
            FVector P(A->center.x*100.,A->center.y*100.,A->center.z*100.);
            if(Span)P=.5*(P+FVector(Adjacent->center.x,Adjacent->center.y,Adjacent->center.z)*100.);
            const FVector Ref(A->center.x*100.,A->center.y*100.,A->center.z*100.);
            FHitResult Top;
            const bool HasTop=First->Keybed->SweepComponent(Top,Ref+FVector(0.,0.,4.),Ref-FVector(0.,0.,3.),
                FQuat::Identity,FCollisionShape::MakeSphere(.085f),false);
            Expect(HasTop&&PhysicalFace(First->Keybed,Top)&&Top.ImpactNormal.Z>.98,TEXT("loadDatum"),0,39);
            // The lower face starts 0.50 mm above the cooked top of C4.
            Z0=Top.ImpactPoint.Z;
            P.Z=Z0+1.05;
            auto* B=NewObject<UBoxComponent>(Owner.Site);
            Owner.Site->AddInstanceComponent(B);
            B->SetMobility(EComponentMobility::Movable);
            B->SetWorldLocationAndRotation(P,FRotator(0.,A->yaw,0.));
            B->InitBoxExtent(FVector(Span?1.84:.69,.82,1.0));
            B->SetCanEverAffectNavigation(false);
            B->SetGenerateOverlapEvents(false);
            B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            B->SetCollisionObjectType(ECC_PhysicsBody);
            B->SetCollisionResponseToAllChannels(ECR_Ignore);
            B->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
            B->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            B->RegisterComponent();
            B->SetUseCCD(true);B->SetMassOverrideInKg(NAME_None,.086f,true);
            B->SetEnableGravity(true);B->SetSimulatePhysics(true);Block=B;
        }
        if(Part==2&&Local<64&&Block.IsValid())
        {
            UBoxComponent* CapBody=First->Keybed;
            auto* LoadBody=Block.Get();
            auto* CapBI=CapBody->GetBodyInstance();
            auto* LoadBI=LoadBody->GetBodyInstance();
            if(CapBI&&LoadBI&&CapBI->IsValidBodyInstance()&&LoadBI->IsValidBodyInstance())
            {
                const auto BoundCap=CapBI->GetBodyBounds();
                const auto BoundLoad=LoadBI->GetBodyBounds();
                const FVector PlayerPos=LoadBody->GetComponentLocation();
                const FVector OffsetPos=PlayerPos-FVector(A->center.x*100.,A->center.y*100.,Z0);
                const double PositionError=(PlayerPos-LoadBI->GetUnrealWorldTransform().GetLocation()).Size();
                const double PivotError=(CapBody->GetComponentLocation()-CapBI->GetUnrealWorldTransform().GetLocation()).Size();
                UE_LOG(LogTemp,Display,TEXT("QILAN_C4_PATH frame=%d dt_ns=%d contact=%d pressed=%d hits=%d cap=%d load=%d pair=%d z_mm=%.5f xy_mm=%.5f gap_mm=%.5f pen_mm=%.5f cap_miss=%.5f load_miss=%.5f"),
                    Local,int(FMath::RoundToInt(double(Owner.GetWorld()->GetDeltaSeconds())*1.e9)),
                    int(First->Load.Get()==LoadBody),int(First->Down),int(PhysicalAttacks-Baseline),
                    int(CapBody->GetCollisionEnabled()),int(LoadBody->GetCollisionEnabled()),int(CapBody->GetCollisionResponseToComponent(LoadBody)),
                    10.*OffsetPos.Z,10.*OffsetPos.Size2D(),10.*(BoundLoad.Min.Z-BoundCap.Max.Z),
                    10.*(BoundCap.Min.Z-BoundLoad.Max.Z),10.*PivotError,10.*PositionError);
            }
        }
        if(Part==4&&Local>=30&&Local<42&&Block.IsValid())
        {
            // Move along the same white key by 13.2 mm, with a physical
            // collision update between every incremental displacement.
            auto* B=Block.Get();
            const FVector Along=FRotator(0.,A->yaw,0.).RotateVector(FVector(0.,-.11,0.));
            B->SetWorldLocation(B->GetComponentLocation()+Along,false,nullptr,ETeleportType::TeleportPhysics);
            B->WakeAllRigidBodies();
        }
        if(Local>=48&&Local<=63&&Block.IsValid())
        {
            const auto Md=[this](FWeight* W){return FMath::RoundToInt(1000.*Members[W->Index].Bearing.Position);};
            QuietMin=FMath::Min(QuietMin,Md(First));
            QuietMax=FMath::Max(QuietMax,FMath::Max(Md(First),Md(Second)));
            TouchMin=FMath::Min(TouchMin,int(First->Load.IsValid())+int(Second->Load.IsValid()));
        }
        if(Local==63)
        {
            const double Fall=Block.IsValid()?(Z0+1.05-Block->GetComponentLocation().Z)*10.:-99.;
            UE_LOG(LogTemp,Display,TEXT("QILAN_QUIET_LOAD part=%d hits=%d contact=%d min=%d max=%d dz_mm=%.4f down=%d locked=%d"),
                Part,int(PhysicalAttacks-Baseline),TouchMin,QuietMin,QuietMax,Fall,int(First->Down),int(Blocked(0,39)));
            Expect(PhysicalAttacks==Baseline,TEXT("quietPlacement"),0,Part);
            Expect(TouchMin==(Span?2:1),TEXT("bearingCount"),0,Part);
            Expect(Span?QuietMax<10:QuietMin>980,TEXT("pressureShare"),0,Part);
            Expect(Span?!Blocked(0,39):Blocked(0,39),TEXT("blockedWhileLoaded"),0,Part);
            Expect(!Concert.Held(0,39),TEXT("silentMechanism"),0,Part);
            if(Block.IsValid())Block->DestroyComponent();
            Block.Reset();
        }
        if(Local==89)
        {
            const double Return=Members[First->Index].Bearing.Position;
            Expect(Return<.005&&!Blocked(0,39)&&!Blocked(0,41),TEXT("quietReturn"),0,Part);
            UE_LOG(LogTemp,Display,TEXT("QILAN_QUIET_FREE part=%d pressure=%.5f locked=%d"),Part,Return,Obstructions.Num());
        }
        return true;
    }
    if(MeasureLoads&&Part>=5&&Part<8)
    {
        const int DeskId=Part==5?QScore::Bars:QScore::Kit;
        const int HitSlot=Part==5?14:4;
        const bool Firm=Part==7;
        const auto* Zone=Targets.FindByPredicate([&](const auto& A){return A.id==DeskId&&A.slot==HitSlot;});
        FWeight* Pad=nullptr;
        for(auto& Pair:Contacts)
        {
            const auto& M=Members[Pair.Value.Index];
            if(M.Desk==DeskId&&M.Slot==HitSlot){Pad=&Pair.Value;break;}
        }
        if(!Pad||!Zone){Expect(false,TEXT("padMissing"),DeskId,HitSlot);return true;}
        static int Resting=0;
        static FVector ProbeNormal,ProbeStart;
        static double Drift=0.;
        if(!Local)
        {
            const int Camera=Owner.Stations.IndexOfByPredicate([&](const auto& S){return S.Name==Marks[DeskId];});
            if(Camera>=0)Owner.GoTo(Camera,true);
            Baseline=PhysicalAttacks;
            Resting=0;MaxSpeed=0.;Drift=0.;
            const FVector Center=FVector(Zone->center.x,Zone->center.y,Zone->center.z)*100.;
            FHitResult Cap;
            const bool Swept=Pad->Keybed->SweepComponent(Cap,Center+FVector(0,0,8.),Center-FVector(0,0,8.),
                FQuat::Identity,FCollisionShape::MakeSphere(.085f),false);
            if(!Swept||!PhysicalFace(Pad->Keybed,Cap)||Cap.Normal.Z<.8)
            {
                Expect(false,TEXT("padAim"),DeskId,HitSlot);return true;
            }
            ProbeNormal=Cap.Normal.GetSafeNormal();
            const auto FaceUp=FQuat::FindBetweenNormals(FVector::UpVector,ProbeNormal);
            ProbeStart=Cap.ImpactPoint+ProbeNormal*(Firm?4.30:1.05);
            UBoxComponent* B=NewObject<UBoxComponent>(Owner.Site);
            Owner.Site->AddInstanceComponent(B);
            B->SetMobility(EComponentMobility::Movable);
            B->SetWorldLocationAndRotation(ProbeStart,FaceUp);
            B->InitBoxExtent(FVector(.73,.82,1.));
            B->SetCanEverAffectNavigation(false);
            B->SetGenerateOverlapEvents(false);
            B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            B->SetCollisionObjectType(ECC_PhysicsBody);
            B->SetCollisionResponseToAllChannels(ECR_Ignore);
            B->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
            B->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            B->SetNotifyRigidBodyCollision(true);
            B->RegisterComponent();
            B->SetUseCCD(true);B->SetMassOverrideInKg(NAME_None,.086f,true);
            B->SetEnableGravity(true);B->SetSimulatePhysics(true);
            Block=B;
        }
        const int Watch=(8*PadRate+9)/10,StopAt=(21*PadRate)/10;
        if(Local<=StopAt&&Block.IsValid())
        {
            auto* Cube=Block.Get();
            const FVector Delta=Cube->GetComponentLocation()-ProbeStart;
            const bool Supported=Pad->Load.Get()==Cube&&Pad->Down&&Blocked(DeskId,HitSlot);
            const double Planar=FVector::VectorPlaneProject(Delta,ProbeNormal).Size()*10.;
            const FVector Travel=Cube->GetPhysicsLinearVelocity();
            const double Speed=Travel.Size();
            const double Normal=FVector::DotProduct(Travel,ProbeNormal);
            const FVector Omega=Cube->GetPhysicsAngularVelocityInRadians();
            Drift=FMath::Max(Drift,Planar);
            UE_LOG(LogTemp,Display,TEXT("QILAN_PAD_PATH part=%d frame=%d tick_ns=%d events=%d on=%d speed_cms=%.6f normal_cms=%.6f drift_mm=%.6f z_mm=%.6f tilt_deg=%.6f rot_rads=%.6f"),
                Part,Local,int(FMath::RoundToInt(double(Owner.GetWorld()->GetDeltaSeconds())*1.e9)),
                int(PhysicalAttacks-Baseline),int(Supported),Speed,Normal,Planar,FVector::DotProduct(Delta,ProbeNormal)*10.,
                FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Cube->GetUpVector(),ProbeNormal),-1.,1.))),Omega.Size());
            if(Local>=Watch)
            {
                MaxSpeed=FMath::Max(MaxSpeed,Speed);
                if(Supported)++Resting;
            }
        }
        if(Local==StopAt)
        {
            const int Count=int(PhysicalAttacks-Baseline);
            const auto& State=Concert.Nodes[DeskId][HitSlot];
            UE_LOG(LogTemp,Display,TEXT("QILAN_PAD_QA part=%d id=%d slot=%d hits=%d held=%d ringing=%d blocked=%d rest=%d drift_mm=%.5f max_cms=%.5f"),
                Part,DeskId,HitSlot,Count,int(State.Held),int(State.Ringing),int(Blocked(DeskId,HitSlot)),Resting,Drift,MaxSpeed);
            Expect(Count==int(Firm),TEXT("padImpulse"),DeskId,HitSlot);
            Expect(Resting==StopAt-Watch+1&&MaxSpeed<5.,TEXT("padWeight"),DeskId,HitSlot);
            Expect(!State.Held&&!State.Ringing,TEXT("padDamp"),DeskId,HitSlot);
            if(Block.IsValid())Block->DestroyComponent();
            Block.Reset();
        }
        if(Local==PadRate*3-1)
        {
            Expect(!Blocked(DeskId,HitSlot)&&!Concert.Held(DeskId,HitSlot)&&ActiveContacts==0,
                TEXT("padReturn"),DeskId,HitSlot);
            UE_LOG(LogTemp,Display,TEXT("QILAN_PAD_FREE part=%d locked=%d"),Part,Obstructions.Num());
        }
        return true;
    }
    if(MeasureLoads&&(Part==8||Part==9))
    {
        // Same 16-inch crash. Drop on opposite sides of its rocking axis.
        // +Y in the plate basis is the player's side, not the camera right.
        constexpr int CymbalSlot=7;
        const int ExpectedSign=Part==8?1:-1;
        static TWeakObjectPtr<USphereComponent> Bead;
        static FVector DatumArm,PlateUp;
        static double InitialDrive,InitialAmount,HeightMm,SlopeZ;
        static int SeenFrame;
        FWeight* PlateWeight=nullptr;
        for(auto& Pair:Contacts)
        {
            const auto& Member=Members[Pair.Value.Index];
            if(Member.Desk==QScore::Kit&&Member.Slot==CymbalSlot){PlateWeight=&Pair.Value;break;}
        }
        const auto* Zone=Targets.FindByPredicate([](const auto& A){return A.id==QScore::Kit&&A.slot==7;});
        if(!PlateWeight||!Zone){Expect(false,TEXT("swayMissing"),QScore::Kit,Part);return true;}
        const auto& Plate=Members[PlateWeight->Index];
        if(!Local)
        {
            const int SiteIndex=Owner.Stations.IndexOfByPredicate([&](const auto& S){return S.Name==Marks[QScore::Kit];});
            if(SiteIndex>=0)Owner.GoTo(SiteIndex,true);
            // Reset between trials, not between release and the reading.
            Flush();Animate(0.);
            SeenFrame=-1;InitialDrive=2.;InitialAmount=0.;HeightMm=0.;SlopeZ=0.;
            PlateUp=FVector(Zone->normal.x,Zone->normal.y,Zone->normal.z).GetSafeNormal();
            DatumArm=FVector::ZeroVector;
            Baseline=PhysicalAttacks;
        }
        if(Local==5)
        {
            const FVector Across=FVector::CrossProduct(PlateUp,Plate.Axis).GetSafeNormal();
            const FVector Pivot=PlateWeight->Keybed->GetComponentLocation();
            const FVector AimAt=Pivot+Across*(ExpectedSign*.58*20.32);
            FHitResult Face;
            const bool Swept=PlateWeight->Keybed->SweepComponent(Face,AimAt+FVector(0,0,9.),AimAt-FVector(0,0,12.),
                FQuat::Identity,FCollisionShape::MakeSphere(.085f),false);
            if(!Swept||!PhysicalFace(PlateWeight->Keybed,Face)||Face.Normal.Z<.7)
            {
                Expect(false,TEXT("swayAim"),QScore::Kit,Part);
                return true;
            }
            DatumArm=Face.ImpactPoint-Pivot;
            SlopeZ=Face.Normal.Z;
            // For a swept sphere the collision profile's opposing face can
            // be several degrees off the actual tangent on small convexes.
            // Position the ball normal to the struck triangle, then check
            // the equivalent centre with the actual 14 mm sphere.
            const FVector Tangent=Face.ImpactPoint+Face.Normal.GetSafeNormal()*1.4;
            FHitResult Check;
            const bool AtSurface=PlateWeight->Keybed->SweepComponent(Check,
                Tangent+FVector(0.,0.,3.30),Tangent-FVector(0.,0.,3.30),
                FQuat::Identity,FCollisionShape::MakeSphere(1.4f),false);
            const double AtError=AtSurface?10.*FVector::Dist(Check.Location,Tangent):999.;
            const double TipError=AtSurface?10.*FVector::Dist(Check.ImpactPoint,Face.ImpactPoint):999.;
            UE_LOG(LogTemp,Display,TEXT("QILAN_SWEEP_QA part=%d n=%.8f opposing=%.8f center_mm=%.7f point_mm=%.7f"),
                Part,Face.Normal.Z,Face.ImpactNormal.Z,AtError,TipError);
            Expect(AtSurface&&AtError<.1&&TipError<.25,TEXT("swaySweep"),QScore::Kit,Part);
            const FVector At=Tangent+FVector(0.,0.,3.30);
            USphereComponent* Ball=NewObject<USphereComponent>(Owner.Site);
            Owner.Site->AddInstanceComponent(Ball);
            Ball->SetMobility(EComponentMobility::Movable);
            Ball->SetWorldLocation(At);
            Ball->InitSphereRadius(1.4f);
            Ball->SetCanEverAffectNavigation(false);
            Ball->SetGenerateOverlapEvents(false);
            Ball->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Ball->SetCollisionObjectType(ECC_PhysicsBody);
            Ball->SetCollisionResponseToAllChannels(ECR_Ignore);
            Ball->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
            Ball->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            Ball->SetNotifyRigidBodyCollision(true);
            Ball->RegisterComponent();
            Ball->SetUseCCD(true);Ball->SetMassOverrideInKg(NAME_None,.086f,true);
            Ball->SetEnableGravity(true);Ball->SetSimulatePhysics(true);
            Bead=Ball;
        }
        if(Local>5&&Local<=60&&SeenFrame<0&&PhysicalAttacks>Baseline)
        {
            const double Cursor=Mechanics.Amount(QScore::Kit,CymbalSlot,false);
            if(FMath::Abs(Cursor)>.0002)
            {
                SeenFrame=Local;InitialDrive=PlateWeight->SwayDrive;InitialAmount=Cursor;
                const FVector LocalArm=Plate.Rest.InverseTransformVector(DatumArm);
                const FVector Turned=Plate.Mesh->GetRelativeTransform().TransformVector(LocalArm);
                HeightMm=10.*FVector::DotProduct(Turned-DatumArm,PlateUp);
                if(Bead.IsValid())Bead->DestroyComponent();
                Bead.Reset();
            }
        }
        if(Local==61)
        {
            if(Bead.IsValid())Bead->DestroyComponent();
            Bead.Reset();
            const int Hits=int(PhysicalAttacks-Baseline);
            UE_LOG(LogTemp,Display,TEXT("QILAN_SWAY_QA part=%d slot=%d sign=%d frame=%d attacks=%d nz=%.6f drive=%.8f amount=%.8f dh_mm=%.5f"),
                Part,CymbalSlot,ExpectedSign,SeenFrame,Hits,SlopeZ,InitialDrive,InitialAmount,HeightMm);
            Expect(SeenFrame>5&&Hits==1,TEXT("swayImpact"),QScore::Kit,Part);
            Expect(FMath::Abs(InitialDrive)<=1.&&InitialDrive*ExpectedSign>0.&&
                InitialAmount*ExpectedSign>0.&&HeightMm<-.001,TEXT("swaySense"),QScore::Kit,Part);
        }
        if(Local==89)Expect(ActiveContacts==0,TEXT("swayRelease"),QScore::Kit,Part);
        return true;
    }
    // Cooked level, same as an actual falling body. Measure both the middle
    // of a footboard under load and a second stroke after the first release.
    // Kick and hi-hat share slots with other members. Track the actuators,
    // not a hit to the membrane or to the upper plate.
    static const bool TestFoot=FParse::Param(FCommandLine::Get(),TEXT("QScoreFeet"));
    if(MeasureLoads&&TestFoot&&Part>=10&&Part<16)
    {
        constexpr int Instrument=QScore::Kit;
        const bool HatPlate=Part>=13;
        const int HitSlot=HatPlate?QScore::Clutch:0;
        const int StrokeIndex=(Part-10)%3;
        const bool Forceful=StrokeIndex!=0;
        const TCHAR* BoardName=HatPlate?TEXT("ScoreKitM011"):TEXT("ScoreKitM006");
        const auto* Zone=Targets.FindByPredicate([&](const auto& T)
            {return T.id==Instrument&&T.slot==HitSlot&&!T.round;});
        FWeight* Pad=nullptr;
        for(auto& Pair:Contacts)
        {
            const auto& M=Members[Pair.Value.Index];
            if(M.Desk==Instrument&&M.Slot==HitSlot&&M.Group==BoardName){Pad=&Pair.Value;break;}
        }
        if(!Pad||!Zone){Expect(false,TEXT("boardMissing"),Instrument,HitSlot);return true;}
        const int Settle=(PadRate*8+9)/10,Finish=PadRate*21/10;
        static FVector RestPoint,FootNormal;
        static int Grounded=0,VoicedAt=-1,HitsAtRest=-1;
        static double SurfaceDrift=0.,SurfaceSpeed=0.,FootDepth=0.,BodyClearance=0.;
        if(!Local)
        {
            const int Camera=Owner.Stations.IndexOfByPredicate([&](const auto& S){return S.Name==Marks[Instrument];});
            if(Camera>=0)Owner.GoTo(Camera,true);
            Baseline=PhysicalAttacks;
            Grounded=0;VoicedAt=HitsAtRest=-1;
            SurfaceDrift=SurfaceSpeed=FootDepth=BodyClearance=0.;
            const FVector Center=FVector(Zone->center.x,Zone->center.y,Zone->center.z)*100.;
            FHitResult Cap;
            const bool Swept=Pad->Keybed->SweepComponent(Cap,Center+FVector(0,0,6.),Center-FVector(0,0,4.),
                FQuat::Identity,FCollisionShape::MakeSphere(.06f),false);
            if(!Swept||Cap.Normal.Z<.94||!PhysicalFace(Pad->Keybed,Cap))
            {Expect(false,TEXT("boardSurface"),Instrument,Part);return true;}
            FootNormal=Cap.Normal.GetSafeNormal();
            const auto FaceUp=FQuat::FindBetweenNormals(FVector::UpVector,FootNormal);
            RestPoint=Cap.ImpactPoint;
            const FVector Begin=RestPoint+FootNormal*(Forceful?4.3:1.05);
            const auto Around=FVector::CrossProduct(Members[Pad->Index].Axis,RestPoint-Pad->Keybed->GetComponentLocation());
            Expect(Around.Z< -4.,TEXT("boardMoment"),Instrument,Part);
            UBoxComponent* B=NewObject<UBoxComponent>(Owner.Site);
            Owner.Site->AddInstanceComponent(B);
            B->SetMobility(EComponentMobility::Movable);
            B->SetWorldLocationAndRotation(Begin,FaceUp);
            B->InitBoxExtent(FVector(.73,.82,1.));
            B->SetCanEverAffectNavigation(false);
            B->SetGenerateOverlapEvents(false);
            B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            B->SetCollisionObjectType(ECC_PhysicsBody);
            B->SetCollisionResponseToAllChannels(ECR_Ignore);
            B->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
            B->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            B->SetNotifyRigidBodyCollision(true);
            B->RegisterComponent();
            B->SetUseCCD(true);B->SetMassOverrideInKg(NAME_None,.086f,true);
            B->SetEnableGravity(true);B->SetSimulatePhysics(true);
            Block=B;
        }
        if(Block.IsValid()&&Local<=Finish)
        {
            auto* Cube=Block.Get();
            const int Count=int(PhysicalAttacks-Baseline);
            const auto& M=Members[Pad->Index];
            const auto Pose=Pad->Keybed->GetComponentTransform();
            const auto Face=Pose.TransformPosition(M.Rest.InverseTransformPosition(RestPoint));
            const auto Up=Pose.TransformVectorNoScale(M.Rest.InverseTransformVectorNoScale(FootNormal));
            const FVector Delta=Cube->GetComponentLocation()-Face;
            const double Planar=FVector::VectorPlaneProject(Delta,Up).Size()*10.;
            const auto Axis=Cube->GetComponentQuat().UnrotateVector(Up).GetAbs();
            const auto Height=FVector::DotProduct(Cube->GetScaledBoxExtent(),Axis);
            const double Gap=(FVector::DotProduct(Delta,Up)-Height)*10.;
            const double Speed=Cube->GetPhysicsLinearVelocity().Size();
            const double Depth=FVector::DotProduct(RestPoint-Face,FootNormal)*10.;
            if(Count&&VoicedAt<0)
            {
                VoicedAt=Local;
                Expect(Pad->Voice==HitSlot&&QScore::OpenNote(Instrument,Pad->Voice)==(HatPlate?44:36),
                    TEXT("boardGM"),Instrument,Part);
            }
            if(Local==Settle)HitsAtRest=Count;
            FootDepth=FMath::Max(FootDepth,Depth);
            if(Local>=Settle)
            {
                SurfaceSpeed=FMath::Max(SurfaceSpeed,Speed);
                SurfaceDrift=FMath::Max(SurfaceDrift,Planar);
                BodyClearance=FMath::Max(BodyClearance,FMath::Abs(Gap));
                if(Pad->Load.Get()==Cube)++Grounded;
            }
            UE_LOG(LogTemp,Display,TEXT("QILAN_FOOT_PATH part=%d frame=%d tick_ns=%d events=%d voice=%d anchor=%d foot_mm=%.5f gap_mm=%.5f drift_mm=%.5f speed_cms=%.5f"),
                Part,Local,int(FMath::RoundToInt(double(Owner.GetWorld()->GetDeltaSeconds())*1.e9)),Count,Pad->Voice,
                int(Pad->Load.Get()==Cube),Depth,Gap,Planar,Speed);
        }
        if(Local==Finish)
        {
            const int Hits=int(PhysicalAttacks-Baseline);
            const bool Mute=Blocked(Instrument,HitSlot);
            UE_LOG(LogTemp,Display,TEXT("QILAN_FOOT_QA part=%d slot=%d gm=%d hard=%d attacks=%d first=%d late=%d mute=%d anchors=%d count=%d travel_mm=%.5f gap_mm=%.5f drift_mm=%.5f max_cms=%.5f"),
                Part,HitSlot,QScore::OpenNote(Instrument,HitSlot),int(Forceful),Hits,VoicedAt,Hits-HitsAtRest,int(Mute),Grounded,Finish-Settle+1,
                FootDepth,BodyClearance,SurfaceDrift,SurfaceSpeed);
            Expect(Hits==int(Forceful)&&HitsAtRest==Hits,TEXT("boardVoice"),Instrument,Part);
            Expect(!Mute&&!Concert.Held(Instrument,HitSlot),TEXT("boardActuator"),Instrument,Part);
            Expect(Forceful?FootDepth>.1:FootDepth<.1,TEXT("boardMotion"),Instrument,Part);
            Expect(Grounded==Finish-Settle+1,TEXT("boardSupport"),Instrument,Part);
            Expect(SurfaceSpeed<5.&&SurfaceDrift<28.&&BodyClearance<1.8,TEXT("boardRest"),Instrument,Part);
            if(Block.IsValid())Block->DestroyComponent();
            Block.Reset();
        }
        if(Local==PadRate*3-1)
        {
            Expect(!Pad->Load.IsValid()&&!Blocked(Instrument,HitSlot)&&ActiveContacts==0,
                TEXT("boardReturn"),Instrument,Part);
            UE_LOG(LogTemp,Display,TEXT("QILAN_FOOT_FREE part=%d anchor=%d active=%d"),Part,int(Pad->Load.IsValid()),ActiveContacts);
        }
        return true;
    }
    if(Part==(MeasureLoads?(TestFoot?16:10):2)&&Local==0)
    {
        UE_LOG(LogTemp,Display,TEXT("QILAN_CYCLE trial=%d checks=%d errors=%d"),TrialIndex,Acts,Errors);
        if(++TrialIndex<Attempts)
        {
            Frame=QScore::Desks;
            return true;
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_RECITAL_END contacts=%d shifts=%d cameras=%d assertions=%d errors=%d"),
            Points,Bends,ViewsTested,Acts,Errors);
        FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
    }
    return true;
}
#endif
