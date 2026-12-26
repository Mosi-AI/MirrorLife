#include "QilanJade.h"
#include "QilanLeagueView.h"
#include "QilanPawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "QilanHandling.h"
#include "Camera/CameraComponent.h"
#include "HAL/PlatformTime.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "ProceduralMeshComponent.h"

namespace QJadeSite
{
    // Match the actual local half dimensions, excluding any generous margins
    // along the row. A click between adjacent honours belongs to one card only.
    const FVector Shape(QJade::Width*.5,QJade::Height*.5,QJade::Thin*.5);
    double Intersect(const FTransform& Object,const FVector& Eye,const FVector& Dir,const FVector& Half)
    {
        const FVector P=Object.InverseTransformPositionNoScale(Eye);
        const FVector V=Object.InverseTransformVectorNoScale(Dir);
        double A=0.,B=280.;
        for(int32 K=0;K<3;++K)
        {
            if(FMath::Abs(V[K])<1.e-7)
            {
                if(FMath::Abs(P[K])>Half[K])return 1.e5;
                continue;
            }
            const double X=(-Half[K]-P[K])/V[K],Y=(Half[K]-P[K])/V[K];
            A=FMath::Max(A,FMath::Min(X,Y));B=FMath::Min(B,FMath::Max(X,Y));
            if(B<A)return 1.e5;
        }
        return A;
    }
    const TCHAR* Stage(QJade::Phase P)
    {
        using QJade::Phase;
        switch(P)
        {
        case Phase::Bloom:return TEXT("bloom");
        case Phase::Admire:return TEXT("flower");
        case Phase::Refill:return TEXT("refill");
        case Phase::Shake:return TEXT("shake");
        case Phase::Cut:return TEXT("cut");
        case Phase::Fan:return TEXT("fan");
        case Phase::Watch:return TEXT("watch");
        case Phase::React:return TEXT("respond");
        case Phase::Show:return TEXT("meld");
        case Phase::Supplement:return TEXT("supplement");
        case Phase::Join:return TEXT("ron");
        case Phase::Gather:return TEXT("gather");
        case Phase::Align:return TEXT("align");
        case Phase::Lower:return TEXT("lower");
        case Phase::Shut:return TEXT("shut");
        case Phase::Sort:return TEXT("sort");
        case Phase::Reveal:return TEXT("reveal");
        case Phase::Rise:return TEXT("rise");
        case Phase::Wall:return TEXT("wall");
        case Phase::First:return TEXT("first");
        case Phase::Second:return TEXT("second");
        case Phase::Third:return TEXT("third");
        case Phase::Single:return TEXT("single");
        case Phase::Await:return TEXT("await");
        case Phase::Draw:return TEXT("draw");
        case Phase::Choose:return TEXT("choose");
        case Phase::Pick:return TEXT("pick");
        case Phase::Throw:return TEXT("throw");
        case Phase::CloseGap:return TEXT("order");
        case Phase::Win:return TEXT("win");
        case Phase::Empty:return TEXT("empty");
        case Phase::Return:return TEXT("return");
        case Phase::Unpack:return TEXT("unpack");
        default:return TEXT("display");
        }
    }
    FQuat Orient(double Heading,double Tilt)
    {
        return FQuat(FVector::UpVector,FMath::DegreesToRadians(Heading))*
               FQuat(FVector::ForwardVector,FMath::DegreesToRadians(Tilt));
    }
}
bool FQilanJade::Attach(const FString& Key,UStaticMeshComponent* Piece)
{
    if(!Piece)return false;
    if(Key==TEXT("Stock"))
    {
        if(Stock.IsValid())return false;
        Stock=Cast<UInstancedStaticMeshComponent>(Piece);
        return Stock.IsValid();
    }
    FPart* Out=nullptr;
    if(Key==TEXT("Die0"))Out=&Die[0];
    if(Key==TEXT("Die1"))Out=&Die[1];
    for(int32 I=0;I<4;++I)
    {
        if(Key==FString::Printf(TEXT("Lift%d"),I))Out=&Lift[I];
        if(Key==FString::Printf(TEXT("Rod%d"),I))Out=&Rod[I];
        if(Key==FString::Printf(TEXT("Door%d"),I))Out=&Door[I];
    }
    for(int32 I=0;I<12;++I)if(Key==FString::Printf(TEXT("Key%d"),I))Out=&Keys[I];
    if(!Out||Out->Piece.IsValid()||Cast<UInstancedStaticMeshComponent>(Piece))return false;
    Out->Piece=Piece;Out->Rest=Piece->GetComponentTransform();
    return true;
}
bool FQilanJade::Setup(const TSharedPtr<FJsonObject>& World)
{
    if(!World->HasField(TEXT("jadeRound")))return !Stock.IsValid();
    if(!Owner.Hands||!Stock.IsValid()||Stock->GetInstanceCount()!=QJade::Fixed)return false;
    for(const auto& K:Keys)if(!K.Piece.IsValid())return false;
    for(int32 I=0;I<4;++I)if(!Lift[I].Piece.IsValid()||!Rod[I].Piece.IsValid()||!Door[I].Piece.IsValid())return false;
    const auto& Data=World->GetObjectField(TEXT("jadeRound"));
    const auto& Rows=Data->GetArrayField(TEXT("cards"));
    const auto& Pivot=Data->GetArrayField(TEXT("centre"));
    const auto& Names=Data->GetArrayField(TEXT("held"));
    const auto& Size=Data->GetArrayField(TEXT("piece"));
    const int32 Format=Data->GetIntegerField(TEXT("version"));
    HasGarden=Format==3;
    HasDice=Format==2||HasGarden;
    if((Format!=1 && !HasDice) || Die[0].Piece.IsValid()!=HasDice || Die[1].Piece.IsValid()!=HasDice)return false;
    if(Rows.Num()!=QJade::Total||Pivot.Num()!=3||Names.Num()!=2||Size.Num()!=3||
       Data->GetIntegerField(TEXT("line"))!=8)return false;
    for(int32 I=0;I<3;++I)
    {
        Centre[I]=Pivot[I]->AsNumber()*100.;
        if(FMath::Abs(Size[I]->AsNumber()*50.-QJadeSite::Shape[I])>.0001)return false;
    }
    QJade::Initial Home;
    for(int32 I=0;I<QJade::Total;++I)
    {
        const auto& R=Rows[I]->AsArray();
        if(R.Num()!=9)return false;
        Home[I]={int(R[0]->AsNumber()),int(R[1]->AsNumber()),int(R[2]->AsNumber()),int(R[3]->AsNumber()),
                 R[4]->AsNumber(),R[5]->AsNumber(),R[6]->AsNumber(),R[7]->AsNumber(),R[8]->AsNumber()};
    }
    if(!Table.Init(Home))return false;
    // Entropy is sampled once. Frame rate, browsing and return from a pause
    // never change a throw or the order of the already shuffled pack.
    const uint64 Stamp=FPlatformTime::Cycles64();
    Table.Seed(uint32(Stamp)^uint32(Stamp>>32));
    auto& H=*Owner.Hands;
    for(int32 K=0;K<2;++K)
    {
        const FString Name=Names[K]->AsString();
        for(int32 I=0;I<H.Items.Num();++I)if(H.Items[I].ID==Name)Pair[K]=I;
        if(!H.Items.IsValidIndex(Pair[K]))return false;
        const auto& Item=H.Items[Pair[K]];
        const auto Planned=Transform(QJade::Fixed+K);
        if(!Item.Shape.IsValid()||!Item.Half.Equals(QJadeSite::Shape,.03)||
            !Item.Home.GetLocation().Equals(Planned.GetLocation(),.035)||
            Item.Home.GetRotation().AngularDistance(Planned.GetRotation())>.001)return false;
        Tiles[QJade::Fixed+K].Guard=Item.Shape;
    }
    if(Pair[0]==Pair[1])return false;
    // Four real travelling supports close the openings in the permanent
    // cloth. Only the two genuinely graspable bodies are ever simulated.
    for(int32 I=0;I<4;++I)
    {
        auto Guard=[&](FPart& Part,FVector Half,double Drop)
        {
            Part.Socket=FTransform(FVector(0.,0.,-Drop));
            Part.Guard=H.Box(Half,Part.Socket*Part.Rest,true);
        };
        Guard(Lift[I],{26.87,2.536,.539},.539);
        Guard(Door[I],{26.91,2.576,.14},.14);
    }
    for(int32 I=0;I<QJade::Fixed;++I)
        Tiles[I].Guard=H.Box(QJadeSite::Shape,Transform(I),true);
    if(!Build())return false;
    Reset();
    return true;
}
bool FQilanJade::DeviceLine()const
{
    // Branch 8 also feeds the B2 room; bit 14 is the *lighting* master.
    return Owner.MEP.Live(QSupply::PJade);
}
bool FQilanJade::Close()const
{
    const FVector D=Owner.GetActorLocation()-Centre;
    return D.Z>5. && D.Z<171. && D.SizeSquared2D()<FMath::Square(164.) &&
        FVector::DotProduct(Owner.GetActorForwardVector(),(-D).GetSafeNormal())>.20;
}
int32 FQilanJade::Seat()const
{
    const FVector D=Owner.GetActorLocation()-Centre;
    if(FMath::Abs(D.X)>FMath::Abs(D.Y))return D.X<0.?1:3;
    return D.Y<0.?2:0;
}
bool FQilanJade::Locks(int32 Index)const
{
    return Latched && Index>=0 && (Pair[0]==Index || Pair[1]==Index);
}
void FQilanJade::Sense()
{
    auto& H=*Owner.Hands;
    Table.Line=DeviceLine();
    Table.Block=0;
    for(int32 I=0;I<H.Items.Num();++I)
    {
        const auto& V=H.Items[I];
        auto* Body=V.Shape.Get();
        if(!Body)continue;
        if(I==Pair[0]||I==Pair[1])
        {
            if(Latched)continue;
            if(I==H.Stowed||I==H.Holding){Table.Block=3;continue;}
            if(!Body->GetComponentLocation().Equals(V.Home.GetLocation(),.16)||
                Body->GetComponentQuat().AngularDistance(V.Home.GetRotation())>.043||
                (V.Active && Body->GetPhysicsLinearVelocity().SizeSquared()>4.))
                if(!Table.Block)Table.Block=1;
            continue;
        }
        if(I==H.Stowed)continue;
        // Axis-projected bounds include the complete envelope, not just the
        // body's origin. A cloth or glass set down next to a slot inhibits it.
        const FVector D=Body->Bounds.Origin-Centre;
        const FVector E=Body->Bounds.BoxExtent;
        if(FMath::Abs(D.X)<51.85+E.X && FMath::Abs(D.Y)<51.85+E.Y &&
           D.Z+E.Z> -7.2 && D.Z-E.Z<11.35 && Table.Block!=3)Table.Block=2;
    }
}
void FQilanJade::Magazine(bool Load)
{
    if(LoadedGarden==Load)return;
    // The tail of the instance buffer belongs only to the eight singles.
    // Insert while the shutters are closed. Pop in descending order so
    // neither the base pack nor the loose honours are ever renumbered.
    if(Load)
    {
        check(HasGarden&&Latched&&Stock->GetInstanceCount()==QJade::Total);
        for(int32 I=QJade::Total;I<QJade::Capacity;++I)
        {
            auto& Tile=Tiles[I];
            Tile.Last=Transform(I);Tile.Glyph=-1;
            Stock->AddInstance(Tile.Last,true);
            if(!Tile.Guard.IsValid())Tile.Guard=Owner.Hands->Box(QJadeSite::Shape,Tile.Last,true);
            else
            {
                Tile.Guard->SetWorldTransform(Tile.Last,false,nullptr,ETeleportType::TeleportPhysics);
                Tile.Guard->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            }
        }
    }
    else
    {
        for(int32 I=QJade::Capacity-1;I>=QJade::Total;--I)
        {
            Stock->RemoveInstance(I);
            auto& Tile=Tiles[I];
            if(auto* Guard=Tile.Guard.Get())
            {
                Guard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                // Hand sweeps also track registered boxes. Park the stowed
                // guards completely inside the inaccessible machine plinth.
                const double H=-20.-2.28*(I-QJade::Total);
                Guard->SetWorldLocation(Centre+FVector(0.,0.,H),false,nullptr,ETeleportType::TeleportPhysics);
            }
            Tile.Last=FTransform::Identity;Tile.Glyph=-1;
        }
    }
    LoadedGarden=Load;Revision=-1;
}
void FQilanJade::Retain(bool Own)
{
    auto& H=*Owner.Hands;
    if(Latched==Own)return;
    for(int32 Id:Pair)
    {
        H.Reset(H.Items[Id]);
        if(H.Picked==Id)H.Picked=-1;
    }
    // The two loose objects keep their guards and IDs. Cover their fixed
    // ink when seated and show those same two shells through the common
    // movable stock instead. The same privacy gate now covers all 136.
    if(Own)
    {
        for(int32 K=0;K<2;++K)
            Stock->AddInstance(Transform(QJade::Fixed+K),true);
    }
    else
    {
        Magazine(false);
        Stock->RemoveInstance(QJade::Fixed+1);
        Stock->RemoveInstance(QJade::Fixed);
    }
    for(int32 Id:Pair)for(const auto& Part:H.Items[Id].Coatings)
        if(auto* Surface=Part.Get())Surface->SetVisibility(!Own,true);
    H.Markers.Reset();H.RefreshMarkers=0.;
    Latched=Own;
    Revision=-1;
    for(auto& Tile:Tiles)Tile.Glyph=-1;
}
FTransform FQilanJade::Transform(int32 Id)const
{
    const auto A=Table.LeaguePose(Id);
    return FTransform(QJadeSite::Orient(A.Yaw,A.Roll),Centre+FVector(A.X,A.Y,A.Z));
}
void FQilanJade::Move(FPart& Part,const FTransform& Pose)
{
    Part.Piece->SetWorldTransform(Pose,false,nullptr,ETeleportType::TeleportPhysics);
    if(auto* Guard=Part.Guard.Get())
        Guard->SetWorldTransform(Part.Socket*Pose,false,nullptr,ETeleportType::TeleportPhysics);
}

void FQilanJade::Sync()
{
    if(HasDice && (Table.Cup.Spins!=LastSpin || Table.Cup.Age!=LastBeat))
    {
        for(int32 I=0;I<2;++I)
        {
            const auto& D=Table.Cup.A[I];
            const auto& Q=D.Q;
            const FVector P=Centre+FVector(D.P.X,QJade::Dome::OriginY+D.P.Y,QJade::Dome::Floor+D.P.Z);
            Move(Die[I],FTransform(FQuat(Q.XYZ.X,Q.XYZ.Y,Q.XYZ.Z,Q.W),P));
        }
        LastSpin=Table.Cup.Spins;LastBeat=Table.Cup.Age;
    }
    const double Depth=Table.Lift,Shift=Table.Cover;
    if(LastLift!=Depth)
    {
        for(int32 I=0;I<4;++I)
        {
            auto P=Lift[I].Rest;P.AddToTranslation({0.,0.,-QJade::RiseCm*Depth});Move(Lift[I],P);
            P=Rod[I].Rest;P.SetScale3D({1.,1.,1.-QJade::RiseCm*Depth/QJade::ShaftCm});Move(Rod[I],P);
        }
        LastLift=Depth;
    }
    if(LastCover!=Shift)
    {
        for(auto& Part:Door)
        {
            auto P=Part.Rest;
            P.AddToTranslation(P.GetRotation().RotateVector({0.,-QJade::TravelCm*Shift,0.}));
            Move(Part,P);
        }
        LastCover=Shift;
    }
    if(Previous!=Table.Key||LastKnock!=Table.Knock)
    {
        for(int32 I=0;I<12;++I)if(I==Previous||I==Table.Key)
        {
            auto P=Keys[I].Rest;
            if(I==Table.Key)P.AddToTranslation({0.,0.,-.12*QJade::Smooth(Table.Knock/.141)});
            Move(Keys[I],P);
        }
        Previous=Table.Key;LastKnock=Table.Knock;
    }
    Magazine(Latched&&Table.Wide());
    if(Revision!=Table.Revision)
    {
        bool Changed=false,InkChanged=false;
        for(int32 I=0;I<Table.DeckCount();++I)
        {
            if(I>=QJade::Fixed&&!Latched)continue;
            const FTransform Pose=Transform(I);
            auto& Tile=Tiles[I];
            // Atlas cell 34 is unmarked ivory, never another players rank.
            const int32 Ink=Table.Visible(I)?Table.Face[I]:QJade::Subjects;
            if(Tile.Glyph!=Ink){InkChanged=true;Tile.Glyph=Ink;}
            if(Tile.Last.Equals(Pose,1.e-6))continue;
            Tile.Last=Pose;
            Stock->UpdateInstanceTransform(I,Pose,true,false,true);
            Changed=true;
            if(auto* Body=Tile.Guard.Get())Body->SetWorldTransform(Pose,false,nullptr,ETeleportType::TeleportPhysics);
        }
        if(Changed)Stock->MarkRenderStateDirty();
        if(Changed||InkChanged)DrawInk();
        Revision=Table.Revision;
    }
    const bool Pulsing=(Table.Motor()||Table.Cup.Shaking)&&Table.Fed()&&!Table.Block;
    if(Wake||LastBlock!=Table.Block||LastEvent!=Table.Event||Lit!=Table.Line||(Pulsing&&LampTick<=0.))
    {
        Readout();LastBlock=Table.Block;LampTick=.050;
        Lit=Table.Line;LastEvent=Table.Event;Wake=false;
    }
}
void FQilanJade::Reset()
{
    if(!Table.Ready)return;
    Retain(false);Table.Reset();Table.Line=DeviceLine();Wake=true;Pulse=0.;Sync();
}
void FQilanJade::Tick(double Seconds)
{
    if(!Table.Ready)return;
    const bool Nearby=Close(),Supply=DeviceLine();
    Owner.MEP.Frame.Load(QSupply::PJade,Table.Stable()?6.4:156.);
    if(!Nearby&&Table.Stable()&&!Table.Indicators.Busy()&&Table.Restart<0&&!Table.Arm&&!Table.Knock&&!Table.FaultTime&&Supply==Table.Line)return;
    if(Nearby||!Table.Stable()||Table.Indicators.Busy()||Table.Restart>=0)Sense();
    else Table.Line=Supply;
    const int32 Event=Table.Event;
    const auto Stage=Table.Stage;
    Table.Tick(Seconds);
    if(Table.Fed()&&!Table.Block)Pulse+=Seconds;
    LampTick-=Seconds;
    if(Event!=Table.Event||Stage!=Table.Stage)
    {
        Wake=true;
        if(Nearby)Owner.NextSignal=0.f;
    }
    Retain(Table.Secured());Sync();
}
int32 FQilanJade::Select(const FVector& Eye,const FVector& Ray,double& Distance)
{
    if(!Table.Ready||!Close())return -1;
    double Hit=Distance;int32 Code=-1;Look=-1;
    for(int32 I=0;I<12;++I)
    {
        const FTransform Key=FTransform(FVector(0.,0.,.19))*Keys[I].Rest;
        const double T=QJadeSite::Intersect(Key,Eye,Ray,FVector(1.46,1.42,.34));
        if(T<Hit){Hit=T;Code=1020+I%3;Look=I/3;}
    }
    // The transparent lens is also the physical shaker switch. Select a
    // true circular cap, never an oversized box reaching the nearby LEDs.
    if(HasDice&&Ray.Z<-.0001&&Table.Stable()&&
       (Table.Full||Table.Stage==QJade::Phase::Display||Table.Terminal()))
    {
        const double T=(Centre.Z+3.884-Eye.Z)/Ray.Z;
        const FVector Offset=Eye+T*Ray-Centre-FVector(0.,QJade::Dome::OriginY,0.);
        if(T>0. && T<Hit && Offset.SizeSquared2D()<FMath::Square(3.48))
        {
            Hit=T;Look=Seat();
            if(!Table.On)Code=1020;
            else if(Table.Stage==QJade::Phase::Cut)Code=1141;
            else if(Table.Block==1)Code=1024;
            else if(Table.Stage==QJade::Phase::Display||Table.Terminal())Code=Table.Reg.Family?1159:1140;
            else Code=1024;
        }
    }
    const bool Trading=Table.Stage==QJade::Phase::React&&Table.Reg.Dialog==QJade::ClubTable::PickSwap;
    if(Table.Stage==QJade::Phase::Choose||Table.Stage==QJade::Phase::Await||Trading)
    {
        // A standing rank occludes the wall behind it. Only the player's own
        // rank is live. In draw mode an exposed wall pair is a draw gesture.
        for(int32 I=0;I<Table.DeckCount();++I)
        {
            if(Table.Storage(I))continue;
            const auto& A=Table.Board[I];
            const double T=QJadeSite::Intersect(Tiles[I].Last,Eye,Ray,QJadeSite::Shape+FVector(.033));
            if(T>=Hit)continue;
            Hit=T;Code=-1;Look=Table.Player;
            if(A.Kind==2&&Table.Stage==QJade::Phase::Await)Code=1022;
            if(A.Kind==0&&A.Seat==Table.Player&&(Trading||Table.Stage==QJade::Phase::Choose))Code=1026+A.Slot;
        }
    }
    if(Code>=0)Distance=Hit;
    return Code;
}
bool FQilanJade::Shortcuts(APlayerController* PC)
{
    if(!PC||Owner.bStreaming||!Table.Ready||!HasDice||!Close())return false;
    using QJade::Phase;
    const auto Hit=[PC](const FKey& K){return PC->WasInputKeyJustPressed(K);};
    if(Hit(EKeys::P))return Press(1020,false);
    if(!Table.Fed()||Table.Block)return false;
    if(Hit(EKeys::BackSpace))return Press(1024,false);
    const auto P=Table.Stage;
    if(P==Phase::Display)
    {
        if(Hit(EKeys::One))return Press(1157,false);
        if(Hit(EKeys::Two))return Press(1158,false);
        if(Hit(EKeys::Three))return Press(1140,false);
    }
    if(!Table.Reg.Family)return false;
    if(Table.Terminal())return Hit(EKeys::Enter)&&Press(1159,false);
    if(Hit(EKeys::T))return Press(1169,false);
    if(P==Phase::Cut&&Hit(EKeys::Enter))return Press(1142,false);
    if(P==Phase::Await&&Hit(EKeys::Enter))return Press(1022,false);
    if(P==Phase::Choose)
    {
        if(Hit(EKeys::R))return Press(1160,false);
        if(Hit(EKeys::H))return Press(1025,false);
    }
    if(P==Phase::React)
    {
        switch(Table.Reg.Dialog)
        {
        case QJade::ClubTable::PickSwap:
            if(Hit(EKeys::H))return Press(1165,false);
            if(Hit(EKeys::Enter))return Press(1164,false);
            break;
        case QJade::ClubTable::ChooseSuit:
            if(Hit(EKeys::One))return Press(1161,false);
            if(Hit(EKeys::Two))return Press(1162,false);
            if(Hit(EKeys::Three))return Press(1163,false);
            break;
        case QJade::ClubTable::Blood:
            if(Hit(EKeys::Enter))return Press(1166,false);
            break;
        case QJade::ClubTable::TenpaiOffer:
            if(Hit(EKeys::One))return Press(1167,false);
            if(Hit(EKeys::Two))return Press(1168,false);
            break;
        default:break;
        }
    }
    // The brass dial remains the single source of legal actions.
    if(P==Phase::React||P==Phase::Choose)
    {
        if(Hit(EKeys::SpaceBar))return Press(1021,true);
        if(Hit(EKeys::Enter))return Press(1022,true);
    }
    return false;
}
bool FQilanJade::Input(const FString& Op)
{
    const FString S=Op.Mid(5);
    if(S.IsEmpty()||S.Len()>2)return false;
    const int32 K=FCString::Atoi(*S);
    const bool Club=Op.StartsWith(TEXT("club_"),ESearchCase::CaseSensitive);
    if(K<0||(Club?(K>29||K==15):K>19)||S!=FString::FromInt(K))return false;
    return Press((Club?1140:1020)+K,false);
}
bool FQilanJade::Press(int32 Code,bool PanelKey)
{
    if(!Table.Ready||!IsKey(Code)||!Close())return false;
    auto& H=*Owner.Hands;
    if(!H.Mode||H.TestingDrops||H.Holding>=0||H.FetchNext||H.Lower.Run)return false;
    const bool Club=Code>=1140;
    if(Club&&!HasDice)return false;
    if(!HasGarden&&(Code==1156||(Code==1022&&Table.Stage==QJade::Phase::Display&&PanelKey)))return false;
    const int32 K=Code-(Club?1140:1020);
    const int32 Side=PanelKey&&Look>=0?Look:Seat();
    Sense();
    if(Club)Table.Panel(K,Side);
    else if(K==4&&Table.Stage==QJade::Phase::Display&&Table.Block==1&&Table.Fed())
    {
        // Explicit local restoration only. Do not steal a held/stowed sample
        // and never clear another fixture's dishes, taps or working session.
        if(Table.Arm>0.)
        {
            for(int32 I:Pair)H.Reset(H.Items[I]);
            Table.Arm=0.;Table.Notice(0);Sense();Table.Signal(6);
        }
        else{Table.Arm=3.65;Table.Signal(1);}
    }
    else if(PanelKey)Table.Brass(K,Side);
    else Table.Press(K,Side);
    Retain(Table.Secured());Wake=true;Sync();
    Owner.NextSignal=0.f;
    return true;
}
FString FQilanJade::Label(int32 Code)const
{
    if(!IsKey(Code))return FString();
    return Code>=1140?FString::Printf(TEXT("club_%d"),Code-1140):FString::Printf(TEXT("jade_%d"),Code-1020);
}
namespace QJadeText
{
    static const TCHAR* Side(int S)
    {
        static const TCHAR* const Names[]={TEXT("south"),TEXT("west"),TEXT("north"),TEXT("east")};
        return Names[S&3];
    }
    static FString FaceName(int F)
    {
        static const TCHAR* const Suit[]={TEXT("dots"),TEXT("bamboo"),TEXT("characters")};
        static const TCHAR* const Word[]={TEXT("East"),TEXT("South"),TEXT("West"),TEXT("North"),
            TEXT("Red dragon"),TEXT("Green dragon"),TEXT("White dragon")};
        static const TCHAR* const Garden[]={TEXT("Spring"),TEXT("Summer"),TEXT("Autumn"),TEXT("Winter"),
            TEXT("Plum"),TEXT("Orchid"),TEXT("Bamboo"),TEXT("Chrysanthemum")};
        if(F>=QJade::Faces&&F<QJade::Subjects)return FString(Garden[F-QJade::Faces]);
        if(F<0||F>=QJade::Faces)return FString();
        return F>=27?FString(Word[F-27]):FString::Printf(TEXT("%d %s"),1+F%9,Suit[F/9]);
    }
    static FString Command(const QJade::ClubTable& T,int Op)
    {
        if(Op==3)return TEXT("pass");
        if(Op==4)return TEXT("win");
        if(Op==5)return TEXT("pung");
        if(Op==6)return TEXT("open kong");
        if(Op>=7&&Op<=9)
        {
            const int F=T.LastFace-(Op-7);
            return FString::Printf(TEXT("chow %d-%d-%s"),F%9+1,F%9+2,*FaceName(F+2));
        }
        if(Op>=10&&Op<=13)
        {
            const auto A=T.OwnKongs();
            if(Op-10>=int32(A.size()))return FString();
            const int F=A[Op-10];
            return FString::Printf(TEXT("%s kong %s"),T.AddedTo(T.Player,F)>=0?TEXT("add"):TEXT("closed"),*FaceName(F));
        }
        if(Op==20)return T.Reg.Armed?TEXT("undo riichi choice"):TEXT("declare riichi");
        if(Op==21)return TEXT("void dots");
        if(Op==22)return TEXT("void bamboo");
        if(Op==23)return TEXT("void characters");
        if(Op==24)return TEXT("exchange");
        if(Op==25)return TEXT("suggest three");
        if(Op==26)return TEXT("continue");
        if(Op==27)return TEXT("show tenpai");
        if(Op==28)return TEXT("stay hidden");
        if(Op==14)return TEXT("sort");
        if(Op==15&&T.Selected>=0)
        {
            const int I=QJade::AtSlot(T.Board,0,T.Player,T.Selected);
            if(I>=0)return FString::Printf(TEXT("discard %s"),*FaceName(T.Face[I]));
        }
        return TEXT("suggest tile");
    }
}
FString FQilanJade::Hint(int32 Code)const
{
    if(!Table.Ready||!Close())return FString();
    if(!DeviceLine())return TEXT("Restore the B2 tea-room supply (8)");
    if(Code==1020)return Table.On?TEXT("Switch off the mahjong table"):TEXT("Power the mahjong table");
    if(!Table.On)return TEXT("Left key to power on    /    Glass dome starts a four-player hand");
    if(Table.Arm>0.)return TEXT("Press the same reset control again to return all tiles");
    if(Table.Block==2)return TEXT("Clear the baize around the lifts");
    if(Table.Block==1&&HasDice)return TEXT("Return the loose honours or double-click the glass dome to reset them");
    if(Table.Block)return TEXT("Return both loose honours before dealing");
    if(!Owner.bStreaming&&HasDice&&Table.Stage==QJade::Phase::Display)
        return TEXT("Hold X    /    1 Sichuan    2 Riichi    3 House rules    Middle practice");
    if(HasGarden&&Table.Stage==QJade::Phase::Display)
        return Table.NextGarden?TEXT("144 with flowers    /    Glass play    Middle practice    Right switch to 136"):
            TEXT("136 standard    /    Glass play    Middle practice    Right add 8 flowers");
    if(HasDice&&Table.Stage==QJade::Phase::Display)
        return TEXT("Glass for four players    /    Middle for practice    /    Left for power");
    if(Table.Full)
    {
        using QJade::Phase;
        const auto P=Table.Stage;
        if(Table.Restoring)return TEXT("Restoring the original display");
        if(Table.ShowingFlower())
        {
            const TCHAR* Whose=Table.FlowerSide==Table.Player?TEXT("Your"):QJadeText::Side(Table.FlowerSide);
            return FString::Printf(TEXT("%s flower: %s    /    %s    /    %d tiles left"),Whose,
                *QJadeText::FaceName(Table.FlowerFace),P==Phase::Refill?TEXT("Drawing from the tail"):
                Table.Left()==0?TEXT("Wall empty"):TEXT("Reveal and replace"),Table.Left());
        }
        if(P==Phase::Shake)return TEXT("Rolling both dice. Wait for the dice to settle");
        if(P==Phase::Cut)
            return FString::Printf(TEXT("%d + %d    %s wall, stack %d from right    /    Middle reroll    Right deal"),
                Table.Cup.Value(0),Table.Cup.Value(1),QJadeText::Side(Table.BreakSide),Table.Columns(Table.BreakSide)-Table.BreakAt);
        if(Table.Terminal())
        {
            if(Table.Reg.Family)
            {
                const int32 Me=Table.Player;
                const FString Result=P==Phase::Empty?FString(TEXT("Drawn hand")):
                    Table.ShuGame()?FString(TEXT("Three players have won")):
                    FString::Printf(TEXT("%s won with %s"),Table.Winner==Me?TEXT("You"):QJadeText::Side(Table.Winner),
                        *QJadeText::FaceName(Table.WonFace));
                return FString::Printf(TEXT("%s    /    You: %d (%+d)    Enter %s"),*Result,
                    Table.Reg.Score[Me],Table.Reg.Score[Me]-Table.Reg.Before[Me],Table.Reg.Done?TEXT("new match"):TEXT("next hand"));
            }
            const FString End=P==Phase::Empty?FString(TEXT("Drawn hand")):
                FString::Printf(TEXT("%s won with %s"),Table.Winner==Table.Player?TEXT("You"):QJadeText::Side(Table.Winner),
                *QJadeText::FaceName(Table.WonFace));
            return End+TEXT("    /    Middle rematch    Right twice reset");
        }
        if(Code==1024)return TEXT("Click the glass dome twice to restore the original display");
        if(P==Phase::Await)return TEXT("Your draw. Click a wall or the right key    /    Glass dome twice to reset");
        if(Table.Indicators.Busy())return TEXT("Turning the dora indicator");
        if(P==Phase::React)
        {
            if(Table.Reg.Dialog==QJade::ClubTable::PickSwap)return FString::Printf(TEXT("Select 3 of one suit (%d/3)    /    H suggest    Enter exchange"),
                int32(Table.Reg.Bundle[Table.Player].size()));
            if(Table.Reg.Dialog==QJade::ClubTable::ChooseSuit)return TEXT("Choose void suit    /    1 dots    2 bamboo    3 characters");
            if(Table.Reg.Dialog==QJade::ClubTable::Blood)return TEXT("Win recorded    /    Enter to continue");
            if(Table.Reg.Dialog==QJade::ClubTable::TenpaiOffer)return TEXT("Tenpai    /    1 reveal    2 stay hidden");
        }
        if(P==Phase::React||P==Phase::Choose)
        {
            if(Code>=1026&&Code<=1039&&P==Phase::Choose)
            {
                const int I=QJade::AtSlot(Table.Board,0,Table.Player,Code-1026);
                if(I>=0)return FString::Printf(TEXT("%s %s    /    Middle cycles actions"),
                    Table.Selected==Code-1026?TEXT("Discard"):TEXT("Select"),*QJadeText::FaceName(Table.Face[I]));
            }
            if(P==Phase::Choose&&Table.Japanese()&&Table.Reg.Armed)
                return TEXT("Choose a riichi discard    /    H suggest    R cancel");
            const FString Prompt=P==Phase::React?
                FString::Printf(TEXT("%s played %s"),QJadeText::Side(Table.LastSide),*QJadeText::FaceName(Table.LastFace)):
                Table.SelfWin()?FString(TEXT("You can win")):FString(TEXT("Pick a tile or cycle"));
            const FString Action=QJadeText::Command(Table,Table.Highlight());
            const FString Next=QJadeText::Command(Table,Table.Highlight(true));
            if(!Owner.bStreaming&&Table.Reg.Family)
                return FString::Printf(TEXT("%s    /    Space: %s    Enter: %s"),*Prompt,*Next,*Action);
            return FString::Printf(TEXT("%s    /    Middle cycles to %s    Right selects %s"),*Prompt,*Next,*Action);
        }
        if(P==Phase::Gather||Table.Motor()||P==Phase::Align||P==Phase::Wall)
            return TEXT("Collecting, shuffling and raising four walls");
        if(P==Phase::First||P==Phase::Second||P==Phase::Third||P==Phase::Single)
            return TEXT("Dealing from the break");
        if(P==Phase::Supplement)return TEXT("Kong. Drawing from the tail");
        if(P==Phase::Pick||P==Phase::Fan)return TEXT("Sorting the tiles");
        return FString::Printf(TEXT("%s seat playing    /    %d tiles left"),QJadeText::Side(Table.Turn),Table.Remaining());
    }
    if(Code==INDEX_NONE)return FString();
    if(!Table.Stable())return TEXT("Wait for the current stroke");
    if(Code==1140)return Table.NextGarden?TEXT("Shuffle 144 tiles including eight flowers"):
        TEXT("Shuffle 136 tiles and play with three opponents");
    if(Code==1141)return TEXT("Roll the pair again");
    if(Table.Stage==QJade::Phase::Cut)return Code==1022?TEXT("Cut at this throw and deal"):TEXT("Roll both dice");
    if(Table.Stage==QJade::Phase::React)return TEXT("Choose a claim or pass");
    if(Code==1021)return TEXT("Collect, shuffle and raise the four walls");
    if(Code==1022&&Table.Stage==QJade::Phase::Await)return TEXT("Draw one tile");
    if(Code>=1026&&Code-1026!=Table.Selected)return TEXT("Select this tile, click again to discard");
    return Table.Selected>=0?TEXT("Discard the selected tile"):TEXT("Select a standing tile from your hand");
}
FString FQilanJade::Status()const
{
    if(!Table.Ready||!Close())return TEXT("null");
    const bool Nearby=true;
    // Expose only the active player's own visible rank and derived waits.
    // Never send the random wall order or other seats' faces over the wire.
    FString Hand,Waiting;
    const bool Live=Nearby&&Table.Secured()&&!Table.Restoring&&
        Table.Stage!=QJade::Phase::Gather&&Table.Stage!=QJade::Phase::Align;
    if(Live)
    {
        for(int I:Table.Hand()){if(!Hand.IsEmpty())Hand+=TEXT(",");Hand+=FString::FromInt(Table.Face[I]);}
        for(int F:Table.Wants){if(!Waiting.IsEmpty())Waiting+=TEXT(",");Waiting+=FString::FromInt(F);}
    }
    FString Extra;
    if(HasDice)
    {
        Extra=TEXT(",\"club\":{\"play\":0}");
        if(Table.Full)
        {
            const bool OwnChoice=Table.Playing() && Table.Stage==QJade::Phase::Choose && Table.Turn==Table.Player;
            const bool Claim=Table.NeedsResponse();
            const bool Rolled=Table.BreakAt>=0;
            const bool Seen=Rolled||Table.Cup.Shaking;
            FString Kongs;
            if(OwnChoice)
            {
                for(int F:Table.OwnKongs())
                {
                    if(!Kongs.IsEmpty())Kongs+=TEXT(",");
                    Kongs+=FString::FromInt(F+(Table.AddedTo(Table.Player,F)>=0?34:0));
                }
            }
            // Publish only observed events, player decisions and released
            // dice faces. Keep the seed, unrevealed hands and draw IDs local.
            const auto& C=Table.Cup;
            Extra=FString::Printf(TEXT(",\"club\":{\"play\":1,\"dial\":%d,\"roll\":[%d,%d,%d,%d,%.2f],\"cut\":[%d,%d],\"self\":%d,\"calls\":%d,\"kongs\":[%s],\"last\":[%d,%d,%d],\"result\":[%d,%d,%d]}"),
                Table.Highlight(),Seen?C.Spins:0,Rolled?C.Value(0):0,Rolled?C.Value(1):0,C.SoundId,C.Strength,
                Table.BreakSide,Table.BreakAt,int32(OwnChoice&&Table.SelfWin()),
                Claim?Table.Pending:0,*Kongs,Table.LastKind,Table.LastSide,Table.LastFace,
                Table.Winner,Table.WonBy,Table.WonFace);
        }
    }
    if(Table.Reg.Family)
    {
        const auto Data=QJade::LeagueJson(Table);
        Extra+=UTF8_TO_TCHAR(Data.c_str());
    }
    if(HasGarden&&(Table.Wide()||Table.NextGarden||Table.Stage==QJade::Phase::Display||Table.Terminal()))
    {
        const bool Show=Table.ShowingFlower();
        Extra+=FString::Printf(TEXT(",\"garden\":{\"next\":%d,\"wide\":%d,\"side\":%d,\"face\":%d,\"seats\":[%d,%d,%d,%d]}"),
            int32(Table.NextGarden),int32(Table.Wide()),Show?Table.FlowerSide:-1,Show?Table.FlowerFace:-1,
            Table.Bouquet(0),Table.Bouquet(1),Table.Bouquet(2),Table.Bouquet(3));
    }
    return FString::Printf(TEXT("{\"near\":%d,\"line\":%d,\"on\":%d,\"phase\":\"%s\",\"mode\":%d,\"seat\":%d,\"turn\":%d,\"left\":%d,\"count\":%d,\"pick\":%d,\"tip\":%d,\"arm\":%d,\"block\":%d,\"note\":%d,\"lift\":%.4f,\"cover\":%.4f,\"home\":%d,\"n\":%d,\"hand\":[%s],\"wait\":[%s],\"event\":[%d,%d]%s}"),
        int32(Nearby),int32(Table.Line),int32(Table.On),QJadeSite::Stage(Table.Stage),int32(Table.Guided),Table.Player,
        Table.Turn,Table.Left(),Table.Valid()?Table.ActiveCount():0,
        Table.Stage==QJade::Phase::Pick?Table.Choice:Table.Selected,Table.Advice,int32(Table.Arm>0.),Table.Block,
        Table.Fault,Table.Lift,Table.Cover,int32(Table.Restoring),Table.HandNo,*Hand,*Waiting,Table.Event,Table.Sound,*Extra);
}
