// Include once, in QilanRoomLink.cpp after FRoomState. The site actor owns
// all registered geometry. No map export, lab process or guest is required.
#include "Components/BoxComponent.h"
#include "Dom/JsonValue.h"

namespace QResidenceKit {
using FEntry=TSharedPtr<FJsonValue>;
static FEntry Metres(const FVector& Cm){
    TArray<FEntry> Values;
    Values.Reserve(3);
    Values.Add(MakeShared<FJsonValueNumber>(Cm.X*.01));
    Values.Add(MakeShared<FJsonValueNumber>(Cm.Y*.01));
    Values.Add(MakeShared<FJsonValueNumber>(Cm.Z*.01));
    return MakeShared<FJsonValueArray>(MoveTemp(Values));
}

// Keep the house's existing ID, bearing, pickup, rest and reset semantics.
// QPK3 stores the hull in cm measured up from the underside. Hands expects
// metres relative to an oriented box CENTRE and a separate visual offset.
static bool Fit(const FString& Key,const TSharedPtr<FJsonObject>& Mesh,
                const QDeskSurface::FMount& Mount,bool Mouse){
    if(!Mesh || !Mesh->HasField(TEXT("body")) || Mount.Hull.Num()<4)return false;
    TArray<FEntry> Physics=Mesh->GetArrayField(TEXT("body"));
    if(Physics.Num()<7 || Physics[0]->AsString()!=Key || Physics[4]->AsString()!=TEXT("box"))
        return false;
    const FBox Bounds(Mount.Hull);
    const FVector Mid=Bounds.GetCenter();
    const FVector Half=Bounds.GetExtent();
    const FVector Expected=Mouse?FVector(3.96,6.57,2.055):FVector(23.75,7.5,1.13);
    if(!Half.Equals(Expected,.015) || FMath::Abs(Bounds.Min.Z)>.005)return false;
    TArray<FEntry> Hull,Cells;
    Hull.Reserve(Mount.Hull.Num());
    for(const FVector& P:Mount.Hull)Hull.Add(Metres(P-Mid));
    Cells.Add(MakeShared<FJsonValueArray>(MoveTemp(Hull)));
    Physics.SetNum(8);
    // Nominal masses of the reference full-size wireless keyboard and mouse.
    // The balance bias sits below the switch plane and towards the battery.
    Physics[1]=MakeShared<FJsonValueNumber>(Mouse?.106:1.081);
    Physics[2]=Metres(Half);
    Physics[5]=Metres(Mid);
    Physics[6]=Metres(Mouse?FVector(.06,.32,-.36):FVector(0.,-.23,-.24));
    Physics[7]=MakeShared<FJsonValueArray>(MoveTemp(Cells));
    Mesh->SetArrayField(TEXT("body"),MoveTemp(Physics));
    return true;
}

static void Retire(UStaticMeshComponent* Item){
    if(!Item)return;
    Item->SetVisibility(false,false);
    Item->SetCastShadow(false);
    Item->SetVisibleInRayTracing(false);
    Item->SetAffectDistanceFieldLighting(false);
    Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
static void Light(URectLightComponent* Lamp,float Lumens){
    if(!Lamp)return;
    if(FMath::Abs(Lamp->Intensity-Lumens)>.035f)Lamp->SetIntensity(Lumens);
    if(Lamp->IsVisible()!=(Lumens>.01f))Lamp->SetVisibility(Lumens>.01f);
}
} // namespace QResidenceKit

void FQilanRoomLink::ArrangeKit(TMap<FString,TArray<FTransform>>& Groups){
    auto& D=*Data;
    if(D.KitPrepared || !Owner.Site)return;
    auto One=[&](const TCHAR* Name)->FTransform*{
        auto* Group=Groups.Find(Name);
        return Group && Group->Num()==1?&(*Group)[0]:nullptr;
    };
    auto* Board=One(TEXT("StudyKeyboard"));
    auto* Mouse=One(TEXT("StudyMouse"));
    auto* Vase=One(TEXT("Scan_ceramic_vase_01"));
    const FVector NewVase(1459.6,880.6,46.10502);
    // Refuse to hide a merged wall or move an unrelated copy on another shelf.
    if(!Board || !Mouse || !Vase || !One(TEXT("TowerCase")) || !One(TEXT("WorkLoom")) ||
       !One(TEXT("TowerCase_glass")) ||
       !(Vase->GetLocation().Equals(FVector(1769.9,880.6,46.1),.015) ||
         Vase->GetLocation().Equals(NewVase,.015))){
        UE_LOG(LogQilanRoom,Error,TEXT("RESIDENCE kit layout mismatch. No furniture replaced."));
        return;
    }
    if(!D.Gear.Load(Owner.Site.Get()) || D.Gear.Moving.Num()!=133 || D.Gear.Solids.Num()!=2){
        UE_LOG(LogQilanRoom,Error,TEXT("RESIDENCE invalid RoomKit/desk.bin"));
        return;
    }
    *Board=D.Gear.Mounts[0].Home;
    *Mouse=D.Gear.Mounts[1].Home;
    Vase->SetLocation(NewVase);
    D.KitPrepared=true;
}

void FQilanRoomLink::KitPart(const FString& Key,UStaticMeshComponent* Object,
                             const TSharedPtr<FJsonObject>& Mesh){
    auto& D=*Data;
    if(!D.KitPrepared || !Object)return;
    const bool Mouse=Key==TEXT("StudyMouse");
    if(Mouse || Key==TEXT("StudyKeyboard")){
        const auto& Mount=D.Gear.Mounts[Mouse?1:0];
        if(!QResidenceKit::Fit(Key,Mesh,Mount,Mouse)){
            UE_LOG(LogQilanRoom,Error,TEXT("RESIDENCE incompatible body %s"),*Key);
            return;
        }
        if(Mouse)D.KitMouse=Object;
        else D.KitKeyboard=Object;
        return;
    }
    const bool Pane=Key==TEXT("TowerCase_glass");
    if(!(Pane || Key==TEXT("TowerCase") || Key==TEXT("WorkLoom")) || !Object->GetStaticMesh())return;
    const auto& Slots=Object->GetStaticMesh()->GetStaticMaterials();
    for(int32 I=0;I<Slots.Num();++I){
        auto* Surface=Object->GetMaterial(I);
        if(Surface)D.KitSurfaces.Add(Slots[I].MaterialSlotName.ToString(),Surface);
    }
    if(!Pane)D.KitCase.Add(Object);
}

bool FQilanRoomLink::LoadKit(){
    auto& D=*Data;
    if(!D.KitPrepared || !D.KitKeyboard.IsValid() || !D.KitMouse.IsValid() ||
       D.KitCase.Num()!=2 || !D.KitSurfaces.Contains(TEXT("WorkPane"))){
        UE_LOG(LogQilanRoom,Error,TEXT("RESIDENCE desk or tower anchors missing"));
        return false;
    }
    if(!D.Ports.Load(Owner.Site.Get(),D.KitSurfaces,D.InitialMask|(D.InitialLan<<2)) ||
       !D.Dock.Load(Owner.Site.Get(),QSalonDrive::TvPc|QSalonDrive::Android)){
        UE_LOG(LogQilanRoom,Error,TEXT("RESIDENCE invalid RoomKit ports or salon geometry"));
        return false;
    }
    // Hands->Add has already installed a UQilanEnvelope. Attach the visible
    // shell as a sibling of the legacy visual so hiding the latter cannot
    // suppress the keys, reset their local animations or add a second body.
    UStaticMeshComponent* Hosts[]={D.KitKeyboard.Get(),D.KitMouse.Get()};
    for(int32 I=0;I<2;++I){
        auto* Shape=Cast<UPrimitiveComponent>(Hosts[I]->GetAttachParent());
        auto* Shell=D.Gear.Mounts[I].Shell.Get();
        if(!Shell || !Shape || Shape->GetCollisionObjectType()!=ECC_PhysicsBody ||
           !Shell->AttachToComponent(Shape,FAttachmentTransformRules::KeepWorldTransform)){
            UE_LOG(LogQilanRoom,Error,TEXT("RESIDENCE input shape %d was not mounted"),I);
            return false;
        }
    }
    for(auto* Host:Hosts)QResidenceKit::Retire(Host);
    for(auto& Old:D.KitCase)QResidenceKit::Retire(Old.Get());
    D.KitSurfaces.Reset();
    D.Gear.Obstructed=[this](const FVector& Eye,const FVector& Ray,double Depth){
        if(!Owner.GetWorld())return true;
        const double Range=Depth-.015;
        auto V=[](const FVector& P){return QRoom::Vec{P.X,P.Y,P.Z};};
        auto Hit=[&](const auto& B){
            return QRoom::Blocks(V(Eye),V(Ray),Range,V(B.Center),V(B.Half),B.C,B.S);
        };
        int32 Index=-1;
        for(const auto& B:Owner.Solids){
            ++Index;
            if(!Owner.WalkOnly.Contains(Index) && Hit(B))return true;
        }
        for(const auto& B:Owner.HandSupports)if(Hit(B))return true;
        for(const auto& B:Owner.BathSupports)if(Hit(B))return true;
        // The invisible pickup envelopes ignore ECC_Visibility. Query moving
        // physics bodies explicitly, excluding only our two already ray-tested
        // meshes. A phone or book left on a key must actually obscure it.
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ResidenceKit),false,&Owner);
        auto Skip=[&](UStaticMeshComponent* Host){
            if(Host)if(auto* Shape=Cast<UPrimitiveComponent>(Host->GetAttachParent()))
                Query.AddIgnoredComponent(Shape);
        };
        Skip(Data->KitKeyboard.Get());
        Skip(Data->KitMouse.Get());
        const FVector End=Eye+Ray*Range;
        return Owner.GetWorld()->LineTraceTestByObjectType(Eye,End,FCollisionObjectQueryParams(ECC_PhysicsBody),Query) ||
               Owner.GetWorld()->LineTraceTestByChannel(Eye,End,ECC_Visibility,Query);
    };

    // The cabinet itself uses the fixed deck and port triangles. Its moving
    // front gets a kinematic rail at the same hinge as the 21 visual samples.
    // This avoids cooking a new collision mesh on every frame of an opening.
    auto* Cover=NewObject<UBoxComponent>(Owner.Site.Get(),TEXT("Q_Salon_CoverGuard"));
    Owner.Site->AddInstanceComponent(Cover);
    Cover->SetupAttachment(Owner.Site->GetRootComponent());
    Cover->SetMobility(EComponentMobility::Movable);
    Cover->InitBoxExtent(FVector(20.235,.344,6.715));
    Cover->SetRelativeLocation(D.Dock.Origin+FVector(0.,17.5,8.01));
    Cover->SetGenerateOverlapEvents(false);
    Cover->SetCanEverAffectNavigation(false);
    Cover->SetVisibility(false);
    Cover->SetHiddenInGame(true);
    Cover->SetCollisionObjectType(ECC_WorldDynamic);
    Cover->SetCollisionResponseToAllChannels(ECR_Ignore);
    Cover->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
    Cover->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Cover->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Cover->RegisterComponent();
    D.KitCover=Cover;

    auto Strip=[&](const TCHAR* Name,const FVector& Place,const FVector& Target,
                   float Width,float Height,float Range,float Kelvin){
        auto* Lamp=NewObject<URectLightComponent>(Owner.Site.Get(),FName(Name));
        Owner.Site->AddInstanceComponent(Lamp);
        Lamp->SetupAttachment(Owner.Site->GetRootComponent());
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetRelativeLocationAndRotation(Place,(Target-Place).Rotation());
        Lamp->SetSourceWidth(Width);
        Lamp->SetSourceHeight(Height);
        Lamp->SetIntensityUnits(ELightUnits::Lumens);
        Lamp->SetAttenuationRadius(Range);
        Lamp->SetTemperature(Kelvin);
        Lamp->SetUseTemperature(true);
        Lamp->SetIntensity(0.f);
        Lamp->SetCastShadows(true);
        Lamp->SetCastRaytracedShadows(ECastRayTracedShadow::Enabled);
        Lamp->SetVisibility(false);
        Lamp->RegisterComponent();
        return Lamp;
    };
    // Existing ceiling and desk lights remain in the residence. Supplement
    // only the immediate grazing detail, powered service light and hidden hood.
    D.KitRim=Strip(TEXT("Q_Study_DeskLip"),FVector(2555.6,401.2,459.7),
                   FVector(2573.6,379.2,443.9),31.f,12.f,63.f,5740.f);
    D.KitService=Strip(TEXT("Q_Study_Service"),FVector(2415.3,377.2,480.6),
                       FVector(2433.3,367.2,463.),18.f,7.2f,53.f,5080.f);
    D.KitHood=Strip(TEXT("Q_Salon_Hood"),FVector(1774.2,890.86405,60.794361),
                    FVector(1774.2,878.,55.7),35.6f,.45f,38.f,3970.f);
    D.Rooms=true;
    KitView();
    UE_LOG(LogQilanRoom,Display,TEXT("RESIDENCE kit ready input=%d hulls=%d/%d ports=%d dock=%d"),
        D.Gear.Moving.Num(),D.Gear.Mounts[0].Hull.Num(),D.Gear.Mounts[1].Hull.Num(),
        D.Ports.Morph.Num(),D.Dock.Morph.Num());
    return true;
}

void FQilanRoomLink::KitView(){
    auto& D=*Data;
    D.KitClose=false;
    D.KitServiceView=false;
    if(Owner.Stations.IsValidIndex(Owner.Station)){
        const auto& View=Owner.Stations[Owner.Station].Name;
        // Open once on arrival for a service close-up. The user may still
        // close it while examining the cabinet; never change the patch leads.
        if(D.Dock.Ready && (View==TEXT("SalonTV") || View==TEXT("SalonBox")))
            D.Dock.Rack.Cover(true);
        D.KitServiceView=View==TEXT("StudioVideo") || View==TEXT("StudioLAN");
        D.KitClose=View.StartsWith(TEXT("Studio")) && !D.KitServiceView &&
                   !View.StartsWith(TEXT("StudioShelf"));
    }
    Owner.NextSignal=0.f;
}

void FQilanRoomLink::TickKit(float Dt){
    auto& D=*Data;
    if(!D.KitPrepared || !D.Rooms || !D.Dock.Ready || !D.Ports.Ready)return;
    Dt=FMath::Clamp(Dt,0.f,.1f);
    D.Gear.Tick(Dt);
    const bool Moving=D.Ports.Rack.Busy() || D.Dock.Rack.Busy();
    const bool Online=D.Active && D.Link.page;
    const auto* Page=Online && D.Link.Mux()?D.Link.page->words:nullptr;
    const bool PC=Owner.UtilityOn(0),AV=Owner.AVSupply(0);
    D.Dock.Animate(Dt,Page?Page[26]:0u,Page?Page[27]:0u,AV);
    D.Ports.Animate(Dt,Online && PC && D.Link.page->words[1]!=0,Page?Page[38]:0u);
    if(Moving && !D.Ports.Rack.Busy() && !D.Dock.Rack.Busy())Owner.NextSignal=0.f;
    if(auto* Cover=D.KitCover.Get()){
        const float T=float(D.Dock.Rack.Door());
        if(T!=D.KitAngle){
            const FQuat Tilt(FVector::ForwardVector,FMath::DegreesToRadians(151.*double(T)));
            const FVector Hinge=D.Dock.Origin+FVector(0.,17.6,15.4);
            Cover->SetRelativeLocationAndRotation(Hinge+Tilt.RotateVector(FVector(0.,-.1,-7.39)),Tilt);
            D.KitAngle=T;
        }
    }
    const float Day=Owner.Daylight*(.33f+.67f*FMath::SmoothStep(.03f,.78f,Owner.Elevation));
    D.Gear.Meter(Day,Page?D.InputStatus():0u,PC);
    QResidenceKit::Light(D.KitRim.Get(),PC && D.KitClose?9.f+Day*214.f:0.f);
    QResidenceKit::Light(D.KitService.Get(),PC && D.KitServiceView?56.f+Day*710.f:0.f);
    QResidenceKit::Light(D.KitHood.Get(),AV?(18.f+Day*72.f)*D.Dock.Hood():0.f);
}
