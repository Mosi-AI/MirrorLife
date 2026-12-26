#include "QilanTartine.h"
#include "QilanHandling.h"
#include "QilanPawn.h"
#include "QilanDrinks.h"
#include "QilanGrip.h"
#include "QilanPlumbing.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Base64.h"
#include "ProceduralMeshComponent.h"

namespace QTartHand
{
    QTart::V From(const FVector& p){return {p.X,p.Y,p.Z};}
    FVector To(QTart::V p){return {p.X,p.Y,p.Z};}
    QTart::Frame Relative(const FTransform& Pose,const FTransform& Base)
    {
        const FQuat q=Base.GetRotation().Inverse()*Pose.GetRotation();
        return {From(Base.InverseTransformPosition(Pose.GetLocation())),
                From(q.GetAxisX()),From(q.GetAxisY()),From(q.GetAxisZ())};
    }
    FQuat JamAttitude()
    {
        return FQuat(FVector::ForwardVector,FMath::DegreesToRadians(-90.));
    }
    FQuat BreadAttitude()
    {
        return FQuat(FVector::ForwardVector,FMath::DegreesToRadians(-11.))*
               FQuat(FVector::RightVector,FMath::DegreesToRadians(177.));
    }
    FVector BreadOffset(const QTart::Meal& Food,int32 N,const FVector2D& Spot)
    {
        QTart::Frame test=Relative(FTransform(BreadAttitude()),FTransform::Identity);
        test.P=QTart::V{Spot.X,Spot.Y,0.}-test.Tip();
        const double up=Food.Support(N,test);
        return To(test.P)+FVector(0.,0.,up<-.3?3.:up);
    }
    bool Level(const FTransform& Table){return Table.GetRotation().GetAxisZ().Z>.992;}
    template<class Field> bool Read(const TSharedPtr<FJsonObject>& Data,const TCHAR* Tag,Field& Out,int Threshold)
    {
        FString Text;
        TArray<uint8> Bytes;
        return Data->TryGetStringField(Tag,Text) && FBase64::Decode(Text,Bytes) &&
               Out.Import(Bytes.GetData(),Bytes.Num(),Threshold);
    }
}

FQilanTartine::FQilanTartine(FQilanHands& InHands):Hands(InHands),Owner(InHands.Owner){}
int32 FQilanTartine::Which(int32 Index)const
{
    if(Ready && Index>=0)for(int32 K=0;K<4;++K)if(Item[K]==Index)return K;
    return INDEX_NONE;
}
bool FQilanTartine::KnifeHeld()const{return Knife(Hands.Holding);}
void FQilanTartine::Setup(const TSharedPtr<FJsonObject>& World)
{
    if(Ready || !World || !World->HasField(TEXT("tartine")))return;
    const auto& Data=World->GetObjectField(TEXT("tartine"));
    if(!Data || Data->GetIntegerField(TEXT("version"))!=1 ||
        !QTartHand::Read(Data,TEXT("crust"),Food.Cake,8100) ||
        !QTartHand::Read(Data,TEXT("guard"),Food.Guard,8100) ||
        !QTartHand::Read(Data,TEXT("steel"),Food.Knife,1050))return;
    const TCHAR* Keys[]={TEXT("DiningKnifeWest"),TEXT("DiningKnifeEast"),
                         TEXT("DiningBerryJam"),TEXT("DiningCroissant")};
    for(int32 k=0;k<4;++k)
    {
        const auto* Key=Keys[k];
        Item[k]=Hands.Items.IndexOfByPredicate([Key](const auto& I){return I.ID==Key;});
        if(Item[k]<0 || !Hands.Items[Item[k]].Shape.IsValid())return;
        Original[k]=Hands.Items[Item[k]].Kg;
    }
    for(const auto& Entry:Data->GetArrayField(TEXT("jets")))
    {
        const auto& A=Entry->AsArray();
        if(A.Num()!=4)continue;
        Jet& J=Jets.AddDefaulted_GetRef();
        J.Tap=int32(A[0]->AsNumber());
        J.At=FVector(A[1]->AsNumber(),A[2]->AsNumber(),A[3]->AsNumber())*100.;
    }
    UMaterialInterface* Surface=LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Qilan/Materials/MI_BerryPress.MI_BerryPress"));
    if(!Surface)
    {
        UE_LOG(LogTemp,Warning,TEXT("QILAN_TARTINE missing MI_BerryPress"));return;
    }
    for(int32 k=0;k<4;++k)
    {
        auto* Art=NewObject<UProceduralMeshComponent>(Owner.Site);
        if(!Art)return;
        Art->SetMobility(EComponentMobility::Movable);
        Art->SetupAttachment(Hands.Items[Item[k]].Shape.Get());
        Art->SetGenerateOverlapEvents(false);
        Art->SetCanEverAffectNavigation(false);
        Art->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Art->SetCastShadow(k==2);
        Art->SetVisibleInRayTracing(k==2);
        Art->SetAffectDynamicIndirectLighting(false);Art->SetAffectDistanceFieldLighting(false);
        Art->SetMaterial(0,Surface);Art->RegisterComponent();
        Paint[k]=Art;
    }
    Ready=true;Reset();
    UE_LOG(LogTemp,Display,TEXT("QILAN_TARTINE ready %.3f mL %d taps"),Food.Pot.Left,Jets.Num());
}
void FQilanTartine::Reset()
{
    if(!Ready)return;
    Release();
    Uses=Sweeps=0;Slide=0.;ActiveJet=INDEX_NONE;Recent=0.;
    Food.Reset();Masses();Render(true);++Sequence;
}
void FQilanTartine::ClearIntent()
{
    Intent=Target::None;
    ActiveJet=INDEX_NONE;PreviousValid=false;ContactTime=0.;Work=0.;Passage=0.;Touched=false;
}
void FQilanTartine::Stage(Step Next)
{
    if(Phase==Next)return;
    Phase=Next;ContactTime=0.;PreviousValid=false;Passage=0.;Touched=false;Work=0.;
}
void FQilanTartine::Mark(int32 Code)
{
    if(Cue==Code)return;
    Cue=Code;++Sequence;Owner.NextSignal=0.f;
}
bool FQilanTartine::Toggle()
{
    if(!KnifeHeld() || !Hands.Mode || Hands.TestingDrops)return false;
    if(Hands.Lower.Run || Hands.Stowed==Hands.Holding)return true;
    if(Enabled){Leaving=true;return true;}
    const auto* Box=Hands.Items[Hands.Holding].Shape.Get();if(!Box)return true;
    LastPose=Box->GetComponentTransform();
    Enabled=true;Leaving=false;RimLatch=false;Current=0.;
    ClearIntent();Stage(Step::Hover);Mark(Seek);
    return true;
}
void FQilanTartine::Release()
{
    if(!Enabled)return;
    Enabled=false;Leaving=false;
    ClearIntent();Stage(Step::Hover);Mark(Free);
}
bool FQilanTartine::Visible(const FVector& At,int32 Ignore)const
{
    const FVector Eye=Owner.GetActorLocation();
    const FVector Ray=At-Eye;
    if(Ray.SizeSquared()>235.*235. || Ray.SizeSquared()<22.*22.)return false;
    for(bool StaticOnly:{false,true})
    {
        FHitResult Hit;
        if(!Hands.Drinks->Trace(Eye,At,Hit,Hands.Holding,StaticOnly) || Hit.Time>.9989f)continue;
        if(Ignore>=0 && Hit.GetComponent()==Hands.Items[Ignore].Shape.Get())continue;
        return false;
    }
    return true;
}
bool FQilanTartine::Obstructed(const FTransform& Jar)const
{
    for(int32 I=0;I<Hands.Items.Num();++I)
    {
        if(I==Item[2] || I==Hands.Holding || I==Hands.Stowed || Hands.Items[I].Broken)continue;
        const auto& Body=Hands.Items[I];auto* C=Body.Shape.Get();
        if(!C || FVector::DistSquared(C->GetComponentLocation(),Jar.GetLocation())>
            FMath::Square(Body.Half.Size()+6.5))continue;
        for(const FVector2D Side:{FVector2D::ZeroVector,FVector2D(.93,.0),FVector2D(-.93,.0),
                                  FVector2D(.0,.85),FVector2D(.0,-.85)})
        {
            const auto From=Jar.TransformPosition(FVector(Side.X,Side.Y,5.6));
            const auto To=Jar.TransformPosition(FVector(Side.X,Side.Y,1.83));
            FHitResult Hit;
            if(C->LineTraceComponent(Hit,From,To,FCollisionQueryParams::DefaultQueryParam))return true;
        }
    }
    return false;
}

FQilanTartine::Place FQilanTartine::Locate()const
{
    const FVector Eye=Owner.GetActorLocation(),Ray=Hands.Direction;
    Place Result;
    for(int32 i=2;i<=3;++i)
    {
        if(Hands.Items[Item[i]].Broken)continue;
        const auto* Box=Hands.Items[Item[i]].Shape.Get();
        if(!Box || Hands.Stowed==Item[i] || FVector::Dist(Eye,Box->GetComponentLocation())>244.)continue;
        const auto Body=Box->GetComponentTransform();
        const auto Start=Body.InverseTransformPosition(Eye);
        const auto Dir=Body.InverseTransformVectorNoScale(Ray);
        if(Dir.Z>-.16)continue;
        const double Time=((i==2?QTart::Rim:2.12)-Start.Z)/Dir.Z;
        if(Time<22. || Time>235.)continue;
        FVector P=Start+Time*Dir;
        if(i==2)
        {
            if(P.Size2D()>(Intent==Target::Pot?3.31:2.63))continue;
            P=FVector(.0,.0,QTart::Rim);
        }
        else
        {
            if(FMath::Square(P.X/7.93)+FMath::Square((P.Y+.32)/3.33)>1.)continue;
            for(int32 k=0;k<2;++k)
            {
                const int32 At=Food.Cake.Index(P.X,P.Y);
                if(At<0 || Food.Cake.Z[At]<.12)break;
                P=Start+((Food.Cake.Z[At]-Start.Z)/Dir.Z)*Dir;
            }
            P.X=FMath::Clamp(P.X,-5.11,5.11);
            P.Y=FMath::Clamp(P.Y,-1.15,.24);
            const int32 I=Food.Cake.Index(P.X,P.Y);
            if(I<0 || Food.Cake.Z[I]<.014)continue;
            P.Z=Food.Cake.Z[I];
        }
        Result.What=i==2?Target::Pot:Target::Plate;
        Result.Table=Body;Result.Press=P;
        if(!QTartHand::Level(Body) || Box->GetPhysicsLinearVelocity().Size()>6. ||
            Box->GetPhysicsAngularVelocityInRadians().Size()>.65)Result.Tap=-3;
        else if(!Visible(Body.TransformPosition(P),Item[i]) || (i==2 && Obstructed(Body)))Result.Tap=-2;
        return Result;
    }
    if(Owner.Plumbing)for(const auto& J:Jets)
    {
        const FVector P=J.At-FVector(0.,0.,9.67);
        const double D=FVector::DotProduct(P-Eye,Ray);
        if(D<24. || D>230. || FVector::Dist(Eye+Ray*D,P)>4.6 || !Visible(P,-1))continue;
        Result.What=Target::Water;Result.Press=P;Result.Tap=J.Tap;
        break;
    }
    return Result;
}
void FQilanTartine::Guide(FVector& Point,FRotator& Angle,double Elapsed)
{
    if(!Assisting())return;
    const int32 Index=Which(Hands.Holding);
    auto* Box=Hands.Items[Hands.Holding].Shape.Get();
    if(!Box || Index<0 || Index>1){Release();return;}
    const double dt=FMath::Clamp(Elapsed,.0001,.096);
    const FTransform Live=Box->GetComponentTransform();
    const FVector Here=Live.GetLocation();
    const FQuat Now=Live.GetRotation();
    const auto Go=[&](FVector Destination,FQuat Rotation,double Speed,double Spin=5.36)
    {
        // No teleports or gravity toggles. Bound command lead relative to
        // the actual utensil if a glass or another prop blocks the stroke.
        const auto P=LastPose.GetLocation();
        const auto Q=LastPose.GetRotation();
        const FVector Advance=P+(Destination-P).GetClampedToMaxSize(Speed*dt);
        const double Cap=FMath::Clamp(Speed*.092,.42,6.28);
        Point=Here+(Advance-Here).GetClampedToMaxSize(Cap);
        const double Sweep=Q.AngularDistance(Rotation);
        const auto Goal=Sweep>Spin*dt?FQuat::Slerp(Q,Rotation,Spin*dt/Sweep).GetNormalized():Rotation;
        const double Delta=Now.AngularDistance(Goal);
        const FQuat Next=Delta>.453?FQuat::Slerp(Now,Goal,.453/Delta).GetNormalized():Goal;
        Angle=Next.Rotator();LastPose=FTransform(Next,Point);
    };
    const auto Close=[&](const FVector& P,const FQuat& Q,double Distance,double Sweep)
    {return FVector::Dist(Here,P)<Distance && Now.AngularDistance(Q)<Sweep;};

    auto Want=Leaving?Place():Locate();
    int32 Reason=Seek;
    if(Want.Tap<-1)
    {
        Reason=Want.Tap==-3?WrongSide:Covered;
        Want.What=Target::None;
    }
    const bool FullBlade=Food.Tool[Index].Full();
    if(Want.What!=Target::Pot)RimLatch=false;
    if(Want.What==Target::Pot)
    {
        if((FullBlade || RimLatch) && Phase!=Step::InJar && Phase!=Step::Back)
        {Want.What=Target::None;Reason=FullBlade?Loaded:Empty;}
        else if(Food.Pot.Level(-.37,0.)<QTart::Bottom+.219){Want.What=Target::None;Reason=Empty;}
    }
    if(Want.What==Target::Plate && !FullBlade && Phase!=Step::Paint && Phase!=Step::Touch)
    {Want.What=Target::None;Reason=Dry;}
    // Keep the same line through the neck until the last millimetre of
    // steel clears the rim. Pause on contact rather than dragging the jar.
    if(Phase==Step::Back || ((Phase==Step::Down || Phase==Step::InJar) &&
             Intent==Target::Pot && Want.What!=Target::Pot))
    {
        Stage(Step::Back);
        Go(Exit,Withdraw,21.);Mark(Lift);
        if(Close(Exit,Withdraw,.154,.03))
        {
            Stage(Step::Full);ClearIntent();
            Mark(FullBlade?Loaded:Empty);
        }
        return;
    }
    if(Phase==Step::Depart || (Intent!=Target::None && (Intent!=Want.What ||
        (Intent==Target::Water && Want.Tap!=ActiveJet)) &&
        (Phase==Step::Touch || Phase==Step::Paint || Phase==Step::Clean || Phase==Step::Down)))
    {
        if(Phase!=Step::Depart)
        {
            Stage(Step::Depart);Withdraw=Now;
            // Slide along the blade axis before lifting it. The nozzle is
            // directly above the steel, so lifting straight up snags the neck.
            Exit=Intent==Target::Water ?
                Here-Now.GetAxisY()*8.13+FVector(0.,0.,.24) : Here+FVector(0.,0.,6.1);
        }
        Go(Exit,Withdraw,31.6);Mark(Rising);Passage+=dt;
        if(Close(Exit,Withdraw,.18,.036) || Passage>.75){Stage(Step::Hover);ClearIntent();}
        return;
    }
    if(Want.What==Target::None)
    {
        ClearIntent();Stage(Step::Hover);
        const FVector P=Point;
        const auto Normal=FRotator(0.,Angle.Yaw,0.).Quaternion();
        const FVector Hand=Owner.GetActorLocation();
        const auto* Cake=Hands.Items[Item[3]].Broken?nullptr:Hands.Items[Item[3]].Shape.Get();
        const auto* Pot=Hands.Items[Item[2]].Broken?nullptr:Hands.Items[Item[2]].Shape.Get();
        double Z=P.Z;
        for(const auto* Support:{Cake,Pot})
            if(Support && FMath::Abs(Here.Z-Support->GetComponentLocation().Z)<70. &&
               FVector::Dist2D(Here,Support->GetComponentLocation())<131.)
                Z=FMath::Max(Z,Support->GetComponentLocation().Z+19.);
        FVector At(P.X,P.Y,Z);
        if(Leaving)
        {
            if(Now.AngularDistance(Normal)>.08 && Here.Z<Z-1.)At=FVector(Here.X,Here.Y,Z);
            const bool Turning=Now.AngularDistance(Normal)>.04;
            Go(At,Here.Z<Z-1. && Turning?Now:Normal,55.);
            Mark(Rising);Current+=dt;
            if((!Turning && Here.Z>Z-1.5) || Current>1.36)
            {
                // Return the real travel depth to normal hand mode.
                Hands.Length=FMath::Clamp(FVector::Dist(Hand,Here),24.,235.);
                Release();
            }
            return;
        }
        Current=0.;
        if(Now.AngularDistance(Normal)>.17 && Here.Z<Z-1.51)
            Go(FVector(Here.X,Here.Y,Z),Now,53.);
        else Go(At,Normal,74.);
        Mark(Reason==Seek && FullBlade?Loaded:Reason);
        return;
    }
    const bool Pot=Want.What==Target::Pot,Plate=Want.What==Target::Plate;
    const FQuat Q=Pot ? Want.Table.GetRotation()*QTartHand::JamAttitude() :
                  Plate ? Want.Table.GetRotation()*QTartHand::BreadAttitude() :
                  FRotator(0.,Owner.GetActorRotation().Yaw-90.,0.).Quaternion();
    if(Intent!=Want.What || (Want.What==Target::Water && ActiveJet!=Want.Tap))
    {
        ClearIntent();Stage(Step::Over);Intent=Want.What;
        ActiveJet=Want.Tap;Path=FVector2D(Want.Press.X,Want.Press.Y);
    }
    const FVector2D Asked(Want.Press.X,Want.Press.Y);
    if(Phase==Step::Over || Phase==Step::Down || Phase==Step::Touch)Path=Asked;
    if(Phase==Step::Paint)
    {
        FVector2D Change=Asked-Path;
        const double StepCm=4.87*dt;
        if(Change.Size()>StepCm)Change=Change.GetSafeNormal()*StepCm;
        if(Change.Size()>.0009)
        {
            const auto Next=Path+Change;
            const FVector Future=Want.Table.TransformPosition(QTartHand::BreadOffset(Food,Index,Next));
            const double High=Future.Z-Here.Z;
            if(High<.076 || dt>.055)
                Path=Next;
            else Path+=Change*FMath::Clamp(.061/High,.096,.78);
            Work=.069;
        }
        else Work=FMath::Max(0.,Work-dt);
    }
    const double Bottom=FMath::Max(QTart::Bottom+QTart::FloorGuard,Food.Pot.Level(-.37,0.)-QTart::Depth);
    const FVector End=Pot ? Want.Table.TransformPosition(FVector(0.,QTart::PourY,10.954+Bottom)) :
        Plate ? Want.Table.TransformPosition(QTartHand::BreadOffset(Food,Index,Path)) :
        Want.Press-Q.RotateVector(FVector(-.25,9.98,-.307));
    const double High=Pot || Plate?Want.Table.GetLocation().Z+21.55:End.Z+.89;
    const FVector Clear(End.X,End.Y,High);
    if(Phase==Step::Over)
    {
        // Raise before turning the handle over the loose cap or the plate.
        if(Here.Z<High-1.59 && (Pot || Plate))
            Go(FVector(Here.X,Here.Y,High),Now,51.);
        else Go(Clear,Q,71.);
        Mark(Transit);
        if(Close(Clear,Q,Pot?.093:.19,Pot?.013:.024))
        {
            Stage(Step::Down);
            if(Pot)
            {
                Exit=Want.Table.TransformPosition(FVector(.0,QTart::PourY,14.94));
                Withdraw=Q;
            }
        }
        return;
    }
    if(Pot)
    {
        if(FVector::Dist2D(Here,End)>.39 || Now.AngularDistance(Q)>.032)
        {
            Stage(Step::Back);Go(Exit,Withdraw,17.);Mark(Wait);return;
        }
        Go(End,Q,(Here.Z-End.Z>2.14)?26.2:7.69);
        if(Phase==Step::Down)
        {
            Mark(Align);
            if(Close(End,Q,.062,.012)){Stage(Step::InJar);Mark(Dip);}
        }
        return;
    }
    if(Plate)
    {
        if(Phase==Step::Down)
        {
            Go(End,Q,Here.Z-End.Z>2.8?37.:6.63);Mark(Align);
            if(Close(End,Q,.132,.009)){Stage(Step::Touch);Mark(Contact);}
        }
        else
        {
            Go(End,Q,Phase==Step::Paint?8.23:6.8);
            if(Phase==Step::Touch && Close(End,Q,.064,.006))
            {Stage(Step::Paint);Mark(Contact);Path=Asked;}
        }
        return;
    }
    Go(End,Q,15.);Stage(Step::Clean);
    const bool Open=Owner.Plumbing && Owner.Plumbing->IsOpen(Want.Tap);
    if(Food.Tool[Index].Ml<1.e-6)Mark(Done);
    else if(!Open || Owner.MEP.Tap(0)<.01)Mark(TapOff);
    else Mark(Recent>0.?Running:ForWash);
}

void FQilanTartine::Tick(double Elapsed)
{
    if(!Ready || Hands.TestingDrops)return;
    const double dt=FMath::Clamp(Elapsed,.0,.124);
    Recent=FMath::Max(0.,Recent-dt);
    if(Assisting()&&((Hands.Items[Item[2]].Broken&&(Intent==Target::Pot||Phase==Step::InJar))||
        (Hands.Items[Item[3]].Broken&&(Intent==Target::Plate||Phase==Step::Paint))))Release();
    if(Assisting())
    {
        const int32 N=Which(Hands.Holding);
        const auto* Held=Hands.Items[Hands.Holding].Shape.Get();
        if(Held && Phase==Step::InJar)
        {
            auto* Jar=Hands.Items[Item[2]].Shape.Get();
            if(Jar)
            {
                const auto Motion=QTartHand::Relative(Held->GetComponentTransform(),Jar->GetComponentTransform());
                if(!Obstructed(Jar->GetComponentTransform()) && Motion.Tip().Flat()<.423 &&
                   Motion.Tip().Z<QTart::Rim-.51 && Held->GetPhysicsLinearVelocity().Size()<5.)
                    Work+=Food.Pick(N,Motion,dt);
            }
            ContactTime+=dt;
            if(ContactTime>.47)
            {
                RimLatch=true;
                if(Work>.0004)++Uses;
                Stage(Step::Back);Mark(Lift);
            }
        }
        else if(Held && Phase==Step::Paint)
        {
            auto* Plate=Hands.Items[Item[3]].Shape.Get();
            if(Plate)
            {
                const auto Pose=QTartHand::Relative(Held->GetComponentTransform(),Plate->GetComponentTransform());
                const double Gap=Food.Support(N,Pose);
                const bool OnTop=FMath::Abs(Gap)<.092 && Pose.K.Z<-.92;
                if(PreviousValid && OnTop && Work>0.)
                {
                    const double Changed=Food.Sweep(N,Previous,Pose,dt);
                    if(Changed>.000001)
                    {
                        if(!Touched)++Sweeps;
                        Touched=true;Slide+=(Pose.Tip()-Previous.Tip()).Flat();
                        Mark(Glide);
                    }
                }
                if(!Food.Tool[N].Full() && Work<=0.)Mark(ForWash);
                else if(Work<=0.)Mark(OnTop?Contact:Wait);
                Previous=Pose;PreviousValid=OnTop;
            }
        }
    }
    RenderIn-=dt;
    if(Food.Update!=Drawn && RenderIn<=0.)
    {
        Masses();Render();RenderIn=1./26.;
    }
}
void FQilanTartine::Masses()
{
    const double Value[]={Food.Tool[0].Ml,Food.Tool[1].Ml,Food.Pot.Left-QTart::Jar::Start,Food.Garnish};
    for(int32 I=0;I<4;++I)
    {
        auto& V=Hands.Items[Item[I]];
        const double Kg=Original[I]+Value[I]*QTart::Sugar*.001;
        if(FMath::Abs(Kg-V.Kg)<.0000019)continue;
        V.Kg=Kg;
        if(!V.Active || !V.Shape.IsValid())continue;
        V.Shape->SetMassOverrideInKg(NAME_None,float(Kg),true);
        if(Hands.Hand.IsValid() && Hands.Holding==Item[I])
            QGrip::Tune(*Hands.Hand.Get(),Kg);
    }
}
void FQilanTartine::Rinse(int32 Index,FVector Hit,double Ml)
{
    if(!Knife(Index) || Ml<=0.)return;
    const auto* Body=Hands.Items[Index].Shape.Get();
    if(!Body)return;
    const auto At=QTartHand::From(Body->GetComponentTransform().InverseTransformPosition(Hit));
    if(Food.Rinse(Which(Index),At,Ml)>0.)Recent=.32;
}
void FQilanTartine::Wash(int32 Index,double Seconds,double HeatSeconds,double RinseSeconds)
{
    if(Knife(Index))Food.Cycle(Which(Index),Seconds,HeatSeconds,RinseSeconds);
}
double FQilanTartine::Wipe(int32 Index,const FTransform& Pose,const FVector& Half,double Travel,
                            double Water,double Gel,double Press)
{
    if(!Knife(Index) || Water<.46 || Travel<=.0001 || Press<=.024)return .0;
    const auto* Body=Hands.Items[Index].Shape.Get();
    if(!Body)return .0;
    const FTransform Relative=Body->GetComponentTransform().GetRelativeTransform(Pose);
    const double Soaked=QTart::Ease((Water-.45)/3.6);
    const double Rate=Travel*QTart::Clip(Press,.0,1.)*(.41+.88*Soaked+.92*QTart::Sat(Gel/.044));
    return Food.Clean(Which(Index),QTart::Drain::Cloth,Rate,[&](QTart::V pt)
    {
        const FVector Q=Relative.TransformPosition(QTartHand::To(pt));
        if(FMath::Abs(Q.X)>Half.X || FMath::Abs(Q.Y)>Half.Y || Q.Z>-.40*Half.Z)return .0;
        return QTart::Ease((.32+Half.Z+Q.Z)/.277)*
               QTart::Ease((Half.X-FMath::Abs(Q.X))/.37)*QTart::Ease((Half.Y-FMath::Abs(Q.Y))/.37);
    });
}
FString FQilanTartine::Status(int32 Observe)const
{
    const int32 I=Which(Observe);
    if(I<0)return FString();
    const bool Active=Assisting() && Observe==Hands.Holding;
    return FString::Printf(TEXT(",\"tart\":[%d,%d,%d,%.5f,%.5f,%.5f,%.3f,%.5f,%.5f,%.5f,%.9f,%d,%d,%.3f,%d,%.5f,%d]"),
        I,int32(Active),Active?Cue:Free,I<2?Food.Tool[I].Ml:0.,Food.Pot.Left,Food.Garnish,Food.AreaCm(),
        Food.Out[0],Food.Out[1],Food.Out[2],Food.Balance(),Uses,Sweeps,Slide,int32(Active && PreviousValid),
        I<2?Food.Tool[1-I].Ml:Food.Tool[0].Ml+Food.Tool[1].Ml,Sequence);
}
