// Included after QilanHob.inl so the same front-left thermostat, water
// service and liquid solver are used for the robot and the visitor.
#include "QilanBrewer.h"
#include "QilanLids.h"
#include "QilanPlumbing.h"
#include "RobotLifeRig.h"
#include "Components/BoxComponent.h"

namespace QBrewerPose
{
constexpr int32 LinkCount=46;
using FPose=FTransform[LinkCount];

// Keep both bone lengths, bend in the pole plane and move every attached
// segment with its joint. The wrist/ankle orientation follows its target.
static void Bend(FPose& P,int32 A,int32 B,int32 C,const FVector& Goal,
                 const FVector& Pole,const FQuat& EndRotation,int32 First,int32 Last)
{
    const FVector Base=P[A].GetLocation(),Joint=P[B].GetLocation(),Tip=P[C].GetLocation();
    const double U=FVector::Distance(Joint,Base),V=FVector::Distance(Tip,Joint);
    if(U<.01 || V<.01 || (Goal-Base).IsNearlyZero())return;
    const FVector Dir=(Goal-Base).GetSafeNormal();
    const double D=FMath::Clamp(FVector::Distance(Goal,Base),FMath::Abs(U-V)+.0001,U+V-.0001);
    const double Along=(D*D+U*U-V*V)/(2.*D);
    const FVector Axis=(Pole-Dir*FVector::DotProduct(Pole,Dir)).GetSafeNormal();
    const FVector Mid=Base+Dir*Along+Axis*FMath::Sqrt(FMath::Max(0.,U*U-Along*Along));
    const FVector End=Base+Dir*D;
    const FQuat Upper=FQuat::FindBetweenNormals((Joint-Base).GetSafeNormal(),(Mid-Base).GetSafeNormal());
    const FQuat Lower=FQuat::FindBetweenNormals((Tip-Joint).GetSafeNormal(),(End-Mid).GetSafeNormal());
    const FQuat Wrist=(EndRotation*P[C].GetRotation().Inverse()).GetNormalized();
    const FTransform R1(Upper,Base-Upper.RotateVector(Base));
    const FTransform R2(Lower,Mid-Lower.RotateVector(Joint));
    const FTransform R3(Wrist,End-Wrist.RotateVector(Tip));
    for(int32 K=A;K<B;++K)P[K]=P[K]*R1;
    for(int32 K=B;K<C;++K)P[K]=P[K]*R2;
    P[C]=P[C]*R3;
    for(int32 K=First;K<=Last;++K)P[K]=P[K]*R3;
}

static FTransform Root(const QBrewer::Route& Path,const FVector& Origin,double Down=0.)
{
    const FQuat Rot=FRotator(0.,Path.Yaw,0.).Quaternion();
    return FTransform(Rot,FVector(Path.X,Path.Y,Origin.Z-Down)-Rot.RotateVector(Origin));
}

// Each foot rests at a fixed world point during support. Rewinding the same
// track naturally reverses the gait on the return trip. No actor root warp.
static void Feet(FPose& P,const FPose& Start,bool Serve,double Time,const FTransform& Body)
{
    constexpr double Stride=.384;
    for(int32 Side=0;Side<2;++Side)
    {
        const double Offset=Side*Stride*.5;
        const double A=FMath::FloorToDouble((Time-Offset)/Stride)*Stride+Offset;
        const double Alpha=QPour::Sat((Time-A)*2./Stride-1.);
        const FVector Base=Start[1].GetLocation();
        const int32 Hip=3+6*Side,Ankle=Hip+3;
        const FTransform From=Start[Ankle]*Root(QBrewer::Path(Serve,A+.25*Stride),Base);
        const FTransform To=Start[Ankle]*Root(QBrewer::Path(Serve,A+1.25*Stride),Base);
        const double Span=FVector::Distance(From.GetLocation(),To.GetLocation());
        const double T=QBrewer::Ease(Alpha);
        FVector Point=FMath::Lerp(From.GetLocation(),To.GetLocation(),T);
        Point.Z+=FMath::Min(4.15,Span*.27)*FMath::Sin(UE_DOUBLE_PI*T);
        const FQuat Rotation=FQuat::Slerp(From.GetRotation(),To.GetRotation(),T).GetNormalized();
        Bend(P,Hip,Hip+2,Ankle,Point,Body.TransformVectorNoScale(FVector(0.,-1.,0.)),Rotation,Ankle+1,Ankle+1);
    }
}

static FTransform Walk(FPose& P,const FPose& Start,const QBrewer::Route& Path,bool Serve,double Time)
{
    const auto Tail=QBrewer::Path(Serve,Time-.16),Nose=QBrewer::Path(Serve,Time+.16);
    const double Travel=FMath::Abs(Tail.X-Nose.X)+FMath::Abs(Tail.Y-Nose.Y)+.2*FMath::Abs(Tail.Yaw-Nose.Yaw);
    const double Flex=QBrewer::Ease(Travel/12.)*(1.65+.38*FMath::Cos(Time*(4.*UE_DOUBLE_PI/.384)));
    const FTransform Body=Root(Path,Start[1].GetLocation(),Flex);
    for(int32 K=0;K<LinkCount;++K)P[K]=Start[K]*Body;
    Feet(P,Start,Serve,Time,Body);
    return Body;
}

static FTransform Carry(FPose& P,const FPose& Start,const QBrewer::Program& Run,
                        const FTransform& Home,const FVector& Pivot,const FVector& Spout,
                        const FVector& Rim,double Angle,double Hinge)
{
    const bool Serve=Run.AtCup();
    const auto Path=QBrewer::Path(Serve,Run.Walk);
    const FTransform Body=Walk(P,Start,Path,Serve,Run.Walk);
    const FVector Ahead=Home.GetUnitAxis(EAxis::X);
    FTransform Pot=Home*Root(Path,Start[1].GetLocation());
    if(Serve)
    {
        // Keep the spout over the near side of the actual bowl while the
        // vessel tips. The falling parcels have to cross its rim to count.
        const FQuat Tip(FVector::CrossProduct(FVector::UpVector,Ahead).GetSafeNormal(),Angle);
        Pot.SetRotation((Tip*Home.GetRotation()).GetNormalized());
        const FVector Lip=Rim+FVector(0.,0.,17.8)-Ahead*3.06;
        const FVector Above=Lip-Pot.GetRotation().RotateVector(Pivot+Spout);
        const FVector Lifted=Home.GetLocation()+FVector(0.,0.,Path.Lift*9.2);
        Pot.SetLocation(FMath::Lerp(Lifted,Above+FVector(0.,0.,(1.-Path.Lower)*6.5),Path.Reach));
    }
    else
    {
        const FVector Lifted=Pot.GetLocation()+Body.TransformVectorNoScale(FVector(0.,5.1,8.3))*Path.Lift;
        const FVector Above(2961.5,1075.35,118.-22.7*Path.Lower);
        const FVector Below=FMath::Lerp(Lifted,Above,Path.Reach);
        // Use the existing kitchen mixer inlet, offset from the pivot to
        // keep the stream in the clear arc between the lid and bail.
        Pot.SetLocation(FMath::Lerp(Below,FVector(2960.485,1059.59,95.3),
                                   QBrewer::Ease(Run.Slide/QBrewer::ToTap)));
        Pot.SetRotation(FQuat::Slerp(Pot.GetRotation(),Home.GetRotation(),Path.Reach).GetNormalized());
    }
    // Frame 246 has a measured left palm contact on the wooden bail.
    const FTransform Hand=Start[22].GetRelativeTransform(Home)*Pot;
    const FVector Grip=Pot.TransformPosition(Pivot+FVector(0.,0.,23.9));
    const FQuat Around(FVector::UpVector,FMath::DegreesToRadians(Serve?0.:23.*Path.Reach));
    const FVector Shift(13.*FMath::Sin(Hinge),0.,13.*(FMath::Cos(Hinge)-1.));
    const FVector Goal=Grip+Around.RotateVector(Hand.GetLocation()-Grip)+Pot.TransformVectorNoScale(Shift);
    const FVector Pole=P[19].GetLocation()-P[17].GetLocation();
    Bend(P,17,19,22,Goal,Pole,(Around*Hand.GetRotation()).GetNormalized(),38,45);
    return Pot;
}
}

struct FQilanGalley::FBrew
{
    int32 Cup=INDEX_NONE;
    QBrewer::Program Run;
    QBrewer::Reading Read;
    double Drank=0.,Dose=0.,Tea=0.,Angle=0.;
    bool Gas=false,Power=false;
    double FreeWalk=0.,LetGo=-1.;
    bool FromCup=false;
    // The gripping hand must not block its own lid sweep. Leave the torso,
    // other arm, fixtures and other hand-held items in the collision scene.
    TArray<TWeakObjectPtr<UBoxComponent>> Grip;
    void Restore()
    {
        for(const auto& Piece:Grip)if(auto* Hit=Piece.Get())
            Hit->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
        Grip.Reset();
    }
};

void FQilanGalley::ManualRange()
{
    if(Brew)Brew->Run.ManualRange();
}

bool FQilanGalley::DrinkTea()
{
    if(!Brew || !Owner.Hands || Owner.Hands->Holding>=0 || Owner.Hands->Bail.Phase ||
       !Owner.Stations.IsValidIndex(Owner.Station) || Owner.Stations[Owner.Station].Name!=TEXT("G1Kettle") ||
       FVector::DistSquared(Owner.GetActorLocation(),Owner.Stations[Owner.Station].Eye)>FMath::Square(210.))
        return false;
    const bool Accepted=Brew->Run.Sip(Brew->Read);
    if(Accepted)Owner.NextSignal=0.f;
    return Accepted;
}

FString FQilanGalley::BrewStatus()const
{
    if(!Brew)return FString();
    const auto& B=*Brew;
    const auto& I=B.Read;
    return FString::Printf(TEXT(",\"brew\":{\"phase\":\"%s\",\"step\":%d,\"cup\":%.3f,\"kettle\":%.3f,\"temp\":%.2f,\"tea\":%.2f,\"cups\":%d,\"drank\":%.3f,\"ready\":%d,\"tap\":%d,\"water\":%d,\"power\":%d,\"gas\":%d,\"owned\":%d,\"dose\":%.6f}"),
        ANSI_TO_TCHAR(QBrewer::Label(B.Run.S)),int32(B.Run.S),I.Cup,I.Ml,I.Celsius,B.Tea,B.Run.Cups,
        B.Drank,int32(B.Run.CanSip(I)),int32(I.Valve),int32(I.Pressure),int32(B.Power),int32(B.Gas),int32(B.Run.Fire),B.Dose);
}

void FQilanGalley::StepBrewer(FRobotRig& Rig,double Dt)
{
    if(Rig.Links()!=QBrewerPose::LinkCount || Rig.Frames<1021 || Rig.Rate!=60 ||
       !Ready || !Owner.Hands || !Owner.Hands->Drinks || !Owner.Plumbing || !Range || !Range->Installed)
    {
        Rig.Pose(Dt);return;
    }
    auto& Hands=*Owner.Hands;
    auto& Drinks=*Hands.Drinks;
    if(!Brew)
    {
        Brew=MakeShared<FBrew>();
        Brew->Cup=Hands.Items.IndexOfByPredicate([](const auto& V){return V.ID==TEXT("KitchenTeaCup");});
    }
    auto& B=*Brew;
    const int32 K=Range->Article[0];
    auto* C=Drinks.Cup(B.Cup);
    auto* Pot=Drinks.Cup(K);
    if(!Pot || !C || !Pot->Lid || !Hands.Items.IsValidIndex(K) || !Hands.Items.IsValidIndex(B.Cup))
    {
        Rig.Pose(Dt);return;
    }
    auto& M=Range->Sim;
    auto& Zone=M.U[1];
    auto& Bowl=Hands.Items[B.Cup];
    auto& V=Hands.Items[K];
    auto& Run=B.Run;
    auto& I=B.Read;
    B.Power=M.Electric;B.Gas=M.Header && M.Gas;
    B.Tea=C->Bath.Heat.Celsius;B.Dose=C->Drink.TeaDose();B.Drank=Drinks.Sipped.Ml;
    I.Ml=Pot->Drink.Ml;I.Cup=C->Drink.Ml;I.Capacity=Pot->Shape.Capacity;I.CupCapacity=C->Shape.Capacity;
    I.Rate=Sim.Rate;
    I.Celsius=Pot->Bath.Heat.Celsius;I.Open=Pot->Lid->Open();I.Shut=Pot->Lid->Shut();
    // Peer loss precedes the frame-rate limiter's nine-second grace period.
    // Stop the robot's own services at the first confirmed loss.
    I.Present=!Owner.bStreaming || (!Owner.bIdleStream && Owner.bViewerConfirmed);
    I.Supply=M.Ready();I.Valve=Owner.Plumbing->IsOpen(0);I.Pressure=Owner.MEP.Tap(0)>.01;
    I.AtHob=Zone.Load==0;I.On=Zone.On;I.Boiled=Zone.Message==QHob::EMessage::Done;
    // Keep the two existing guided kettle views available for manual use.
    // Dynamic bodies stay dynamic until a stationary, aligned kettle is
    // picked up again. Never retrieve a moved vessel from elsewhere.
    const bool Guided=Hands.BailHere();
    if(Guided)Run.Delay=FMath::Max(Run.Delay,1.5);
    const bool Parked=V.Active && !V.Broken && V.Shape.IsValid() && !Guided && !Hands.Mode &&
        I.AtHob && V.Shape->GetPhysicsLinearVelocity().SizeSquared()<.16 &&
        V.Shape->GetPhysicsAngularVelocityInRadians().SizeSquared()<.001 &&
        FVector::DistSquared(V.Shape->GetComponentLocation(),V.Home.GetLocation())<FMath::Square(.85) &&
        V.Shape->GetComponentQuat().AngularDistance(V.Home.GetRotation())<FMath::DegreesToRadians(2.);
    I.PotBusy=V.Broken || !V.Shape.IsValid() || (V.Active && !Parked) || Hands.Holding==K || Hands.Stowed==K ||
        Hands.Bail.Phase!=0 || Pot->Bath.Any() || Pot->Waterline.Open();
    I.CupBusy=Bowl.Broken || !Bowl.Shape.IsValid() || Hands.Holding==B.Cup || Hands.Stowed==B.Cup ||
        C->Bath.Any() || C->Waterline.Open() || Bowl.Shape->GetUpVector().Z<.995 ||
        FVector::DistSquared(Bowl.Shape->GetComponentLocation(),Bowl.Home.GetLocation())>FMath::Square(1.);
    const auto Before=Run.S;
    const bool Held=Run.Carrying();
    // If a visitor takes the moving kettle, relinquish it immediately. The
    // empty-handed robot still follows the aisle all the way back to the hob.
    if(Held && I.PotBusy)
    {
        B.FreeWalk=Run.Walk;B.FromCup=Run.AtCup();B.LetGo=0.;
    }
    if(B.LetGo>=0.)Run.Delay=FMath::Max(1.,Run.Delay);
    const auto Out=Run.Advance(I,Dt);
    if(Out.CloseTap && I.Valve)Owner.Plumbing->Toggle(0);
    if(Out.OpenTap && !I.Valve)Owner.Plumbing->Toggle(0);
    I.Valve=Owner.Plumbing->IsOpen(0);
    if(Out.OpenLid && Pot->Lid->Shut())Drinks.ToggleLid(K);
    if(Out.CloseLid)Pot->Lid->Close();
    if(Out.Stop && Zone.On)Zone.Stop(QHob::EMessage::Stopped);
    if(Out.Light && M.Ready() && Zone.Load==0 && !Zone.On &&
       M.Key(1,QHob::EKey::Boil) && M.Key(1,QHob::EKey::Ignite))
    {
        Range->Drive[1].PressTime=.184;
        Owner.NextLamps=0.f;
    }
    if(Out.SipMl>0.)
    {
        Drinks.Sipped.Add(C->Drink.Take(Out.SipMl));
        C->Still=0.;C->Ready=C->Live=true;
        Drinks.Recently=Drinks.Now+1.5;
        B.Drank=Drinks.Sipped.Ml;B.Dose=C->Drink.TeaDose();I.Cup=C->Drink.Ml;
    }
    if(Run.Carrying())
    {
        if(!Held)
        {
            if(Parked){V.Shape->SetSimulatePhysics(false);V.Active=false;}
            for(const auto& Piece:Rig.Solids)if(auto* Hit=Piece.Get())
            {
                const auto* Parent=Hit->GetAttachParent();
                for(int32 L=16;L<Rig.Links();++L)
                {
                    if(L>22 && L<38)continue;
                    if(Rig.Parts[L].Get()!=Parent)continue;
                    if(Hit->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block)
                    {
                        Hit->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Ignore);
                        B.Grip.Add(Hit);
                    }
                    break;
                }
            }
        }
        double Hinge=I.Open?1.:0.;
        if(Run.S==QBrewer::Stage::Open)Hinge=QBrewer::Ease(Run.Age/(.873*.38));
        else if(Run.S==QBrewer::Stage::Close)Hinge=QBrewer::Ease((.873-Run.Age)/(.873*.38));
        Hinge*=FMath::DegreesToRadians(34.);
        if(Run.S==QBrewer::Stage::Pour)B.Angle=QBrewer::Angle(Pot->Shape,I.Ml,Pot->Spout.X,Pot->Spout.Z);
        const FVector Rim=(FTransform(C->Pivot)*Bowl.Home).TransformPosition(FVector(0.,0.,C->Shape.Rim().H));
        QBrewerPose::FPose Initial,Links;
        for(int32 L=0;L<Rig.Links();++L)Initial[L]=Rig.Frame(246,L);
        const auto Placement=QBrewerPose::Carry(Links,Initial,Run,V.Home,Pot->Pivot,Pot->Spout,Rim,
            QBrewer::Ease(Run.Tilt)*B.Angle,Hinge);
        Rig.Time=Run.SampleTime();
        for(int32 L=0;L<Rig.Links();++L)Rig.Apply(L,Links[L]);
        V.Shape->SetWorldTransform(Placement,false,nullptr,ETeleportType::TeleportPhysics);
        Pot->Ready=true;Pot->Still=0.;
    }
    else
    {
        if(Held)
        {
            B.Restore();
            if(!I.PotBusy)
            {
                V.Shape->SetWorldTransform(V.Home,false,nullptr,ETeleportType::TeleportPhysics);
                Pot->Ready=true;Pot->Still=0.;
            }
        }
        if(B.LetGo>=0.)
        {
            const double Step=FMath::Clamp(Dt,0.,.12);
            B.LetGo+=Step;
            if(B.LetGo>.62)B.FreeWalk=FMath::Max(0.,B.FreeWalk-Step);
            QBrewerPose::FPose Relaxed,Links;
            Rig.Time=Run.SampleTime();
            for(int32 L=0;L<Rig.Links();++L)Relaxed[L]=Rig.Sample(Rig.Time,L);
            QBrewerPose::Walk(Links,Relaxed,QBrewer::Path(B.FromCup,B.FreeWalk),B.FromCup,B.FreeWalk);
            const double Blend=B.LetGo<.62?1.-FMath::Exp(-7.4*Step):1.;
            for(int32 L=0;L<Rig.Links();++L)
            {
                if(Blend<1. && Rig.Parts[L].IsValid())
                {
                    const auto From=Rig.Parts[L]->GetComponentTransform();
                    Links[L].SetRotation(FQuat::Slerp(From.GetRotation(),Links[L].GetRotation(),Blend).GetNormalized());
                    Links[L].SetLocation(FMath::Lerp(From.GetLocation(),Links[L].GetLocation(),Blend));
                }
                Rig.Apply(L,Links[L]);
            }
            if(B.FreeWalk<=0. && B.LetGo>=.62)B.LetGo=-1.;
        }
        else Rig.PlaceAt(Run.SampleTime(),FTransform::Identity);
    }
    if(Run.S!=Before)
    {
        Owner.NextSignal=0.f;
        UE_LOG(LogTemp,Display,TEXT("QILAN_BREW phase=%s step=%d kettle=%.3f temp=%.2f tap=%d water=%d power=%d gas=%d fire=%d cup=%.3f tea=%.2f dose=%.6f drank=%.3f cups=%d"),
            ANSI_TO_TCHAR(QBrewer::Label(Run.S)),int32(Run.S),I.Ml,I.Celsius,int32(I.Valve),int32(I.Pressure),
            int32(B.Power),int32(B.Gas),int32(Zone.Firing),I.Cup,B.Tea,B.Dose,B.Drank,Run.Cups);
    }
}
