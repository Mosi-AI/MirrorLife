#include "QilanFeeder.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "QilanWater.h"
#include "Components/PrimitiveComponent.h"
#include "Components/BoxComponent.h"
#include "QilanFeedShell.h"

namespace QKoiWorld
{
    inline FVector Position(QFeed::Point P){return FVector(P.X,P.Y,P.Z)*100.;}
    constexpr const TCHAR* Parts[]={TEXT("key"),TEXT("gauge"),TEXT("wheel"),
        TEXT("grain0"),TEXT("grain1"),TEXT("grain2"),TEXT("grain3")};
    inline FVector Seat(int32 K)
    {
        const auto C=K==2?QFeed::Cog:K==1?QFeed::Point{0.,0.,.251}:QFeed::Pad;
        return Position(QFeed::Site(C.X,C.Y,C.Z));
    }
}

void FQilanFeeder::FPart::Set(const FTransform& Transform,bool Show)
{
    auto* Model=Mesh.Get();
    if(!Model)return;
    if(Show && !Last.Equals(Transform,.0001))
    {
        Model->SetWorldTransform(Transform,false,nullptr,ETeleportType::None);
        Last=Transform;
    }
    if(Shown!=Show){Shown=Show;Model->SetVisibility(Show);}
}
bool FQilanFeeder::Add(const FString& Role,UPrimitiveComponent* Mesh,const FTransform& At)
{
    static_assert(UE_ARRAY_COUNT(QKoiWorld::Parts)==Total);
    for(int32 I=0;I<Total;++I)if(Role==QKoiWorld::Parts[I])
    {
        FPart& Part=Parts[I];
        if(!Mesh || Part.Mesh.IsValid())return false;
        if(I<FirstGrain && !At.GetLocation().Equals(QKoiWorld::Seat(I),.078))return false;
        Part.Mesh=Mesh;Part.Origin=Part.Last=At;
        if(I>=FirstGrain)
        {
            Mesh->SetCastShadow(false);
            Mesh->SetVisibleInRayTracing(false);
            Part.Set(At,false);
        }
        ++Count;
        return true;
    }
    return false;
}
bool FQilanFeeder::Setup()
{
    if(!Count)return true; // old site, no new controls or altered routes
    if(Count!=Total || !Owner.Water || Owner.Water->Map.Num()!=4)return false;
    int32 Index=0,N0=0,N1=0;
    for(const auto& Fish:Owner.GardenMotion)
    {
        if(Fish.Type>=1.5f)continue;
        if(!Fish.Model.IsValid() || Index>=QShoal::Count)return false;
        auto& Route=Unit.Paths[Index++];
        Route.Spec={Fish.Rx,Fish.Ry,Fish.Speed,Fish.Start,Fish.Seed,Fish.Rest.GetLocation().Z*.01};
        Route.Scale=Fish.Rest.GetScale3D().Y;
        if(!(Route.Scale>.71&&Route.Scale<1.26))return false;
        if(Route.Circuit()==0 && Route.Spec.Speed<0.)++N0;
        if(Route.Circuit()==1 && Route.Spec.Speed>0.)++N1;
    }
    if(Index!=QShoal::Count || N0!=2 || N1!=2)return false;
    if(!Owner.Hands)return false;
    // Guard only the moving contact profiles. Attach to the existing render
    // roots so the bearing and the engraved control share one pose.
    for(int32 K=0;K<FirstGrain;++K)
    {
        TArray<TArray<FVector>> Cells;
        Cells.SetNum(QFeedShell::Count(K));
        QFeedShell::Build(K,[&](int J,QFeed::Point Vertex){
            Cells[J].Add(QKoiWorld::Position(Vertex));
        });
        const double Radius=100.*QFeedShell::Radius[K];
        const FVector Half(Radius,Radius,100.*QFeedShell::Height[K]);
        const FTransform Offset(FVector(0.,0.,100.*QFeedShell::Center[K]));
        auto* Bearing=Owner.Hands->Box(Half,Offset*Parts[K].Origin,true,false,&Cells);
        if(!Bearing || !Bearing->AttachToComponent(Parts[K].Mesh.Get(),FAttachmentTransformRules::KeepWorldTransform))return false;
        Bearing->SetPhysMaterialOverride(Owner.Hands->Finish(K==0?6:2));
    }
    Installed=true;
    return true;
}
bool FQilanFeeder::NearDeck() const
{
    if(!Installed)return false;
    const FVector Eye=Owner.GetActorLocation()*.01;
    const double X=Eye.X-37.69,Y=Eye.Y-30.68;
    if(Eye.Z<.399||Eye.Z>2.12 || std::abs(.898794*X-.438371*Y)>1.743 ||
       std::abs(.438371*X+.898794*Y)>1.31)return false;
    return QFeed::Sq(Eye.X-QFeed::StationX)+QFeed::Sq(Eye.Y-QFeed::StationY)<1.54*1.54;
}
bool FQilanFeeder::Held() const{return Owner.Hands&&Owner.Hands->Holding>=0;}
bool FQilanFeeder::Active() const{return Installed && Unit.Busy() && NearDeck();}

int32 FQilanFeeder::Select(const FVector& Eye,const FVector& Ray,double& Distance) const
{
    if(!NearDeck() || Ray.Z>=-.038)return INDEX_NONE;
    int32 Found=INDEX_NONE;
    for(int32 K:{QFeed::Dose,QFeed::Prime})
    {
        const bool Prime=K==QFeed::Prime;
        const auto& Face=Parts[Prime?2:0].Last;
        const FVector P=Face.GetLocation();
        const double T=(P.Z-Eye.Z)/Ray.Z;
        if(T<1.4 || T>=Distance || T>=226.)continue;
        const FVector D=Eye+T*Ray-P;
        // The active disk includes the metal bezel but not the gauge track.
        if(D.X*D.X+D.Y*D.Y>QFeed::Sq(Prime?2.62:4.03))continue;
        // A click through the larger barrel does not reach the winding wheel.
        if(Prime)
        {
            const auto Center=Parts[0].Origin.GetLocation();
            const double H=Ray.X*Ray.X+Ray.Y*Ray.Y;
            if(H>1.e-8)
            {
                const auto A=Center-Eye;
                const double D0=FMath::Max(0.,(Center.Z-Eye.Z)/Ray.Z);
                const double Closest=FMath::Clamp((A.X*Ray.X+A.Y*Ray.Y)/H,D0,T);
                const FVector Gap=A-Closest*Ray;
                if(Gap.X*Gap.X+Gap.Y*Gap.Y<7.35*7.35)continue;
            }
        }
        Found=K;Distance=T;
    }
    return Found;
}
void FQilanFeeder::Press(int32 K)
{
    if(!Key(K)||!Installed)return;
    Unit.Request(K,Owner.Season,NearDeck(),Held());
    Owner.NextSignal=0.f;
}
bool FQilanFeeder::Input(const FString& Op)
{
    if(Op==TEXT("koi_feed"))Press(QFeed::Dose);
    else if(Op==TEXT("koi_prime"))Press(QFeed::Prime);
    else return false;
    return true;
}
FString FQilanFeeder::Hint(int32 K) const
{
    if(Held())return TEXT("Set the object down");
    if(Unit.Reload>0.)return TEXT("Indexing portions");
    if(K==QFeed::Prime)return Unit.Stock?TEXT("Refill when empty"):TEXT("Wind the feeder");
    if(Owner.Season==3)return TEXT("Feeding pauses in winter");
    if(!Unit.Stock)return TEXT("Wind the brass wheel");
    if(Unit.Live()||Unit.Wait>0.)return TEXT("Wait for this portion");
    return TEXT("Feed the koi");
}
void FQilanFeeder::Present()
{
    FTransform KeyHome=Parts[0].Origin;
    KeyHome.AddToTranslation(FVector(0.,0.,-.87*Unit.Push()));
    Parts[0].Set(KeyHome);
    for(int32 I=1;I<FirstGrain;++I)
    {
        FTransform Dial=Parts[I].Origin;
        const double R=I==1?36.*Unit.Index():360.*Unit.Spring();
        Dial.SetRotation(FQuat(FVector::UpVector,QFeed::D2R*R)*Dial.GetRotation());
        Parts[I].Set(Dial);
    }
    const bool Near=FVector::DistSquared(Owner.GetActorLocation(),Parts[0].Origin.GetLocation())<FMath::Square(3480.);
    for(int32 I=0;I<QFeed::Grains;++I)
    {
        const auto& G=Unit.Food[I];
        auto& Part=Parts[FirstGrain+I];
        if(!G.Shown()||!Near){Part.Set(Part.Origin,false);continue;}
        const double Rate=G.State==QFeed::Launched?473.:18.;
        const double W=G.Age*Rate+I*73.;
        Part.Set(FTransform(FRotator(.61*W,W,-.44*W),QKoiWorld::Position(G.P)));
    }
}
bool FQilanFeeder::Advance(double Seconds)
{
    if(!Installed || !Owner.Water)return false;
    const bool Live=Unit.Live()||Unit.Reload>0.||Unit.Since<.7;
    const int32 Wet=Unit.Wet,Done=Unit.Eaten+Unit.Lost;
    Unit.Advance(Owner.Water->Garden,Owner.Water->Map[0].Lake,Seconds,Owner.Season,Owner.WindGain);
    if(Live)Present();
    if((Unit.Wet!=Wet||Done!=Unit.Eaten+Unit.Lost)&&NearDeck())Owner.NextSignal=0.f;
    return true;
}
FString FQilanFeeder::Status() const
{
    if(!Installed)return FString();
    return FString::Printf(TEXT(",\"feeder\":{\"near\":%d,\"stock\":%d,\"capacity\":%d,\"window\":%.2f,\"winter\":%d,\"why\":%d,\"press\":%.3f,\"prime\":%.3f,\"sent\":%d,\"air\":%d,\"staged\":%d,\"wet\":%d,\"floating\":%d,\"sinking\":%d,\"eaten\":%d,\"lost\":%d,\"loads\":%d,\"fish\":%d,\"bite\":%d}"),
        NearDeck()?1:0,Unit.Stock,QFeed::Pack,std::ceil(Unit.Wait*100.)*.01,Owner.Season==3?1:0,int32(Unit.Denied),Unit.Push(),
        Unit.Reload>0.?FMath::Max(.001,Unit.Spring()):0.,Unit.Sent,Unit.Tally(QFeed::Launched),Unit.Tally(QFeed::Staged),
        Unit.Wet,Unit.Tally(QFeed::Floating),Unit.Tally(QFeed::Falling),Unit.Eaten,Unit.Lost,Unit.Reloads,
        Unit.LastFish,Unit.Pulse>0.?1:0);
}
