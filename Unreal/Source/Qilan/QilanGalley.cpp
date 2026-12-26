#include "QilanGalley.h"
#include "QilanGrid.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "QilanGrill.h"
#include "QilanBakery.h"
#include "QilanDrinks.h"
#include "QilanHobModel.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace QGalley
{
using namespace QKitchen;
enum class EMotion : uint8 { Program,Level,Push,Fan,Icon };
struct FButton
{
    int32 Unit;
    EKey Center,Left,Right;
    FVector P,N,T;
    double HalfW,HalfH;
    int32 Part;
};
struct FReadout
{
    int32 Unit;
    FVector P,T,N;
    double Height,Width;
    const TCHAR* Material;
};
struct FDrive
{
    int32 Unit;
    FVector P,N;
    EMotion Type;
};
#include "QilanGalleySchedule.inl"

static const TCHAR* const Names[]={
    TEXT("oven"),TEXT("combi"),TEXT("hood"),TEXT("cold"),TEXT("wine"),TEXT("rice"),
    TEXT("air"),TEXT("wash0"),TEXT("wash1"),TEXT("plate"),TEXT("grate")
};
static const TCHAR* const Fixture[]={
    TEXT("GalleyOven"),TEXT("GalleyCombi"),TEXT(""),TEXT("GalleyColdWest"),TEXT("GalleyWine"),
    TEXT("GalleyRice"),TEXT("GalleyAir_0_0"),TEXT("GalleyWash_0_0"),TEXT("GalleyWash_0_1"),
    TEXT("EmberHood"),TEXT("EmberHood")
};
static const TCHAR* const Stages[]={
    TEXT("idle"),TEXT("armed"),TEXT("delay"),TEXT("preheat"),TEXT("cook"),TEXT("rest"),TEXT("warm"),
    TEXT("ready"),TEXT("paused"),TEXT("vent"),TEXT("fill"),TEXT("wash"),TEXT("drain"),TEXT("rinse"),
    TEXT("dry"),TEXT("cooling"),TEXT("extract"),TEXT("defrost")
};
static const TCHAR* const Fields[]={TEXT("temp"),TEXT("time"),TEXT("delay"),TEXT("menu"),TEXT("aux"),TEXT("fan")};
static const TCHAR* const Notices[]={TEXT("ok"),TEXT("circuit"),TEXT("door"),TEXT("pressure"),TEXT("water"),
    TEXT("armed"),TEXT("finished"),TEXT("unsupported"),TEXT("blocked")};
static const TCHAR* const Ops[]={
    TEXT("power"),TEXT("start"),TEXT("stop"),TEXT("menu"),TEXT("back"),TEXT("next"),TEXT("minus"),
    TEXT("plus"),TEXT("time"),TEXT("temp"),TEXT("delay"),TEXT("steam"),TEXT("light"),TEXT("fan"),
    TEXT("chill"),TEXT("freeze"),TEXT("upper_minus"),TEXT("upper_plus"),TEXT("lower_minus"),
    TEXT("lower_plus"),TEXT("previous"),TEXT("advance"),TEXT("confirm"),TEXT("open"),TEXT("close"),
    TEXT("view"),TEXT("lid"),TEXT("drawer")
};
static_assert(UE_ARRAY_COUNT(Names)==Count && UE_ARRAY_COUNT(Fixture)==Count);
static_assert(UE_ARRAY_COUNT(Stages)==int32(EStage::Defrost)+1);
static_assert(UE_ARRAY_COUNT(Ops)==int32(EKey::NoneKey));
static const TCHAR* Program(int32 I,int32 P)
{
    static const TCHAR* const Roast[]={TEXT("fan"),TEXT("bake"),TEXT("top"),TEXT("grill")};
    static const TCHAR* const Microwave[]={TEXT("micro"),TEXT("convection"),TEXT("mixed"),TEXT("defrost")};
    static const TCHAR* const Pot[]={TEXT("white"),TEXT("quick"),TEXT("brown"),TEXT("porridge"),TEXT("warm")};
    static const TCHAR* const Basket[]={TEXT("manual"),TEXT("vegetable"),TEXT("fish"),TEXT("bake")};
    static const TCHAR* const Drawer[]={TEXT("rinse"),TEXT("quick"),TEXT("daily"),TEXT("heavy")};
    if(I==Oven)return Roast[P];
    if(I==Combi)return Microwave[P];
    if(I==Rice)return Pot[P];
    if(I==Air)return Basket[P];
    if(Dishwasher(I))return Drawer[P];
    return Names[I];
}
static bool Decode(int32 Code,const FButton*& Button,EKey& Op)
{
    if(Code<200 || Code>=200+int32(UE_ARRAY_COUNT(Buttons))*3)return false;
    Button=&Buttons[(Code-200)/3];
    const int32 Mode=(Code-200)%3;
    Op=Mode==1?Button->Left:Mode==2?Button->Right:Button->Center;
    return Op!=EKey::NoneKey;
}
static bool Visible(int32 I,const FState& A)
{
    if(I==Wine)return A.Door>.60;
    if(I==Cold)return A.Door>.43;
    if(Dishwasher(I))return A.Door>.108;
    return true;
}
static bool IsPanelLit(const FString& Name,int32& I)
{
    if(Name==TEXT("GalRoastLed"))I=Oven;
    else if(Name==TEXT("GalCombiLed"))I=Combi;
    else if(Name==TEXT("GalColdLed"))I=Cold;
    else if(Name==TEXT("GalCellarLed"))I=Wine;
    else if(Name==TEXT("GalRiceLed"))I=Rice;
    else if(Name==TEXT("GalAirLed") || Name==TEXT("GalAirPilot"))I=Air;
    else if(Name==TEXT("GalWashLowerLed"))I=Wash0;
    else if(Name==TEXT("GalWashLed"))I=Wash1;
    else if(Name==TEXT("EmberPlanchaLed"))I=Plate;
    else if(Name==TEXT("EmberGrateLed"))I=Grate;
    else return false;
    return true;
}
}

#include "QilanColdLight.inl"

FQilanGalley::FQilanGalley(AQilanPawn& Pawn):Owner(Pawn)
{
    Screens.SetNum(UE_ARRAY_COUNT(QGalley::Readouts));
    Mechanisms.SetNum(UE_ARRAY_COUNT(QGalley::Drives));
    for(int32& I:Pivots)I=INDEX_NONE;
}
void FQilanGalley::Bind(const FString& Key,UStaticMeshComponent* Part)
{
    if(Key==TEXT("HobConsole") || Key.StartsWith(TEXT("HobDisc"))){BindRange(Key,Part);return;}
    if(!Part || Key.Len()!=10)return;
    const int32 I=FCString::Atoi(*Key.Right(2));
    if(Key.StartsWith(TEXT("CookMove")) && Mechanisms.IsValidIndex(I))
    {
        Mechanisms[I].Model=Part;
        Part->SetAffectDistanceFieldLighting(false);
    }
    if(Key.StartsWith(TEXT("CookRead")) && Screens.IsValidIndex(I))Screens[I].Original=Part;
}
void FQilanGalley::Setup()
{
    using namespace QGalley;
    if(Ready || !Owner.Site || !Owner.Hands)return;
    const auto& List=Owner.Hands->Joints;
    for(int32 K=0;K<List.Num();++K)
    {
        for(int32 I=0;I<Count;++I)
            if(Fixture[I][0] && List[K].ID==Fixture[I])Pivots[I]=K;
        if(List[K].ID==TEXT("GalleyColdEast"))ColdEast=K;
        if(List[K].ID==TEXT("GalleyFreeze_0_0"))Freezer=K;
    }
    int32 Installed=0;
    for(int32 I=0;I<Screens.Num();++I)
    {
        FSegment& D=Screens[I];
        auto* Original=D.Original.Get();
        if(!Original)continue;
        const int32 Slot=Original->GetMaterialIndex(FName(Readouts[I].Material));
        UMaterialInterface* Material=Slot==INDEX_NONE?nullptr:Original->GetMaterial(Slot);
        if(!Material)continue;
        auto* Mesh=NewObject<UProceduralMeshComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(Mesh);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetupAttachment(Owner.Site->GetRootComponent());
        Mesh->SetGenerateOverlapEvents(false);Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);Mesh->SetVisibleInRayTracing(false);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetAffectDynamicIndirectLighting(false);Mesh->SetAffectDistanceFieldLighting(false);
        Mesh->SetMaterial(0,Material);Mesh->RegisterComponent();
        D.Display=Mesh;
        Original->SetVisibility(false);
        ++Installed;
    }
    int32 Motors=0;
    for(const auto& M:Mechanisms)if(M.Model.IsValid())++Motors;
    Ready=true;
    SetupRange();
    if(Installed>0)
    {
        InstallCaseLights();
        SpawnLight(Wine,{2751.2,1077.,77.9},23.f,9.f,3020.f);
        SpawnLight(Oven,{3129.4,904.1,132.6},21.f,13.f,2810.f);
        SpawnLight(Combi,{3129.4,904.1,191.3},20.f,8.f,3100.f);
    }
    Sensors();Display();Illuminate();Move(0.);
    UE_LOG(LogTemp,Display,TEXT("QILAN_GALLEY installed=%d/%d drives=%d/%d keys=%d"),Installed,Screens.Num(),Motors,Mechanisms.Num(),int32(UE_ARRAY_COUNT(Buttons)));
}
void FQilanGalley::SpawnLight(int32 Which,const FVector& Location,float Radius,float Lumens,float Kelvin)
{
    auto* P=NewObject<UPointLightComponent>(Owner.Site);
    Owner.Site->AddInstanceComponent(P);
    P->SetMobility(EComponentMobility::Movable);
    P->SetupAttachment(Owner.Site->GetRootComponent());
    P->SetRelativeLocation(Location);
    P->SetIntensityUnits(ELightUnits::Lumens);
    P->SetIntensity(Lumens);
    P->SetSourceRadius(1.36f);P->SetSoftSourceRadius(3.17f);
    P->SetAttenuationRadius(Radius);P->SetSpecularScale(.49f);
    P->SetUseTemperature(true);P->SetTemperature(Kelvin);
    P->SetCastShadows(false);P->SetVolumetricScatteringIntensity(0.f);
    P->SetIndirectLightingIntensity(0.f);P->SetVisibility(false);
    P->RegisterComponent();
    auto& Row=Lights.AddDefaulted_GetRef();
    Row.Point=P;Row.Which=Which;
}


double FQilanGalley::Progress(int32 Index,bool IncludeTarget)const
{
    if(!Owner.Hands || !Owner.Hands->Joints.IsValidIndex(Index))return 0.;
    const auto& J=Owner.Hands->Joints[Index];
    const double X=FMath::Clamp(J.U,0.,1.);
    const double Actual=X*X*(3.-2.*X);
    return IncludeTarget && J.Target>0. ? FMath::Max(.005,Actual):Actual;
}
FTransform FQilanGalley::Turn(int32 Which)const
{
    using namespace QKitchen;
    if((Which!=Rice && !Dishwasher(Which)) || !Owner.Hands || !Owner.Hands->Joints.IsValidIndex(Pivots[Which]))
        return FTransform::Identity;
    const auto& J=Owner.Hands->Joints[Pivots[Which]];
    return J.Turn(J.U);
}
bool FQilanGalley::MayOpen(const FString& Joint)const
{
    return Joint!=TEXT("GalleyRice") || !Sim.U[QKitchen::Rice].Locked();
}
void FQilanGalley::Sensors()
{
    using namespace QKitchen;
    if(!Owner.Hands)return;
    auto& Joints=Owner.Hands->Joints;
    if(Joints.IsValidIndex(Pivots[Rice]))
    {
        auto& Lid=Joints[Pivots[Rice]];
        // Cover direct pointer operation as well as browser state requests.
        if(Sim.U[Rice].Locked() && Lid.Target>0.)
        {
            Lid.Target=0.;Sim.Show(Rice,ENotice::Pressure);Owner.NextSignal=0.;
        }
    }
    for(int32 I=0;I<Count;++I)
    {
        double DoorU=Progress(Pivots[I],HasLid(I)),Other=0.;
        if(I==Cold){DoorU=FMath::Max(DoorU,Progress(ColdEast));Other=Progress(Freezer);}
        if(PlateZone(I))DoorU=1.-DoorU;
        Sim.Sensors(I,Owner.MEP.Live(QSupply::GalleyPort(I)),DoorU,Other);
    }
}
bool FQilanGalley::CommandDoor(int32 Index,bool Open)
{
    if(!Owner.Hands || !Owner.Hands->Joints.IsValidIndex(Index))return false;
    auto& Page=Owner.Hands->Joints[Index];
    if(Open && !MayOpen(Page.ID))
    {
        Sim.Show(QKitchen::Rice,QKitchen::ENotice::Pressure);
        return false;
    }
    if(Owner.Hands->Pull.Index==Index)Owner.Hands->FinishPanel(true);
    Page.Glide={};
    if(Open && !Page.Track.IsEmpty())
        for(auto& B:Owner.Hands->Joints)if(&B!=&Page && B.Track==Page.Track)B.Target=0.;
    Page.Target=Open?1.:0.;
    Owner.Hands->Recent=Index;
    return true;
}
bool FQilanGalley::Door(int32 Which,QKitchen::EKey Operation)
{
    using namespace QKitchen;
    if(Which<0 || Which>=Count || !Owner.Hands)return false;
    int32 Index=Pivots[Which];
    if(Operation==EKey::FreezeDoor)
    {
        if(Which!=Cold)return false;
        Index=Freezer;
    }
    if(!Owner.Hands->Joints.IsValidIndex(Index))return false;
    const bool Toggle=Operation==EKey::ToggleDoor || Operation==EKey::FreezeDoor;
    const bool PeerOpen=Which==Cold && Index!=Freezer && Owner.Hands->Joints.IsValidIndex(ColdEast) &&
        Owner.Hands->Joints[ColdEast].Target>.5;
    const bool Open=Toggle?(!PeerOpen && Owner.Hands->Joints[Index].Target<.5):Operation==EKey::Open;
    // On the roof U=0 is the parked, open hood. All other appliances start shut.
    if(Which==Cold && Index!=Freezer)CommandDoor(ColdEast,Open);
    if(!CommandDoor(Index,PlateZone(Which) && !Toggle?!Open:Open))return false;
    Sensors();
    return true;
}
void FQilanGalley::View(const FString& Name)
{
    using namespace QGalley;
    if(!Ready)return;
    if(ViewRange(Name))return;
    if(Owner.Hands && Owner.Hands->Bakery && Owner.Hands->Bakery->Enabled())
    {
        const bool Shelf=Name.Equals(TEXT("BakeShelf"),ESearchCase::IgnoreCase);
        const bool Counter=Name.Equals(TEXT("BakePass"),ESearchCase::IgnoreCase);
        if(Shelf || Counter || Name.Equals(TEXT("BakeWindow"),ESearchCase::IgnoreCase))
        {
            Sim.Show(Oven);
            const auto& Cooker=Sim.U[Oven];
            // Visiting the macro lens never interrupts a running oven.
            if((Shelf || Counter) && !Cooker.Active() && !Cooker.Hot() && Cooker.Phase!=EStage::Paused)
                Owner.Hands->Bakery->Slide(true);
            Owner.NextSignal=0.f;
            return;
        }
    }
    const bool Bin=Name.Equals(TEXT("FreezerBin"),ESearchCase::IgnoreCase);
    if(Bin || Name.Equals(TEXT("ColdInside"),ESearchCase::IgnoreCase) || Name.Equals(TEXT("IceWell"),ESearchCase::IgnoreCase))
    {
        Sim.Show(Cold);
        Door(Cold,Bin?EKey::Close:EKey::Open);
        CommandDoor(Freezer,Bin);Owner.NextSignal=0.f;
        return;
    }
    for(int32 I=0;I<Count;++I)
    {
        if(!Name.Equals(CameraNames[I],ESearchCase::IgnoreCase))continue;
        const int32 Chosen=I==Plate && Sim.Focus==Grate?Grate:I;
        Sim.Show(Chosen);
        if(I==Cold || I==Wine || Dishwasher(I))
        {
            if(Dishwasher(I))
            {
                const int32 Peer=I==Wash0?Wash1:Wash0;
                if(Sim.U[Peer].Phase!=EStage::Armed)CommandDoor(Pivots[Peer],false);
            }
            // Looking at an active wash must not abort it or expose the basin.
            if(!Dishwasher(I) || !Sim.U[I].Active())Door(I,EKey::Open);
        }
        else if(I==Rice || I==Air || I==Oven || I==Combi)Door(I,EKey::Close);
        Owner.NextSignal=0.f;
        return;
    }
}
bool FQilanGalley::Key(int32 Which,QKitchen::EKey Operation,int32 Part)
{
    using namespace QGalley;
    if(!Ready || Which<0 || Which>=Count)return false;
    Sensors();Sim.Show(Which);Owner.NextSignal=0.f;
    bool Accepted=false;
    if(Operation==EKey::Open || Operation==EKey::Close || Operation==EKey::ToggleDoor || Operation==EKey::FreezeDoor)
        Accepted=Door(Which,Operation);
    else if(Operation==EKey::View)
    {
        for(int32 I=0;I<Owner.Stations.Num();++I)
        {
            if(Owner.Stations[I].Name!=CameraNames[Which])continue;
            Owner.GoTo(I);Accepted=true;break;
        }
    }
    else
    {
        const auto Before=Sim.U[Which];
        Accepted=Sim.Key(Which,Operation);
        if(Accepted)
        {
            const auto& A=Sim.U[Which];
            // Drive the specific physical dial, even in response to a web nudge.
            const int32 Drive=Which==Oven?0:Which==Combi?2:Which==Air?4:Which==Plate?5:Which==Grate?6:-1;
            if(Drive>=0)
            {
                const bool Reverse=Operation==EKey::ModeBack || Operation==EKey::Minus || Operation==EKey::Back;
                const int32 Dir=Reverse?-1:1;
                if((Which==Oven || Which==Combi) && A.Program!=Before.Program)
                    Mechanisms[Drive].Goal+=Dir*30.;
                const bool Changed=A.Target!=Before.Target || A.Minutes!=Before.Minutes || A.DelayMinutes!=Before.DelayMinutes;
                if((Which==Oven || Which==Combi) && Changed && A.Program==Before.Program)
                    Mechanisms[Drive+1].Goal+=Dir*15.;
                if(Which==Air && (Changed || Before.Program!=A.Program))Mechanisms[Drive].Goal+=Dir*15.;
                if(PlateZone(Which))
                    Mechanisms[Drive].Goal=(A.Power?(A.Target-190)*1.6:-134.)-(Which==Plate?24.:-8.);
            }
        }
    }
    if(Part<0)
    {
        for(const auto& B:Buttons)
            if(B.Unit==Which && B.Center==Operation && B.Part>=0){Part=B.Part;break;}
    }
    if(Mechanisms.IsValidIndex(Part) && (Drives[Part].Type==EMotion::Push ||
        (Part==4 && Operation==EKey::Confirm)))Mechanisms[Part].PressTime=.174;
    if(!Accepted && Sim.Notice==ENotice::Ok)Sim.Show(Which,ENotice::NoAction);
    Owner.NextLamps=0.f;DisplayClock=0.;
    return Accepted;
}
bool FQilanGalley::Input(const FString& Op)
{
    using namespace QGalley;
    if(!Ready || Op.Len()>69)return false;
    if(Op==TEXT("brew_drink"))return DrinkTea();
    FString Actual=Op;
    Actual.RemoveFromStart(TEXT("QilanAct_"),ESearchCase::CaseSensitive);
    if(!Actual.RemoveFromStart(TEXT("kitchen:"),ESearchCase::CaseSensitive))return false;
    FString Area,Command;
    if(!Actual.Split(TEXT(":"),&Area,&Command))return false;
    if(Area.StartsWith(TEXT("hob")))return RangeCommand(Area,Command);
    if(Area==TEXT("oven") && Command==TEXT("slide") && Owner.Hands && Owner.Hands->Bakery)
    {
        Sim.Show(Oven);Owner.NextSignal=0.f;
        return Owner.Hands->Bakery->Slide();
    }
    if(Area==TEXT("cold") && Owner.Hands && (Command==TEXT("west") || Command==TEXT("east")))
    {
        const int32 Index=Command==TEXT("west")?Pivots[Cold]:ColdEast;
        if(!Owner.Hands->Joints.IsValidIndex(Index))return false;
        Sim.Show(Cold);Owner.NextSignal=0.f;
        return CommandDoor(Index,Owner.Hands->Joints[Index].Target<.5);
    }
    if(Area==TEXT("all"))
    {
        if(Command==TEXT("real"))Sim.Rate=1.;
        else if(Command==TEXT("demo"))Sim.Rate=12.;
        else if(Command==TEXT("fast"))Sim.Rate=60.;
        else return false;
        Owner.NextSignal=0.f;
        return true;
    }
    for(int32 I=0;I<Count;++I)if(Area==Names[I])
        for(int32 J=0;J<int32(UE_ARRAY_COUNT(Ops));++J)if(Command==Ops[J])
            return Key(I,EKey(J));
    return false;
}

int32 FQilanGalley::Select(const FVector& Eye,const FVector& Direction,double& Distance)const
{
    using namespace QGalley;
    if(!Ready || !Owner.Hands)return INDEX_NONE;
    // Most queries originate elsewhere in the estate. Avoid inspecting
    // the individual button planes for those frames.
    if(!((Eye.Z<486. && Eye.Z>-250. && Eye.X>2430. && Eye.X<3690. && Eye.Y>610. && Eye.Y<1500.) ||
        (Eye.Z>530. && Eye.Z<1120. && Eye.X>1180. && Eye.X<1830. && Eye.Y>251. && Eye.Y<818.)))return INDEX_NONE;
    int32 Chosen=INDEX_NONE;
    double Depth=Distance,Score=1.e10;
    for(int32 I=0;I<int32(UE_ARRAY_COUNT(Buttons));++I)
    {
        const auto& B=Buttons[I];
        const int32 K=B.Unit;
        const auto& A=Sim.U[K];
        if(!Visible(K,A))continue;
        if(K==Cold && Progress(B.P.X<3404.1?Pivots[Cold]:ColdEast)<.42)continue;
        if(K==Rice && B.Part!=12 && A.Door>.13)continue;
        const FTransform X=B.Part==12?FTransform::Identity:Turn(K);
        const FVector N=X.TransformVectorNoScale(B.N);
        const double Facing=-FVector::DotProduct(N,Direction);
        if(Facing<.23)continue;
        const FVector P=X.TransformPosition(B.P);
        const double D=FVector::DotProduct(N,Eye-P)/Facing;
        if(D<1.7 || D>280.)continue;
        // Tolerate only the controller's own broad-phase proxy. A separate
        // piece of furniture, a loose item or another door still wins.
        const bool Own=Owner.Hands->Picked<0 && Owner.Hands->Panel>=0 && Owner.Hands->Panel==Pivots[K];
        const double Allow=Own && (K==Rice || Dishwasher(K))?3.25:.05;
        if(D>Distance+Allow)continue;
        const FVector T=X.TransformVectorNoScale(B.T);
        const FVector V=Eye+D*Direction-P;
        const double Dx=FVector::DotProduct(T,V),Dy=FVector::DotProduct(FVector::CrossProduct(T,N),V);
        // A small screen-angle allowance gives the compact keys usable
        // hit targets from the normal standing views without expanding depth.
        const double Pad=FMath::Clamp(.0047*D,.21,1.07);
        const double Xs=FMath::Abs(Dx)/(B.HalfW+Pad),Ys=FMath::Abs(Dy)/(B.HalfH+Pad);
        if(Xs>1. || Ys>1.)continue;
        const bool Dial=B.Left!=EKey::NoneKey;
        if(Dial && Xs*Xs+Ys*Ys>1.)continue;
        const double Q=Xs*Xs+Ys*Ys+D*.002;
        if(Q>=Score)continue;
        Score=Q;Depth=D;
        const int32 Side=Dial && FMath::Abs(Dx)>.26*B.HalfW?(Dx<0.?1:2):0;
        Chosen=200+I*3+Side;
    }
    if(Chosen>=0)Distance=Depth;
    const int32 RangeCode=SelectRange(Eye,Direction,Distance);
    return RangeCode>=0?RangeCode:Chosen;
}
bool FQilanGalley::Press(int32 Code)
{
    if(Code>=400 && Code<420)return Input(RangeAction(Code));
    const QGalley::FButton* B=nullptr;QKitchen::EKey K;
    if(!QGalley::Decode(Code,B,K))return false;
    return Key(B->Unit,K,B->Part);
}
FString FQilanGalley::Hint(int32 Code)const
{
    if(Code>=400 && Code<420)return RangeHint(Code);
    using namespace QGalley;
    const FButton* B=nullptr;EKey K;
    if(!Decode(Code,B,K))return FString();
    const auto& A=Sim.U[B->Unit];
    if(B->Part==12 && A.Locked())return TEXT("Rice cooker / venting, lid locked");
    if(!A.Supply && K!=EKey::ToggleDoor)return TEXT("Circuit switched off");
    if(B->Left!=EKey::NoneKey)
        return FString::Printf(TEXT("%s / %s  |  dial sides to adjust"),Names[B->Unit],Ops[int32(K)]);
    if(K==EKey::Confirm)return A.Active()?TEXT("Pause / cancel start"):TEXT("Start or resume");
    return FString::Printf(TEXT("%s / %s"),Names[B->Unit],Ops[int32(K)]);
}
FString FQilanGalley::Action(int32 Code)const
{
    if(Code>=400 && Code<420)return RangeAction(Code);
    using namespace QGalley;
    const FButton* B=nullptr;EKey K;
    if(!Decode(Code,B,K))return FString();
    return FString::Printf(TEXT("kitchen:%s:%s"),Names[B->Unit],Ops[int32(K)]);
}



bool FQilanGalley::InteriorOn(int32 Which)const
{
    using namespace QKitchen;
    const auto& A=Sim.U[Which];
    if(!A.On())return false;
    if(Which==Cold)return CabinetGain>.0001f || BinGain>.0001f;
    if(Refrigerator(Which))return A.Light || A.Door>.009 || A.OtherDoor>.009;
    if(Which==Hood)return A.Light;
    return (Which==Oven || Which==Combi) && (A.Light || A.Door>.009 || A.Running());
}
bool FQilanGalley::Lit(const FString& Material)const
{
    if(Material.StartsWith(TEXT("CookHob")) || Material.StartsWith(TEXT("CookSet")))return RangeLit(Material);
    using namespace QGalley;
    int32 Unit=INDEX_NONE;
    if(IsPanelLit(Material,Unit))return Sim.U[Unit].On();
    if(Material==TEXT("CookColdLight"))return CabinetGain>.0001f;
    if(Material==TEXT("CookFreezeLight"))return BinGain>.0001f;
    if(Material==TEXT("CookWineLight"))return InteriorOn(Wine);
    if(Material==TEXT("CookRoastLight"))return InteriorOn(Oven);
    if(Material==TEXT("CookCombiLight"))return InteriorOn(Combi);
    if(Material==TEXT("CookHoodStrip"))return InteriorOn(Hood);
    if(Material.StartsWith(TEXT("CookHood")) && Material.Len()==9)
        return Sim.U[Hood].On() && (Sim.U[Hood].Speed>int32(Material[8]-'0'));
    if(Material==TEXT("CookPlatePilot") || Material==TEXT("CookGratePilot"))
    {
        const auto& A=Sim.U[Material==TEXT("CookPlatePilot")?Plate:Grate];
        return A.On() && A.Running();
    }
    if(Material==TEXT("CookGrateHeat"))return Sim.U[Grate].Heat>.008;
    return true;
}
float FQilanGalley::Dimmer(const FString& Material,float Day)const
{
    using namespace QGalley;
    int32 Unit=INDEX_NONE;
    const bool Face=IsPanelLit(Material,Unit);
    if(!Face && !Material.StartsWith(TEXT("Cook")))return -1.f;
    if(!Lit(Material))return 0.f;
    if(Material.StartsWith(TEXT("CookHob")))return 1.31f+6.2f*Day;
    if(Material.StartsWith(TEXT("CookSet")))return .69f+3.74f*Day;
    if(Face)
    {
        const auto& A=Sim.U[Unit];
        const float Lux=PlateZone(Unit)?5.1f:2.1f;
        const float Mark=A.Blink>0.?.71f:A.Running()?.551f:.318f;
        return Mark+Lux*Day;
    }
    if(Material==TEXT("CookGrateHeat"))return .47f*float(Sim.U[Grate].Heat);
    if(Material==TEXT("CookColdLight"))return CabinetGain*(.83f+3.6f*Day);
    if(Material==TEXT("CookFreezeLight"))return BinGain*(.69f+3.1f*Day);
    if(Material==TEXT("CookHoodStrip"))return .771f+7.7f*Day;
    if(Material.EndsWith(TEXT("Pilot")))return 1.12f+6.2f*Day;
    return .777f+2.45f*Day;
}
float FQilanGalley::LampScale(const FVector& PositionCm)const
{
    // Existing calibrated task emitter, independent of the adjacent pantry.
    const bool Hood=FMath::Abs(PositionCm.X-2965.1)<2.4 &&
                    FMath::Abs(PositionCm.Y-892.6)<2.4 && FMath::Abs(PositionCm.Z-164.7)<2.4;
    if(!Hood)return 1.f;
    if(!InteriorOn(QKitchen::Hood))return 0.f;
    const float Adapt=Owner.Daylight*(.18f+.82f*FMath::SmoothStep(.036f,.71f,Owner.Elevation));
    return .821f+9.2f*Adapt;
}
void FQilanGalley::Illuminate()
{
    UpdateCaseLights();
    uint64 Mask=0;
    for(int32 I=0;I<QKitchen::Count;++I)
    {
        const auto& A=Sim.U[I];
        const int32 Flags=(A.On()?1:0)|(InteriorOn(I)?2:0)|(A.Blink>0.?4:0)|(A.Running()?8:0);
        Mask|=uint64(Flags)<<(I*4);
    }
    Mask|=uint64(Sim.U[QKitchen::Hood].Speed)<<44;
    Mask|=uint64(FMath::RoundToInt(Sim.U[QKitchen::Grate].Heat*32.))<<48;
    if(Mask==LastMask)return;
    LastMask=Mask;Owner.NextLamps=0.f;
    for(const auto& P:Lights)
    {
        if(auto* Light=P.Point.Get())
        {
            const bool On=InteriorOn(P.Which);
            if(Light->IsVisible()!=On)Light->SetVisibility(On);
        }
    }
}
void FQilanGalley::Move(double Dt)
{
    using namespace QGalley;
    for(int32 I=0;I<Mechanisms.Num();++I)
    {
        FControl& M=Mechanisms[I];
        const auto& D=Drives[I];
        auto* P=M.Model.Get();
        if(!P)continue;
        const auto& A=Sim.U[D.Unit];
        if(D.Type==EMotion::Fan || D.Type==EMotion::Icon)
        {
            if(A.Fan==0. && M.Previous>-1.e6)continue;
            M.Angle=FMath::Fmod(M.Angle+Dt*A.Fan*(D.Type==EMotion::Icon?133.:492.),360.);
        }
        else
        {
            if(PlateZone(D.Unit))M.Goal=(A.Power?(A.Target-190)*1.6:-134.)-(D.Unit==Plate?24.:-8.);
            M.Angle=FMath::FInterpConstantTo(M.Angle,M.Goal,Dt,326.);
        }
        if(M.PressTime<=0. && M.Previous==M.Angle)continue;
        M.PressTime=FMath::Max(0.,M.PressTime-Dt);
        const double Stroke=(I==4?.065:I==12?.04:.051)*FMath::Sin(UE_DOUBLE_PI*M.PressTime/.174);
        const FQuat R(D.N.GetSafeNormal(),FMath::DegreesToRadians(M.Angle));
        const FVector Translation=D.P-R.RotateVector(D.P)-D.N*Stroke;
        P->SetWorldTransform(FTransform(R,Translation));
        M.Previous=M.PressTime>0.?-1.e8:M.Angle;
    }
}
FString FQilanGalley::Status()const
{
    using namespace QGalley;
    const auto* Focus=Sim.Focus>=0 && Sim.Focus<Count?Names[Sim.Focus]:TEXT("");
    FString Out=FString::Printf(TEXT("{\"speed\":%d,\"focus\":\"%s\",\"note\":\"%s\",\"units\":{"),
        int32(Sim.Rate),Focus,Notices[int32(Sim.Notice)]);
    Out.Reserve(4200);
    for(int32 I=0;I<Count;++I)
    {
        const auto& A=Sim.U[I];
        const int32 Delay=FMath::CeilToInt(A.Phase==EStage::Delay?A.Wait:A.DelayMinutes*60.);
        const bool Timed=A.Active() || A.Phase==EStage::Paused;
        const int32 Sec=FMath::CeilToInt(Timed?A.Remaining:A.Phase==EStage::Ready?0.:A.Minutes*60.);
        const int32 Fan=I==Hood?A.Speed:FMath::RoundToInt(100.*A.Fan);
        if(I)Out.AppendChar(',');
        Out+=FString::Printf(TEXT("\"%s\":{\"on\":%d,\"supply\":%d,\"phase\":\"%s\",\"mode\":\"%s\",\"edit\":\"%s\",\"set\":%d,\"aux\":%d,\"c\":%.1f,\"c2\":%.1f,\"sec\":%d,\"delay\":%d,\"door\":%.3f,\"other\":%.3f,\"fan\":%d,\"water\":%.0f,\"inlet\":%.0f,\"w\":%.1f,\"wh\":%.2f,\"light\":%d,\"lock\":%d,\"dry\":%d,\"feed\":%d,\"heat\":%d}"),
            Names[I],int32(A.On()),int32(A.Supply),Stages[int32(A.Phase)],Program(I,A.Program),Fields[int32(A.Field)],
            A.Target,A.AuxTarget,A.Temperature,A.Secondary,Sec,Delay,A.Door,A.OtherDoor,Fan,A.Water,A.Intake,A.Watts,A.WattHours,
            int32(InteriorOn(I)),int32(A.Locked()),int32(A.Extra),int32(!A.NeedWater),int32(A.Heater));
        if(I==Cold)
        {
            Out.LeftChopInline(1,EAllowShrinking::No);
            Out+=FString::Printf(TEXT(",\"leaves\":[%.3f,%.3f],\"litZones\":[%.3f,%.3f],\"bright\":%d}"),
                Progress(Pivots[Cold]),Progress(ColdEast),CabinetGain,BinGain,int32(A.Light));
        }
    }
    Out+=TEXT("}");Out+=RangeStatus();Out+=RackStatus();Out+=BrewStatus();
    if(Owner.Hands && Owner.Hands->Grill)Out+=Owner.Hands->Grill->Status();
    if(Owner.Hands && Owner.Hands->Bakery)Out+=Owner.Hands->Bakery->Status();
    Out+=TEXT("}");
    return Out;
}



namespace QGalley
{
static FString DisplayTime(double Seconds,bool Hours)
{
    const int32 Tick=FMath::CeilToInt(Hours?Seconds/60.:Seconds);
    return FString::Printf(TEXT("%d:%02d"),Tick/60,Tick%60);
}
static FString ReadText(int32 Slot,const FState& A,int32& Bars)
{
    const int32 Unit=Readouts[Slot].Unit;
    Bars=0;
    if(!A.On())return FString();
    const bool Aux=Slot==3 || Slot==5;
    if(Refrigerator(Unit))
    {
        const int32 Target=Aux?A.AuxTarget:A.Target;
        const int32 Now=FMath::RoundToInt(Aux?A.Secondary:A.Temperature);
        return FString::Printf(TEXT("%d\u00b0C"),A.ShowFor>0.?Target:Now);
    }
    const int32 N=PlateZone(Unit)?6:Unit==Rice?5:Unit==Oven || Unit==Combi?11:0;
    const double Done=A.Nominal>1.?1.-A.Remaining/A.Nominal:0.;
    double Fill=Unit==Rice?(A.Program+1)/5.:PlateZone(Unit)?(A.Target-110.)/160.:
        Unit==Combi && (A.Program==0 || A.Program==3)?A.Target/900.:A.Target/280.;
    if(A.Phase==EStage::Preheat)Fill=Limit(A.Temperature/FMath::Max(1.,double(A.Target)),0.,1.);
    else if(A.Running())Fill=Done;
    Bars=Clamp(FMath::RoundToInt(Fill*N),0,N);
    if(A.NeedWater)return TEXT("H2O");
    if(A.Phase==EStage::Vent)return TEXT("L0C");
    if(A.Phase==EStage::Ready)return TEXT("End");
    if(A.Phase==EStage::Warm && A.ShowFor<=0.)return TEXT("65\u00b0");
    if(A.Phase==EStage::Delay)return DisplayTime(A.Wait,true);
    if(A.Field==EField::Delay && !A.Running())return DisplayTime(A.DelayMinutes*60.,true);
    const bool Armed=A.Phase==EStage::Armed;
    const bool Active=A.Running() || A.Phase==EStage::Paused;
    const double Time=Active?A.Remaining:A.Minutes*60.;
    if(Unit==Rice || Dishwasher(Unit))return DisplayTime(Time,true);
    if(Unit==Air && Slot==8)return DisplayTime(Time,Time>=6000.);
    if(Armed || (Unit!=Air && A.Field==EField::Time && A.ShowFor>0.))
        return DisplayTime(Time,Time>=6000.);
    if(Unit==Combi && (A.Program==0 || A.Program==3))
        return Active && A.ShowFor<=0.?DisplayTime(Time,Time>=6000.):FString::FromInt(A.Target);
    if(Unit==Oven && A.Phase==EStage::Cook && A.ShowFor<=0.)
        return DisplayTime(Time,Time>=6000.);
    const bool Live=A.Phase==EStage::Preheat && A.ShowFor<=0.;
    const int32 Temp=Live?FMath::RoundToInt(A.Temperature):A.Target;
    return Unit==Air || PlateZone(Unit)?FString::Printf(TEXT("%d\u00b0C"),Temp):
        FString::Printf(TEXT("%d\u00b0"),Temp);
}

struct FGlyphs
{
    // Stable index buffer. A short string collapses unused strips to
    // zero area. Mesh proxies are updated only on a visible segment change.
    static constexpr int32 MaxStrokes=80;
    TArray<FVector> V;
    const FReadout& Shape;
    FVector Up;
    explicit FGlyphs(const FReadout& R):Shape(R),Up(FVector::CrossProduct(R.T,R.N))
    {V.Reserve(6*MaxStrokes);}
    void Stroke(double X,double Z,double DX,double DZ,double Radius)
    {
        const double L=FMath::Sqrt(DX*DX+DZ*DZ);
        if(L<.0001 || V.Num()>=6*MaxStrokes)return;
        const FVector P=X*Shape.T+Z*Up;
        const FVector Ax=(DX*Shape.T+DZ*Up)/L;
        const FVector Side=(DX*Up-DZ*Shape.T)/L;
        const double K=FMath::Min(L*.69,Radius);
        V.Add(P-L*Ax);V.Add(P-(L-K)*Ax+Radius*Side);V.Add(P+(L-K)*Ax+Radius*Side);
        V.Add(P+L*Ax);V.Add(P+(L-K)*Ax-Radius*Side);V.Add(P-(L-K)*Ax-Radius*Side);
    }
    static uint8 Mask(TCHAR C)
    {
        static constexpr uint8 Digits[]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
        if(C>='0' && C<='9')return Digits[C-'0'];
        switch(C)
        {
        case 'C':return 0x39;
        case 'H':return 0x76;
        case 'O':return 0x3f;
        case 'L':return 0x38;
        case 'E':return 0x79;
        case 'n':return 0x54;
        case 'd':return 0x5e;
        case '-':return 0x40;
        default:return 0;
        }
    }
    static double Size(TCHAR C){return C==':' || C==0xb0?.34:.765;}
    void Type(const FString& Run,int32 Slot,int32 Bars)
    {
        double Width=0.;
        for(TCHAR C:Run)Width+=Size(C);
        const double H=FMath::Min(Shape.Height,Shape.Width/FMath::Max(Width,.01));
        double X=-.5*H*Width;
        for(TCHAR C:Run)
        {
            X+=Size(C)*H*.5;
            if(C==':')
            {
                Stroke(X,-H*.21,H*.059,0.,H*.052);
                Stroke(X,H*.21,H*.059,0.,H*.052);
            }
            else if(C==0xb0)
            {
                for(int32 J=0;J<10;++J)
                {
                    const double A=J*UE_DOUBLE_PI*.2;
                    const double Co=FMath::Cos(A),Si=FMath::Sin(A);
                    Stroke(X+H*.091*Co,H*(.369+.091*Si),-H*.043*Si,H*.043*Co,H*.026);
                }
            }
            else
            {
                static constexpr int32 A[]={0,1,1,0,-1,-1,0},B[]={2,1,-1,-2,-1,1,0};
                const uint8 Pattern=Mask(C);
                for(int32 J=0;J<7;++J)
                    if(Pattern&(1<<J))
                        Stroke(X+A[J]*H*.251,B[J]*H*.25,A[J]?0.:H*.223,A[J]?H*.223:0.,H*.047);
            }
            X+=Size(C)*H*.5;
        }
        for(int32 I=0;I<Bars;++I)
        {
            if(Slot==0 || Slot==1)Stroke(-.30+.68*(I-5),-1.90,.25,0.,.058);
            if(Slot==6)Stroke(1.2*(I-2),-1.57,.43,0.,.057);
            if(Slot==11 || Slot==12)Stroke(-3.3+1.4*I,-3.,.51,0.,.125);
        }
        while(V.Num()<6*MaxStrokes)V.Add(FVector::ZeroVector);
    }
    void Submit(UProceduralMeshComponent* Dest)
    {
        TArray<FVector> Normals;Normals.Init(Shape.N,V.Num());
        TArray<FVector2D> UV;UV.Init(FVector2D::ZeroVector,V.Num());
        TArray<FProcMeshTangent> Tangents;Tangents.Init(FProcMeshTangent(Shape.T,false),V.Num());
        TArray<FLinearColor> Colors;Colors.Init(FLinearColor::White,V.Num());
        if(Dest->GetNumSections()>0)
            Dest->UpdateMeshSection_LinearColor(0,V,Normals,UV,Colors,Tangents,false);
        else
        {
            TArray<int32> Indices;
            Indices.Reserve(12*MaxStrokes);
            for(int32 J=0;J<V.Num();J+=6)
                for(int32 I=1;I<5;++I){Indices.Add(J);Indices.Add(J+I+1);Indices.Add(J+I);}
            Dest->CreateMeshSection_LinearColor(0,V,Indices,Normals,UV,Colors,Tangents,false,false);
        }
    }
};
}

#include "QilanHob.inl"
#include "QilanBrewer.inl"

// Stove vessels retain their own SI heat state, including after a pickup.
// A kettle keeps the measured temperature for pouring. Incoming liquid
// imports its actual mass and heat, including water released by melting.
bool FQilanGalley::IceRange(int32 Body,double& Deg,double NetJ,double AddedGrams)
{
    if(!Range || !Range->Installed || Body<0)return false;
    for(int K=0;K<QHob::Vessels;++K)if(Range->Article[K]==Body)
    {
        auto& P=Range->Sim.P[K];
        if(!P.Known)return false;
        QIce::IntoPot(P,NetJ,AddedGrams);
        Deg=FMath::Clamp(P.C,0.,100.);
        return true;
    }
    return false;
}

void FQilanGalley::Display()
{
    using namespace QGalley;
    for(int32 I=0;I<Screens.Num();++I)
    {
        FSegment& D=Screens[I];const auto& R=Readouts[I];
        auto* Screen=D.Display.Get();
        const auto& A=Sim.U[R.Unit];
        if(D.LastU!=A.Door && (D.LastU<0. || R.Unit==Rice || Dishwasher(R.Unit)))
        {
            const auto Pose=Turn(R.Unit);
            if(Screen)Screen->SetWorldTransform(FTransform(R.P+R.N*.004)*Pose);
            else if(auto* Prior=D.Original.Get())Prior->SetWorldTransform(Pose);
            D.LastU=A.Door;
        }
        if(!Screen || DisplayClock>0.)continue;
        int32 Bars=0;
        FString Text=ReadText(I,A,Bars);
        if(Text==D.Text && Bars==D.Bars)continue;
        D.Text=Text;D.Bars=Bars;
        Screen->SetVisibility(!Text.IsEmpty());
        if(!Text.IsEmpty())
        {
            FGlyphs TextMesh(R);TextMesh.Type(Text,I,Bars);TextMesh.Submit(Screen);
        }
    }
    if(DisplayClock<=0.)DisplayClock=.079;
}
void FQilanGalley::Reset()
{
    if(!Ready)return;
    if(Brew)
    {
        if(Brew->Run.Tap && Owner.Plumbing && Owner.Plumbing->IsOpen(0))Owner.Plumbing->Toggle(0);
        Brew->Restore();Brew.Reset();
    }
    Sim.Restore();
    ResetRange();
    for(auto& M:Mechanisms){M.Goal=0.;M.PressTime=0.;M.Previous=-1.e8;}
    Owner.NextSignal=0.f;Owner.NextLamps=0.f;
    DisplayClock=0.;
    RackGuide={};RackSlot=INDEX_NONE;
    for(auto& Log:TrayLog)Log.Reset();
    Sensors();Display();Illuminate();
}
void FQilanGalley::Tick(float DeltaSeconds)
{
    if(!Ready)return;
    Sensors();
    const double Dt=FMath::Clamp(double(DeltaSeconds),0.,1.);
    auto* Grill=Owner.Hands?Owner.Hands->Grill.Get():nullptr;
    if(Grill)Grill->Sample();
    auto* Bakery=Owner.Hands?Owner.Hands->Bakery.Get():nullptr;
    if(Bakery)Bakery->Sample();
    const auto& Drawer0=Sim.U[QKitchen::Wash0];
    const auto& Drawer1=Sim.U[QKitchen::Wash1];
    double BeforeWh[QKitchen::Count];
    for(int32 I=0;I<QKitchen::Count;++I)BeforeWh[I]=Sim.U[I].WattHours;
    const double Supply0=Drawer0.Intake+Drawer1.Intake,Drain0=Drawer0.Discharged+Drawer1.Discharged;
    Sim.Tick(Dt,Owner.MEP.Feed(QSupply::FKitchen),[&](double Step)
    {
        if(Grill)Grill->Cook(Step,Sim.U[QKitchen::Plate].Temperature,Sim.U[QKitchen::Grate].Temperature,
            1.-Sim.U[QKitchen::Plate].Door);
        if(Bakery)Bakery->Cook(Step,Sim.U[QKitchen::Oven]);
    });
    // Drawer hydraulics already integrate the time-lapse cycle in mL.
    Owner.MEP.Frame.Use(Drawer0.Intake+Drawer1.Intake-Supply0);
    Owner.MEP.Frame.Drain(Drawer0.Discharged+Drawer1.Discharged-Drain0);
    Owner.MEP.Frame.CookingWh=0.;
    for(int32 K=0;K<QKitchen::Count;++K)
    {
        const int32 Feed=QSupply::GalleyPort(K);
        Owner.MEP.Frame.Load(Feed,Sim.U[K].Watts);
        if(Owner.MEP.Live(Feed))Owner.MEP.Frame.CookingWh+=FMath::Max(0.,Sim.U[K].WattHours-BeforeWh[K]);
    }
    if(Grill)Grill->Present(Dt,Owner.Site,Owner,double(Owner.WindGain));
    if(Bakery)Bakery->Present(Dt);
    TickRange(Dt);
    DisplayClock-=Dt;
    Illuminate();Display();Move(Dt);
    WashFaces(Dt);
    WashContents(Dt);
}
