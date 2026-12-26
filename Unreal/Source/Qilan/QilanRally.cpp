#include "QilanRally.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "QilanRallyBrush.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "QilanRallySound.inl"

namespace QTennis
{
    using QClear::V;
    static FVector Native(V A){return FVector(A.x,A.y,A.z);}
    static V Point(FVector P){return QRally::local({P.X*.01,P.Y*.01,P.Z*.01});}
    static V Vector(FVector Q){return QRally::incoming({Q.X,Q.Y,Q.Z});}
    static FVector Axis(V A){return Native(QRally::basis(A));}
    static FVector Site(V P){return Native(QRally::world(P))*100.;}
    static constexpr const TCHAR* Names[]={TEXT("RallyHand"),TEXT("RallyBlade"),TEXT("RallyLive"),
        TEXT("RallyDrive"),TEXT("RallyUpper"),TEXT("RallyFore"),TEXT("RallyBeacon"),TEXT("RallyWeave")};
    static constexpr const TCHAR* Tags[]={TEXT("rally_join"),TEXT("rally_hit"),TEXT("rally_mode"),
        TEXT("rally_new"),TEXT("rally_hold"),TEXT("rally_leave"),TEXT("rally_light"),TEXT("rally_left"),
        TEXT("rally_mid"),TEXT("rally_right")};
    static_assert(UE_ARRAY_COUNT(Tags)==QRally::Limit-QRally::Join);
    static void Place(UStaticMeshComponent* Part,V P,V U,V N)
    {
        const FQuat Q=FRotationMatrix::MakeFromXZ(Axis(U),Axis(N)).ToQuat();
        Part->SetWorldLocationAndRotation(Site(P),Q,false,nullptr,ETeleportType::TeleportPhysics);
    }
}
#include "QilanRallyGrip.inl"
#include "RobotRally.inl"

FString FQilanRally::Action(int32 Id)
{
    return Key(Id)?FString(QTennis::Tags[Id-QRally::Join]):FString();
}
FString FQilanRally::Help(int32 Id)
{
    switch(Id)
    {
        case QRally::Join:return TEXT("Table tennis   /   Step up");
        case QRally::Hold:return TEXT("Pause or resume this point");
        case QRally::Depart:return TEXT("Step away and rack the bat");
        case QRally::Practice:return TEXT("Training pace or match pace");
        case QRally::Reset:return TEXT("Restart   /   Press twice");
        case QRally::Lights:return TEXT("Court lights   /   High, low, off");
        default:return TEXT("Serve or return");
    }
}
bool FQilanRally::Add(const FString& Name,UStaticMeshComponent* Part,const TArray<FTransform>& Initial)
{
    if(!Part || Initial.IsEmpty())return false;
    if(auto* Group=Cast<UInstancedStaticMeshComponent>(Part))
    {
        const int32 K=Name==TEXT("RallyStems")?1:Name==TEXT("RallyDashes")?0:-1;
        if(K<0 || Initial.Num()!=(K?24:18) || Digits[K].IsValid())return false;
        Digits[K]=Group;Sockets[K]=Initial;
        Group->SetCastShadow(false);
        return true;
    }
    if(Initial.Num()!=1)return false;
    if(Name==TEXT("RallyToss"))
    {
        if(Palm)return false;
        Palm=MakeShared<FQilanRallyGrip>();
        Palm->FreeSide=true;
        Palm->Palm=Part;
        Part->SetVisibility(false);
        return true;
    }
    if(Name==TEXT("RallyPlayer"))
    {
        if(Grip)return false;
        Grip=MakeShared<FQilanRallyGrip>();
        Grip->Palm=Part;
        Part->SetVisibility(false);
        return true;
    }
    for(int32 I=0;I<int32(UE_ARRAY_COUNT(QTennis::Names));++I)if(Name==QTennis::Names[I])
    {
        if(Parts[I].IsValid())return false;
        Parts[I]=Part;
        if(I==6)Part->SetCastShadow(false);
        return true;
    }
    for(int32 I=0;I<QRally::Pads;++I)if(Name==FString::Printf(TEXT("RallyPad%d"),I))
    {
        if(Pad[I].IsValid() || !Initial[0].GetLocation().Equals(QTennis::Site(QRally::centre(I)),.015))return false;
        Pad[I]=Part;Origin[I]=Initial[0];return true;
    }
    return false;
}
bool FQilanRally::Setup()
{
    View=Owner.Stations.IndexOfByPredicate([](const auto& M){return M.Name==TEXT("RallyPlay");});
    if(View<0)return !Parts[0].IsValid();
    if(!Owner.Hands)return false;
    for(const auto& P:Parts)if(!P.IsValid())return false;
    for(const auto& P:Pad)if(!P.IsValid())return false;
    for(const auto& P:Digits)if(!P.IsValid())return false;
    const auto& S=Owner.Stations[View];
    if(!S.Seat || !S.HasLanding || !S.Eye.Equals(QTennis::Site(QRally::Seat),.01) ||
       !S.Walk.Equals(QTennis::Site(QRally::Aisle),.12))return false;
    if(!Grip || !Palm || !Grip->Pair() || !Palm->Pair())return false;
    Fitted=true;
    SetLineup(false,false);Pose();Controls();Counter();
    return true;
}
bool FQilanRally::Player() const{return Own(Owner.Station) && Owner.bSeated;}
bool FQilanRally::Nearby() const
{
    return Player() || (Fitted && !Owner.bSeated && !Owner.bFly && !Owner.bInCar && !Owner.WetLane &&
       Owner.Leap==0. && Owner.LeapSpeed==0. && QRally::area(QTennis::Point(Owner.GetActorLocation())));
}
bool FQilanRally::Line() const{return Owner.MEP.Live(QSupply::PRally);}
bool FQilanRally::Carrying() const
{
    return Owner.Hands && (Owner.Hands->Holding>=0 || Owner.Hands->TestingDrops || Owner.Hands->Lower.Run);
}
bool FQilanRally::Load(int32 PlaceIndex) const
{
    using namespace QTennis;
    for(const auto& Item:Owner.Hands->Items)
    {
        const auto* Shape=Item.Shape.Get();
        if(!Shape || Shape->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        const auto Center=QTennis::Point(Shape->GetComponentLocation());
        if(std::abs(Center.x)>2.76 || std::abs(Center.y)>4.13 || std::abs(Center.z)>2.36)continue;
        const auto Q=Shape->GetComponentQuat();
        // Half sizes belong to the box axes. Rotate the axes, not the unsigned lengths.
        const FVector Span=Shape->GetScaledBoxExtent();
        const QClear::OBB Body={Center,{Span.X*.01,Span.Y*.01,Span.Z*.01},
                                {Vector(Q.GetAxisX()),Vector(Q.GetAxisY()),Vector(Q.GetAxisZ())}};
        if(PlaceIndex==2?QRally::tableBusy(Body):QRally::occupied(PlaceIndex,Body))return true;
    }
    return false;
}
bool FQilanRally::Accessible() const
{
    return (Nearby() || Spectator()) && !Player() && !Carrying() && !Load(0) && !Load(-1);
}
bool FQilanRally::Enter()
{
    if(!Fitted)return false;
    if(Player())return true;
    if(Carrying()){Alert(QRally::FreeHands);return false;}
    if(Load(0) || Load(-1)){Alert(QRally::Occupied);return false;}
    Owner.Stations[View].Walk=QTennis::Site(QRally::Aisle);
    return true;
}
bool FQilanRally::Exit()
{
    if(!Player())return true;
    if(Carrying()){Alert(QRally::FreeHands);return false;}
    for(int32 Side:{-1,1})
    {
        if(Load(Side))continue;
        auto Rest=QRally::Aisle;
        Rest.x=std::abs(Rest.x)*Side;
        const FVector Floor=QTennis::Site(Rest);
        FVector P=Floor+FVector(0.,0.,152.);
        double Base=Floor.Z;
        if(!Owner.TryStep(P,P,Base) || std::abs(Base-Floor.Z)>1.7)continue;
        Owner.Stations[View].Walk=Floor;
        return true;
    }
    Alert(QRally::Occupied);return false;
}
void FQilanRally::Change(int32 Next)
{
    if(!Fitted)return;
    // The gallery controls the spectator UI, never the robots' attendance.
    const bool Exhibition=!Own(Next) && Owner.TableRobot(0) && Owner.TableRobot(1);
    const bool Occupied=Own(Next) || Exhibition;
    if(Occupied==Round.present && Exhibition==RobotDemo &&
       Round.robots[0].enabled==(Owner.TableRobot(0)!=nullptr))return;
    StopLocalSound();
    SetLineup(Exhibition,Occupied);
    if(!Round.present || RobotDemo)
    {
        NativeStroke=0;NativeCoverUntil=0.;
        Grip->Show(false);Palm->Show(false);Round.homeHandVisible=false;
    }
    NeedsPose=true;Recheck=0.;Watched=false;
}
void FQilanRally::Controls()
{
    for(int32 I=0;I<QRally::Pads;++I)
    {
        const double U=QRally::ease(Pressure[I]*11.);
        Pad[I]->SetWorldLocation(Origin[I].GetLocation()-QTennis::Axis(QRally::PanelOut)*(.231*U));
    }
}
void FQilanRally::Pose()
{
    using namespace QTennis;
    Place(Parts[0].Get(),Round.home.p,Round.home.handle,Round.home.normal);
    Place(Parts[1].Get(),Round.other.p,Round.other.handle,Round.other.normal);
    Place(Parts[2].Get(),Round.ball,Round.ballX,Round.ballZ);
    // The dedicated movable net carries four scalars on primitive slots
    // 9..12. They follow the same substep time as the ball even on pause.
    // No dynamic material allocation, per-tick transform or frame timer.
    bool CurrentWave=false;
    if(Round.active() || Round.paused)
    {
        constexpr uint64 Slots=UE_ARRAY_COUNT(Round.impacts);
        const uint64 LastEvent=Round.impactId;
        for(uint64 I=LastEvent;I>0 && LastEvent-I<Slots;--I)
        {
            const auto& Hit=Round.impacts[(I-1)%Slots];
            const double Age=Round.impactTime-Hit.time;
            if(Hit.id!=I || Age>.49)break;
            if(Hit.kind!=QRally::HitKind::NetCloth && Hit.kind!=QRally::HitKind::Tape)continue;
            const double Energy=FMath::Min(1.,FMath::Abs(Hit.pushY)*.131);
            const double Gain=(Hit.kind==QRally::HitKind::NetCloth?5.25:2.66)*FMath::Sqrt(Energy);
            if(Gain<.025)continue;
            const TArray<float> Band={float(100.*Hit.p.x),float(100.*Hit.p.z),float(Age),float(Gain*(Hit.pushY<0.?-1.:1.))};
            Parts[7]->SetCustomPrimitiveDataFloatArray(9,Band);
            CurrentWave=true;
            break;
        }
    }
    if(WeaveMoving && !CurrentWave)Parts[7]->SetCustomPrimitiveDataFloat(12,0.f);
    WeaveMoving=CurrentWave;
    const bool Robot=PoseRobot(0);
    PoseRobot(1);
    // Preserve the powered floor rail, table, both paddles and score display.
    // No second actuator may appear behind the actual moving machine.
    for(int32 I=3;I<=5;++I)
        if(auto* Part=Parts[I].Get();Part && Part->IsVisible()==Robot)
        {
            Part->SetVisibility(!Robot);
            Part->SetVisibleInRayTracing(!Robot);
            Part->SetCastShadow(!Robot);
        }
    if(!Robot)
    {
        const auto Arm=QRally::follower(Round.other);
        Place(Parts[3].Get(),Arm.base,{1.,0.,0.},{0.,0.,1.});
        Place(Parts[4].Get(),Arm.base,{1.,0.,0.},Arm.joint-Arm.base);
        Place(Parts[5].Get(),Arm.joint,{1.,0.,0.},Arm.wrist-Arm.joint);
    }
    NeedsPose=false;
}
void FQilanRally::Counter()
{
    const auto& Points=Round.score;
    const int32 Stamp=Points.us*10000+Points.them*2+(Points.first==QRally::Home?1:0);
    if(Stamp==PriorScore)return;
    PriorScore=Stamp;
    for(int32 K=0;K<2;++K)
    {
        TArray<FTransform> Next=Sockets[K];
        for(int32 I=0;I<Next.Num();++I)if(QRally::lit(Points,I,K==1))
            Next[I].AddToTranslation(FVector(100.*QRally::SegmentMove,0.,0.));
        Digits[K]->BatchUpdateInstancesTransforms(0,Next,false,true,true);
    }
    const int32 Lead=Points.complete()?Points.last:Points.service();
    Parts[6]->SetWorldLocation(QTennis::Site({1.388-.141*Lead,-1.8434,.437}));
}
void FQilanRally::Alert(int32 Reason)
{
    Round.reject(Reason);Owner.NextSignal=0.f;
}
int32 FQilanRally::Select(const FVector& Eye,const FVector& Dir,double& Distance) const
{
    if(!Nearby())return -1;
    double Range=Distance*.01;
    const int32 Id=QRally::pick(QTennis::Point(Eye),QTennis::Vector(Dir),Range,Player(),Round.home);
    if(Key(Id))Distance=Range*100.;
    return Id;
}
void FQilanRally::Click(int32 Id,const QRally::Aimpoint& Choice,int32 Style)
{
    if(!Fitted || !Key(Id))return;
    if(RobotDemo && Spectator() && Owner.QueuedStation<0)
    {
        if(Id==QRally::Join){if(Enter())Owner.GoTo(View);return;}
        if(Id==QRally::Hold && !RobotStopped)
        {
            Round.option(QRally::Hold);Owner.NextSignal=0.f;return;
        }
    }
    if(!Nearby() || Owner.QueuedStation>=0){Alert(QRally::MoveCloser);return;}
    if(Carrying() && Id!=QRally::Hold){Alert(QRally::FreeHands);return;}
    const int32 Cap=QRally::physical(Id);
    if(Cap>=0){Pressure[Cap]=.196;Controls();}
    Owner.NextSignal=0.f;
    if(Id==QRally::Join)
    {
        if(Player())return;
        const FVector At=Owner.GetActorLocation();
        const FVector End=QTennis::Site(QRally::Aisle);
        if(FVector::DistSquared2D(At,End)>131.*131.){Alert(QRally::MoveCloser);return;}
        if(!Enter())return;
        double Base=Owner.FootZ;
        FVector Previous=At;
        const int32 N=FMath::Max(1,FMath::CeilToInt(FVector::Dist2D(At,End)/5.));
        for(int32 J=1;J<=N;++J)
        {
            FVector P=FMath::Lerp(At,End,double(J)/N);
            P.Z=Base+152.;
            if(!Owner.TryStep(Previous,P,Base)){Alert(QRally::Occupied);return;}
            Previous=P;
        }
        Owner.GoTo(View);return;
    }
    if(Id==QRally::Depart)
    {
        if(Player())Owner.StandUp();else Alert(QRally::StepUp);
        return;
    }
    if(Id==QRally::Lights)
    {
        Dim=Dim==0?2:Dim-1;
        Owner.NextLamps=0.f;Owner.bAdjusting=true;return;
    }
    if(!Player()){Alert(QRally::StepUp);return;}
    Round.supply(Line());
    if((Blocked=Load(2)) && Id!=QRally::Reset){Alert(QRally::Occupied);return;}
    if(Id==QRally::Strike || Id==QRally::Port || Id==QRally::Centre || Id==QRally::Starboard)
    {
        using Stroke=QRally::Brush::Stroke;
        const Stroke Requested=Style==1?Stroke::Loop:Style==2?Stroke::Chop:Stroke::Normal;
        Stroke Prepared=Stroke::Normal;
        if(QRally::Brush::cue(Round,Choice,Requested,&Prepared))
        {
            BrushSerial=Round.serial;
            BrushType=Prepared==Stroke::Loop?1:Prepared==Stroke::Chop?2:0;
            // Serve setup is always conventional. Only report an accepted
            // return that could not safely use the requested spin.
            if(!Owner.bStreaming)
                NativeCoverUntil=Round.phase==QRally::Playing && Requested!=Stroke::Normal &&
                    Prepared==Stroke::Normal ? Round.impactTime+1.10 : 0.;
        }
    }
    else Round.option(Id);
    NeedsPose=true;
}
void FQilanRally::Press(int32 Id)
{
    const double Side=Id==QRally::Port?-.826:Id==QRally::Starboard?.826:0.;
    // The same path receives the physical paddle and the six panel keys.
    // Pixel Streaming supplies its own explicit per-action stroke.
    Click(Id,{Side,Side==0.?.471:.673},!Owner.bStreaming && Player()?NativeStroke:0);
}
void FQilanRally::ChooseReturn(int32 Style)
{
    if(!Owner.bStreaming && Player() && Style>=0 && Style<=2)NativeStroke=Style;
}
FString FQilanRally::NativeChoice() const
{
    const TCHAR* Selection=NativeStroke==1?TEXT("1 Normal  [2 Topspin]  3 Chop"):
                           NativeStroke==2?TEXT("1 Normal  2 Topspin  [3 Chop]"):
                                           TEXT("[1 Normal]  2 Topspin  3 Chop");
    return FString::Printf(TEXT("%s  %s"),Round.guided?TEXT("Slow"):TEXT("Match"),Selection);
}
FString FQilanRally::NativeScore() const
{
    const auto& M=Round;
    const TCHAR* Prompt=TEXT("Watch the ball");
    if(!M.power)Prompt=TEXT("Table power off");
    else if(Blocked || M.why==QRally::Occupied)Prompt=TEXT("Clear the playing area");
    else if(M.why==QRally::FreeHands)Prompt=TEXT("Put down the item");
    else if(M.reset>0.)Prompt=TEXT("N again to restart");
    else if(M.paused)Prompt=TEXT("P to resume");
    else if(M.rematchQueued)Prompt=TEXT("Next game queued");
    else if(M.phase==QRally::Game)Prompt=M.score.us>M.score.them?
        TEXT("You win  N next game"):TEXT("You lost  N next game");
    else if(M.phase==QRally::Ready)Prompt=M.score.service()==QRally::Home?TEXT("J to serve"):TEXT("J to receive");
    else if(M.phase==QRally::Between)Prompt=M.provisional==0?TEXT("Let     Serve again"):
        M.provisional==QRally::Home?TEXT("Your point"):TEXT("Opponent's point");
    else if(M.canTap())Prompt=TEXT("Return now");
    else if(M.why==QRally::Busy)Prompt=TEXT("Wait until point ends");
    else if(M.phase==QRally::Rising)Prompt=TEXT("Watch the serve");
    else if(M.why==QRally::Late)Prompt=TEXT("Too late");
    else if(M.impactTime<NativeCoverUntil)Prompt=TEXT("Normal save selected");
    else if(M.swing.armed && M.swing.side==QRally::Home && BrushSerial==M.serial)
        Prompt=BrushType==1?TEXT("Topspin ready"):BrushType==2?TEXT("Chop ready"):TEXT("Normal return ready");
    else if(M.waiting() || M.why==QRally::Early)Prompt=TEXT("Get ready");
    return FString::Printf(TEXT("You %d - %d   %s"),M.score.us,M.score.them,Prompt);
}
bool FQilanRally::Input(const FString& Op)
{
    if(!Fitted)return false;
    if(Op==TEXT("rally_demo"))
    {
        const int32 Gallery=Owner.Stations.IndexOfByPredicate([](const auto& P)
            {return P.Name==TEXT("GalbotRally");});
        if(RobotGallery(Gallery) && Owner.QueuedStation<0 && Exit())Owner.GoTo(Gallery);
        return true;
    }
    for(int32 Id=QRally::Join;Id<QRally::Limit;++Id)
        if(Op.Equals(QTennis::Tags[Id-QRally::Join],ESearchCase::CaseSensitive)){Press(Id);return true;}
    QRally::Aimpoint Target;
    const int32 Style=QRally::parseStroke(*Op,Target);
    if(!Style && !QRally::parseShot(*Op,Target))return false;
    Click(QRally::Strike,Target,Style);
    return true;
}
void FQilanRally::Tick(double Dt)
{
    if(!Fitted)return;
    const bool Human=Player(),Observer=Spectator();
    const bool Here=Human || Observer || Nearby(),Feed=Line();
    const bool Exhibit=!Human && Owner.TableRobot(0) && Owner.TableRobot(1);
    if((Human||Exhibit)!=Round.present || Exhibit!=RobotDemo || Round.robots[0].enabled!=(Owner.TableRobot(0)!=nullptr))
        Change(Human?Owner.Station:INDEX_NONE);
    Owner.MEP.Frame.Load(QSupply::PRally,Round.live()?42.:4.4);
    if(Feed!=Round.power){Round.supply(Feed);Round.robotStep(0.);NeedsPose=true;}
    bool Moved=false;
    for(double& T:Pressure)if(T>0.){Moved=true;T=FMath::Max(0.,T-Dt);}
    if(Moved)Controls();
    if(Round.present)
    {
        Recheck-=Dt;
        if(Recheck<=0.)
        {
            Blocked=Load(2);Recheck=Round.live()?.067:.25;
        }
        if(Owner.bViewerConfirmed && Round.active())Watched=true;
        const bool Halt=Blocked || (Human && (Carrying() || (Watched && Owner.bIdleStream)));
        if(RobotDemo)
        {
            if(Halt){RobotStopped=true;Round.paused=true;}
            else if(RobotStopped || !Here || Owner.bIdleStream){RobotStopped=false;Round.paused=false;}
        }
        if(Round.active() && Halt)
        {
            Round.paused=true;
            Alert(Blocked?QRally::Occupied:Carrying()?QRally::FreeHands:QRally::Deadline);
        }
        if(!Round.active())Watched=false;
    }
    else if(!NeedsPose && !Moved && Round.feedback<=0.)return;
    const bool Active=Round.active();
    const auto Before=Round.impactId;
    const bool Enabled=Here && !RobotDemo && Feed && Grip && Grip->Ready && Palm && Palm->Ready;
    const bool OnCourt=Enabled && Round.gripAllowed();
    const QTennis::V Below=OnCourt?FQilanRallyGrip::Fall(Owner.GetActorRotation(),Owner.Lens->FieldOfView):QTennis::V{};
    const bool Coming=Round.readyToServe() || (Round.phase==QRally::Between && !Round.endInHand && Round.score.service()==QRally::Home);
    const bool Clearance=!Coming || (QRally::OpenService::approach(.72).p-QRally::Seat).dot(Below)>.19;
    Round.homeHandVisible=OnCourt && Clearance && FQilanRallyGrip::Framed(Round.framingPose(),Below);
    if(Round.syncService())NeedsPose=true;
    // The gym pocket can be part-way through a move when a spent ball
    // escapes the open doorway. Read travel in metres from the visible leaf.
    if(Round.present)
    {
        Round.play.fitnessOffset=0.;
        for(const auto& Door:Owner.Sliders)
        {
            if(Door.Name!=TEXT("PocketFitness"))continue;
            if(const auto* Leaf=Door.Panel.Get())
            {
                const double Shift=Leaf->GetComponentLocation().X-Door.Closed.GetLocation().X;
                Round.play.fitnessOffset=FMath::Clamp(.01*Shift,0.,1.181);
            }
            break;
        }
    }
    if(RobotDemo)
    {
        const int32 Sequence=Round.serial;
        Round.exhibit(Dt);
        NeedsPose|=Sequence!=Round.serial;
    }
    else Round.tick(Dt);
    if(OnCourt || Grip->Shown || Palm->Shown)
    {
        const bool InView=OnCourt && Round.gripAllowed() && Clearance && FQilanRallyGrip::Framed(Round.home,Below);
        Grip->Draw(Round.home,Below,InView);
        Round.homeHandVisible=Grip->Shown;
        QRally::Pose Left{};
        const bool Offer=InView && Round.freeHand(Left) && FQilanRallyGrip::Framed(Left,Below,true);
        Palm->Draw(Left,Below,Offer);
    }
    if(Here && Before!=Round.impactId)Owner.NextSignal=0.f;
    if(LocalSound || (Here && !Owner.bStreaming && Before!=Round.impactId))LocalContacts(Before,Dt);
    if(NeedsPose || Active || (RobotDemo && Round.active()))
    {
        Pose();Counter();
        if(Here)Owner.NextSignal=FMath::Min(Owner.NextSignal,.074f);
    }
    if(Here && (Round.reset>0. || Round.feedback>0.))Owner.NextSignal=FMath::Min(Owner.NextSignal,.122f);
}
FString FQilanRally::Status() const
{
    if(!Fitted)return FString();
    if(!Nearby() && !Spectator())return FString::Printf(TEXT(",\"rally\":{\"near\":0,\"play\":0,\"why\":%d,\"spectatorHits\":%llu}"),Round.why,static_cast<uint64>(Round.impactId));
    const auto& M=Round;
    const auto& P=M.play;
    const auto& S=M.score;
    // Time belongs to the physics integrator. Carry consecutive contacts so
    // one late network update cannot erase a serve, a net clip or a bounce.
    FString Sound;
    if(Player() || RobotDemo)
    {
        Sound.Reserve(572);
        // The first rally starts before any ball-to-video timing samples
        // exist. Tell the receiver which prior to use without exposing the URL.
        static const bool Avc=[](){
            FString Codec;
            return FParse::Value(FCommandLine::Get(),TEXT("PixelStreamingEncoderCodec="),Codec)
                && Codec.Equals(TEXT("H264"),ESearchCase::IgnoreCase);
        }();
        if(Avc)Sound+=TEXT(",\"avc\":1");
        Sound.Appendf(TEXT(",\"brush\":1,\"stroke\":%d,\"omega\":[%.2f,%.2f,%.2f]"),
                      BrushSerial==M.serial?BrushType:0,P.ball.w.x,P.ball.w.y,P.ball.w.z);
        Sound.Appendf(TEXT(",\"openPalm\":%d,\"liftStep\":%d"),int32(Palm && Palm->Shown),M.palmTick);
        Sound.Appendf(TEXT(",\"grip\":%d"),int32(Grip && Grip->Shown && M.homeHandVisible));
        Sound.Appendf(TEXT(",\"impacts\":[%llu,%.5f,["),static_cast<uint64>(M.impactId),M.impactTime);
        constexpr uint64 Count=UE_ARRAY_COUNT(M.impacts);
        const uint64 Start=M.impactId>=Count?M.impactId-Count+1:1;
        bool Comma=false;
        for(uint64 Index=Start;Index<=M.impactId;++Index)
        {
            const auto& E=M.impacts[(Index-1)%Count];
            if(E.id!=Index || M.impactTime-E.time>1.25)continue;
            const auto Pnt=QRally::world(E.p);
            if(Comma)Sound.AppendChar(TEXT(','));
            Sound.Appendf(TEXT("[%llu,%d,%.5f,%.4f,%.4f,%.4f,%.3f,%.3f,%.5f]"),
                          Index,int32(E.kind),E.time,Pnt.x,Pnt.y,Pnt.z,E.normal,E.tangent,E.offset);
            Comma=true;
        }
        // Newest first, indexed by head-id. Keep all nine measured fields
        // unchanged for existing viewers, including any still in a pause.
        Sound+=TEXT("]],\"takes\":\"");
        for(uint64 Step=0;Step<FMath::Min<uint64>(Count,M.impactId);++Step)
        {
            const uint64 Id=M.impactId-Step;
            const auto& Hit=M.impacts[(Id-1)%Count];
            Sound.AppendChar(static_cast<TCHAR>('0'+(Hit.id==Id?Hit.take:0)));
        }
        Sound.AppendChar(TEXT('"'));
    }
    Sound.Appendf(TEXT(",\"galbot\":%d,\"auto\":%d"),int32(RobotShown[0]==1)+int32(RobotShown[1]==1),int32(RobotDemo));
    return FString::Printf(
        TEXT(",\"rally\":{\"near\":1,\"play\":%d,\"power\":%d,\"lamp\":%d,\"lit\":%d,\"assist\":%d,\"phase\":%d,\"pause\":%d,\"me\":%d,\"bot\":%d,\"serve\":%d,")
        TEXT("\"hit\":%d,\"best\":%d,\"turn\":%d,\"tap\":%d,\"arm\":%d,\"eta\":%.3f,\"now\":%.3f,\"last\":%d,\"end\":%d,\"let\":%d,\"side\":%d,")
        TEXT("\"land\":%d,\"across\":%d,\"net\":%d,\"b\":[%.4f,%.4f,%.4f],\"v\":[%.3f,%.3f,%.3f],\"count\":%d,\"seq\":%d,\"reset\":%.2f,\"why\":%d,\"cargo\":%d%s}"),
        int32(Player()),int32(M.power),Dim,int32(Owner.Powered(9) && Dim>0),int32(M.guided),M.phase,int32(M.paused),S.us,S.them,S.service(),
        M.hits,M.best,int32(M.waiting()),int32(M.active() && M.canTap()),int32(M.flying() && M.swing.armed),FMath::Max(0.,M.timeLeft()),M.duration,
        M.provisional,M.outcome,M.lets,P.hitter,P.contacts,int32(P.crossed),int32(P.kiss),M.ball.x,M.ball.y,M.ball.z,
        P.ball.v.x,P.ball.v.y,P.ball.v.z,M.contact,M.serial,M.reset,M.why,int32(Player() && Blocked),*Sound);
}
