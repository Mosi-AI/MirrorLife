#include "QilanGrid.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "QilanGT.h"
#include "QilanPortal.h"
#include "QilanStudySeat.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SpotLightComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "QilanPlugSweep.h"
#include "QilanFlexGuide.h"
#include "QilanUtilityFlex.inl"

namespace QServiceView
{
    static bool Read(const TSharedPtr<FJsonObject>& D,const TCHAR* Field,int32 N,double* Out)
    {
        if(!D->HasField(Field))return true;
        const TArray<TSharedPtr<FJsonValue>>* V=nullptr;
        if(!D->TryGetArrayField(Field,V)||!V||V->Num()!=N)return false;
        for(int32 I=0;I<N;++I)
        {
            if(!(*V)[I]->TryGetNumber(Out[I])||!FMath::IsFinite(Out[I])||FMath::Abs(Out[I])>720.)return false;
        }
        return true;
    }
    static double Ray(const FVector& Eye,const FVector& Dir,const FVector& P,const FVector& Half)
    {
        double Enter=0.,Leave=280.;
        for(int32 I=0;I<3;++I)
        {
            const double D=P[I]-Eye[I];
            if(FMath::Abs(Dir[I])<1.e-8)
            {
                if(FMath::Abs(D)>Half[I])return 1.e8;
                continue;
            }
            const double M=D/Dir[I],R=Half[I]/FMath::Abs(Dir[I]);
            Enter=FMath::Max(Enter,M-R);Leave=FMath::Min(Leave,M+R);
            if(Enter>Leave)return 1.e8;
        }
        return Enter;
    }
}
#include "QilanPlugMotion.inl"

bool FQilanGrid::Decode(const FString& ID,FTerminal& Out)
{
    Out.Key=ID;
    if(ID.Len()==4&&ID[0]=='w'&&ID[1]=='c'&&ID[2]>='0'&&ID[2]<='3'&&(ID[3]=='h'||ID[3]=='f'))
    {
        Out.Type=EType::Flush;Out.Slot=2*(ID[2]-'0')+(ID[3]=='f'?1:0);return true;
    }
    if(ID==TEXT("replace")){Out.Type=EType::Cartridge;return true;}
    if(ID==TEXT("master")){Out.Type=EType::Main;return true;}
    for(int32 I=0;I<QSupply::Ports;++I)
        if(ID.Equals(ANSI_TO_TCHAR(QSupply::PortName[I]),ESearchCase::CaseSensitive))
        {Out.Type=EType::Port;Out.Slot=I;return true;}
    for(int32 I=0;I<QSupply::Valves;++I)
        if(ID.Equals(ANSI_TO_TCHAR(QSupply::ValveName[I]),ESearchCase::CaseSensitive))
        {Out.Type=EType::Valve;Out.Slot=I;return true;}
    for(int32 I=0;I<QSupply::Branches;++I)
        if(ID==FString::Printf(TEXT("b%d"),I)){Out.Type=EType::Branch;Out.Slot=I;return true;}
    return false;
}
bool FQilanGrid::On(const FTerminal& T) const
{
    const auto& M=Owner.MEP;
    if(T.Type==EType::Valve)return M.Open(T.Slot);
    if(T.Type==EType::Branch)return M.Closed(T.Slot);
    if(T.Type==EType::Main)return M.Main;
    if(T.Type==EType::Cartridge)return !M.Drawn;
    if(T.Type==EType::Flush)return false;
    return Leads[T.Slot].Installed?Leads[T.Slot].Wanted:M.In(T.Slot);
}
bool FQilanGrid::Outlet(int32 I)const
{
    const auto& M=Owner.MEP;
    return Leads[I].Installed?M.Upstream(I)==0:M.Live(I);
}
bool FQilanGrid::Powered(const FTerminal& T) const
{
    const auto& M=Owner.MEP;
    if(T.Type==EType::Port)return Outlet(T.Slot);
    if(T.Type==EType::Valve)
    {
        if(T.Slot==QSupply::VDrink)return On(T)&&M.Drinking()>.01;
        if(T.Slot==QSupply::VGas)return M.Open(QSupply::VGas);
        if(T.Slot==QSupply::VCook)return M.GasPath();
        if(T.Slot==QSupply::VHot)return M.Feed(QSupply::FHot)>.01;
        if(T.Slot==QSupply::VRO)return M.Feed(QSupply::FRO)>.01;
        if(T.Slot>=QSupply::VKitchen&&T.Slot<=QSupply::VGarden)return M.Feed(T.Slot-QSupply::VKitchen)>.01;
        return On(T)&&(T.Slot==QSupply::VInlet||M.Open(QSupply::VInlet));
    }
    return M.Main&&On(T);
}
// Bit 0 is the indoor B1 service gallery, bit 1 the kitchen. Query the
// actual lens so that walking outside a saved view invalidates access too.
// An override in the web inspector can never substitute for being on site.
int32 FQilanGrid::FuelRoom() const
{
    if(!Owner.Lens)return 0;
    const FVector P=Owner.Lens->GetComponentLocation();
    if(P.Z>-335.&&P.Z<-44.&&P.X>=1240.&&P.X<=1800.&&P.Y>=700.&&P.Y<=1098.)return 1;
    if(P.Z>5.&&P.Z<345.&&P.X>=2610.&&P.X<=3495.&&P.Y>=858.&&P.Y<=1250.)return 2;
    return 0;
}
// The ray hint and the action sample the same current room independently.
// Re-evaluate on release, including after walking away with a panel open.
FQilanGrid::EAccess FQilanGrid::Access(const FTerminal& T) const
{
    const bool Valve=T.Type==EType::Valve;
    if(T.Type==EType::Main || (Valve&&(T.Slot==QSupply::VInlet || T.Slot==QSupply::VGas)))
        return FuelRoom()==1 ? EAccess::Allowed : EAccess::GoToGallery;
    // The hob isolator and its valve can also be operated at the stove.
    // Shared branch breakers keep their own independent circuit controls.
    if((T.Type==EType::Port&&T.Slot==QSupply::PHob) || (Valve&&T.Slot==QSupply::VCook))
        return FuelRoom()!=0 ? EAccess::Allowed : EAccess::GalleryOrKitchen;
    return EAccess::Allowed;
}
bool FQilanGrid::Set(const FTerminal& T,bool Closed)
{
    auto& M=Owner.MEP;
    if(Access(T)!=EAccess::Allowed)
    {
        Owner.NextSignal=0.f;
        UE_LOG(LogTemp,Display,TEXT("QILAN_LOCAL_ONLY %s"),*T.Key);
        return false;
    }
    if(T.Type==EType::Flush)
    {
        if(Closed)Tanks[T.Slot/2].Press((T.Slot&1)!=0);
    }
    else if(T.Type==EType::Cartridge)
    {
        if(AutoSeat>0.)return true;
        if(Closed)M.Replace();else M.Withdraw();
    }
    else if(T.Type==EType::Main)M.SetMain(Closed);
    else if(T.Type==EType::Port)
    {
        auto& Lead=Leads[T.Slot];
        if(Lead.Installed)
        {
            if(Lead.Held)LetGo(false);
            Lead.Request(Closed);
            if(GripCode<0){GripSlot=T.Slot;FeedbackLeft=1.45;}
        }
        else M.Plug(T.Slot,Closed);
    }
    else if(T.Type==EType::Valve)
    {
        M.Valve(T.Slot,Closed);
    }
    else M.Breaker(T.Slot,Closed);
    Owner.bAdjusting=true;Owner.NextSignal=Owner.NextLamps=0.f;
    UE_LOG(LogTemp,Display,TEXT("QILAN_UTILITY %s set=%d"),*T.Key,int32(Closed));
    return true;
}
bool FQilanGrid::Input(const FString& Op)
{
    if(!Op.StartsWith(TEXT("net_"),ESearchCase::CaseSensitive)||Op.Len()<7||Op.Len()>24)return false;
    if(Op.StartsWith(TEXT("net_trace_"),ESearchCase::CaseSensitive))
    {
        const FString ID=Op.Mid(10);
        FTerminal T;
        if(ID!=TEXT("waste")&&ID!=TEXT("off")&&(!Decode(ID,T)||T.Type==EType::Cartridge||T.Type==EType::Flush||T.Type==EType::Main))return false;
        TraceID=ID==TEXT("off")?FString():ID;
        Idle=0.;Owner.NextSignal=0.f;
        return true;
    }
    if(Op==TEXT("net_lens_0")||Op==TEXT("net_lens_1"))
    {
        AllowInspection=Op.EndsWith(TEXT("1"));
        Owner.NextSignal=0.f;return true;
    }
    if(Op==TEXT("net_replace_1"))
    {
        const bool Done=AutoSeat<=0.&&(Owner.MEP.Drawn?Owner.MEP.Replace():Owner.MEP.Withdraw());
        if(Done&&Owner.MEP.Drawn)AutoSeat=.82;
        Owner.NextSignal=0.f;
        UE_LOG(LogTemp,Display,TEXT("QILAN_CARTRIDGE changed=%d"),int32(Done));return true;
    }
    const int32 Last=Op.Len()-1;
    if(Op[Last-1]!='_'||(Op[Last]!='0'&&Op[Last]!='1'))return false;
    FTerminal T;
    if(Op==TEXT("net_replace_0"))return false;
    return Decode(Op.Mid(4,Last-5),T)&&Set(T,Op[Last]=='1');
}
bool FQilanGrid::Attach(UPrimitiveComponent* Object,const TSharedPtr<FJsonObject>& D)
{
    if(!D||!Object||Parts.Num()+Shields.Num()>=Limit-First)return false;
    FPiece Piece;
    if(!Decode(D->GetStringField(TEXT("id")),Piece.Terminal))return false;
    const FString Role=D->GetStringField(TEXT("role"));
    if(Role==TEXT("shutter"))Piece.Role=EPart::Shutter;
    else if(Role==TEXT("guard"))Piece.Role=EPart::Guard;
    else if(Role==TEXT("valve"))Piece.Role=EPart::Valve;
    else if(Role==TEXT("breaker"))Piece.Role=EPart::Breaker;
    else if(Role==TEXT("live"))Piece.Role=EPart::Live;
    else if(Role==TEXT("working"))Piece.Role=EPart::Working;
    else if(Role==TEXT("in"))Piece.Role=EPart::In;
    else if(Role==TEXT("out"))Piece.Role=EPart::Out;
    else if(Role==TEXT("gauge"))Piece.Role=EPart::Gauge;
    else if(Role==TEXT("plunger")&&Piece.Terminal.Type==EType::Flush)Piece.Role=EPart::Plunger;
    else if(Role==TEXT("tripped"))Piece.Role=EPart::Trip;
    else if(Role==TEXT("counter"))
    {
        Piece.Role=EPart::Counter;Piece.Step=D->GetNumberField(TEXT("step"));
        if(D->HasField(TEXT("digit")))Piece.Digit=D->GetIntegerField(TEXT("digit"));
        if(Piece.Step<=0.||Piece.Digit>9||Piece.Terminal.Type!=EType::Valve)return false;
    }
    else if(Role!=TEXT("plug"))return false;
    double Step[6]={},Hit[6]={},Normal[3]={};
    if(!QServiceView::Read(D,TEXT("off"),6,Step)||!QServiceView::Read(D,TEXT("hit"),6,Hit)||
       !QServiceView::Read(D,TEXT("normal"),3,Normal))return false;
    Piece.Move=FVector(Step[0],Step[1],Step[2])*100.;
    Piece.Turn=FRotator(Step[4],Step[3],Step[5]);
    Piece.Axis=FVector(Normal[0],Normal[1],Normal[2]).GetSafeNormal();
    Piece.Mesh=Object;Piece.Home=Object->GetComponentTransform();
    Piece.Touch=D->HasField(TEXT("hit"));
    if(Piece.Touch)
    {
        Piece.Grip=FVector(Hit[0],Hit[1],Hit[2])*100.;
        Piece.Half=FVector(Hit[3],Hit[4],Hit[5])*50.;
        if(Piece.Half.GetMin()<.09||Piece.Half.GetMax()>22.)return false;
    }
    if(Piece.Role==EPart::Shutter||Piece.Role==EPart::Guard)
    {
        if(Piece.Touch||Piece.Terminal.Type!=EType::Port||!Piece.Turn.IsZero()||Piece.Move.Size()>1.)return false;
        for(const auto& Q:Shields)
            if(Q.Terminal.Slot==Piece.Terminal.Slot&&Q.Role==Piece.Role)return false;
        Shields.Add(MoveTemp(Piece));
        return true;
    }
    if(Piece.Role==EPart::Plug&&D->HasField(TEXT("flex")))
    {
        auto Cable=MakeShared<FFlex>();
        Cable->Control=Parts.Num();
        if(!Cable->Read(D->GetObjectField(TEXT("flex"))))return false;
        if(Piece.Terminal.Type!=EType::Port||Leads[Piece.Terminal.Slot].Installed)return false;
        if(!ConfigureJack(Piece,*Cable,D))return false;
        Cords.Add(MoveTemp(Cable));
    }
    Parts.Add(MoveTemp(Piece));
    return true;
}
bool FQilanGrid::Setup(const TSharedPtr<FJsonObject>& World)
{
    if(!Parts.IsEmpty())
    {
        TSet<int32> Wired;
        for(const auto& Value:World->GetArrayField(TEXT("serviceRuns")))
        {
            const auto& R=Value->AsObject();
            auto& Path=Routes.AddDefaulted_GetRef();
            Path.Zone=R->GetStringField(TEXT("zone"));
            Path.Hidden=R->GetBoolField(TEXT("hidden"));
            const FString Type=R->GetStringField(TEXT("system"));
            if(Type==TEXT("cold"))Path.Kind=ERun::Cold;
            else if(Type==TEXT("hot"))Path.Kind=ERun::Hot;
            else if(Type==TEXT("ro"))Path.Kind=ERun::RO;
            else if(Type==TEXT("gas"))Path.Kind=ERun::Gas;
            else if(Type==TEXT("waste"))Path.Kind=ERun::Waste;
            else if(Type==TEXT("control"))
            {
                if(!Path.Hidden||(Path.Zone!=TEXT("gas")&&Path.Zone!=TEXT("inlet")))return false;
                Path.Kind=ERun::Control;
            }
            else if(Type==TEXT("power")&&Path.Hidden&&Path.Zone==TEXT("recital"))
            {
                Path.Port=INDEX_NONE; // Concealed, dedicated B2 amplifier spur.
            }
            else if(Type==TEXT("power"))
            {
                FTerminal T;
                if(!Decode(Path.Zone,T)||T.Type!=EType::Port)return false;
                Path.Port=T.Slot;Wired.Add(T.Slot);
            }
            else return false;
            for(const auto& Node:R->GetArrayField(TEXT("points")))
            {
                const auto& P=Node->AsArray();
                if(P.Num()!=3)return false;
                Path.Nodes.Add(FVector(P[0]->AsNumber(),P[1]->AsNumber(),P[2]->AsNumber())*100.);
            }
            if(Path.Nodes.Num()<2)return false;
        }
        if(Wired.Num()!=QSupply::Ports)return false;
    }
    for(const auto& Cable:Cords)if(!Cable->Bind(Owner.Site,Parts))return false;
    for(const auto& Q:Shields)if(!Leads[Q.Terminal.Slot].Installed)return false;
    TSet<FString> Keys;
    for(const FPiece& P:Parts)if(P.Touch)Keys.Add(P.Terminal.Key);
    Present(0.,true);
    UE_LOG(LogTemp,Display,TEXT("QILAN_RUNS paths=%d cables=%d"),Routes.Num(),Cords.Num());
    UE_LOG(LogTemp,Display,TEXT("QILAN_SERVICES meshes=%d controls=%d"),Parts.Num()+Shields.Num(),Keys.Num());
    return true;
}
void FQilanGrid::Present(double Dt,bool Reset)
{
    const auto& M=Owner.MEP;
    for(FPiece& P:Parts)
    {
        auto* Mesh=P.Mesh.Get();
        if(!Mesh)continue;
        const FTerminal& T=P.Terminal;
        const bool In=On(T);
        if((P.Role==EPart::In||P.Role==EPart::Out)&&T.Type==EType::Port&&Leads[T.Slot].Installed)continue;
        if(P.Role==EPart::Working||P.Role==EPart::Live||P.Role==EPart::In||P.Role==EPart::Out||P.Role==EPart::Trip)
        {
            const bool Trip=T.Type==EType::Branch&&(M.Trip&QSupply::Bit(T.Slot))!=0;
            const bool Working=T.Type==EType::Port&&M.Live(T.Slot)&&M.Watts[T.Slot]>5.;
            const bool Visible=P.Role==EPart::Working?Working:P.Role==EPart::Live?Powered(T):P.Role==EPart::Trip?Trip:P.Role==EPart::In?In:!In;
            if(Mesh->IsVisible()!=Visible)Mesh->SetVisibility(Visible);
            continue;
        }
        double Goal=In?0.:1.;
        if(P.Role==EPart::Gauge)
        {
            const double Ratio=T.Type==EType::Branch?M.Demand[T.Slot]/QSupply::Rated[T.Slot]:
                T.Type==EType::Main?M.Power/24000.:T.Slot==QSupply::PBoost?M.Pressure/600.:
                T.Slot==QSupply::PPurifier?M.Product/QSupply::Model::Capacity:T.Slot==QSupply::PHeater?M.HotC/80.:0.;
            Goal=1.-QSupply::Unit(Ratio);
        }
        const bool Button=P.Role==EPart::Plunger;
        if(Button)Goal=Tanks[T.Slot/2].Stroke((T.Slot&1)!=0);
        const bool Counter=P.Role==EPart::Counter;
        if(Counter)
        {
            const double Quantity=T.Slot==QSupply::VGas?M.GasMeter:M.Meter;
            Goal=std::fmod(Quantity/P.Step,1.);
            if(P.Digit>=0)
            {
                // Carry the higher wheels only in the final fraction of a
                // division of the least significant drum. Avoid half digits.
                const double N=10.*Goal,Digit=std::floor(N);
                const double Ratio=QSupply::Unit(1.-(1.+Digit-N)*std::pow(10.,P.Digit)*8.);
                Goal=(Digit+Ratio*Ratio*(3.-2.*Ratio))*.1;
            }
        }
        const double Speed=P.Role==EPart::Breaker?7.9:P.Role==EPart::Plug?3.47:P.Role==EPart::Gauge?1.27:3.86;
        const bool Jack=P.Role==EPart::Plug&&T.Type==EType::Port&&Leads[T.Slot].Installed;
        P.State=Jack?Leads[T.Slot].Position:Reset||Counter||Button?Goal:FMath::FInterpConstantTo(P.State,Goal,Dt,Speed);
        if(!Reset&&FMath::Abs(P.State-P.Shown)<.00005)continue;
        P.Shown=P.State;
        const double V=P.State;
        const double A=P.Role==EPart::Gauge||Counter?V:V*V*(3.-2.*V);
        const FQuat R=(P.Turn*A).Quaternion();
        P.Slide=Jack?Leads[T.Slot].Travel(Leads[T.Slot].X):A;
        P.Lift=Jack?Leads[T.Slot].Rise(Leads[T.Slot].X)*.1:0.;
        const FVector Offset=P.Move*P.Slide+P.Axis*P.Lift;
        FTransform Pose=P.Home;
        Pose.AddToTranslation(Offset);Pose.SetRotation((R*P.Home.GetRotation()).GetNormalized());
        Mesh->SetWorldTransform(Pose,false,nullptr,Jack?ETeleportType::None:ETeleportType::TeleportPhysics);
        P.Center=P.Grip+Offset;
        if(P.Touch&&!P.Turn.IsZero())P.Center=Pose.GetLocation()+R.RotateVector(P.Grip-P.Home.GetLocation());
    }
    ShowShields();
    for(const auto& Cord:Cords)Cord->Apply(Parts[Cord->Control]);
}
// A small off-axis maintenance lamp at the inspection camera, not connected
// to the house breakers. Keep the wall texture and the pin shadow legible
// inside cabinets without raising the exposure of the entire room.
void FQilanGrid::Inspection(double Dt)
{
    if(!Owner.Lens||!Owner.Stations.IsValidIndex(Owner.Station))return;
    const auto& S=Owner.Stations[Owner.Station];
    USpotLightComponent* L=TaskLight.Get();
    const bool Changed=Metered!=Owner.Station;
    if(Changed)
    {
        Metered=Owner.Station;
        TaskLux=0.f;
        struct FReading {const TCHAR* Key;float Lux;};
        static const FReading Profile[]={
            {TEXT("FeedJade"),148.f},{TEXT("FeedDock"),487.f},{TEXT("FeedDesk"),445.f},
            {TEXT("FeedRally"),89.f},{TEXT("FeedStride"),125.f},{TEXT("FeedKtv"),145.f},
            {TEXT("FeedCold"),750.f},{TEXT("FeedWine"),718.f},{TEXT("FeedRead"),672.f},
            {TEXT("FeedDryer"),198.f},{TEXT("FeedWash"),211.f},{TEXT("FeedPure"),382.f},
            {TEXT("FeedOskar"),102.f},{TEXT("FeedMedia"),87.f},{TEXT("FeedPleat"),184.f},
            {TEXT("NookKey"),131.f},{TEXT("FeedNook"),68.f},{TEXT("FeedRack"),59.f},{TEXT("FeedDish"),74.f},
            {TEXT("HobStop"),86.f},{TEXT("WaterEntry"),37.f},{TEXT("WaterZones"),28.f},
            {TEXT("FlushFamily"),52.f},{TEXT("FlushGuest"),72.f},{TEXT("FlushPool"),36.f}
        };
        for(const auto& Row:Profile)if(S.Name==Row.Key){TaskLux=Row.Lux;break;}
    }
    if(TaskLux<=0.f&&!L)return;
    const FVector Eye=Owner.Lens->GetComponentLocation();
    const FVector Forward=Owner.Lens->GetForwardVector();
    const float Distance=FMath::Clamp(S.FocusCm,32.f,150.f);
    const double Weight=AllowInspection&&TaskLux>0.f?
        (1.-FMath::SmoothStep(9.,48.,FVector::Distance(Eye,S.Eye)))*
        FMath::SmoothStep(.65,.957,FVector::DotProduct(Forward,S.Aim.Vector())):0.;
    const float TargetCd=TaskLux*.0001f*Distance*Distance*float(Weight);
    InspectionCd=Changed?TargetCd:FMath::FInterpTo(InspectionCd,TargetCd,float(Dt),15.f);
    if(InspectionCd<.035f)
    {
        if(L&&L->IsVisible())L->SetVisibility(false);
        return;
    }
    if(!L)
    {
        L=NewObject<USpotLightComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(L);
        L->SetMobility(EComponentMobility::Movable);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetUseTemperature(true);L->SetTemperature(4340.f);
        L->SetOuterConeAngle(43.f);L->SetInnerConeAngle(14.f);
        L->SetSourceRadius(1.64f);L->SetSoftSourceRadius(3.72f);
        L->SetIndirectLightingIntensity(.12f);
        L->SetSpecularScale(.312f);
        L->SetVolumetricScatteringIntensity(0.f);
        L->SetCastShadows(true);
        L->SetIntensity(InspectionCd);
        L->SetVisibility(false);
        TaskLight=L;
    }
    const FVector Origin=Eye+Forward*2.2+Owner.Lens->GetUpVector()*FMath::Min(8.,Distance*.118)
        -Owner.Lens->GetRightVector()*FMath::Min(8.5,Distance*.146);
    const FVector Aim=Eye+Forward*Distance;
    L->SetAttenuationRadius(Distance*1.57f+14.f);
    L->SetWorldLocationAndRotation(Origin,(Aim-Origin).Rotation());
    if(!L->IsRegistered())L->RegisterComponent();
    L->SetIntensity(InspectionCd);
    if(!L->IsVisible())L->SetVisibility(true);
}

void FQilanGrid::Tick(double Dt)
{
    Inspection(Dt);
    auto& M=Owner.MEP;
    if(!TraceID.IsEmpty()&&Owner.Lens)
    {
        const FVector Eye=Owner.Lens->GetComponentLocation(),Aim=Owner.Lens->GetForwardVector();
        if(!Eye.Equals(LastEye,1.)||!Aim.Equals(LastAim,.006))
        {
            Idle=0.;LastEye=Eye;LastAim=Aim;
        }
        else Idle+=Dt;
        if(Idle>=180.||Owner.bIdleStream){TraceID.Reset();Owner.NextSignal=0.f;}
    }
    if(AutoSeat>0.)
    {
        AutoSeat=FMath::Max(0.,AutoSeat-FMath::Min(.16,Dt));
        if(AutoSeat<=0.){M.Replace();Owner.NextSignal=0.;}
    }
    M.Frame.Load(QSupply::PBasin,467.*Owner.Flow);
    constexpr double MediaWatts[]={236.,163.,680.,417.,54.};
    for(int32 I=0;I<5;++I)M.Frame.Load(QSupply::PMedia0+I,Owner.DeviceOn(I)?MediaWatts[I]:1.6);
    const unsigned Before=M.Trip;
    for(int32 I=0;I<4;++I)
        Tanks[I].Tick(FMath::Min(.25,Dt),M.Feed(I<2?QSupply::FUpper:QSupply::FGround),M.Frame);
    if(M.Advance(Dt)){Owner.bAdjusting=true;Owner.NextLamps=Owner.NextSignal=0.f;}
    if(Before!=M.Trip)UE_LOG(LogTemp,Display,TEXT("QILAN_ELECTRIC trip=%u"),M.Trip);
    Present(Dt,false);
#include "QilanServiceProbe.inl"
#include "QilanPinProbe.inl"
#include "QilanMainsProbe.inl"
}
const FQilanGrid::FPiece* FQilanGrid::Target(int32 Code) const
{
    if(!Key(Code)||!Parts.IsValidIndex(Code-First)||!Parts[Code-First].Touch)return nullptr;
    return &Parts[Code-First];
}
int32 FQilanGrid::Select(const FVector& Eye,const FVector& Direction,double& Distance) const
{
    int32 Result=-1;
    for(int32 I=0;I<Parts.Num();++I)
    {
        const auto& P=Parts[I];
        if(!P.Touch||!P.Mesh.IsValid()||FVector::DistSquared(Eye,P.Center)>FMath::Square(Distance+32.))continue;
        const double D=QServiceView::Ray(Eye,Direction,P.Center,P.Half);
        if(D<Distance){Result=First+I;Distance=D;}
    }
    return Result;
}
FString FQilanGrid::Label(int32 Code) const
{
    const auto* P=Target(Code);
    return P?P->Terminal.Key:FString();
}
FString FQilanGrid::Hint(int32 Code) const
{
    const auto* P=Target(Code);
    if(!P)return FString();
    const auto& T=P->Terminal;
    const EAccess Where=Access(T);
    if(Where==EAccess::GoToGallery)return TEXT("Use the B1 utility room controls");
    if(Where==EAccess::GalleryOrKitchen)return TEXT("Use the kitchen or B1 utility room controls");
    if(T.Type==EType::Flush)
    {
        const auto& Tank=Tanks[T.Slot/2];
        if(Tank.Left>0.)return TEXT("Flushing");
        if(Tank.Volume<.55)return TEXT("Cistern empty");
        return (T.Slot&1)?TEXT("Full flush"):TEXT("Half flush");
    }
    if(T.Type==EType::Cartridge)
    {
        if(Owner.MEP.Drawn)return TEXT("Seat new cartridge");
        if(Owner.MEP.In(QSupply::PPurifier)||Owner.MEP.Open(QSupply::VRO))return TEXT("Isolate RO valve and purifier first");
        return Owner.MEP.Used>0.?TEXT("Withdraw cartridge"):TEXT("Fresh cartridge");
    }
    if(T.Type==EType::Valve&&T.Slot==QSupply::VDrink)return On(T)?TEXT("Select mains water"):TEXT("Select filtered drinking water");
    if(T.Type==EType::Valve)return On(T)?TEXT("Click to shut valve"):TEXT("Click to open valve");
    if(P->Role==EPart::Plug)return On(T)?TEXT("Pull down to unplug / tap"):TEXT("Push up to plug in / tap");
    if(T.Type==EType::Branch&&(Owner.MEP.Trip&QSupply::Bit(T.Slot)))return TEXT("Reset tripped breaker");
    return On(T)?TEXT("Isolate supply"):TEXT("Restore supply");
}
void FQilanGrid::Press(int32 Code)
{
    if(const auto* P=Target(Code))Set(P->Terminal,!On(P->Terminal));
}
FString FQilanGrid::Status() const
{
    const auto& M=Owner.MEP;
    FString S=FString::Printf(TEXT(",\"grid\":{\"main\":%d,\"w\":%u,\"lens\":[%d,%d],\"p\":["),int32(M.Main),M.Valving,int32(AllowInspection),int32(InspectionCd>=.035f));
    for(int32 I=0;I<QSupply::Ports;++I)
    {
        const int32 Fault=M.Fault(I);
        if(I)S+=TEXT(",");
        S+=FString::FromInt(Fault?Fault:FMath::RoundToInt(M.Watts[I]));
    }
    S+=TEXT("],\"grip\":");
    S+=GripStatus();
    S+=TEXT(",\"moving\":[");
    bool FirstLead=true;
    for(int32 I=0;I<QSupply::Ports;++I)if(Leads[I].Moving())
    {
        if(!FirstLead)S+=TEXT(",");
        FirstLead=false;
        S+=FString::Printf(TEXT("[%d,%d,%.4f]"),I,int32(Leads[I].Wanted),Leads[I].Position);
    }
    S+=FString::Printf(TEXT("],\"aux\":[%.2f,%.2f,%.3f,%.5f,%.5f,%.5f,%.5f],\"wc\":["),
        M.Lighting,M.Drapery,100.*M.Charge/QSupply::Model::Pack,M.Discarded,M.Reject,M.GardenMeter,M.TotalMade);
    for(int32 I=0;I<4;++I)
    {
        const auto& Tank=Tanks[I];
        if(I)S+=TEXT(",");
        S+=FString::Printf(TEXT("[%.4f,%.4f,%.4f]"),Tank.Volume,Tank.FlushRate,Tank.FillRate);
    }
    S+=TEXT("],\"b\":[");
    for(int32 B=0;B<QSupply::Branches;++B)
    {
        if(B)S+=TEXT(",");
        S+=FString::FromInt((M.Trip&QSupply::Bit(B))?-2:!M.Closed(B)?-1:FMath::RoundToInt(M.Demand[B]));
    }
    S+=TEXT("],\"f\":[");
    for(int32 I=0;I<QSupply::Feeds;++I)
    {
        if(I)S+=TEXT(",");
        S+=FString::FromInt(FMath::RoundToInt(1000.*M.Feed(I)));
    }
    const FString Focus=Owner.Hands&&Owner.Hands->Mode?Label(Owner.Hands->Button):FString();
    return S+FString::Printf(TEXT("],\"m\":[%.1f,%.3f,%.4f,%.4f,%.7f,%.3f,%.5f,%.7f,%.1f,%.7f,%.3f,%.3f],\"focus\":\"%s\",\"changes\":%d,\"drawn\":%d,\"fuelHere\":%d,\"trace\":\"%s\"}"),
        M.Pressure,M.Flow,M.Meter,M.Product,M.LifeLeft(),M.HotC,M.Gas,M.GasMeter,M.Power,M.Energy,M.Production,M.Waste,*Focus,M.Changes,int32(M.Drawn),FuelRoom(),*TraceID);
}

bool FQilanGrid::Include(const FRoute& Path) const
{
    const auto& Z=Path.Zone;
    if(Path.Kind==ERun::Control)return TraceID==Z;
    if(Path.Kind==ERun::Waste)return TraceID==TEXT("waste");
    if(Path.Kind==ERun::Power)
    {
        if(TraceID==Z)return true;
        if(Z==TEXT("recital"))return TraceID==TEXT("b7");
        const int32 B=QSupply::Branch[Path.Port];
        return B>=0&&TraceID.StartsWith(TEXT("b"))&&TraceID==FString::Printf(TEXT("b%d"),B);
    }
    if(Path.Kind==ERun::Gas)return TraceID==TEXT("gas")||TraceID==TEXT("cook");
    if(TraceID==TEXT("heater")||TraceID==TEXT("purifier")||TraceID==TEXT("boost"))return false;
    if(TraceID==Z)return true;
    if(TraceID==TEXT("hot"))return Path.Kind==ERun::Hot||Z==TEXT("heater");
    if(TraceID==TEXT("inlet"))return Z==TEXT("filter")||Z==TEXT("boost");
    if(TraceID==TEXT("filter"))return Z==TEXT("inlet")||Z==TEXT("boost");
    if(TraceID==TEXT("ro")||TraceID==TEXT("drink"))
        return Path.Kind==ERun::RO||Z==TEXT("purifier");
    return false;
}
bool FQilanGrid::Wet(const FRoute& Path) const
{
    const auto& M=Owner.MEP;
    if(Path.Kind==ERun::Power)return Path.Zone==TEXT("recital")?Owner.MEP.RecitalLive():Outlet(Path.Port);
    // A closed valve still reports its position over the dry feedback pair.
    if(Path.Kind==ERun::Control)return true;
    if(Path.Kind==ERun::Waste)return true;
    if(Path.Kind==ERun::Gas)return Path.Zone==TEXT("gas")?M.Open(QSupply::VGas):M.GasPath();
    if(Path.Kind==ERun::RO)
    {
        // The accumulator has pressure even when production stops. The
        // downstream tee opens only with the kitchen isolator.
        if(Path.Zone==TEXT("purifier"))return M.Feed(QSupply::FRO)>.01||M.Production>0.;
        if(Path.Zone==TEXT("kitchen"))return M.Drinking()>.01;
        if(Path.Zone==TEXT("drink"))return M.Drinking()>.01&&M.Open(QSupply::VDrink);
        return M.Feed(QSupply::FRO)>.01;
    }
    if(Path.Zone==TEXT("inlet"))return M.Open(QSupply::VInlet);
    if(Path.Zone==TEXT("filter"))return M.Open(QSupply::VFilter)&&M.Open(QSupply::VInlet);
    if(Path.Zone==TEXT("purifier"))return M.Open(QSupply::VRO)&&M.Pressure>1.;
    if(Path.Kind==ERun::Hot&&M.Feed(QSupply::FHot)<.01)return false;
    for(int I=QSupply::VKitchen;I<=QSupply::VGarden;++I)
        if(Path.Zone==ANSI_TO_TCHAR(QSupply::ValveName[I]))return M.Feed(I-QSupply::VKitchen)>.01;
    return M.Pressure>1.;
}
void FQilanGrid::Overlay(AHUD& Hud,float Width,float Height) const
{
    if(TraceID.IsEmpty()||!Owner.Lens||Width<=0||Height<=0)return;
    const FVector Eye=Owner.Lens->GetComponentLocation();
    const FVector Forward=Owner.Lens->GetForwardVector();
    const FLinearColor Hues[]={FLinearColor(1.f,.788f,.251f),FLinearColor(.21f,.65f,1.f),
        FLinearColor(1.f,.27f,.118f),FLinearColor(.11f,.957f,.714f),
        FLinearColor(1.f,.491f,.089f),FLinearColor(.747f,.487f,1.f),FLinearColor(.225f,.911f,1.f)};
    const float Scale=FMath::Clamp(Height/1080.f,.76f,2.1f);
    const FLinearColor Ink(.013f,.029f,.058f,.77f);
    // A service diagram over the current perspective, deliberately using a
    // separate pass: it cannot contribute light to a reflection or to Lumen.
    for(const FRoute& Path:Routes)
    {
        if(!Include(Path))continue;
        const bool Fed=Wet(Path);
        FLinearColor Tint=Fed?Hues[int32(Path.Kind)]:FLinearColor(.63f,.676f,.722f);
        // A dry control pair, distinct from the blue water main and the gas repeater.
        if(Path.Kind==ERun::Control&&Path.Zone==TEXT("inlet"))Tint=FLinearColor(.242f,1.f,.398f);
        Tint.A=Path.Hidden?.814f:.947f;
        for(int32 I=1;I<Path.Nodes.Num();++I)
        {
            FVector A=Path.Nodes[I-1],B=Path.Nodes[I];
            const double Near=4.,D0=FVector::DotProduct(A-Eye,Forward),D1=FVector::DotProduct(B-Eye,Forward);
            if(D0<Near&&D1<Near)continue;
            if(D0<Near)A=FMath::Lerp(A,B,(Near-D0)/(D1-D0));
            else if(D1<Near)B=FMath::Lerp(A,B,(Near-D0)/(D1-D0));
            const FVector P=Hud.Project(A),Q=Hud.Project(B);
            const double X=Q.X-P.X,Y=Q.Y-P.Y;
            double Lo=0.,Hi=1.;
            auto Inside=[&](double Origin,double Dir,double End)
            {
                if(FMath::Abs(Dir)<1.e-5)return Origin>=0.&&Origin<=End;
                const double U=-Origin/Dir,V=(End-Origin)/Dir;
                Lo=FMath::Max(Lo,FMath::Min(U,V));Hi=FMath::Min(Hi,FMath::Max(U,V));
                return Lo<=Hi;
            };
            if(!Inside(P.X,X,Width)||!Inside(P.Y,Y,Height))continue;
            const double L=FMath::Sqrt(X*X+Y*Y);
            if((Hi-Lo)*L<.55)continue;
            const float Weight=Scale*float(FMath::Clamp(3.85-FMath::Max(0.,FMath::Min(D0,D1))*.00143,1.62,3.85));
            auto Line=[&](double U,double V,FLinearColor Color,float W)
            {
                Hud.DrawLine(float(P.X+X*U),float(P.Y+Y*U),float(P.X+X*V),float(P.Y+Y*V),Color,W);
            };
            if(Path.Kind==ERun::Control)
            {
                const float W=Weight*.74f;
                const double Step=14.*Scale/L;
                for(double U=Lo;U<Hi;U+=Step)
                {
                    const double V=FMath::Min(Hi,U+Step*.57);
                    Line(U,V,Ink,W+Scale*2.2f);
                    Line(U,V,Tint,W);
                }
                auto Terminal=[&](const FVector& S)
                {
                    const float X0=float(S.X),Y0=float(S.Y),R=5.f*Scale;
                    Hud.DrawRect(Ink,X0-R,Y0-R,R*2.f,R*2.f);
                    Hud.DrawRect(Tint,X0-R*.6f,Y0-R*.6f,R*1.2f,R*1.2f);
                };
                if(I==1&&D0>=Near&&Lo<.00001)Terminal(P);
                if(I==Path.Nodes.Num()-1&&D1>=Near&&Hi>.99999)Terminal(Q);
                continue;
            }
            Line(Lo,Hi,Ink,Weight+Scale*2.74f);
            Line(Lo,Hi,Tint,Weight);
            // Hidden runs have short spacing marks in place of extra labels.
            if(Path.Hidden||!Fed)
                for(double U=Lo+11.*Scale/L;U<Hi;U+=32.*Scale/L)
                    Line(U,FMath::Min(Hi,U+5.*Scale/L),Ink,Weight);
            if(D1>=Near&&Hi>.99999&&(I==Path.Nodes.Num()-1||L>21.*Scale))
            {
                const float R=Scale*(I==Path.Nodes.Num()-1?4.3f:2.1f);
                Hud.DrawRect(Ink,float(Q.X)-R-Scale,float(Q.Y)-R-Scale,2*(R+Scale),2*(R+Scale));
                Hud.DrawRect(Tint,float(Q.X)-R,float(Q.Y)-R,2*R,2*R);
            }
        }
    }
}

