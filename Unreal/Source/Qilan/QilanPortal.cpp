#include "QilanPortal.h"
#include "QilanPortalMotion.h"
#include "QilanAirflow.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInterface.h"

namespace QPortalEngine
{
    inline QClear::V Point(const FVector& P){return {P.X,P.Y,P.Z};}
    inline FVector World(QClear::V P){return {P.x,P.y,P.z};}
    inline QClear::OBB Obstacle(const FTransform& T,FVector Half)
    {
        const FQuat Q=T.GetRotation();
        return {Point(T.GetLocation()),Point(Half),{Point(Q.GetAxisX()),Point(Q.GetAxisY()),Point(Q.GetAxisZ())}};
    }
}

struct FQilanPortal::FLeaf
{
    int32 Legacy=INDEX_NONE;
    int32 AirIndex=INDEX_NONE;
    FString Name;
    FTransform Closed;
    TWeakObjectPtr<UPrimitiveComponent> Panel;
    TWeakObjectPtr<UBoxComponent> Guard[8];
    QPortal::Leaf Spec;
    QPortal::Motion State;
    TSharedPtr<QPortal::Skin> Current;

    bool HasLatch()const
    {
        return Legacy!=INDEX_NONE && Spec.Kind==QPortal::Type::Felt &&
            (Name==TEXT("Recital") || Name==TEXT("Prelude"));
    }

    void Present(const QPortal::Skin& Next)
    {
        using namespace QPortalEngine;
        *Current=Next;
        const FQuat Q=Spec.Turns()?(Closed.GetRotation()*
            (Spec.Kind==QPortal::Type::Pivot?FQuat(FVector::UpVector,State.Opening()*Spec.Travel*QPortal::Rad):
                FQuat(FVector::ForwardVector,-State.Opening()*Spec.Travel*QPortal::Rad))).GetNormalized():Closed.GetRotation();
        if(auto* M=Panel.Get())
            M->SetWorldLocationAndRotation(World(Next.Root.c),Q,false,nullptr,ETeleportType::TeleportPhysics);
        for(int32 I=0;I<Next.Count;I++)
            if(auto* B=Guard[I].Get())
                B->SetWorldLocationAndRotation(World(Next.Part[I].c),Q,false,nullptr,ETeleportType::TeleportPhysics);
    }
};

bool FQilanPortal::Add(const FString& Key,UPrimitiveComponent* Component,const FTransform& Rest,
                       const FString& Mechanism,double Width,double Height,double Travel)
{
    if(!Key.StartsWith(TEXT("Portal")) || !Component || Width<.4 || Width>2.2 || Height<.32 || Height>3.45 ||
       !FMath::IsFinite(Width) || !FMath::IsFinite(Height) || !FMath::IsFinite(Travel))return false;
    auto Ptr=MakeShared<FLeaf>();
    auto& R=*Ptr;
    R.Name=Key.Mid(6);
    if(R.Name.IsEmpty() || R.Name.Len()>19)return false;
    for(const TCHAR C:R.Name)if(!FChar::IsAlnum(C))return false;
    R.Panel=Component;
    R.Closed=Rest;
    auto& Spec=R.Spec;
    Spec.Half=50.*Width;
    Spec.Height=100.*Height;
    if(Mechanism==TEXT("patio"))
    {
        if(FMath::Abs(Travel)<.85 || FMath::Abs(Travel)>Width)return false;
        Spec.Kind=QPortal::Type::Patio;
        Spec.Travel=100.*Travel;
        R.Closed.SetLocation(Rest.TransformPosition(FVector(-Spec.Travel,0.,0.)));
    }
    else if(Mechanism==TEXT("pivot"))
    {
        if(Travel<70. || Travel>90.)return false;
        Spec.Kind=QPortal::Type::Pivot;
        Spec.Travel=Travel;
        R.Closed.SetRotation((Rest.GetRotation()*FQuat(FVector::UpVector,-Travel*QPortal::Rad)).GetNormalized());
    }
    else if(Mechanism==TEXT("vent"))
    {
        if(Travel<4. || Travel>19.)return false;
        Spec.Kind=QPortal::Type::Vent;
        Spec.Travel=Travel;
    }
    else return false;
    Spec.Frame=QPortalEngine::Obstacle(R.Closed,FVector::ZeroVector);
    R.State.Progress=Spec.Passage()?1.:0.;
    R.State.Want=Spec.Passage();
    R.Current=MakeShared<QPortal::Skin>(Spec,R.State.Opening());
    Annex.Add(Ptr);
    return true;
}

bool FQilanPortal::Setup()
{
    using namespace QPortalEngine;
    if(!Rows.IsEmpty() || !Owner.Hands || Owner.Sliders.Num()!=Owner.Hands->PocketBoxes.Num())return false;
    for(int32 I=0;I<Owner.Sliders.Num();I++)
    {
        const auto& Door=Owner.Sliders[I];
        if(!Door.Name.StartsWith(TEXT("Pocket")) || !Door.Panel.IsValid())return false;
        auto Leaf=MakeShared<FLeaf>();
        auto& Row=*Leaf;
        Row.Legacy=I;
        Row.Name=Door.Name.Mid(6);
        if(Row.Name.IsEmpty()||Rows.ContainsByPredicate([&](const auto& P){return P->Name==Row.Name;}))return false;
        Row.Closed=Door.Closed;
        Row.Panel=Door.Panel;
        auto& L=Row.Spec;
        L.Kind=Row.Name==TEXT("Sky")?QPortal::Type::Sky:
            Door.Closed.GetLocation().Z<-650.?QPortal::Type::Felt:QPortal::Type::Oak;
        L.Wet=Row.Name==TEXT("ElderWash") || Row.Name==TEXT("Bath") || Row.Name==TEXT("Powder") ||
            Row.Name==TEXT("Family") || Row.Name==TEXT("Laundry");
        L.Frame=Obstacle(Row.Closed,FVector::ZeroVector);
        L.Half=Door.HalfWidth;L.Height=Door.Height;
        L.Travel=L.Kind==QPortal::Type::Sky?-124.:Door.Travel;
        if(L.Height<235. || L.Half<46. || L.Stroke()<71. || L.Stroke()>L.Half*2.)return false;
        Row.Current=MakeShared<QPortal::Skin>(L,0.);
        auto* Box=Owner.Hands->PocketBoxes[I].Get();
        if(!Box)return false;
        Row.Guard[0]=Box;
        Box->SetBoxExtent(World(Row.Current->Part[0].half),false);
        for(int32 J=1;J<Row.Current->Count;J++)
        {
            const auto& Face=Row.Current->Part[J];
            const FTransform Pose(Row.Closed.GetRotation(),World(Face.c));
            Row.Guard[J]=Owner.Hands->Box(World(Face.half),Pose,true);
        }
        Row.Present(*Row.Current);
        Rows.Add(Leaf);
    }
    for(auto& Ptr:Annex)
    {
        auto& R=*Ptr;
        if(!R.Panel.IsValid() || Rows.ContainsByPredicate([&](const auto& B){return B->Name==R.Name;}))return false;
        for(int32 I=0;I<R.Current->Count;I++)
        {
            const auto& Face=R.Current->Part[I];
            R.Guard[I]=Owner.Hands->Box(World(Face.half),
                FTransform(R.Panel->GetComponentQuat(),World(Face.c)),true);
        }
        R.Present(*R.Current);
        Rows.Add(Ptr);
    }
    Annex.Reset();
    if(Rows.Num()>40)return false;
    static const TCHAR* const AirNames[]={
        TEXT("Salon"),TEXT("Dining"),TEXT("Bower"),TEXT("Bedroom"),TEXT("Olive"),
        TEXT("Terra"),TEXT("PoolBreeze"),TEXT("FamilyBreeze"),TEXT("Foyer"),TEXT("ServiceEntry"),
        TEXT("Sky"),TEXT("Powder"),TEXT("ElderSleep"),TEXT("ElderWash"),TEXT("Bath"),
        TEXT("Family"),TEXT("Study"),TEXT("Suite"),TEXT("Sage"),TEXT("Apricot")
    };
    static_assert(UE_ARRAY_COUNT(AirNames)==QVent::RouteCount);
    for(auto& P:Rows)for(int32 I=0;I<QVent::RouteCount;++I)
    {
        if(P->Name==AirNames[I]){P->AirIndex=I;break;}
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_PORTAL groups=%d"),Rows.Num());
    return true;
}

void FQilanPortal::Advance(float Seconds,bool Instant)
{
    using namespace QPortalEngine;
    if(!Owner.Hands)return;
    auto& Hands=*Owner.Hands;
    QPortal::Observer Who;
    Who.Eye=Point(Owner.GetActorLocation());
    Who.Forward=Point(Owner.GetActorForwardVector());
    if(Hands.Items.IsValidIndex(Hands.Holding))
    {
        if(const auto* Object=Hands.Items[Hands.Holding].Shape.Get())
        {
            Who.Carry=true;Who.Finger=Point(Object->GetComponentLocation());
        }
    }
    for(auto& Ptr:Rows)
    {
        auto& Row=*Ptr;
        if(!Row.Panel.IsValid())continue;
        auto& State=Row.State;
        const auto Plan=State.Plan(Row.Spec,Who,Seconds,Instant);
        if(Plan.Next==State.Progress)continue;
        const QPortal::Skin Trial(Row.Spec,QPortal::Ease(Plan.Next));
        if(Row.Spec.Turns())
        {
            TArray<QClear::OBB,TInlineAllocator<16>> Nearby;
            const auto Center=QPortal::Place(Row.Spec.Frame,
                {0.,0.,Row.Spec.Height*(Row.Spec.Kind==QPortal::Type::Pivot?.5:-.5)});
            for(const auto& Item:Hands.Items)
            {
                const auto* Body=Item.Shape.Get();
                if(!Body)continue;
                const auto Box=Obstacle(Body->GetComponentTransform(),Body->GetScaledBoxExtent());
                const double R=200.+std::sqrt(Box.half.sq());
                if((Box.c-Center).sq()<=R*R)Nearby.Add(Box);
            }
            const auto Check=[&](const QClear::OBB& A,const QClear::OBB& B,const QClear::OBB& Span,QClear::V AxisPoint,double Angle)
            {
                for(const auto& Box:Nearby)if(QPortal::EnterArc(A,B,Span,Box,.029,AxisPoint,Angle))return true;
                return false;
            };
            State.Stop=QPortal::Turn(Row.Spec,State.Opening(),QPortal::Ease(Plan.Next),Who,Instant,Check);
        }
        else
        {
            State.Stop=QPortal::Guard(*Row.Current,Trial,Who,Instant);
            if(State.Stop!=QPortal::Halt::None)continue;
            for(const auto& Item:Hands.Items)
            {
                const auto* Body=Item.Shape.Get();
                if(!Body)continue;
                const auto Box=Obstacle(Body->GetComponentTransform(),Body->GetScaledBoxExtent());
                if(QPortal::Intercepts(*Row.Current,Trial,Box))
                {
                    State.Stop=QPortal::Halt::Item;break;
                }
            }
        }
        if(State.Stop!=QPortal::Halt::None)continue;
        State.Progress=Plan.Next;
        if(State.Rule==QPortal::Mode::Gap && !State.Running())State.Want=true;
        Row.Present(Trial);
        if(Row.Legacy==INDEX_NONE)continue;
        auto& Door=Owner.Sliders[Row.Legacy];
        Door.Alpha=float(State.Progress);
        Door.Hold=float(State.Hold);
    }
}

void FQilanPortal::ReadOpenings(QVent::Schedule& Result)const
{
    // Set and Press only request a movement. The same accepted opening and
    // closed frame used by the kinematic guards also determine the airflow.
    for(const auto& Ref:Rows)
    {
        const auto& R=*Ref;
        if(R.AirIndex<0 || !R.Panel.IsValid())continue;
        const auto& L=R.Spec;
        const auto& C=L.Frame.c;
        const auto& A=L.Frame.a[0];
        Result.Insert(R.AirIndex,{.01*C.x,.01*C.y,.01*C.z},{A.x,A.y},
            .02*L.Half,.01*L.Height,L.Turns()?L.Travel:.01*L.Travel,R.State.Opening());
    }
}

bool FQilanPortal::Active()const
{
    for(const auto& P:Rows)
        if(P->State.Running() && P->State.Stop==QPortal::Halt::None)return true;
    return false;
}

bool FQilanPortal::CanPass(const FVector& From,const FVector& To,double Floor)
{
    const auto A=QPortalEngine::Point(From),B=QPortalEngine::Point(To);
    const double Top=FMath::Max(Floor+168.,From.Z+12.);
    for(auto& P:Rows)
    {
        auto& R=*P;
        if(Floor>R.Spec.Frame.c.z+R.Spec.Height || Top<R.Spec.Ground())continue;
        double Carry=0.;
        if(R.Spec.Kind==QPortal::Type::Pivot && Owner.Hands && Owner.Hands->Items.IsValidIndex(Owner.Hands->Holding))
        {
            if(const auto* Body=Owner.Hands->Items[Owner.Hands->Holding].Shape.Get())
            {
                const auto Grip=QPortalEngine::Point(Body->GetComponentLocation());
                Carry=QPortal::Clamp(R.Spec.Frame.a[1].dot(A-Grip)+Body->GetScaledBoxExtent().Size()+3.,0.,196.);
            }
        }
        R.State.Ask(R.Spec,A,B,Floor,Carry);
        if(QPortal::SwingWait(R.Spec,R.State,A,B,Carry))return false;
        if(!QPortal::Walk(*R.Current,A,B,Floor,Top))return false;
    }
    return true;
}

FVector FQilanPortal::Reach(const FVector& Eye,const FVector& Requested,bool& Blocked)const
{
    const auto A=QPortalEngine::Point(Eye),B=QPortalEngine::Point(Requested);
    double T=1.;
    for(const auto& P:Rows)T=FMath::Min(T,QPortal::Reach(*P->Current,A,B));
    if(T>=1.)return Requested;
    Blocked=true;
    return Eye+(Requested-Eye)*FMath::Max(.0,T-.001);
}

FVector FQilanPortal::Fly(const FVector& A,const FVector& B)const
{
    using namespace QPortalEngine;
    bool Stop=false;
    const auto Query=[&](const QClear::OBB& Camera,QClear::V D,double Pad,QClear::Hit& Hit)
    {
        for(const auto& P:Rows)for(int I=0;I<P->Current->Count;I++)
            QClear::sweep(Camera,D,P->Current->Part[I],Pad,Hit);
    };
    return World(QClear::slide(QClear::OBB{Point(A),{.71,.71,.71}},Point(B),.03,Query,Stop));
}

int32 FQilanPortal::Select(const FVector& Eye,const FVector& Direction,double& Distance)const
{
    QPortal::Trace Query;
    for(int32 I=0;I<Rows.Num();I++)
    {
        const auto& R=*Rows[I];
        Query.Test(*R.Current,I,QPortalEngine::Point(Eye),QPortalEngine::Point(Direction));
    }
    const int32 I=Query.Result(Distance);
    return I<0?I:FirstKey+I;
}

void FQilanPortal::Set(int32 Slot,int32 Mode)
{
    if(!Rows.IsValidIndex(Slot) || Mode<0 || Mode>2)return;
    Rows[Slot]->State.Set(QPortal::Mode(Mode));
    Owner.NextSignal=0.f;
}
void FQilanPortal::Press(int32 Id)
{
    if(!Key(Id)||!Rows.IsValidIndex(Id-FirstKey))return;
    Rows[Id-FirstKey]->State.Click();
    Owner.NextSignal=0.f;
}
void FQilanPortal::Reset()
{
    for(auto& R:Rows)R->State.Set(QPortal::Mode::Auto);
    Owner.NextSignal=0.f;
}
bool FQilanPortal::Input(const FString& Op)
{
    if(Op==TEXT("portal_auto")){Reset();return true;}
    FString Name,Mode;
    if(!Op.StartsWith(TEXT("portal_"),ESearchCase::CaseSensitive) ||
       !Op.Mid(7).Split(TEXT("_"),&Name,&Mode) || Name.IsEmpty())return false;
    const int32 I=Rows.IndexOfByPredicate([&](const auto& P){return P->Name==Name;});
    const int32 Choice=Mode==TEXT("auto")?0:Mode==TEXT("open")?1:Mode==TEXT("shut")?2:-1;
    if(I<0)return false;
    if(Choice>=0){Set(I,Choice);return true;}
    auto& Row=*Rows[I];
    if(!Row.HasLatch() || !Name.Equals(Row.Name,ESearchCase::CaseSensitive) ||
       !Row.State.SetGap(Row.Spec,QPortal::ReadGap(*Mode,Mode.Len())))return false;
    Owner.NextSignal=0.f;
    return true;
}
FString FQilanPortal::Status()const
{
    FString Text=TEXT(",\"portals\":[");
    for(int32 I=0;I<Rows.Num();I++)
    {
        const auto& Row=*Rows[I];
        const auto& M=Row.State;
        if(I)Text+=TEXT(",");
        if(Row.HasLatch())
        {
            Text+=FString::Printf(TEXT("[\"%s\",%d,%.3f,%d,%d,%d,%d]"),
                *Row.Name,int32(M.Rule),M.Opening(),int32(M.Want),int32(M.Stop),M.GapPercent,M.ClearGap(Row.Spec));
            continue;
        }
        Text+=FString::Printf(TEXT("[\"%s\",%d,%.3f,%d,%d]"),
            *Row.Name,int32(M.Rule),M.Opening(),int32(M.Want),int32(M.Stop));
    }
    return Text+TEXT("]");
}
FString FQilanPortal::Focus(int32 Id)const
{
    if(!Key(Id)||!Rows.IsValidIndex(Id-FirstKey))return FString();
    return TEXT("portal:")+Rows[Id-FirstKey]->Name;
}
FString FQilanPortal::Hint(int32 Id)const
{
    if(!Key(Id)||!Rows.IsValidIndex(Id-FirstKey))return FString();
    const auto& S=Rows[Id-FirstKey]->State;
    if(S.Stop==QPortal::Halt::Person)return TEXT("Step back to close the doorway");
    if(S.Stop==QPortal::Halt::Arm)return TEXT("Withdraw the held item");
    if(S.Stop==QPortal::Halt::Item)return TEXT("Remove the obstacle");
    if(Rows[Id-FirstKey]->Spec.Kind==QPortal::Type::Vent)
        return S.Want?TEXT("Click to close the vent"):TEXT("Click to tilt the vent");
    return S.Want?TEXT("Click pull to close"):TEXT("Click pull to open");
}
