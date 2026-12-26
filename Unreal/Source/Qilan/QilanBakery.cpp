#include "QilanBakery.h"
#include "QilanGalleyModel.h"
#include "QilanHandling.h"
#include "QilanEnvelope.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"

namespace QBakeLive
{
static QOvenGuide::V Point(const FVector& P){return {P.X,P.Y,P.Z};}
static FVector World(QOvenGuide::V P){return {P.X,P.Y,P.Z};}
static double Share(double C,double H,double Low,double High)
{
    const double Span=FMath::Min(C+H,High)-FMath::Max(C-H,Low);
    return H<.001?0.:FMath::Clamp(Span/(H*2.),0.,1.);
}
static double InCavity(const UBoxComponent& Body)
{
    const FTransform T=Body.GetComponentTransform();
    const auto Q=T.GetRotation();
    const FVector C=T.GetLocation(),H=Body.GetScaledBoxExtent();
    const FVector E=Q.GetAxisX().GetAbs()*H.X+Q.GetAxisY().GetAbs()*H.Y+Q.GetAxisZ().GetAbs()*H.Z;
    // Stop at the real front crossbar. A fully extended shelf and food
    // sitting under the neighbouring appliance must be outside this zone.
    return Share(C.X,E.X,3106.2,3152.6)*Share(C.Y,E.Y,877.2,917.)*Share(C.Z,E.Z,101.,139.4);
}
}

FQilanBakery::FQilanBakery(FQilanHands& Source):Hands(Source){}

int32 FQilanBakery::Find(int32 Body)const
{
    if(Body>=0 && Enabled())for(int32 I=0;I<Count;++I)if(Map[I]==Body)return I;
    return INDEX_NONE;
}

void FQilanBakery::Setup()
{
    const int32 Runner=Hands.Joints.IndexOfByPredicate([](const auto& J){return J.ID==TEXT("BakeRunner_0_0");});
    if(Runner<0)return;
    Leaf=Hands.Joints.IndexOfByPredicate([](const auto& J){return J.ID==TEXT("GalleyOven");});
    if(Leaf<0 || Hands.Joints[Runner].Tray.Num()<1)return;
    static const TCHAR* const Names[]={TEXT("BakePan"),TEXT("BakeButter"),TEXT("BakeAlmond"),
                                      TEXT("BakeSesame"),TEXT("BakeHoney")};
    static_assert(UE_ARRAY_COUNT(Names)==Count);
    for(int32 I=0;I<Count;++I)
    {
        const int32 Body=Hands.Items.IndexOfByPredicate([&](const auto& V){return V.ID==Names[I];});
        if(Body<0 || !Hands.Items[Body].Shape.IsValid())return;
        Map[I]=Body;
    }
    Rail=Runner;
    for(int32 Index:Map)Hands.Items[Index].HomeTray=Rail;
    Reset();
    UE_LOG(LogTemp,Display,TEXT("QILAN_BAKE fitted %d shelf members, %d independent bodies"),
        Hands.Joints[Rail].Tray.Num(),Count);
}

void FQilanBakery::Reset()
{
    if(!Enabled())return;
    Heat.Reset();Warning=0;Message=0.;Confirm=-1;Carried=-1;PaintTime=0.;
    Sample();Paint();
}

FTransform FQilanBakery::Seat()const
{
    const auto& J=Hands.Joints[Rail];
    return Hands.Items[Map[0]].Home*J.Turn(J.U);
}

bool FQilanBakery::Landed()const
{
    if(!Enabled() || Hands.Holding==Map[0])return false;
    const auto& Pan=Hands.Items[Map[0]];
    const auto* Body=Pan.Shape.Get();
    if(!Body)return false;
    const auto T=Body->GetComponentTransform();
    const auto Q=T.GetRotation();
    return QOvenGuide::Latch::Landed(QBakeLive::Point(T.GetLocation()-Seat().GetLocation()),
        QBakeLive::Point(Pan.Half),FMath::DegreesToRadians(Q.Rotator().Yaw),Q.GetAxisZ().Z,
        Body->GetPhysicsLinearVelocity().Size(),Body->GetPhysicsAngularVelocityInRadians().Size());
}

void FQilanBakery::Warn(int32 Kind,int32 Token)
{
    Warning=Kind;Message=3.;Confirm=Token;
}

bool FQilanBakery::Safe(int32 Token)
{
    if(!Hot())return true;
    if(Warning==1 && Message>0. && Confirm==Token)
    {
        Message=0.;Warning=0;Confirm=-1;
        return true;
    }
    Warn(1,Token);
    return false;
}

bool FQilanBakery::Slide(bool ForceOpen)
{
    if(!Enabled())return false;
    auto& Shelf=Hands.Joints[Rail];
    auto& Door=Hands.Joints[Leaf];
    const bool Open=ForceOpen || Shelf.Target<.5;
    if(!Open && !Landed()){Warn(2);return true;}
    if(ForceOpen && Hot())return true;
    if(Open && Shelf.Target<.5 && !Safe(1))return true;
    if(Open){Door.Glide={};Door.Target=1.;}
    Shelf.Glide={};Shelf.Target=Open?1.:0.;Hands.Recent=Rail;
    if(Warning!=1){Warning=0;Message=0.;}
    return true;
}

bool FQilanBakery::GuideRail(bool Open)
{
    if(!Enabled())return false;
    if(!Open && !Landed()){Warn(2);return false;}
    if(Open && !Safe(1))return false;
    if(Open)
    {
        auto& Door=Hands.Joints[Leaf];
        Door.Glide={};Door.Target=1.;
    }
    if(Warning!=1){Warning=0;Message=0.;}
    return true;
}

bool FQilanBakery::Permit(int32 Joint)
{
    if(!Enabled() || (Joint!=Rail && Joint!=Leaf))return true;
    auto& Door=Hands.Joints[Leaf];
    auto& Shelf=Hands.Joints[Rail];
    const auto& Current=Hands.Joints[Joint];
    using R=QOvenGuide::Latch::EResult;
    // A door closing from 100 to 80 percent is still a closing door.
    const bool Opening=Current.Target>Current.U;
    const auto Allow=QOvenGuide::Latch::Permit(Joint==Leaf,Opening?1.:0.,Door.U,
        Door.Target>=.999999?1.:0.,Shelf.U,Landed());
    if(Allow==R::Free)
    {
        if(Joint==Leaf && !Opening)Shelf.Target=0.;
        return true;
    }
    if(Allow==R::Missing)
    {
        // A held or skewed pan cannot be shut in the hop-over gap. Leave
        // the rack in reach and require a deliberate retry after seating.
        Shelf.Target=1.;Door.Target=1.;Warn(2);Hands.Blocked=true;
    }
    else if(Allow==R::Guard || Joint==Leaf)Shelf.Target=0.;
    return false;
}

void FQilanBakery::Obstruction(int32 Joint)
{
    if(Enabled() && (Joint==Rail || Joint==Leaf))Warn(4);
}

bool FQilanBakery::CanTake(int32 Index)
{
    const int32 I=Find(Index);
    if(I<0)return true;
    const auto* Body=Hands.Items[Index].Shape.Get();
    const auto& SlideJoint=Hands.Joints[Rail];
    if(!Body)return false;
    if((SlideJoint.U<.998 || SlideJoint.Target<.5) &&
       (QBakeLive::InCavity(*Body)>.05 || (I==0?Landed():Contact(Index)>.1 && Landed())))
    {
        Warn(3);return false;
    }
    return I!=0 || Safe(0);
}

double FQilanBakery::Contact(int32 Body)const
{
    if(!Enabled() || Body==Map[0] || !Hands.Items.IsValidIndex(Body))return 0.;
    const auto& Holder=Hands.Items[Map[0]];
    const auto* Sheet=Holder.Shape.Get();
    const auto& Item=Hands.Items[Body];
    const auto* C=Item.Shape.Get();
    if(!C || !Sheet || FVector::DistSquared(C->GetComponentLocation(),Sheet->GetComponentLocation())>31.*31.)return 0.;
    const auto T=Sheet->GetComponentTransform();
    if(T.GetRotation().GetAxisZ().Z<.796)return 0.;
    const auto* Envelope=Cast<UQilanEnvelope>(C);
    const auto Foot=Envelope?Envelope->Sole():C->GetComponentLocation()-FVector(0.,0.,Item.Half.Z);
    const auto L=T.InverseTransformPosition(Foot);
    const double Above=L.Z+Holder.Half.Z-.145;
    if(Above<-.255 || Above>.306 || FMath::Abs(L.X)>16.45 || FMath::Abs(L.Y)>12.36)return 0.;
    const double Edge=QBaking::Ramp(0.,1.13,FMath::Min(16.45-FMath::Abs(L.X),12.36-FMath::Abs(L.Y)));
    return Edge*(1.-QBaking::Ramp(.08,.306,Above));
}

void FQilanBakery::Grab(int32 Index,const FVector& Raw)
{
    Carried=Find(Index);
    if(Carried<0)return;
    const auto* C=Hands.Items[Index].Shape.Get();
    if(!C){Carried=-1;return;}
    if(Carried==0)
    {
        // The four portions start sleeping as authored meshes. Wake the
        // actual riders before the first upward hand target. They continue
        // to slide, tip and spill as separate rigid bodies under gravity.
        for(int32 I=1;I<Count;++I)
            if(Contact(Map[I])>.05)Hands.Simulate(Hands.Items[Map[I]]);
    }
    Motion.Begin(QBakeLive::Point(C->GetComponentLocation()),QBakeLive::Point(Raw),
        C->GetComponentRotation().Yaw,Carried==0,true);
    Warning=0;Confirm=-1;Message=0.;
}

bool FQilanBakery::Passenger(const UBoxComponent* Candidate)const
{
    if(Carried!=0 || !Candidate)return false;
    for(int32 I=1;I<Count;++I)
    {
        const auto& Item=Hands.Items[Map[I]];
        if(Item.Shape.Get()==Candidate)return Item.Active && Contact(Map[I])>.025;
    }
    return false;
}

void FQilanBakery::Guide(FVector& Grip,FRotator& Wrist,double Seconds)
{
    if(Carried<0 || Hands.Holding!=Map[Carried])return;
    const auto* C=Hands.Items[Hands.Holding].Shape.Get();
    if(!C)return;
    const auto& Shelf=Hands.Joints[Rail];
    double Load=0.;
    if(!Carried)for(int32 I=1;I<Count;++I)Load+=Hands.Items[Map[I]].Kg*Contact(Map[I]);
    Motion.Aim(QBakeLive::Point(Grip),QBakeLive::Point(C->GetComponentLocation()),
        QBakeLive::Point(Seat().GetLocation()),Wrist.Yaw,C->GetComponentRotation().Yaw,
        Shelf.U>.998 && Shelf.Target>.5,Seconds,Load);
    Grip=QBakeLive::World(Motion.Target);
    Wrist.Yaw=Motion.Yaw;
    if(Carried==0)
    {
        // Level a pan held by the two grips. The final rotation still goes
        // through MoveGrip's angular path checks and the Chaos drive.
        const FRotator R=C->GetComponentRotation();
        const double Rate=FMath::Clamp(Seconds,0.,.055)*54.;
        Wrist.Roll=FMath::Clamp(0.,R.Roll-Rate,R.Roll+Rate);
        Wrist.Pitch=FMath::Clamp(0.,R.Pitch-Rate,R.Pitch+Rate);
    }
}

void FQilanBakery::Release(bool Thrown)
{
    // The folded lip rests in the shallow wire stops on the two runners.
    // The hand constraint must be gone before handing support to the rack.
    const bool InStops=!Thrown && Carried==0 && Motion.Returning && Motion.Aligned;
    Carried=-1;
    if(!InStops || !Enabled() || Hands.TestingDrops)return;
    const auto& Rack=Hands.Joints[Rail];
    if(Rack.U<.999 || Rack.Target<.999 || !Landed())return;
    auto& Pan=Hands.Items[Map[0]];
    auto* C=Pan.Shape.Get();
    if(!C || !Pan.Active)return;
    const FVector Centre=C->GetComponentLocation(),Bed=Seat().GetLocation();
    const double Dz=Centre.Z-Bed.Z;
    const FRotator R=C->GetComponentRotation();
    const double Heading=FMath::RoundToDouble(R.Yaw/180.)*180.;
    // Under a millimetre of vertical compliance only. A high release, a
    // pitched pan or a moving impact still resolves normally through Chaos.
    if(FMath::Abs(Dz)>.080 || FMath::Abs(R.Roll)>.22 || FMath::Abs(R.Pitch)>.22 ||
       FMath::Abs(Heading-R.Yaw)>.39 || FVector::DistSquared2D(Centre,Bed)>.24*.24 ||
       C->GetPhysicsLinearVelocity().SizeSquared()>4.8*4.8)return;
    C->SetPhysicsLinearVelocity(FVector::ZeroVector);
    C->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    C->SetSimulatePhysics(false);
    C->SetWorldLocationAndRotation(FVector(Centre.X,Centre.Y,Bed.Z),FRotator(0.,Heading,0.),
        false,nullptr,ETeleportType::TeleportPhysics);
    Pan.Active=false;
    // Use TryMoveTray's regular stored-body sweep. The four loaves remain
    // independent dynamic bodies. Grabbing the pan re-enables simulation.
    UE_LOG(LogTemp,Display,TEXT("QILAN_PAN_SEATED dzMM=%.4f xyMM=%.4f roll=%.3f pitch=%.3f"),
        Dz*10.,FVector::Dist2D(Centre,Bed)*10.,R.Roll,R.Pitch);
}

void FQilanBakery::Sample()
{
    if(!Enabled())return;
    const auto* Sheet=Hands.Items[Map[0]].Shape.Get();
    Heat.Inside=Sheet?QBakeLive::InCavity(*Sheet):0.;
    const auto Up=Sheet?Sheet->GetComponentQuat().GetAxisZ():FVector::UpVector;
    for(int32 I=1;I<Count;++I)
    {
        const auto* C=Hands.Items[Map[I]].Shape.Get();
        auto& Place=Heat.Where[I-1];
        Place={};
        if(!C)continue;
        Place.Inside=QBakeLive::InCavity(*C);
        Place.Contact=Contact(Map[I]);
        const auto Axis=C->GetComponentQuat().GetAxisZ();
        Place.Orientation=Place.Contact>.01?FVector::DotProduct(Axis,Up):Axis.Z;
        Place.End=(C->GetComponentLocation().Y-899.8)/16.75;
    }
}

void FQilanBakery::Cook(double Step,QKitchen::FState& State)
{
    if(!Enabled())return;
    Heat.Step(Step,State.Temperature,State.Program,State.FanGoal,State.Heat,State.Door);
}

void FQilanBakery::Paint()
{
    for(int32 I=1;I<Count;++I)
    {
        const auto& Item=Hands.Items[Map[I]];
        const auto& Roll=Heat.Bread[I-1];
        const TArray<float> Data={float(Roll.Set),float(Roll.Top.Gold()),float(Roll.Base.Gold()),
           float(Roll.Top.Toast()),float(Roll.Base.Toast()),float(Item.Half.Z),float(I),
           float(.5*(Roll.Top.Dry()+Roll.Base.Dry()))};
        for(const auto& Ref:Item.Coatings)
            if(auto* Surface=Ref.Get())Surface->SetCustomPrimitiveDataFloatArray(9,Data);
    }
}

void FQilanBakery::Present(double Dt)
{
    if(!Enabled())return;
    Message=FMath::Max(0.,Message-Dt);
    if(Message<=0.){Confirm=-1;Warning=0;}
    if((PaintTime-=Dt)<=0.){PaintTime=.092;Paint();}
}

FString FQilanBakery::One(int32 Slot)const
{
    // The last flags distinguish hot surfaces from a confirmation armed for
    // this particular target. Values are local measurements, not timer cues.
    if(!Slot)
        return FString::Printf(TEXT("[0,0,%.2f,%.2f,%.2f,0,0,%.4f,%d,%d,%d,%d]"),
            Heat.Sheet,Heat.Sheet,Heat.Sheet,Heat.Inside,int32(Landed()),int32(Hot()),
            int32(Warning==1 && Confirm==0),int32(Carried==0 && Motion.Aligned));
    const auto& Roll=Heat.Bread[Slot-1];
    const auto& P=Heat.Where[Slot-1];
    return FString::Printf(TEXT("[%d,%d,%.2f,%.2f,%.2f,%.4f,%.4f,%.4f,%d,%d,0,0]"),
        Slot,Roll.Stage(),Roll.Core,Roll.Top.C,Roll.Base.C,Roll.Colour(),Roll.Char(),
        P.Inside,int32(P.Contact>.16),int32(Roll.Hot()>=52.));
}

FString FQilanBakery::Status()const
{
    if(!Enabled())return {};
    const auto& Shelf=Hands.Joints[Rail];
    FString Out=FString::Printf(TEXT(",\"bake\":{\"rail\":[%.4f,%d,%d,%d,%d,%.2f,%d]"),
        Shelf.U,int32(Shelf.Target>.5),int32(Landed()),int32(Warning==2 || Warning==4),Warning,Message,int32(Hot()));
    for(int32 I=0;I<Count;++I)
        Out+=FString::Printf(TEXT(",\"%s\":"),*Hands.Items[Map[I]].ID)+One(I);
    return Out+TEXT("}");
}

FString FQilanBakery::HandStatus(int32 Index)const
{
    const int32 I=Find(Index);
    return I<0?FString():FString(TEXT(",\"bake\":"))+One(I);
}

FString FQilanBakery::Hint(int32 Index,int32 Joint)const
{
    if(!Enabled())return {};
    const int32 I=Find(Index);
    if(I<0 && !IsRail(Joint) && Joint!=Leaf)return {};
    if(Warning==1)return TEXT("Hot sheet   /   Click the same grip again with oven gloves");
    if(Warning==2)return TEXT("Set the baking sheet flat on the shelf before closing");
    if(Warning==3)return TEXT("Open the oven and pull out the shelf first");
    if(Warning==4)return TEXT("Shelf blocked   /   Move the obstruction clear");
    if(I==0 && Carried==0)
        return Motion.Aligned?TEXT("Sheet aligned   /   Let go to set down"):
            TEXT("Keep level   /   Move over the extended rails to centre the sheet");
    if(I==0)return Hot()?TEXT("Hot baking sheet   /   Click twice to take"):TEXT("Hold the rim to lift the whole sheet");
    if(I>0)return FString::Printf(TEXT("Core %.0f C    Crust %.0f C    /    %s"),Heat.Bread[I-1].Core,
        Heat.Bread[I-1].Hot(),Carried==I?TEXT("Release to set down"):TEXT("Hold to lift"));
    if(IsRail(Joint))return Hands.Joints[Rail].Target>.5?TEXT("Push shelf in"):TEXT("Pull shelf out");
    return {};
}
