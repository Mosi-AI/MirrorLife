#include "QilanPawn.h"
#include "QilanGardenBreeze.h"
#include "QilanRoomLink.h"
#include "RobotLifeRig.h"
#include "RallyRelay.inl"
#include "QilanSquall.h"
#include "QilanSprig.h"
#include "QilanRemote.h"
#include "QilanStudySeat.h"
#include "QilanGalley.h"
#include "QilanEspresso.h"
#include "QilanIce.h"
#include "QilanJade.h"
#include "QilanRiver.h"
#include "QilanCue.h"
#include "QilanLamplight.h"
#include "QilanRally.h"
#include "QilanScore.h"
#include "QilanStride.h"
#include "QilanTaskOptics.h"
#include "QilanSeatAV.h"
#include "QilanFabrics.h"
#include "Components/BoxComponent.h"
#include "QilanHandling.h"
#include "QilanGrid.h"
#include "QilanLaundry.h"
#include "QilanPlumbing.h"
#include "QilanRain.h"
#include "QilanDew.h"
#include "QilanPortal.h"
#include "QilanIrrigation.h"
#include "QilanDesk.h"
#include "QilanFinder.h"
#include "QilanGT.h"
#include "QilanFeeder.h"
#include "QilanHome.h"
#include "QilanStorey.h"
#include "QilanClearance.h"
#include "QilanWater.h"
#include "QilanBasin.h"
#include "QilanIceWalk.h"
#include "Misc/App.h"
#include "UnrealClient.h"
#include "UnrealEngine.h"
#include "HAL/IConsoleManager.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ML56Print.inl"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UnrealType.h"

#include "ObserveViewport56.inl"
DEFINE_LOG_CATEGORY_STATIC(LogQilan, Log, All);
namespace QSite
{
    // The gallery includes 24.75 degree close-ups and a 119 degree interior.
    // A wheel tick must not reverse a zoom or snap an authored wide view.
    static constexpr float MinLens=24.f,MaxLens=119.f;
    using FValue=TSharedPtr<FJsonValue>;
    using FRecord=TSharedPtr<FJsonObject>;
    static FVector Vec(const TArray<FValue>& A,double Scale=1.)
    {
        return FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber())*Scale;
    }
    static FString String(const FRecord& Obj,const TCHAR* Key)
    {
        FString S; Obj->TryGetStringField(Key,S); return S;
    }
    static FRecord Parse(const FString& Text)
    {
        FRecord R;
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),R))return nullptr;
        return R;
    }
    static float Number(const FRecord& R,const TCHAR* Key,float Default=0)
    {
        double D=0;
        return R && R->TryGetNumberField(Key,D) && FMath::IsFinite(D) ? FMath::Clamp(float(D),-10000.f,10000.f) : Default;
    }
    static FString Month(int32 Season)
    {
        const TCHAR* Names[]={TEXT("spring"),TEXT("summer"),TEXT("autumn"),TEXT("winter")};
        return Names[FMath::Clamp(Season,0,3)];
    }
    static float Wrap(float H)
    {
        return FMath::Fmod(FMath::Fmod(H,24.f)+24.f,24.f);
    }
}

namespace QGymFinish
{
    // Source MIs carry per-surface transfer textures. Keep them and their UVs.
    // Split only these equipment slots; shower, pantry, lights and bottles
    // also use Fitness* materials, so replacing their shared MI is unsafe.
    static const TCHAR* Slot(const FString& Key,const FString& Name)
    {
        if(Name!=TEXT("FitnessPaint") && Name!=TEXT("FitnessRubber") &&
           Name!=TEXT("FitnessBrushed") && Name!=TEXT("FitnessAnodised"))return nullptr;
        const bool bBell=Key==TEXT("GymFour") || Key==TEXT("GymSix") ||
            Key==TEXT("HealthBell04") || Key==TEXT("HealthBell06") ||
            Key==TEXT("HealthBell08") || Key==TEXT("HealthBell10");
        const bool bRunner=Key==TEXT("HealthRunnerBase") || Key==TEXT("HealthRunnerControls");
        const bool bCycle=Key==TEXT("HealthSpinFrame");
        const bool bKit=Key==TEXT("HealthWallKit");
        const bool bCleat=Key==TEXT("StrideCleat");
        if(!bBell && !bRunner && !bCycle && !bKit && !bCleat &&
           Key!=TEXT("HealthIronRack") && Key!=TEXT("HealthBench") &&
           Key!=TEXT("HealthSpinSaddle") && Key!=TEXT("HealthSpinRotor") &&
           Key!=TEXT("HealthSpinCranks") && Key!=TEXT("HealthRunnerBelt") &&
           Key!=TEXT("StrideRoller") && Key!=TEXT("StrideClasp") &&
           Key!=TEXT("StridePower") && Key!=TEXT("StrideMinus") && Key!=TEXT("StridePlus"))return nullptr;
        if(Name==TEXT("FitnessPaint"))
        {
            if(bKit)return TEXT("Gym_Band");
            if(bCleat)return TEXT("Gym_Witness");
            if(bBell)return TEXT("Gym_Inset");
            return bCycle?TEXT("Gym_Satin"):TEXT("Gym_Graphite");
        }
        if(Name==TEXT("FitnessRubber"))
        {
            if(bBell)return TEXT("Gym_Urethane");
            return bCleat?TEXT("Gym_Rib"):TEXT("Gym_Grip");
        }
        return Name==TEXT("FitnessBrushed")?TEXT("Gym_Hairline"):TEXT("Gym_Oxide");
    }

    // Read only the three tiling maps from already-bound donors. Applied once,
    // after the mesh loop, independent of mesh order. Never copy a whole MI.
    static void Apply(const TMap<FString,UMaterialInstanceDynamic*>& Styles)
    {
        struct FCoat
        {
            const TCHAR* Target;
            const TCHAR* Maps;
            float R,G,B,Finish,Metal,Bump;
        };
        static constexpr FCoat Palette[]={
            {TEXT("Gym_Graphite"),TEXT("RallyFrame"),   .151f,.167f,.189f,.445f,.135f,.72f},
            {TEXT("Gym_Satin"),   TEXT("RallyFrame"),   .266f,.259f,.243f,.348f,.410f,.53f},
            {TEXT("Gym_Inset"),   TEXT("RallyFrame"),   .198f,.210f,.220f,.376f,.217f,.60f},
            {TEXT("Gym_Witness"), TEXT("RallyFrame"),   .252f,.247f,.229f,.468f,.075f,.57f},
            {TEXT("Gym_Band"),    TEXT("RallyEbony"),   .144f,.171f,.153f,.583f,.000f,.62f},
            {TEXT("Gym_Grip"),    TEXT("RallyEbony"),   .052f,.061f,.069f,.567f,.000f,.82f},
            {TEXT("Gym_Rib"),     TEXT("RallyEbony"),   .036f,.041f,.046f,.620f,.000f,.67f},
            {TEXT("Gym_Urethane"),TEXT("RallyBallSkin"),.108f,.119f,.132f,.524f,.000f,1.08f},
            {TEXT("RallyTwill"),  TEXT("RallyGrain"), .119f,.180f,.281f,.819f,.000f,.304f},
            {TEXT("Gym_Hairline"),nullptr,              .758f,.729f,.694f,.337f,.835f,.25f},
            {TEXT("Gym_Oxide"),   nullptr,              .186f,.180f,.170f,.408f,.720f,.20f}
        };
        int32 Applied=0,Missing=0;
        for(const FCoat& C:Palette)
        {
            auto* To=Styles.FindRef(FString(C.Target));
            if(!To)continue;
            if(C.Maps)
            {
                auto* From=Styles.FindRef(FString(C.Maps));
                auto* D=From?From->K2_GetTextureParameterValue(TEXT("Albedo")):nullptr;
                auto* N=From?From->K2_GetTextureParameterValue(TEXT("Relief")):nullptr;
                auto* R=From?From->K2_GetTextureParameterValue(TEXT("ARM")):nullptr;
                if(!D || !N || !R){++Missing;continue;}
                To->SetTextureParameterValue(TEXT("Albedo"),D);
                To->SetTextureParameterValue(TEXT("Relief"),N);
                To->SetTextureParameterValue(TEXT("ARM"),R);
            }
            To->SetVectorParameterValue(TEXT("Pigment"),FLinearColor(C.R,C.G,C.B,1.f));
            To->SetScalarParameterValue(TEXT("NormalStrength"),C.Bump);
            To->SetScalarParameterValue(TEXT("Finish"),C.Finish);
            To->SetScalarParameterValue(TEXT("Metal"),C.Metal);
            To->SetScalarParameterValue(TEXT("NativeARM"),0.f);
            ++Applied;
        }
        UE_LOG(LogQilan,Display,TEXT("QILAN_GYM_FINISH applied=%d incomplete=%d"),Applied,Missing);
    }
}

#include "MLFrontDoor.inl"

AQilanGameMode::AQilanGameMode()
{
    DefaultPawnClass=AQilanPawn::StaticClass();
    HUDClass=AQilanHUD::StaticClass();
    bStartPlayersAsSpectators=false;
}
AQilanPawn::AQilanPawn()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=true;
    AutoPossessPlayer=EAutoReceiveInput::Disabled;
    SpawnCollisionHandlingMethod=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Lens=CreateDefaultSubobject<UCameraComponent>(TEXT("ArchitecturalLens"));
    Lens->bUsePawnControlRotation=false;
    Lens->bConstrainAspectRatio=false;
    Lens->PostProcessBlendWeight=1;
    SetRootComponent(Lens);
}

bool AQilanPawn::ReadSite()
{
    using namespace QSite;
    FString S;
    if(!FFileHelper::LoadFileToString(S,*(FQilanHands::ContactDirectory()/TEXT("world.json"))))return false;
    FRecord W=Parse(S);
    if(!W || W->GetIntegerField(TEXT("format"))!=1)return false;
    const FString MeterPath=FPaths::ProjectContentDir()/TEXT("QilanData/meter.bin");
    if(FPaths::FileExists(MeterPath))FFileHelper::LoadFileToArray(DaylightMeter,*MeterPath);
    if(DaylightMeter.Num()!=128*128*64)DaylightMeter.Reset();
    UE_LOG(LogQilan,Display,TEXT("QILAN_PHOTOMETER %d cells"),DaylightMeter.Num());
    Utilities=MakeShared<FQilanGrid>(*this);
    Hands=MakeShared<FQilanHands>(*this);
    LaundryRoom=MakeShared<FQilanLaundry>(*this);
    TaskOptics=MakeShared<FQilanTaskOptics>(*this);
    Stride=MakeShared<FQilanStride>(*this);
    Rally=MakeShared<FQilanRally>(*this);
    MusicRoom=MakeShared<FQilanScore>(*this);
    if(!MusicRoom->Load(W))return false;
    Plumbing=MakeShared<FQilanPlumbing>(*this);
    Dew=MakeShared<FQilanDew>(*this);
    Showers=MakeShared<FQilanRain>(*this);
    Portals=MakeShared<FQilanPortal>(*this);
    Facilities=MakeShared<FQilanHome>(*this);
    Galley=MakeShared<FQilanGalley>(*this);
    Espresso=MakeShared<FQilanEspresso>(*this);
    Ice=MakeShared<FQilanIce>(*this);
    River=MakeShared<FQilanRiver>(*this);
    Jade=MakeShared<FQilanJade>(*this);
    CueTable=MakeShared<FQilanCue>(*this);
    LocalLamps=MakeShared<FQilanLamplight>(*this);
    Office=MakeShared<FQilanStudySeat>(*this);
    if(!LocalLamps->Setup(W))return false;
    StudyDesk=MakeShared<FQilanDesk>(*this);
    RoomLink=FQilanRoomLink::Start(*this);
    if(!RoomLink)return false;
    Finder=MakeShared<FQilanFinder>(*this);
    GrandTour=MakeShared<FQilanGT>(*this);
    Feeder=MakeShared<FQilanFeeder>(*this);
    Weather=MakeShared<FQilanSquall>(*this);
    Pots=MakeShared<FQilanSprig>(*this);
    if(!Pots->Setup(W))return false;
    Irrigation=MakeShared<FQilanIrrigation>(*this);
    if(W->HasField(TEXT("irrigation")) && !Irrigation->Setup(W))return false;
    Water=MakeShared<FQilanWater>();
    if(W->HasField(TEXT("basins")) && !Water->Setup(W))return false;
    Site=GetWorld()->SpawnActor<AActor>();
    USceneComponent* R=NewObject<USceneComponent>(Site,TEXT("GardenDatum"));
    R->SetMobility(EComponentMobility::Static);
    Site->SetRootComponent(R); Site->AddInstanceComponent(R); R->RegisterComponent();
    TArray<FValue> Cameras=W->GetArrayField(TEXT("views"));
    GalleryCount=Cameras.Num();
    if(W->HasField(TEXT("seats")))Cameras.Append(W->GetArrayField(TEXT("seats")));
    for(const FValue& Val:Cameras)
    {
        const FRecord& V=Val->AsObject();
        const FVector Eye=Vec(V->GetArrayField(TEXT("pos")),100);
        const FVector Aim=Vec(V->GetArrayField(TEXT("aim")),100);
        const float Mark=Number(V,TEXT("focus"))*100.f;
        Stations.Add(FStation{String(V,TEXT("key")),Eye,(Aim-Eye).Rotation(),
            Number(V,TEXT("fov"),75),Number(V,TEXT("hour"),16),
            Number(V,TEXT("fStop")),Mark>0?Mark:float((Aim-Eye).Size())});
        const TArray<FValue>* Hours = nullptr;
        const bool Marked=V->TryGetArrayField(TEXT("seasonHours"),Hours) && Hours && Hours->Num()==4;
        FStation& Stamp=Stations.Last();
        if(Stamp.Name==TEXT("G1Kettle")){
            // Follow the whole tea route from one position, including the sink and the cup.
            const FVector WorkArea(2962.,948.,96.);
            Stamp.Eye=FVector(3072.,891.,142.);
            Stamp.Aim=(WorkArea-Stamp.Eye).Rotation();
            Stamp.Fov=84.f;
            Stamp.FocusCm=float(FVector::Dist(WorkArea,Stamp.Eye));
        }
        V->TryGetBoolField(TEXT("seat"),Stamp.Seat);
        if(Stamp.Seat)Stamp.Caption=String(V,TEXT("title")).ReplaceCharWithEscapedChar();
        if(Stamp.Seat)Stamp.SeatDevice=QSeatAV::Device(String(V,TEXT("avZone")));
        const TArray<FValue>* Feet=nullptr;
        if(V->TryGetArrayField(TEXT("walk"),Feet) && Feet && Feet->Num()==3 &&
            V->TryGetBoolField(TEXT("fly"),Stamp.FreeLens))
        {
            Stamp.Walk=Vec(*Feet,100.);
            Stamp.HasLanding=!Stamp.Walk.ContainsNaN();
        }
        for(int32 J=0;J<4;++J)
        {
            const double Time=Marked ? (*Hours)[J]->AsNumber() : Stamp.PreferredHour;
            Stamp.Hours[J]=(Time>=0. && Time<24.) ? float(Time) : Stamp.PreferredHour;
        }
    }
    for(const FValue& Val:W->GetArrayField(TEXT("solids")))
    {
        const auto& A=Val->AsArray();
        const double Y=FMath::DegreesToRadians(A[2]->AsNumber());
        Solids.Add(FFootprint{Vec(A[0]->AsArray(),100),Vec(A[1]->AsArray(),50),FMath::Cos(Y),FMath::Sin(Y)});
    }
    if(W->HasField(TEXT("lensRails")))
    {
        for(const FValue& V:W->GetArrayField(TEXT("lensRails")))
        {
            const auto& A=V->AsArray();
            LensRails.Add(FFootprint{Vec(A[0]->AsArray(),100),Vec(A[1]->AsArray(),50),1.,0.});
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_LENS_CLEARANCE %d"),LensRails.Num());
    }
    if(W->HasField(TEXT("bathSupports")))
    {
        for(const FValue& V:W->GetArrayField(TEXT("walkOnly")))WalkOnly.Add(int32(V->AsNumber()));
        for(const FValue& V:W->GetArrayField(TEXT("bathSupports")))
        {
            const auto& A=V->AsArray();
            const double Y=FMath::DegreesToRadians(A[2]->AsNumber());
            BathSupports.Add(FFootprint{Vec(A[0]->AsArray(),100),Vec(A[1]->AsArray(),50),FMath::Cos(Y),FMath::Sin(Y)});
        }
    }
    if(W->HasField(TEXT("handSupports")))
    {
        for(const FValue& V:W->GetArrayField(TEXT("handSupports")))
        {
            const auto& A=V->AsArray();
            const double Y=FMath::DegreesToRadians(A[2]->AsNumber());
            HandSupports.Add(FFootprint{Vec(A[0]->AsArray(),100),Vec(A[1]->AsArray(),50),FMath::Cos(Y),FMath::Sin(Y)});
        }
    }
    TMap<FString,TArray<FTransform>> Groups;
    for(const FValue& Val:W->GetArrayField(TEXT("objects")))
    {
        const auto& A=Val->AsArray();
        // This glass dries upside down on its rim. Convert the two
        // negative axes to the equivalent proper rotation before Chaos
        // builds its convex shell. Every other prop keeps its own pose.
        const FString Entry=A[0]->AsString();
        if((Entry==TEXT("RackTumbler") || Entry.StartsWith(TEXT("RackTumbler_"))) &&
           Vec(A[3]->AsArray()).Equals(FVector(1.,-1.,-1.),.000001))
        {
            Groups.FindOrAdd(Entry).Emplace(FRotator(0,A[2]->AsNumber(),180.),Vec(A[1]->AsArray(),100),FVector(1.));
            continue;
        }
        Groups.FindOrAdd(A[0]->AsString()).Emplace(FRotator(0,A[2]->AsNumber(),0),Vec(A[1]->AsArray(),100),Vec(A[3]->AsArray()));
    }
    TMap<FString,UMaterialInstanceDynamic*> Styles;
    RoomLink->ArrangeKit(Groups);
    constexpr bool bRefitGym=true;
    const FRecord& Materials=W->GetObjectField(TEXT("materials"));
    int32 Count=0, Missing=0,Stems=0;
    UStaticMeshComponent* RetiredRail=nullptr;
    for(const FValue& Row:W->GetArrayField(TEXT("meshes")))
    {
        const FRecord& Data=Row->AsObject();
        const FString Key=String(Data,TEXT("name"));
        const FString Layer=String(Data,TEXT("layer"));
        const FString Months=String(Data,TEXT("season"));
        const FString Art=(Key==TEXT("Gate") || Key==TEXT("Board"))?TEXT("RL_")+Key:Key;
        const FString Path=FString::Printf(TEXT("/Game/Qilan/Meshes/SM_%s.SM_%s"),*Art,*Art);
        const TArray<FTransform>* Transforms=Groups.Find(Key);
        if(!Transforms || Transforms->IsEmpty())continue;
        UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
        if(!Mesh)
        {
            UE_LOG(LogQilan,Error,TEXT("No mesh %s"),*Path);++Missing;continue;
        }
        const FName ID(*(TEXT("Q_")+Key));
        UInstancedStaticMeshComponent* Instances=Transforms->Num()>1 ? NewObject<UInstancedStaticMeshComponent>(Site,ID):nullptr;
        UStaticMeshComponent* Object=Instances?static_cast<UStaticMeshComponent*>(Instances):NewObject<UStaticMeshComponent>(Site,ID);
        Site->AddInstanceComponent(Object);
        if(Key==TEXT("RallySled"))RetiredRail=Object;
        Object->SetupAttachment(R);
        const bool RunningGear=Data->HasField(TEXT("stridePart"));
        const bool Sliding=Data->HasField(TEXT("slide"));
        const bool ExteriorLeaf=Data->HasField(TEXT("portal"));
        const bool Shutter=Data->HasField(TEXT("louvre"));
        const bool Hoist=Data->HasField(TEXT("hoist"));
        bool IsCabSkin=false;
        const bool ChairPart=Data->HasField(TEXT("chairPart"));
        const bool Interactive=ChairPart || Data->HasField(TEXT("joint")) || Data->HasField(TEXT("body")) || Data->HasField(TEXT("draught"));
        const bool Shoots=Layer==TEXT("Shoots");
        const bool Roller=Data->HasField(TEXT("shade"));
        const bool Breaker=Data->HasField(TEXT("breaker"));
        const bool WorkFan=Data->HasField(TEXT("wheel"));
        const bool Domestic=Data->HasField(TEXT("domestic"));
        const bool RinsePart=Data->HasField(TEXT("laundry"));
        const bool GalleyPart=Key.StartsWith(TEXT("CookMove")) || Key.StartsWith(TEXT("CookRead")) ||
            Key.StartsWith(TEXT("HobDisc")) || Key==TEXT("HobConsole");
        const FString GardenPart=String(Data,TEXT("irrigate"));
        const FString FloePart=String(Data,TEXT("floePart"));
        const FString BrewPart=String(Data,TEXT("brewPart"));
        const FString RiverPart=String(Data,TEXT("riverPart"));
        const FString JadePart=String(Data,TEXT("jadePart"));
        const FString CuePart=String(Data,TEXT("cuePart"));
        const FString CoupePart=String(Data,TEXT("gtPart"));
        const FString FeedPart=String(Data,TEXT("feedPart"));
        const bool Service=Data->HasField(TEXT("utilityPart"));
        const bool Instrument=Data->HasField(TEXT("musicPart"))||Data->HasField(TEXT("musicStick"))||Data->HasField(TEXT("musicBow"));
        const bool Animated=Instrument || Service || !CuePart.IsEmpty() || !FloePart.IsEmpty() || !FeedPart.IsEmpty() || !RiverPart.IsEmpty() || !JadePart.IsEmpty() || !BrewPart.IsEmpty() || !CoupePart.IsEmpty() || !GardenPart.IsEmpty() || GalleyPart || RinsePart || Data->HasField(TEXT("tap")) || Data->HasField(TEXT("rain")) || Domestic || WorkFan || Shoots || Roller || Breaker || Interactive || Hoist || Sliding || ExteriorLeaf || Shutter || Data->HasField(TEXT("gardenMotion"));
        Object->SetMobility(Animated?EComponentMobility::Movable:EComponentMobility::Static);
        Object->SetStaticMesh(Mesh);
        if(Key==TEXT("Gate") && Mesh->GetName()==TEXT("SM_RL_Gate"))
        {
            // Dedicated fixed entrance, 34,798 design triangles and 13 sections.
            // It is frequently seen before I/O can supply fine cluster pages.
            // The build specifies an unsimplified, zero-error conventional LOD0.
            const int32 GateFaces56=Mesh->GetNumTriangles(0);
            const int32 GateSlots56=Mesh->GetNumSections(0);
            const bool Full56=GateFaces56>=34624 && GateFaces56<=34798 && GateSlots56==13;
            const bool Select56=Full56 && !FParse::Param(FCommandLine::Get(),TEXT("QGatePages56"));
            if(Select56)
            {
                Object->SetForcedLodModel(1);
                Object->SetForceDisableNanite(true);
            }
            UE_LOG(LogQilan,Display,TEXT("QILAN_ENTRY56 key=Gate faces=%d sections=%d fixed=%d lod=%d"),
                GateFaces56,GateSlots56,int32(Object->IsForceDisableNanite()),Object->GetForcedLodModel());
        }
        if(Data->HasField(TEXT("keycaps")))
        {
            // Only the legends and stems move. Never re-fit a moving
            // collision shape for a small elastomer stroke.
            Object->SetEvaluateWorldPositionOffset(true);
        }
        Object->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Object->SetGenerateOverlapEvents(false);
        Object->SetCanEverAffectNavigation(false);
        const bool Distant=Layer==TEXT("Horizon") || Layer==TEXT("Massif");
        const bool Herb=Key.StartsWith(TEXT("Turf")) || Key.StartsWith(TEXT("FineEdge")) || Key.StartsWith(TEXT("Fringe")) || Key.StartsWith(TEXT("BackBrome"));
        Object->SetCastShadow(Layer!=TEXT("glass") && Layer!=TEXT("water") && !Distant && !Herb);
        if(Shoots)
        {
            Object->SetBoundsScale(1.13f);
            Object->SetEvaluateWorldPositionOffset(true);
            // Set the initial ray tracing flag before this component has a scene proxy.
            // Only the flowers at the main mirror need a dynamic BLAS in normal operation.
            bool bMirrorStems=Key==TEXT("WhiteFlowers_Shoots");
#if !UE_BUILD_SHIPPING
            if(FParse::Param(FCommandLine::Get(),TEXT("Unattended")) &&
               FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")) &&
               FCString::Strifind(FCommandLine::Get(),TEXT("QShots=")) &&
               !FCString::Strifind(FCommandLine::Get(),TEXT("URL=")))
            {
                if(FParse::Param(FCommandLine::Get(),TEXT("QVanityStill")))bMirrorStems=false;
                else if(FParse::Param(FCommandLine::Get(),TEXT("QReflectPosies")))bMirrorStems=!Instances;
                UE_LOG(LogQilan,Display,TEXT("QILAN_POSY id=%s init=%d count=%d"),
                    *Key,int32(bMirrorStems),Transforms->Num());
            }
#endif
            Object->bEvaluateWorldPositionOffsetInRayTracing=bMirrorStems;
            Stems+=Transforms->Num();
        }
        if(Distant || Herb)
        {
            Object->SetVisibleInRayTracing(false);
            Object->SetAffectDistanceFieldLighting(false);
            Object->SetAffectDynamicIndirectLighting(false);
        }
        if(Layer==TEXT("glass") || Layer==TEXT("water"))
        {
            Object->SetAffectDistanceFieldLighting(false);
            Object->SetTranslucentSortPriority(Layer==TEXT("glass")?2:1);
        }
        if(Instances)
        {
            Instances->InstancingRandomSeed=int32((GetTypeHash(Key)&0x7fffffffu)|1u);
            Instances->AddInstances(*Transforms,false,false,false);
        }
        else Object->SetRelativeTransform((*Transforms)[0]);
        if(Layer==TEXT("GTWell"))Object->SetLightingChannels(true,false,true);
        if(Layer==TEXT("MapInsert") || Layer==TEXT("MapLiner"))Object->SetLightingChannels(true,true,false);
        if(Instrument)
        {
            if(Instances||!MusicRoom->Add(Data,Object,(*Transforms)[0]))return false;
        }
        if(Data->HasField(TEXT("rallyPart")))
        {
            Object->SetMobility(EComponentMobility::Movable);
            Object->SetAffectDistanceFieldLighting(false);
            // Only the home bat sees the floor and end-wall returns.
            // The separate hands, sleeves, ball, net and top stay on channel 0.
            if(Key==TEXT("RallyHand"))Object->SetLightingChannels(true,false,true);
            if(!Rally->Add(Key,Object,*Transforms))return false;
        }
        if(RunningGear)
        {
            Object->SetMobility(EComponentMobility::Movable);
            if(!Stride->Add(Key,Object,*Transforms))return false;
            Object->SetAffectDistanceFieldLighting(false);
            // 205 sub-millimetre mouldings lie on the solid shadow caster.
            // The underlying tread, rails, buckle and strap cast normally.
            if(Key==TEXT("StrideCleat"))
            {
                Object->SetCastShadow(false);
                Object->SetAffectDynamicIndirectLighting(false);
            }
        }
        if(WorkFan && !InstallWorkFans(Instances,*Transforms,Data->GetObjectField(TEXT("wheel"))))return false;
        if(!Months.IsEmpty())
        {
            Object->SetVisibility(Months.Contains(Month(Season)));
            Seasonal.Add(FSeasonGroup{Object,Months});
        }
        if(Key==TEXT("Rill") || Key.StartsWith(TEXT("Rill_")) || Key.StartsWith(TEXT("RillHead")) || Key.StartsWith(TEXT("Mistlets")))Spouts.Add(Object);
        FGardenMotion* Motion=nullptr;
        if(Roller || Breaker)
        {
            if(Instances)return false;
            FDrive& Motor=(Roller?Blind:WallSwitches).AddDefaulted_GetRef();
            Motor.Model=Object;Motor.Home=(*Transforms)[0];
            if(Roller)
            {
                Motor.LowerBar=String(Data,TEXT("shade"))==TEXT("Bar");
                Motor.Stroke=100.*Number(Data,TEXT("drop"));
                if(Motor.Stroke<1. || Motor.Stroke>300.)return false;
            }
            else
            {
                Motor.Channel=Data->GetIntegerField(TEXT("breaker"));
                if(Motor.Channel<0 || Motor.Channel>=15)return false;
            }
            Object->SetAffectDistanceFieldLighting(false);
        }
        else if(Hoist)
        {
            const auto& H=Data->GetArrayField(TEXT("hoist"));
            if(Instances || H.Num()!=3)return false;
            auto& Part=CarParts.AddDefaulted_GetRef();
            Part.Model=Object; Part.Home=(*Transforms)[0];
            Part.Kind=int32(H[0]->AsNumber());Part.Floor=int32(H[1]->AsNumber());Part.Stroke=H[2]->AsNumber()*100.;
            // The two landing door banks and hall telltales stay in the building.
            // The moving liner, telescoping leaves and display have their own
            // light receivers, independent of the slab they are passing.
            IsCabSkin=Part.Kind==0 || Part.Kind==1 || Part.Kind==4 || Part.Kind==5 || Part.Kind==7 || Part.Kind==9;
            if(IsCabSkin)Object->SetLightingChannels(false,true,false);
            Object->SetAffectDistanceFieldLighting(false);
        }
        else if(!FeedPart.IsEmpty())
        {
            if(Instances || !Feeder->Add(FeedPart,Object,(*Transforms)[0]))return false;
            Object->SetAffectDistanceFieldLighting(false);
        }
        else if(!CoupePart.IsEmpty())
        {
            if(Instances || !GrandTour->Add(CoupePart,Object,(*Transforms)[0]))return false;
            Object->SetAffectDistanceFieldLighting(false);
        }
        else if(ExteriorLeaf)
        {
            const auto& Spec=Data->GetArrayField(TEXT("portal"));
            if(Instances || Spec.Num()!=4 || !Portals->Add(Key,Object,(*Transforms)[0],Spec[0]->AsString(),
                Spec[1]->AsNumber(),Spec[2]->AsNumber(),Spec[3]->AsNumber()))return false;
            Object->SetAffectDistanceFieldLighting(false);
            if(Spec[0]->AsString()!=TEXT("pivot"))Object->SetTranslucentSortPriority(2);
        }
        else if(Sliding)
        {
            const auto& Spec=Data->GetArrayField(TEXT("slide"));
            if(Instances || Spec.Num()!=3)return false;
            FSlider& Door=Sliders.AddDefaulted_GetRef();
            Door.Panel=Object;
            Door.Name=Key;
            Door.Closed=(*Transforms)[0];
            Door.Travel=Spec[0]->AsNumber()*100.;
            Door.HalfWidth=Spec[1]->AsNumber()*50.;
            Door.Height=Spec[2]->AsNumber()*100.;
            Object->SetAffectDistanceFieldLighting(false);
        }
        else if(Shutter)
        {
            if(!Instances || Instances->GetInstanceCount()!=Transforms->Num())return false;
            auto& Assembly=SolarScreens.AddDefaulted_GetRef();
            Assembly.Blades=Instances;
            Assembly.Pivots=*Transforms;
            Assembly.Bay=Data->GetIntegerField(TEXT("louvre"));
            if(Assembly.Bay<0 || Assembly.Bay>2)return false;
            Object->SetAffectDistanceFieldLighting(false);
        }
        else if(Data->HasField(TEXT("gardenMotion")))
        {
            const auto& Spec=Data->GetArrayField(TEXT("gardenMotion"));
            if(Instances || Spec.Num()!=6)return false;
            Motion=&GardenMotion.AddDefaulted_GetRef();Motion->Model=Object;
            Motion->Rest=(*Transforms)[0];
            Motion->Type=Spec[0]->AsNumber();Motion->Rx=Spec[1]->AsNumber();Motion->Ry=Spec[2]->AsNumber();
            Motion->Speed=Spec[3]->AsNumber();Motion->Start=Spec[4]->AsNumber();Motion->Seed=Spec[5]->AsNumber();
            Object->SetAffectDistanceFieldLighting(false);
            Object->SetBoundsScale(1.45f);
        }
        if(Key.StartsWith(TEXT("Mistlets")) || Key.StartsWith(TEXT("RillHead")))
        {
            Object->SetBoundsScale(6.f); Object->SetCastShadow(false); Object->SetAffectDistanceFieldLighting(false);
            Object->SetVisibleInRayTracing(false);
        }
        for(int32 Index=0;Index<Mesh->GetStaticMaterials().Num();++Index)
        {
            const FString Name=Mesh->GetStaticMaterials()[Index].MaterialSlotName.ToString();
            const FRecord* D=nullptr;
            if(!Materials->TryGetObjectField(Name,D) || !D)continue;
            if(Name==TEXT("StrideLCD") || Name==TEXT("StridePilot"))
            {
                auto* Readout=UMaterialInstanceDynamic::Create(Object->GetMaterial(Index),Site);
                Object->SetMaterial(Index,Readout);
                Stride->Bind(Name,Readout);
                continue;
            }
            if(Name==TEXT("FinderLCD"))
            {
                auto* Monitor=UMaterialInstanceDynamic::Create(Object->GetMaterial(Index),Site);
                Object->SetMaterial(Index,Monitor);
                Finder->Bind(Monitor);
                continue;
            }
            const FString Family=String(*D,TEXT("season"));
            const bool Glow=(*D)->HasField(TEXT("glow"));
            const FString Style=String(*D,TEXT("style"));
            if(Style==TEXT("poolbed") || Style==TEXT("shoal"))
            {
                auto* Wet=UMaterialInstanceDynamic::Create(Object->GetMaterial(Index),Site);
                Object->SetMaterial(Index,Wet);
                Water->Bind(Wet,Name);
                if(Name.StartsWith(TEXT("Lane")))LaneBed.Add(Wet);
                else Refracted.Add(Wet);
                if(Motion)Motion->Scales=Wet;
                continue;
            }
            const bool Windy=Shoots || (Style==TEXT("floret") && Family==TEXT("shrub")) || Style==TEXT("bough") || Style==TEXT("water") || Style==TEXT("hydro") || Style==TEXT("leaf") || Style==TEXT("sward") || Style==TEXT("flower") || Style==TEXT("sprig");
            const bool Transfer=Style==TEXT("base") || Style==TEXT("base2") || Style==TEXT("surface") ||
                Style==TEXT("surface2") || Style==TEXT("reflector") || Style==TEXT("bough") || Style==TEXT("soffit") || Style==TEXT("riprap") || Style==TEXT("print") || Style==TEXT("fabric") || Style==TEXT("worsted") || Style==TEXT("sheer") || Style==TEXT("floret") || Style==TEXT("quarry") ||
                Style==TEXT("flower") || Style==TEXT("sprig") || Style==TEXT("leaf") || Style==TEXT("sward") || Style==TEXT("thatch");
            if(Family.IsEmpty() && !Glow && !Windy && !Transfer && Style!=TEXT("horizon") && Name!=TEXT("Glass"))continue;
            // The cabin and lobbies share nominal finishes, never an instance.
            // The baked building volume contains the empty shaft, not the car.
            const bool bHomeRubber=Key==TEXT("RallyHand") &&
                (Name==TEXT("RallyEbony") || Name==TEXT("RallyRed"));
            const TCHAR* const GymKey=bRefitGym && Style==TEXT("surface")?QGymFinish::Slot(Key,Name):nullptr;
            const bool bLetters56=Key==TEXT("Gate") && Name==TEXT("Brass") &&
                !FParse::Param(FCommandLine::Get(),TEXT("QRawLetters56"));
            UMaterialInstanceDynamic*& Inst=Styles.FindOrAdd(bLetters56?FString(TEXT("GateSatin56")):
                GymKey?FString(GymKey):bHomeRubber?FString(TEXT("Home_"))+Name:
                GardenPart.StartsWith(TEXT("pilot"))?Key+Name:IsCabSkin?TEXT("CarLocal_")+Name:Name);
            if(!Inst)
            {
                Inst=UMaterialInstanceDynamic::Create(Object->GetMaterial(Index),Site);
                if(bLetters56 && Inst)
                {
                    // Keep the source hairline and ARM maps, with a fine satin finish
                    // only on the raised gate lettering. Other brasswork is unchanged.
                    Inst->SetScalarParameterValue(TEXT("NormalStrength"),.245f);
                    Inst->SetScalarParameterValue(TEXT("Finish"),.405f);
                    Inst->SetScalarParameterValue(TEXT("FieldFinish"),.404f);
                    Inst->SetScalarParameterValue(TEXT("Metal"),.836f);
                    Inst->SetScalarParameterValue(TEXT("MarkSize"),8.47f);
                    Inst->SetScalarParameterValue(TEXT("MarkScale"),4.84f);
                    Inst->SetVectorParameterValue(TEXT("Pigment"),FLinearColor(.759f,.456f,.184f,1.f));
                    UE_LOG(LogQilan,Display,TEXT("QILAN_ENTRY56 satin=%s slot=%d"),*Name,Index);
                }
                if(bHomeRubber)
                {
                    // The two rubber sheets have different underlays.
                    // Do not share changes with the automated return bat.
                    const bool bReverse=Name==TEXT("RallyEbony");
                    if(bReverse)
                        Inst->SetVectorParameterValue(TEXT("Pigment"),FLinearColor(.011776f,.01344f,.015872f));
                    Inst->SetScalarParameterValue(TEXT("CourtSpecular"),bReverse?.424f:.347f);
                    Inst->SetScalarParameterValue(TEXT("Finish"),bReverse?.543f:.573f);
                    Inst->SetScalarParameterValue(TEXT("NormalStrength"),bReverse?1.21f:1.28f);
                }
                if(Name==TEXT("RallyIndigo"))
                {
                    // Low-glare blue paint with the existing roller and scuff maps.
                    Inst->SetScalarParameterValue(TEXT("NormalStrength"),.74f);
                    Inst->SetScalarParameterValue(TEXT("CourtSpecular"),.230f);
                    Inst->SetScalarParameterValue(TEXT("Finish"),.848f);
                }
                if(Name==TEXT("Mirror") && !Dew->Bind(Inst))return false;
                if(Name==TEXT("DeskView") || Name==TEXT("WorkGauge"))StudyDesk->Bind(Name,Inst,Object);
                if(Name==TEXT("FitnessDarkTread"))Stride->Bind(Name,Inst);
                if(Style==TEXT("hydro"))Water->Bind(Inst,Name);
                if(Style==TEXT("sward") || Style==TEXT("thatch"))Irrigation->Bind(Inst,false);
                if(Name==TEXT("OrchardSnow"))Irrigation->Bind(Inst,true);
                if(Name==TEXT("Pool") && Style==TEXT("hydro"))Irrigation->BindIce(Inst);
                if((*D)->HasField(TEXT("raincoat"))){Weather->Bind(Inst);Irrigation->BindWinter(Inst);}
                if((*D)->HasField(TEXT("rootwell")))Pots->Bind(Inst);
                if(Name==TEXT("Pond"))PondSurface=Inst;
                // UE single-layer scattering includes outdoor sky irradiance,
                // even with a solid ceiling. The indoor lane receives light
                // through its lit bed, side jets, ripple caustics and reflected
                // ceiling panels. Keep the physical depth term and refraction.
                if(Name==TEXT("LaneWater"))
                {
                    Inst->SetVectorParameterValue(TEXT("VolumeScattering"),FLinearColor(0.f,0.f,0.f,1.f));
                    Inst->SetVectorParameterValue(TEXT("VolumeAbsorption"),FLinearColor(.0035f,.00098f,.00087f,1.f));
                }
                if(Name==TEXT("Glass"))ExteriorLite=Inst;
                FDisplayMaterial& Skin=Skins.AddDefaulted_GetRef();
                const FString Source=String(*D,TEXT("source"));
                Skin.Item=Inst;Skin.Name=Source.IsEmpty()?Name:Source;
                Skin.Family=Family;Skin.Luminous=Glow;Skin.Windy=Windy;Skin.Transfer=Transfer && !IsCabSkin;
                if(IsCabSkin && Transfer)Inst->SetVectorParameterValue(TEXT("SkyFlux"),FLinearColor::Black);
                if(Glow)
                {
                    Skin.Zone=IsCabSkin?FName(TEXT("InsideLift")):FName(*String(*D,TEXT("lampZone")));
                    Skin.Mode=FName(*String(*D,TEXT("lampMode")));
                    Skin.Circuit=int32(Number(*D,TEXT("circuit"),-1));
                    Skin.Layer=int32(Number(*D,TEXT("lampLayer")));
                    Skin.LampSlot=LocalLamps->Surface(Name);
                    Skin.Screen=Style==TEXT("display");
                    const FString Monitor=String(*D,TEXT("av"));
                    if(Monitor==TEXT("Salon"))Skin.Device=0;
                    else if(Monitor==TEXT("Suite"))Skin.Device=1;
                    else if(Monitor==TEXT("Cinema"))Skin.Device=2;
                    else if(Monitor==TEXT("Ktv"))Skin.Device=3;
                    else if(Monitor==TEXT("Gym"))Skin.Device=4;
                    if(Name==TEXT("HifiJewel") || Name==TEXT("DialLight"))Skin.Device=0;
                    if(Name==TEXT("PowerMark"))Skin.Device=1;
                    if(Name==TEXT("SuiteImage") || Name==TEXT("ClubScope"))
                        Inst->SetVectorParameterValue(TEXT("ScreenRest"),FLinearColor(.51f,.514f,.497f));
                }
            }
            Object->SetMaterial(Index,Inst);
            RoomLink->Bind(Name,Inst,Object,Index);
        }
        // A second, single-sided raster view of the same grid. No geometric copy:
        // reverse winding only, without negating UVs, WPO, transforms or WaveRect.
        if(!Instances && Layer==TEXT("water") && Mesh->GetStaticMaterials().Num()==1)
        {
            const FString Top=Mesh->GetStaticMaterials()[0].MaterialSlotName.ToString();
            const bool bInHall=Top==TEXT("LaneWater");
            const FString Back=bInHall?TEXT("LaneReturn"):TEXT("PoolReturn");
            if((bInHall || Top==TEXT("Pool")) && Materials->HasField(Back))
            {
                const FString Asset=FString::Printf(TEXT("/Game/Qilan/Materials/MI_%s.MI_%s"),*Back,*Back);
                UMaterialInterface* Parent=LoadObject<UMaterialInterface>(nullptr,*Asset);
                if(!Parent)
                {
                    UE_LOG(LogQilan,Error,TEXT("Missing pool underside %s"),*Asset);
                    return false;
                }
                auto* Face=NewObject<UStaticMeshComponent>(Site,FName(*(TEXT("Q_")+Back)));
                Site->AddInstanceComponent(Face);
                Face->SetupAttachment(R);
                Face->SetMobility(EComponentMobility::Static);
                Face->SetStaticMesh(Mesh);
                Face->SetRelativeTransform((*Transforms)[0]);
                Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Face->SetGenerateOverlapEvents(false);
                Face->SetCanEverAffectNavigation(false);
                Face->SetReverseCulling(true);
                Face->SetCastShadow(false);
                Face->SetAffectDistanceFieldLighting(false);
                Face->SetAffectDynamicIndirectLighting(false);
                Face->SetVisibleInRayTracing(false);
                Face->SetTranslucentSortPriority(1);
                Face->SetEvaluateWorldPositionOffset(true);
                auto* ReturnMID=UMaterialInstanceDynamic::Create(Parent,Site);
                Face->SetMaterial(0,ReturnMID);
                Water->Bind(ReturnMID,Back);
                FDisplayMaterial& BackSkin=Skins.AddDefaulted_GetRef();
                BackSkin.Item=ReturnMID;BackSkin.Name=Back;
                BackSkin.Windy=true;BackSkin.Transfer=false;BackSkin.Luminous=false;
                if(bInHall)LaneBed.Add(ReturnMID);
                else Refracted.Add(ReturnMID);
                Face->SetVisibility(false);
                if(bInHall)LaneReturnFace=Face;
                else PoolReturnFace=Face;
                Face->RegisterComponent();
                UE_LOG(LogQilan,Display,TEXT("QILAN_IMMERSION %s grid=%s"),*Back,*Key);
            }
        }

        Object->RegisterComponent(); Count+=Transforms->Num();
        RoomLink->KitPart(Key,Object,Data);
        if(Service && (Instances || !Utilities->Attach(Object,Data->GetObjectField(TEXT("utilityPart")))))
        {
            UE_LOG(LogQilan,Error,TEXT("QILAN_SERVICE_INVALID %s"),*Key);
            return false;
        }
        if(!GardenPart.IsEmpty() && !Irrigation->Attach(GardenPart,Object))return false;
        if(Domestic)Facilities->Add(Object,Data);
        if(GalleyPart)Galley->Bind(Key,Object);
        if(!FloePart.IsEmpty() && (Instances || !Ice->Attach(FloePart,Object)))return false;
        if(!BrewPart.IsEmpty() && (Instances || !Espresso->Attach(BrewPart,Object)))return false;
        if(!RiverPart.IsEmpty() && !River->Attach(RiverPart,Object))return false;
        if(!JadePart.IsEmpty() && !Jade->Attach(JadePart,Object))return false;
        if(!CuePart.IsEmpty() && (Instances||!CueTable->Attach(CuePart,Object)))return false;
        if(ChairPart)
        {
            if(!Office->Add(Object,*Transforms,Data))return false;
            Object->SetAffectDistanceFieldLighting(false);
        }
        else if(Interactive)Hands->Add(Object,Data);
        if(Interactive && Data->HasField(TEXT("body")) &&
           Data->GetArrayField(TEXT("body"))[0]->AsString()==TEXT("RimeTumbler"))
            Object->SetTranslucentSortPriority(3);
        if(RinsePart && !LaundryRoom->Add(Object,Instances,*Transforms,Data))return false;
        if(Data->HasField(TEXT("tap")) && (Instances || !Plumbing->Add(Object,Data->GetObjectField(TEXT("tap")))))return false;
        if(Data->HasField(TEXT("rain")) && (Instances || !Showers->Add(Object,Data->GetObjectField(TEXT("rain")))))return false;
    }
    if(!RoomLink->LoadKit())return false;
    if(bRefitGym)QGymFinish::Apply(Styles);
    UE_LOG(LogQilan,Display,TEXT("QILAN_POCKETS sliding=%d"),Sliders.Num());
    int32 WorkFanCount=0;
    for(const auto& Bank:WorkRotorBanks)WorkFanCount+=Bank.Mounts.Num();
    UE_LOG(LogQilan,Display,TEXT("QILAN_WORK_FANS banks=%d rotors=%d"),WorkRotorBanks.Num(),WorkFanCount);
    int32 LouverCount=0;
    for(const auto& Screen:SolarScreens)LouverCount+=Screen.Pivots.Num();
    UE_LOG(LogQilan,Display,TEXT("QILAN_SCREENS groups=%d blades=%d"),SolarScreens.Num(),LouverCount);
    UE_LOG(LogQilan,Display,TEXT("QILAN_WATER dynamic=%d caustics=%d"),GardenMotion.Num(),Refracted.Num());
    Residents=MakeShared<FRobotResidents>(*this);
    if(!Residents->Load())return false;
    // The old rail was a static piece and two unrelated broad-phase rows.
    // Preserve row ordinals for existing furniture, lift and fixture bindings.
    if(RetiredRail && TableRobot(0)){
        RetiredRail->SetVisibility(false);
        RetiredRail->SetHiddenInGame(true);
        RetiredRail->SetCastShadow(false);
        RetiredRail->SetVisibleInRayTracing(false);
        RetiredRail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        TArray<FValue> SkipCloth=W->GetArrayField(TEXT("walkOnly"));
        int32 RetiredCount=0;
        for(int32 I=0;I<Solids.Num();++I){
            auto& B=Solids[I];
            if(FMath::Abs(B.C)>.00001 || FMath::Abs(B.S+1.)>.00001)continue;
            const bool Track=B.Center.Equals(FVector(2228.,56.,-693.4),.002) &&
                B.Half.Equals(FVector(137.2,21.3,9.55),.002);
            const bool Reach=B.Center.Equals(FVector(2271.1,56.,-629.5),.002) &&
                B.Half.Equals(FVector(125.4,57.95,55.95),.002);
            if(!Track && !Reach)continue;
            // Inert, zero-size sentinel below every accessible floor. The
            // hands cache preserves this slot as a disabled component too.
            B.Center=FVector(0.,0.,-4096.);
            B.Half=FVector::ZeroVector;
            SkipCloth.Add(MakeShared<FJsonValueNumber>(double(I)));
            ++RetiredCount;
        }
        W->SetArrayField(TEXT("walkOnly"),MoveTemp(SkipCloth));
        UE_LOG(LogQilan,Display,TEXT("QILAN_MOBILE_COURT barriers=%d"),RetiredCount);
        QRallyRelay::Install(Site.Get());
    }
    Cloth=MakeShared<FQilanClothSystem>();
    if(!Cloth->Load(Site,W))return false;
    WindTarget=WindGain;
    UE_LOG(LogQilan,Display,TEXT("QILAN_BOTANY rooted=%d dynamic shadow casters"),Stems);
    UpdateWind();
    for(const FValue& V:W->GetArrayField(TEXT("lights")))BuildLight(V->AsObject());
    UpdateCar(0.);
    Hands->Setup(W);
    if(!Utilities->Setup(W))return false;
    if(!Office->Setup())return false;
    Remote=MakeShared<FQilanRemote>(*this);
    Remote->Setup(W);
    if(!Stride->Setup())return false;
    if(!Rally->Setup())return false;
    if(!MusicRoom->Setup())return false;
    if(!LaundryRoom->Setup())return false;
    if(!Plumbing->Setup(W))return false;
    if(!Showers->Setup())return false;
    if(!Portals->Setup())return false;
    if(!GrandTour->Setup())return false;
    if(!Feeder->Setup())return false;
    Irrigation->Installed();
    if(!Weather->Setup())return false;
    Facilities->Setup();
    Galley->Setup();
    if(!River->Setup())return false;
    if(!Jade->Setup(W))return false;
    if(!CueTable->Setup())return false;
    if(!Espresso->Setup() || !Ice->Setup())return false;
    UE_LOG(LogQilan,Display,TEXT("QILAN_CAR parts=%d light=%d"),CarParts.Num(),int32(CarLamp.IsValid()));
    UE_LOG(LogQilan,Display,TEXT("QILAN_SITE transforms=%d missing=%d seasonGroups=%d lamps=%d solids=%d cameras=%d"),Count,Missing,Seasonal.Num(),Lamps.Num(),Solids.Num(),Stations.Num());
    return !Missing && !Stations.IsEmpty() && Count>0;
}

#if !UE_BUILD_SHIPPING
static bool QilanOfflineVisitCheck()
{
    static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("QVisitorsTest"))
        && FParse::Param(FCommandLine::Get(),TEXT("Unattended"))
        && FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))
        && !FCString::Strifind(FCommandLine::Get(),TEXT("URL="));
    return Enabled;
}
#endif

void AQilanPawn::BeginPlay()
{
    Super::BeginPlay();
    const TCHAR* Cmd=FCommandLine::Get();
    FParse::Value(Cmd,TEXT("QHour="),Hour);
    FParse::Value(Cmd,TEXT("QNorth="),SiteNorth);
    FParse::Value(Cmd,TEXT("QGardenGain="),GardenGain);
    GardenGain=FMath::Clamp(GardenGain,0.f,3.5f);
    FParse::Value(Cmd,TEXT("QSeason="),Season);
    FParse::Value(Cmd,TEXT("QEV="),ExposureTrim);
    FParse::Value(Cmd,TEXT("QWind="),WindGain);
    bStreaming=false;StreamFPS=0;
    bHelp=FParse::Param(Cmd,TEXT("QHelp"));
    Season=FMath::Clamp(Season,0,3);
    Hour=QSite::Wrap(Hour);
    // The editor owns the host window, process lifetime and Escape during PIE.
    const bool bDesktopGameWorld=GetWorld() && GetWorld()->WorldType==EWorldType::Game;
    if(!ReadSite())
    {
        UE_LOG(LogQilan,Error,TEXT("QILAN_LOAD_FAILED: check scene database, meshes and materials."));
        if(bDesktopGameWorld && (FCString::Strifind(Cmd,TEXT("QShots="))||FParse::Param(Cmd,TEXT("QVisitorsTest")))) FPlatformMisc::RequestExitWithStatus(false,3);
        return;
    }
    BuildWeather();
    ApplySeason();
    FParse::Value(Cmd,TEXT("QMood="),Mood);
    FParse::Value(Cmd,TEXT("QLines="),Circuits);
    FParse::Value(Cmd,TEXT("QTrim="),LightLevel);
    if(FParse::Value(Cmd,TEXT("QMedia="),Media))MediaOverride=31;
    Mood=FMath::Clamp(Mood,0,4);Media&=31;Circuits&=32767;
    MEP.SetZone(Circuits);
    LightLevel=FMath::Clamp(LightLevel,.05f,1.65f);
    UE_LOG(LogTemp,Display,TEXT("QILAN_BOARD switches=%d blind=%d jets=%d"),WallSwitches.Num(),Blind.Num(),Spouts.Num());
    FString View;
    if(!FParse::Value(Cmd,TEXT("QView="),View))View=TEXT("Garden");
    if(!View.IsEmpty())
    {
        for(int32 I=0;I<Stations.Num();++I)if(Stations[I].Name.Equals(View,ESearchCase::IgnoreCase))Station=I;
    }
    GoTo(Station,true);
    TickSystems(0.f,true);
    Clock(0,true);
    UpdateExposure(0,true);
    if(APlayerController* PC=Cast<APlayerController>(GetController()))
    {
        PC->SetShowMouseCursor(!bStreaming);
        if(!bStreaming)
        {
            FInputModeGameAndUI Mode;
            Mode.SetHideCursorDuringCapture(false);
            Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockOnCapture);
            PC->SetInputMode(Mode);
        }
    }
    FString Shots;
    if(bDesktopGameWorld && FParse::Value(Cmd,TEXT("QShots="),Shots) && FParse::Value(Cmd,TEXT("QFolder="),ShotFolder))
    {
        Shots.ParseIntoArray(ShotNames,TEXT("+"),true);
        IFileManager::Get().MakeDirectory(*ShotFolder,true);
        FParse::Value(Cmd,TEXT("QSettle="),ShotDelay);
        ShotDelay=FMath::Clamp(ShotDelay,20,900);
#if !UE_BUILD_SHIPPING
        // Keep paired hot/cold offline trials on an identical physical clock.
        int32 TestWater56=0;
        if(!StreamFPS && FParse::Param(Cmd,TEXT("RenderOffscreen")) &&
           FParse::Param(Cmd,TEXT("unattended")) && FParse::Param(Cmd,TEXT("QTeaTrace")) &&
           !FCString::Strifind(Cmd,TEXT("URL=")) && !FCString::Strifind(Cmd,TEXT("PixelStreaming")) &&
           Shots.StartsWith(TEXT("Hasami~")) && FParse::Value(Cmd,TEXT("QTeaLab56="),TestWater56) &&
           (TestWater56==18 || TestWater56==86))
        {
            FApp::SetFixedDeltaTime(1./60.);
            FApp::SetUseFixedTimeStep(true);
            UE_LOG(LogQilan,Display,TEXT("QILAN_TEA_CLOCK 60hz paired trial"));
        }
#endif
        // Isolated verification takes only. No change to the realtime stream.
        if(!StreamFPS && FParse::Value(Cmd,TEXT("QSequence="),SequenceLength) && SequenceLength>0)
        {
            SequenceLength=FMath::Clamp(SequenceLength,2,3600);
            bGustTake=FParse::Param(Cmd,TEXT("QGust"));
            bDipTake=FParse::Param(Cmd,TEXT("QDip"));
            FParse::Value(Cmd,TEXT("QDipX="),DipX);
            FParse::Value(Cmd,TEXT("QDipY="),DipY);
            FApp::SetFixedDeltaTime(1./30.);
#if !UE_BUILD_SHIPPING
            if(FParse::Param(Cmd,TEXT("QTraverse60"))&&FParse::Param(Cmd,TEXT("Unattended"))&&
               FParse::Param(Cmd,TEXT("RenderOffscreen"))&&!FCString::Strifind(Cmd,TEXT("URL=")))
                FApp::SetFixedDeltaTime(1./60.);
#endif
            FApp::SetUseFixedTimeStep(true);
        }
    }
    bReady=true;
    // A global Slate processor would consume editor shortcuts, even outside the PIE tab.
    if(bDesktopGameWorld && ShotNames.IsEmpty() && FSlateApplication::IsInitialized() && !IsRunningCommandlet())
    {
        FString Data=FPaths::ProjectContentDir()/TEXT("QilanData/FrontDoor");
        DoorLabels=FImageUtils::ImportFileAsTexture2D(Data/TEXT("Journal.png"));
        DoorLogo=FImageUtils::ImportFileAsTexture2D(Data/TEXT("MirrorLife.png"));
        if(DoorLogo && DoorLabels){
            for(const TCHAR* Stop: MLType::stopKeys){
                const auto File=Data/TEXT("Photos")/(FString(Stop)+TEXT(".png"));
                DoorPhotos.Add(FPaths::FileExists(File)?FImageUtils::ImportFileAsTexture2D(File):nullptr);
            }
            FrontDoor=MakeShared<FMLDoor>(this);
            FSlateApplication::Get().RegisterInputPreProcessor(FrontDoor);
        }else{UE_LOG(LogQilan,Error,TEXT("ML_FRONT_DOOR_ART_MISSING"));bHelp=true;}
    }
    int32 StartSky=0;
    if(Weather && FParse::Param(Cmd,TEXT("QSoftSky")))Weather->PermitFlash(false);
    if(Weather && FParse::Value(Cmd,TEXT("QWeather="),StartSky) && StartSky>0 && StartSky<=10)
        Weather->Forecast(StartSky);
    UE_LOG(LogQilan,Display,TEXT("QILAN_READY %s %.2f %s"),*Stations[Station].Name,Hour,*QSite::Month(Season));
}


bool AQilanPawn::FFootprint::Overlaps(const FVector& Location,double Radius) const
{
    const double X=Location.X-Center.X,Y=Location.Y-Center.Y;
    const double U=FMath::Max(0.,FMath::Abs(X*C+Y*S)-Half.X);
    const double V=FMath::Max(0.,FMath::Abs(-X*S+Y*C)-Half.Y);
    return U*U+V*V<Radius*Radius;
}
bool AQilanPawn::TryStep(const FVector& Origin,FVector& To,double& Base) const
{
    constexpr double Radius=17.2;
    if(To.X<55 || To.X>4340 || To.Y>3948 || To.Y<-216)return false;
    if(Cloth && !Cloth->Brush(Origin,To))return false;
    double NewBase=-1e5;
    if(!CarFloor(Origin,To,Base,NewBase))return false;
    const auto Basin=QLane::Bed(To.X,To.Y,Base,Water && Water->Frozen());
    const bool Opening=QLane::Entrance(To.X,To.Y,Base);
    if(QLane::Railing(To.X,To.Y,Base) || QLane::Side(To.X,To.Y,Basin))return false;
    for(const FFootprint& B:Solids)
    {
        const double Top=B.Center.Z+B.Half.Z;
        if(Top<=Base+21.4 && Top>=Base-28. && Top>NewBase && B.Overlaps(To,4.1))NewBase=Top;
    }
    if(Basin.Lane)
    {
        if(Basin.Z>Base+21.4 || Basin.Z<Base-28.)return false;
        NewBase=Basin.Z;
    }
    else if(Opening && Base>-190. && To.Y>=2093.)NewBase=-4.3;
    else if(Opening && Base<-665. && To.X>=2063.)NewBase=-703.;
    if(NewBase<-9999)
    {
        if(Base>-24 && Base<16 && To.Y>=0 && To.Y<=3935 && (To.X>1100 || To.Y<1085 || To.Y>1732))NewBase=-10.5;
        else if(To.Y<20 && Base>-25 && Base<15)NewBase=-5.;
        else return false;
    }
    for(const FFootprint& B:Solids)
    {
        if(Opening && ((FMath::Abs(B.Center.Y-2100.)<.3 && FMath::Abs(B.Half.Z-76.)<.05 && B.Center.Z>0.) ||
            (FMath::Abs(B.Center.X-2070.)<.3 && FMath::Abs(B.Half.Z-79.35)<.05 && B.Center.Z<-600.)))continue;
        if(B.Center.Z-B.Half.Z>NewBase+FMath::Max(168.,double(WalkEye+12)+Leap) || B.Center.Z+B.Half.Z<=NewBase+21.45)continue;
        if(!B.Overlaps(To,Radius))continue;
        // An authored camera may stand just inside a furnishing footprint.
        // Permit a move away from it, without opening a route through walls.
        if(B.Overlaps(Origin,Radius) && FVector::DistSquared2D(To,B.Center)>FVector::DistSquared2D(Origin,B.Center))continue;
        return false;
    }
    if(Hands && !Hands->CanPass(Origin,To,NewBase))return false;
    if(LaundryRoom && !LaundryRoom->CanPass(Origin,To,NewBase))return false;
    Base=NewBase;
    return true;
}
void AQilanPawn::Walk(FVector Displacement,bool StopAtBank)
{
    FVector P=GetActorLocation();
    if(bFly)
    {
        // Near a mirror the near plane must stay outside the actual spout,
        // bouquet and coating even at the longest frame or fastest flight.
        // Remove only inward motion so the observer can pan along the glass.
        auto XYZ=[](const FVector& A){return QClear::V{A.X,A.Y,A.Z};};
        auto Query=[&](const QClear::OBB& Eye,QClear::V D,double Pad,QClear::Hit& Hit)
        {
            for(const auto& B:LensRails)
                QClear::sweep(Eye,D,QClear::OBB{XYZ(B.Center),XYZ(B.Half)},Pad,Hit);
        };
        bool Limited=false;
        if(Portals)Displacement=Portals->Fly(P,P+Displacement)-P;
        const auto At=QClear::slide(QClear::OBB{XYZ(P),{.03,.03,.03}},XYZ(P+Displacement),.03,Query,Limited);
        P=FVector(At.x,At.y,At.z);
        P.X=FMath::Clamp(P.X,-140.,4580.);
        P.Y=FMath::Clamp(P.Y,-540.,5440.);
        P.Z=FMath::Clamp(P.Z,QLane::Indoor(P.X,P.Y)?-826.:-684.,2740.);
        if(Water && Water->IceLensZ(P)>P.Z)
        {
            const FVector Start=GetActorLocation();
            if(!QLane::OverPool(Start.X,Start.Y)){P.X=Start.X;P.Y=Start.Y;}
            else P.Z=Water->IceLensZ(P);
        }
    }
    else
    {
        // Do not intercept landing, seat exits, scripted joins or reset
        // probes. Commit floor height only when both tests accept the step.
        const auto ResidentStep=[&](FVector& Target){
            double TrialBase=FootZ;
            if(!TryStep(P,Target,TrialBase))return false;
            const double Low=TrialBase+FMath::Max(21.45,Leap);
            const double High=TrialBase+FMath::Max(168.,double(WalkEye+12)+Leap);
            if(!WetLane && !bInCar && Residents && !Residents->CanWalk(P,Target,Low,High))return false;
            FootZ=TrialBase;
            return true;
        };
        const int32 Steps=FMath::Max(1,FMath::CeilToInt(Displacement.Size()/4.5));
        const FVector Delta=Displacement/double(Steps);
        for(int32 Step=0;Step<Steps;++Step)
        {
            FVector Next=P+Delta;
            if(ResidentStep(Next))P=Next;
            else
            {
                Next=P+FVector(Delta.X,0,0);
                if(ResidentStep(Next))P=Next;
                Next=P+FVector(0,Delta.Y,0);
                if(ResidentStep(Next))P=Next;
            }
            // Never finish a long frame of unpowered glide across a dry tread.
            if(StopAtBank && !QIceWalk::Contact(P.X,P.Y,FootZ,Leap,LeapSpeed))break;
        }
    }
    SetActorLocation(P);
}
// Approach the aisle on the room side. The cushion itself remains solid.
int32 AQilanPawn::NearSeat() const
{
    if(bSeated)return Station;
    if(bFly || WetLane || bInCar || Leap>0. || LeapSpeed!=0. || QueuedStation>=0 || (Hands && Hands->Busy()))return INDEX_NONE;
    const FVector At=GetActorLocation();
    const FVector Facing=FRotator(0.,GetActorRotation().Yaw,0.).Vector();
    int32 Best=INDEX_NONE;
    double Score=1e8;
    for(int32 I=0;I<Stations.Num();++I)
    {
        const FStation& S=Stations[I];
        if(Rally && Rally->Own(I) && !Rally->Accessible())continue;
        if(Stride && Stride->Own(I) && !Stride->Able())continue;
        if(GrandTour && GrandTour->OwnSeat(I) && !GrandTour->MayBoard())continue;
        if(!S.Seat || !S.HasLanding || FMath::Abs(FootZ-S.Walk.Z)>15.)continue;
        const double D2=FVector::DistSquared2D(S.Walk,At);
        if(D2>93.*93.)continue;
        if(Office && Office->Own(I) && !Office->HasSeat())continue;
        const double Cost=D2+600.*(1.-FVector::DotProduct(Facing,(S.Eye-At).GetSafeNormal2D()));
        if(Cost>=Score)continue;
        // A wall or table can divide two nearby aisles. Check the approach
        // without allowing steps up onto the furniture.
        const int32 Samples=FMath::Max(1,FMath::CeilToInt(FMath::Sqrt(D2)/13.));
        bool Clear=true;
        for(int32 J=1;J<=Samples && Clear;++J)
        {
            const FVector P=FMath::Lerp(At,S.Walk,double(J)/Samples);
            for(const FFootprint& B:Solids)
            {
                if(B.Center.Z-B.Half.Z>FootZ+166. || B.Center.Z+B.Half.Z<=FootZ+21.45)continue;
                if(B.Overlaps(P,15.)){Clear=false;break;}
            }
        }
        if(Clear){Best=I;Score=Cost;}
    }
    return Best;
}
bool AQilanPawn::StandUp()
{
    if(!bSeated || QueuedStation>=0 || !Stations.IsValidIndex(Station))return false;
    if(Office && !Office->MayRise())return false;
    if(GrandTour && !GrandTour->MayLeave())return false;
    const FStation& S=Stations[Station];
    if(Stride && !Stride->MayLeave())return false;
    if(Rally && !Rally->Exit())return false;
    if(!S.HasLanding)return false;
    const float PreviousEye=WalkEye;
    WalkEye=152.f;
    double Base=S.Walk.Z;
    FVector Exit(S.Walk.X,S.Walk.Y,Base+WalkEye);
    if(!TryStep(Exit,Exit,Base) || FMath::Abs(Base-S.Walk.Z)>9.)
    {
        WalkEye=PreviousEye;
        return false;
    }
    if(Hands)Hands->Leave();
    if(GrandTour && GrandTour->Pilot())
    {
        LensTarget=73.f;
        const int32 Outside=Stations.IndexOfByPredicate([](const FStation& P){return P.Name==TEXT("GTApproach");});
        if(Outside>=0)Station=Outside;
    }
    bSeated=bFly=false;
    bMoved=true;
    FootZ=Base;
    Exit.Z=FootZ+WalkEye;
    Leap=LeapSpeed=DoorFacing=0.;
    FRotator Rotation=GetActorRotation();
    Rotation.Pitch=FMath::Clamp(Rotation.Pitch,-24.,24.);
    SetActorLocationAndRotation(Exit,Rotation);
    RemoteMotion=VelocityInput=FVector::ZeroVector;
    PendingLook=FVector2D::ZeroVector;
    NextLamps=NextSignal=0.f;
    SlideDoors(0,true);
    if(APlayerController* PC=Cast<APlayerController>(GetController()))
    {
        if(PC->PlayerCameraManager)
        {
            PC->PlayerCameraManager->SetGameCameraCutThisFrame();
            PC->PlayerCameraManager->StartCameraFade(1.f,0.f,.194f,FLinearColor::Black,false,false);
        }
    }
    return true;
}
void AQilanPawn::SetFlight(bool Enable)
{
    if(Residents && Residents->Cockpit()){if(!Enable)Residents->Pilot(false);return;}
    if(CarState==4 && bInCar)return;
    if(bSeated && !StandUp())return;
    Leap=LeapSpeed=0.;
    if(!Enable && bFly)
    {
        const FVector Eye=GetActorLocation();
        const FStation* Shot=Stations.IsValidIndex(Station) ? &Stations[Station] : nullptr;
        const bool NearMark=Shot && Shot->HasLanding && FVector::DistSquared(Eye,Shot->Eye)<27.*27.;
        if(Hands)Hands->Leave();
        WalkEye=152;
        FRotator Facing=GetActorRotation();
        auto Land=[&](const FVector& At,bool UseMark)->bool
        {
            double Base=At.Z;
            FVector P(At.X,At.Y,At.Z+WalkEye);
            if(!TryStep(P,P,Base))return false;
            FootZ=Base;
            P.Z=FootZ+WalkEye;
            if(UseMark && Shot && (NearMark?Facing.Equals(Shot->Aim,1.5):true))
            {
                const FVector Target=Shot->Eye+Shot->Aim.Vector()*Shot->FocusCm;
                if(FVector::DistSquared(Target,P)>24.*24.)
                {
                    Facing=(Target-P).Rotation();
                    Facing.Pitch=FMath::Clamp(Facing.Pitch,-81.,81.);
                }
            }
            SetActorLocationAndRotation(P,Facing);
            VelocityInput=FVector::ZeroVector;
            bMoved=true;
            DoorFacing=0.;
            SlideDoors(0,true);
            NextLamps=0;
            return true;
        };
        bool Placed=NearMark && Land(Shot->Walk,true);
        if(!Placed && Water && Water->Frozen() && QLane::Outdoor(Eye.X,Eye.Y) && Eye.Z>=QLane::IceZ)
            Placed=Land(FVector(Eye.X,Eye.Y,QLane::IceZ),false);
        if(!Placed && InsideCar())Placed=Land(FVector(Eye.X,Eye.Y,CarHeight),false);
        // Only consider pedestrian levels and actual stair treads. An arbitrary
        // horizontal face may be a mirror shelf, a table, or a canopy.
        if(!Placed)
        {
            const double Level=Eye.Z>=QLift::Deck[QLift::Roof]+14.?QLift::Deck[QLift::Roof]:Eye.Z>=381.?365.:Eye.Z>=14.?0.:Eye.Z>=-364.?-338.:-703.;
            Placed=Land(FVector(Eye.X,Eye.Y,Level),false);
            if(!Placed)
            {
                double Nearest=1.e6,Top=0.;
                for(const FFootprint& B:Solids)
                {
                    const double Z=B.Center.Z+B.Half.Z;
                    if(Z>QLift::Deck[QLift::Roof]+.3 || Z<-705. || B.Half.X<13. || B.Half.Y<13. || !B.Overlaps(Eye,3.))continue;
                    const double Delta=FMath::Abs(Z+WalkEye-Eye.Z);
                    if(Delta<43. && Delta<Nearest && FMath::Min(B.Half.X,B.Half.Y)<19.)
                    {
                        Top=Z;Nearest=Delta;
                    }
                }
                if(Nearest<43.)Placed=Land(FVector(Eye.X,Eye.Y,Top),false);
            }
        }
        if(!Placed && Shot && Shot->HasLanding)Placed=Land(Shot->Walk,true);
        if(!Placed)
        {
            GoTo(1);return;
        }
    }
    IceVelocity=FVector2D::ZeroVector;LastIceTick=0.;
    bFly=Enable;
    EnterLane();
}
void AQilanPawn::GoTo(int32 Index,bool Jump)
{
    if(RoomLink)RoomLink->Blur();
    if(Rally && Rally->Own(Index) && !Rally->Enter())
    {
        if(!Jump)return;
        Index=Stations.IndexOfByPredicate([](const auto& S){return S.Name==TEXT("Rally");});
        if(Index<0)Index=0;
    }
    if(Stride && Stride->Own(Index) && !Stride->MayBoard())
    {
        if(!Jump)return;
        Index=Stations.IndexOfByPredicate([](const auto& S){return S.Name==TEXT("Pace");});
        if(Index<0)Index=0;
    }
    if(Irrigation)Irrigation->ResetWalk();
    if(!Stations.IsValidIndex(Index))return;
    if(CueTable)CueTable->Leave();
    // A viewpoint change moves the listener, never the automatic performance.
    // Manual play still releases contacts and restores the old instrument view.
    if(MusicRoom&&!MusicRoom->Demonstrating())MusicRoom->Leave();
    if(Office && Office->Own(Index) && !Office->MaySit())
    {
        if(!Jump)return;
        // A loose article may enter the seat during the fade.
        Index=Stations.IndexOfByPredicate([](const FStation& P){return P.Name==TEXT("ChairReach");});
        if(Index<0)Index=0;
    }
    if(Office)Office->Cancel();
    if(GrandTour && GrandTour->OwnSeat(Index) && !GrandTour->Pilot() && !GrandTour->MayBoard())
    {
        // A dropped object may enter the landing during the camera fade.
        if(!Jump)return;
        Index=Stations.IndexOfByPredicate([](const FStation& P){return P.Name==TEXT("GTApproach");});
        if(Index<0)Index=0;
    }
    if(!Jump || QueuedStation!=Index)
    {
        const bool ReadPrint56=!StreamFPS && !ShotNames.IsEmpty() && FParse::Param(FCommandLine::Get(),TEXT("QWarmAudit"));
        ML56Print::Page(Stations[Index].Name,Skins,true,ReadPrint56,ShotIndex);
    }
    // Start an atlas-only request during the existing fade. This printed
    // label shares its albedo with other AV panels, so leave warm visits alone.
    if((!Jump || QueuedStation!=Index) && Stations[Index].Name==TEXT("FeedJade"))
    {
        for(const FDisplayMaterial& Surface:Skins)
        {
            if(Surface.Name!=TEXT("ClubLabels"))continue;
            if(auto* FrameMID=Surface.Item.Get())
            {
                UTexture* Atlas=FrameMID->K2_GetTextureParameterValue(TEXT("Albedo"));
                if(Atlas && !Atlas->IsFullyStreamedIn() && !Atlas->ShouldMipLevelsBeForcedResident())
                    Atlas->SetForceMipLevelsToBeResident(2.f);
            }
            break;
        }
    }
    APlayerController* PC=Cast<APlayerController>(GetController());
    if(!Jump && PC && PC->PlayerCameraManager)
    {
        QueuedStation=Index;FadeWait=.136f;
        PC->PlayerCameraManager->StartCameraFade(0,1,.125f,FLinearColor::Black,false,true);
        return;
    }
    if(Hands)Hands->Leave();
    if(Stride)Stride->Change(Index);
    if(Rally)Rally->Change(Index);
    if(GrandTour)GrandTour->ChangedView(Index);
    IceVelocity=FVector2D::ZeroVector;LastIceTick=0.;
    Station=Index;QueuedStation=-1;FadeWait=0;
    if(RoomLink)RoomLink->KitView();
    if(Residents)Residents->Attend(Stations[Index].Name);
    Leap=LeapSpeed=0.;bInCar=false;DoorFacing=0.;
    const FStation& S=Stations[Index];
    SelectMedia(S.Name);
    if(Galley)Galley->View(S.Name);
    SetActorLocationAndRotation(S.Eye,S.Aim);
    SlideDoors(0,true);
    FootZ=S.Eye.Z<-364?-703:S.Eye.Z<0?-338:(S.Eye.Z>QLift::Deck[QLift::Roof]?QLift::Deck[QLift::Roof]:S.Eye.Z>365?365:0);
    if(S.Eye.Y>1550 && FootZ==0)FootZ=-7;
    // A low lens or a still life over a seat cannot begin with a standing footprint.
    // Leave those specific shots in free-camera mode to preserve their authored heights.
    bFly=S.Eye.Z>710 || S.Eye.Z-FootZ<111 || S.Name==TEXT("South") ||
        S.Name==TEXT("Meadow") || S.Name==TEXT("Border") || S.Name==TEXT("Sketch") ||
        S.Name==TEXT("Palette") || S.Name==TEXT("Driver") || S.Name==TEXT("Silk") ||
        S.Name==TEXT("Yarrow") || S.Name==TEXT("Volute") || S.Name==TEXT("Landing") || S.Name==TEXT("Runner") || S.Name==TEXT("Briar") || S.Name==TEXT("Panicle");
    if(S.HasLanding)
    {
        FootZ=S.Walk.Z;
        bFly=S.FreeLens;
    }
    bSeated=S.Seat && S.HasLanding;
    if(Stride && Stride->Own(Index))FootZ=-684.92;
    if(bSeated)bFly=false;
    WalkEye=FMath::Clamp(float(S.Eye.Z-FootZ),109.f,191.f);
    EnterLane();
    bMoved=false;
    LensTarget=S.Fov;
    Lens->SetFieldOfView(LensTarget);
    RemoteMotion=VelocityInput=FVector::ZeroVector;
    PendingLook=FVector2D::ZeroVector;
    NextLamps=0;
    if(PC && PC->PlayerCameraManager)
    {
        PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        if(bReady)PC->PlayerCameraManager->StartCameraFade(1,0,.27f,FLinearColor::Black,false,false);
    }
    UpdateExposure(0,true);
    UE_LOG(LogQilan,Display,TEXT("QILAN_VIEW %s"),*S.Name);
    NextSignal=0;
}
void AQilanPawn::Pan(float Horizontal,float Vertical)
{
    if(Residents && (FMath::Abs(Horizontal)+FMath::Abs(Vertical)>.002f))Residents->FreeCamera();
    PendingLook.X+=FMath::Clamp(Horizontal,-120.f,120.f);
    PendingLook.Y+=FMath::Clamp(Vertical,-90.f,90.f);
}
bool AQilanPawn::VisitResident(int32 Number)
{
    static const TCHAR* Visits[]={TEXT("Go2Meadow"),TEXT("Recital"),TEXT("G1Kettle"),
        TEXT("CleanRun"),TEXT("RoofDrone"),TEXT("GalbotRally")};
    if(!bReady || Number<1 || Number>6 || QueuedStation>=0 || InsideCar())return false;
    const int32 Next=Stations.IndexOfByPredicate([&](const FStation& S){return S.Name==Visits[Number-1];});
    if(Next==INDEX_NONE)return false;
    GoTo(Next);
    return QueuedStation==Next || Station==Next;
}
bool AQilanPawn::LeaveResident()
{
    if(!bReady || QueuedStation>=0)return false;
    if(Residents && Residents->Cockpit())return Residents->Pilot(false);
    if(MusicRoom && MusicRoom->Playing()){MusicRoom->Leave();return true;}
    if(CueTable && CueTable->Playing()){CueTable->Leave();return true;}
    if(Hands && Hands->Busy()){Hands->Leave();return true;}
    if(Rally && Rally->Player())return VisitResident(6);
    if(bSeated)return StandUp();
    return false;
}
void AQilanPawn::LocalInput(float Dt,FVector& Axis)
{
    if(FrontDoor && FrontDoor->IsOpen()){Axis=FVector::ZeroVector;return;}
#if !UE_BUILD_SHIPPING
    if(QilanOfflineVisitCheck())return;
#endif
    APlayerController* PC=Cast<APlayerController>(GetController());
    if(!PC || bStreaming)return;
    if(RoomLink && RoomLink->Native(PC)){Axis=FVector::ZeroVector;return;}
    auto Pressed=[PC](FKey K){return PC->WasInputKeyJustPressed(K);};
    auto Held=[PC](FKey K){return PC->IsInputKeyDown(K)?1.f:0.f;};
#if WITH_EDITOR
    // Route actions through this player's viewport. End leaves an activity, Escape stops PIE.
    if(GetWorld() && GetWorld()->WorldType==EWorldType::PIE && ShotNames.IsEmpty() && !Held(EKeys::X)){
        if(Pressed(EKeys::End) && LeaveResident()){Axis=FVector::ZeroVector;return;}
        if(Pressed(EKeys::N) && FMLDoor::ActAtStation(this)){Axis=FVector::ZeroVector;return;}
        if(!InsideCar() && (Held(EKeys::LeftShift)>0 || Held(EKeys::RightShift)>0)){
            const FKey Pad[]={EKeys::NumPadOne,EKeys::NumPadTwo,EKeys::NumPadThree,
                              EKeys::NumPadFour,EKeys::NumPadFive,EKeys::NumPadSix};
            for(int32 I=0;I<6;++I)if(Pressed(Pad[I])){
                VisitResident(I+1);Axis=FVector::ZeroVector;return;
            }
        }
    }
#endif
    // While X is operating a real table, reserve the physical switch hit
    // and its release. Releasing X restores ordinary navigation immediately.
    if(Held(EKeys::X)>0.f && Hands && Hands->TableOwnsKeys(true))
    {
        Hands->Native(PC);
        bDragged=false;
        return;
    }
    const bool Fast=Held(EKeys::LeftShift)>0 || Held(EKeys::RightShift)>0;
    Axis+=FVector(Held(EKeys::W)-Held(EKeys::S),Held(EKeys::D)-Held(EKeys::A),Held(EKeys::E)-Held(EKeys::Q))*(Fast?2.32:1.);
    if((!Remote || !Remote->Hardware(PC,Dt)) && !(Rally && Rally->Player() && !Held(EKeys::X)))
        Pan((Held(EKeys::Right)-Held(EKeys::Left))*Dt*63,(Held(EKeys::Up)-Held(EKeys::Down))*Dt*53);
    if(Pressed(EKeys::Tab) && GalleryCount>0)GoTo((Station+(Fast?-1:1)+GalleryCount)%GalleryCount);
    const bool AtRally=Rally && Rally->Player() && !InsideCar() && ShotNames.IsEmpty();
    const FKey Shortcuts[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    if(Fast && !InsideCar() && !Held(EKeys::X) && ShotNames.IsEmpty()){
        for(int32 I=0;I<6;++I)if(Pressed(Shortcuts[I])){
            VisitResident(I+1);
            Axis=FVector::ZeroVector;
            return;
        }
    }
    if(!Held(EKeys::X) && !AtRally && !InsideCar() && Stations.IsValidIndex(Station)){
        const auto& Place=Stations[Station].Name;
        if(Pressed(EKeys::N)){
            if(Place==TEXT("RoofDrone") && Residents)Residents->Pilot(!Residents->Cockpit());
            else if(Place==TEXT("G1Kettle"))UseCommand(TEXT("brew_drink"));
            else if(Place==TEXT("CleanRun"))UseCommand(Fast?TEXT("sweep_auto"):TEXT("unit3"));
            else if(Place==TEXT("GalbotRally") && Rally)Rally->Press(QRally::Join);
        }
    }
    static const TCHAR* Stops[]={TEXT("Garden"),TEXT("Overview"),TEXT("Terrace"),TEXT("Tea"),TEXT("Pond"),
        TEXT("Pool"),TEXT("Salon"),TEXT("Dining"),TEXT("Suite")};
    if(InsideCar())
    {
        if(Pressed(EKeys::V) && !Held(EKeys::X))UseCommand(TEXT("turn"));
        if(Pressed(EKeys::Zero))LiftRequest(3);
        if(Pressed(EKeys::B))LiftRequest(0);
        if(Pressed(EKeys::One))LiftRequest(1);
        if(Pressed(EKeys::Two))LiftRequest(2);
        if(Pressed(EKeys::Three) || Pressed(EKeys::NumPadThree))LiftRequest(QLift::Roof);
    }
    if(Pressed(EKeys::K))LiftRequest(-2);
    for(int32 I=0;I<9;++I)if(!InsideCar() && (I>=3 || !AtRally) && Pressed(Shortcuts[I]))
        for(int32 J=0;J<Stations.Num();++J)if(Stations[J].Name==Stops[I]){GoTo(J);break;}
    if(Pressed(EKeys::G) && Held(EKeys::X)==0.f)SetBounce(!bBounce);
    if(Pressed(EKeys::V) && !InsideCar() && !Held(EKeys::X))WindTarget=WindTarget<.1f?1.f:WindTarget<1.4f?1.8f:0.f;
    const FKey Seasons[]={EKeys::F1,EKeys::F2,EKeys::F3,EKeys::F4};
    for(int32 I=0;I<4;++I)if(Pressed(Seasons[I])){Season=I;ApplySeason();}
    if(Weather && !Held(EKeys::X))
    {
        // F5 skips lightning. A storm is always a deliberate, separate key.
        if(Pressed(EKeys::F5))Weather->Forecast(Climate.Key>=6?0:Climate.Key+1);
        if(Pressed(EKeys::F6))
        {
            if(Fast&&Season==3)Weather->SetFastSnow(!Weather->FastSnow());
            else Weather->Request((Climate.Drops()+1)%3);
        }
        if(Pressed(EKeys::F7))
        {
            if(Fast)Weather->PermitFlash(!Climate.ShowFlash);
            else Weather->Forecast(Climate.Key==QClimate::Thunder?0:QClimate::Thunder);
        }
        if(Pressed(EKeys::F8))Weather->Forecast(Climate.Key==QClimate::Passage?0:QClimate::Passage);
        if(Fast&&Pressed(EKeys::F4))
        {
            for(int32 J=0;J<Stations.Num();++J)if(Stations[J].Name==TEXT("SnowWalk")){GoTo(J);break;}
        }
    }
    if(Pressed(EKeys::T) && Stations.IsValidIndex(Station))
    {
        Hour=Stations[Station].LightMark(Season);
        bAnimate=false;
        NextSky=0;
    }
    if(Pressed(EKeys::H))bHelp=!bHelp;
    if(Pressed(EKeys::M))UseCommand(FString::Printf(TEXT("mood%d"),(Mood+1)%5));
    // X has first refusal on a physical press. Never reinterpret its
    // release frame as another stroke or as a new selection.
    if(AtRally && Rally->Player() && !Held(EKeys::X) && !Pressed(EKeys::X) && !PC->WasInputKeyJustReleased(EKeys::X)
        && !Pressed(EKeys::Y) && !Pressed(EKeys::SpaceBar))
    {
        if(Pressed(EKeys::One) || Pressed(EKeys::NumPadOne))Rally->ChooseReturn(0);
        else if(Pressed(EKeys::Two) || Pressed(EKeys::NumPadTwo))Rally->ChooseReturn(1);
        else if(Pressed(EKeys::Three) || Pressed(EKeys::NumPadThree))Rally->ChooseReturn(2);
        if(Pressed(EKeys::P))Rally->Press(QRally::Hold);
        else if(Pressed(EKeys::N))Rally->Press(QRally::Reset);
        else if(Pressed(EKeys::B))Rally->Press(QRally::Practice);
        else if(Pressed(EKeys::I))Rally->Press(QRally::Lights);
        else if(Pressed(EKeys::J))Rally->Press(QRally::Strike);
        else if(Pressed(EKeys::Left))Rally->Press(QRally::Port);
        else if(Pressed(EKeys::Right))Rally->Press(QRally::Starboard);
    }
    if(Pressed(EKeys::J) && WetLane)UseCommand(TEXT("shore"));
    if(Pressed(EKeys::F))SetFlight(!bFly);
    if(Pressed(EKeys::R))GoTo(Station);
    if(Pressed(EKeys::SpaceBar))JumpUp();
    if(Pressed(EKeys::Y) && !Held(EKeys::X))UseCommand(TEXT("sit"));
    if(Pressed(EKeys::U))UseCommand(TEXT("av"));
    if(Pressed(EKeys::Home))GoTo(1);
    const float Dir=Held(EKeys::RightBracket)-Held(EKeys::LeftBracket);
    if(Dir!=0){Hour=QSite::Wrap(Hour+Dt*Dir*(Fast?6.f:1.43f));bAnimate=false;}
    const bool HandMode=Hands && !(Residents && Residents->Cockpit()) && Hands->Native(PC);
    if(Pressed(EKeys::C) && !(HandMode && Hands->Input(TEXT("tapHere"))))LiftRequest(-1);
    if(Pressed(EKeys::L) && !(HandMode && (Hands->Input(TEXT("spread")) || Hands->Input(TEXT("flip")) || Hands->Input(TEXT("pump")) || Hands->Input(TEXT("lid")))))bAnimate=!bAnimate;
    if(HandMode){bDragged=false;return;}
    if(Pressed(EKeys::MouseScrollUp))LensTarget=FMath::Max(QSite::MinLens,LensTarget-4);
    if(Pressed(EKeys::MouseScrollDown))LensTarget=FMath::Min(QSite::MaxLens,LensTarget+4);
    if(Held(EKeys::LeftMouseButton) || Held(EKeys::RightMouseButton))
    {
        float X,Y;
        if(PC->GetMousePosition(X,Y))
        {
            if(bDragged)Pan((X-DragAnchor.X)*.163f,(DragAnchor.Y-Y)*.163f);
            DragAnchor=FVector2D(X,Y);bDragged=true;
        }
        else
        {
            PC->GetInputMouseDelta(X,Y);Pan(X*.161f,Y*.161f);
        }
    }
    else bDragged=false;
}
static bool QilanReportsPadLens(const FVector& P)
{
    return P.Z>-7.1 && P.Z<-3.7 && P.X>5.0 && P.X<12. && P.Y>3. && P.Y<7.1;
}
void AQilanPawn::UpdateCamera(float Dt)
{
    // Only a successful supported ice step may write momentum back.
    const FVector2D PreviousIce=IceVelocity;
    const double PreviousIceTick=LastIceTick;
    IceVelocity=FVector2D::ZeroVector;LastIceTick=0.;
    if(QueuedStation>=0)
    {
        FadeWait-=Dt;
        if(FadeWait<=0)GoTo(QueuedStation,true);
        return;
    }
    if(CueTable&&CueTable->Playing()){
        if(!bStreaming)CueTable->Native(Cast<APlayerController>(GetController()));
        PendingLook=FVector2D::ZeroVector;
        RemoteMotion=VelocityInput=FVector::ZeroVector;
        return;
    }
    if(MusicRoom)
    {
        // A headless test has no focused keyboard. Its scripted commands own
        // the instrument, so don't interpret the missing window as focus loss.
#if !UE_BUILD_SHIPPING
        const bool PollKeyboard=!bStreaming&&!QilanOfflineVisitCheck();
#else
        const bool PollKeyboard=!bStreaming;
#endif
        if(PollKeyboard&&MusicRoom->Native(Cast<APlayerController>(GetController())))return;
        if(MusicRoom->Playing())
        {
            RemoteMotion=VelocityInput=FVector::ZeroVector;
            PendingLook=FVector2D::ZeroVector;
            return;
        }
    }
    RemoteAge+=Dt;
    FVector Input=RemoteAge<.365f?RemoteMotion:FVector::ZeroVector;
    LocalInput(Dt,Input);
    if(CueTable&&CueTable->Playing())return;
    FRotator R=GetActorRotation();
    const FVector2D Look=PendingLook*(1.-FMath::Exp(-37.*Dt));
    PendingLook-=Look;
    if(Look.SizeSquared()>1.e-8 || !InsideCar())DoorFacing=0.;
    if(DoorFacing>0.)
    {
        DoorFacing=FMath::Max(0.,DoorFacing-Dt);
        const double T=1.-DoorFacing/.65;
        const double Blend=T*T*(3.-2.*T);
        R.Pitch=FMath::Lerp(FaceFrom.Pitch,-3.5,Blend);
        R.Yaw=FRotator::NormalizeAxis(FaceFrom.Yaw+FRotator::NormalizeAxis(90.-FaceFrom.Yaw)*Blend);
        R.Roll=0.;
        SetActorRotation(R);
    }
    if(Look.SizeSquared()>1.e-8)
    {
        R.Yaw=FRotator::NormalizeAxis(R.Yaw+Look.X);
        if(bSeated)
        {
            const double Ahead=Stations[Station].Aim.Yaw;
            R.Yaw=FRotator::NormalizeAxis(Ahead+FMath::Clamp(FRotator::NormalizeAxis(R.Yaw-Ahead),-101.,101.));
        }
        R.Pitch=FMath::Clamp(R.Pitch+Look.Y,-87.,87.);
        R.Roll=0;
        SetActorRotation(R);
    }
    const float Zoom=FMath::FInterpTo(Lens->FieldOfView,LensTarget,Dt,14.f);
    if(!FMath::IsNearlyEqual(Lens->FieldOfView,Zoom))
    {
        Lens->SetFieldOfView(Zoom);
        // Only the song tablet projects a pointer against a moving lens.
        // Keep long status intervals elsewhere, and send the settled pose too.
        if(bStreaming && !bIdleStream && bViewerConfirmed && QilanReportsPadLens(GetActorLocation()*.01))
            NextSignal=FMath::Min(NextSignal,FMath::Abs(Zoom-LensTarget)>.001f ? .030f : 0.f);
    }
    if(Residents && Residents->Cockpit()){
        Residents->Fly(Input,R,Dt);
        return;
    }
    if(bSeated)
    {
        if(Input.SizeSquared2D()>.025)StandUp();
        return;
    }
    if(!bFly)
    {
        if(WetLane && FMath::Abs(Input.Z)>.09)
        {
            bDiving=Input.Z<0.;
            bShore=false;bMoved=true;
        }
        Input.Z=0;
        if(bShore && !Input.IsNearlyZero(.05))bShore=false;
    }
    const double Speed=Input.GetAbsMax()>1.01?2.25:1.;
    // The sealed pool owns its XY integrator only while the feet actually
    // rest on it. The local camera filter remains exclusive to other modes.
    const bool IceWalk=Season==3 && Water && Water->Frozen() && !bFly && !bSeated &&
        !WetLane && !bDiving && !bShore && !bInCar && QueuedStation<0;
    const FVector FromIce=IceWalk?GetActorLocation():FVector::ZeroVector;
    auto IceContact=[this](const FVector& P)
    {
        return QIceWalk::Contact(P.X,P.Y,FootZ,Leap,LeapSpeed);
    };
    if(IceWalk && IceContact(FromIce))
    {
        VelocityInput=FVector::ZeroVector;
        const double Now=FPlatformTime::Seconds();
        // RemoteAge was incremented once above. A paused receiver or a
        // newly confirmed viewer needs a fresh move packet before driving.
        const bool Gap=PreviousIceTick<=0. || Now-PreviousIceTick>.365;
        const bool Lost=bStreaming && (bIdleStream || !bViewerConfirmed ||
            (RemoteAge>=.365f && !RemoteMotion.IsNearlyZero()) || (Gap && RemoteAge>Dt));
        if(Dt>0.f && !Lost)
        {
            LastIceTick=Now;
            const FRotator Az(0,R.Yaw,0);
            FVector Target=Input.GetClampedToMaxSize(1)*Speed;
            if(Target.IsNearlyZero(.001))Target=FVector::ZeroVector;
            const double Tracking=FMath::Clamp((double(Zoom)-24.)/49.,.32,1.);
            const FVector WorldGoal=(Az.Vector()*Target.X+
                FRotationMatrix(Az).GetUnitAxis(EAxis::Y)*Target.Y)*(151.*Tracking);
            const auto Plan=QIceWalk::Travel(Gap?QIceWalk::XY{}:QIceWalk::XY{PreviousIce.X,PreviousIce.Y},
                {WorldGoal.X,WorldGoal.Y},Dt,Irrigation?Irrigation->PoolSnowFraction():0.);
            if(Plan.Distance.X!=0. || Plan.Distance.Y!=0.)
            {
                bMoved=true;
                const bool Braking=QIceWalk::Drifting(Plan.Distance.X,WorldGoal.X*Dt) ||
                    QIceWalk::Drifting(Plan.Distance.Y,WorldGoal.Y*Dt);
                Walk(FVector(Plan.Distance.X,Plan.Distance.Y,0.),Braking);
                const FVector To=GetActorLocation();
                if(IceContact(To))
                {
                    IceVelocity.X=QIceWalk::Accepted(Plan.Velocity.X,Plan.Distance.X,To.X-FromIce.X);
                    IceVelocity.Y=QIceWalk::Accepted(Plan.Velocity.Y,Plan.Distance.Y,To.Y-FromIce.Y);
                }
                else if(!Braking)VelocityInput=Target; // Only current controls survive the step onto stone.
            }
        }
        WetMotion(Dt);
        IntegrateJump(Dt);
        return;
    }
    VelocityInput=FMath::VInterpTo(VelocityInput,Input.GetClampedToMaxSize(1)*Speed,Dt,13.f);
    if(!VelocityInput.IsNearlyZero(.001) || bShore)
    {
        bMoved=true;
        FRotator Az(0,R.Yaw,0);
        const FVector Delta=(bFly?R.Vector():Az.Vector())*VelocityInput.X+
            FRotationMatrix(Az).GetUnitAxis(EAxis::Y)*VelocityInput.Y+FVector::UpVector*VelocityInput.Z;
        // Slow down on narrow lenses, especially above a worktop or next to glass.
        const double Tracking=FMath::Clamp((double(Zoom)-24.)/49.,.32,1.);
        const double SpeedCm=bFly?244.:WetLane?(bDiving?74.:116.):151.;
        const FVector Motion=SwimRoute(Delta*(SpeedCm*Tracking*Dt),Dt);
        Walk(Motion);
        if(IceWalk && Dt>0.f && !Input.IsNearlyZero())
        {
            const FVector To=GetActorLocation();
            if(IceContact(To))
            {
                // A real step off the coping carries only accepted motion,
                // not a stored swim, jump or camera-local velocity.
                const FVector Actual=(To-FromIce).GetClampedToMaxSize(Motion.Size())/double(Dt);
                IceVelocity=FVector2D(Actual.X,Actual.Y);
                LastIceTick=FPlatformTime::Seconds();
                VelocityInput=FVector::ZeroVector;
            }
        }
    }
    WetMotion(Dt);
    IntegrateJump(Dt);
}

void AQilanPawn::FromBrowser(const FString& Descriptor)
{
    using namespace QSite;
    if(!bReady || Descriptor.Len()>768)return;
    FRecord J=Parse(Descriptor);
    if(!J)return;
    // Connection is announced before the RTC data track is writable. Wait for a UI packet.
    bViewerConfirmed=true;
    const FString Cmd=String(J,TEXT("op"));
    if(Cmd==TEXT("visit")){
        // This command originates on a new relay publisher, before it is
        // allowed to forward any frames. Idempotent retries preserve play.
        double Sequence=0.;
        if(!bStreaming || !J->TryGetNumberField(TEXT("serial"),Sequence) ||
           !FMath::IsFinite(Sequence) || Sequence<1. || Sequence>2147483647. ||
           FMath::FloorToDouble(Sequence)!=Sequence)return;
        const auto Key=String(J,TEXT("key"));
        const int32 First=Stations.IndexOfByPredicate([&](const FStation& S){return S.Name==Key;});
        if(First==INDEX_NONE)return;
        if(VisitSerial!=int32(Sequence)){
            if(RoomLink){RoomLink->Blur();RoomLink->Select(0);}
            if(Remote)Remote->SilenceShows();
            if(Finder)Finder->NewVisitor();
            if(Facilities)Facilities->ResumePatrol();
            if(Hands)Hands->Leave();
            if(Rally)Rally->NewVisitor();
            RemoteAge=1.f;PendingLook=FVector2D::ZeroVector;
            VelocityInput=RemoteMotion=FVector::ZeroVector;
            bDragged=false;QueuedStation=-1;FadeWait=0;
            GoTo(First,true);
            if(Station!=First)return;
            VisitSerial=int32(Sequence);
            UE_LOG(LogQilan,Display,TEXT("VISIT58_HANDOVER view=%s"),*Key);
        }
        NextSignal=0.f;return;
    }
    if(Cmd==TEXT("room")){if(RoomLink)RoomLink->Browser(J);NextSignal=0;return;}
    if(MusicRoom&&MusicRoom->Playing()&&(Cmd==TEXT("move")||Cmd==TEXT("look")||Cmd==TEXT("zoom")||Cmd==TEXT("flight")))return;
    if(CueTable&&CueTable->Playing()){
        if(Cmd==TEXT("move")||Cmd==TEXT("look")||Cmd==TEXT("zoom")||Cmd==TEXT("flight"))return;
        if(Cmd==TEXT("action")||Cmd==TEXT("view")){
            const FString CueOp=String(J,TEXT("key"));
            // A reduced-motion request can arrive mid-shot. Only allow disabling the pulse.
            if((Cmd==TEXT("action")&&!CueOp.StartsWith(TEXT("cue_"))&&CueOp!=TEXT("bolt_0"))||
               (Cmd==TEXT("view")&&CueOp.StartsWith(TEXT("QilanAct_"))&&!CueOp.StartsWith(TEXT("QilanAct_cue_"))&&
                CueOp!=TEXT("QilanAct_bolt_0")))return;
        }
    }
    if(Cmd==TEXT("action")){UseCommand(String(J,TEXT("key")));return;}
    if(Cmd==TEXT("resolution"))
    {
        double H=0;
        if(!StreamFPS || !J->HasTypedField<EJson::Number>(TEXT("value")) ||
           !J->TryGetNumberField(TEXT("value"),H) ||
           (H!=720 && H!=1080 && H!=1440 && H!=2160))return;
        if(RequestedHeight!=int32(H))
        {
            RequestedHeight=int32(H);
            LastSizeRequest=FPlatformTime::Seconds();
        }
        else if(StreamHeight==RequestedHeight && FPlatformTime::Seconds()>=NextResize)
        {
            // Same request after a dropped or deferred OS resize. A matching viewport
            // must not be resized again just because the video decoder is still catching up.
            const auto* Client=GetWorld()->GetGameViewport();
            const FIntPoint Size=Client && Client->Viewport ? Client->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
            if(Size.X>0 && Size.Y>0 && Size!=FIntPoint(RequestedHeight*16/9,RequestedHeight))
            {
                StreamHeight=0; // UpdateStreamSize coalesces retries with the next command.
                LastSizeRequest=FPlatformTime::Seconds();
                UE_LOG(LogQilan,Display,TEXT("QILAN_DISPLAY retry=%d actual=%dx%d"),RequestedHeight,Size.X,Size.Y);
            }
        }
        NextSignal=0;
        return;
    }
    if(Cmd==TEXT("look")){Pan(Number(J,TEXT("x")),Number(J,TEXT("y")));return;}
    if(Cmd==TEXT("move"))
    {
        RemoteMotion=FVector(Number(J,TEXT("x")),Number(J,TEXT("y")),Number(J,TEXT("z"))).GetClampedToMaxSize(1);
        if(Number(J,TEXT("fast"))==1)RemoteMotion*=2.25;
        RemoteAge=0;return;
    }
    if(Cmd==TEXT("view"))
    {
        const FString Name=String(J,TEXT("key"));
        if(Name.StartsWith(TEXT("QilanAct_"))){UseCommand(Name.Mid(9));return;}
        for(int32 I=0;I<Stations.Num();++I)
            if(Stations[I].Name.Equals(Name,ESearchCase::IgnoreCase)){GoTo(I);break;}
    }
    else if(Cmd==TEXT("hour")){Hour=Wrap(Number(J,TEXT("value"),Hour));bAnimate=false;NextSky=0;}
    else if(Cmd==TEXT("season")){Season=FMath::Clamp(FMath::RoundToInt(Number(J,TEXT("value"),Season)),0,3);ApplySeason();}
    else if(Cmd==TEXT("play"))bAnimate=Number(J,TEXT("value"))>0;
    else if(Cmd==TEXT("flight"))SetFlight(Number(J,TEXT("value"))>0);
    else if(Cmd==TEXT("zoom"))LensTarget=FMath::Clamp(LensTarget+Number(J,TEXT("value")),QSite::MinLens,QSite::MaxLens);
    else if(Cmd==TEXT("pace"))Pace=FMath::Clamp(Number(J,TEXT("value"),1),.25f,8.f);
    else if(Cmd==TEXT("wind"))WindTarget=FMath::Clamp(Number(J,TEXT("value")),0.f,2.f);
    else if(Cmd==TEXT("bounce"))SetBounce(Number(J,TEXT("value"))>.5f);
    else if(Cmd==TEXT("ev"))ExposureTrim=FMath::Clamp(Number(J,TEXT("value")),-2.f,2.f);
    else if(Cmd==TEXT("reset"))GoTo(Station);
    else if(Cmd!=TEXT("status"))return;
    NextSignal=0;
}

void AQilanPawn::Report()
{
    if(!Stream || !bReady || !Stations.IsValidIndex(Station))return;
    UFunction* Fn=Stream->FindFunction(TEXT("SendPixelStreaming2Response"));
    if(!Fn)return;
    const FVector P=GetActorLocation()*.01;
    const FRotator R=GetActorRotation();
    double NearDoor=1.e7,Open=0.;
    for(const FSlider& Door:Sliders)
    {
        const FVector Rel=Door.Closed.InverseTransformPosition(GetActorLocation());
        if(Rel.Z<0. || Rel.Z>Door.Height)continue;
        if(Rel.SizeSquared2D()<NearDoor)
        {
            NearDoor=Rel.SizeSquared2D();
            Open=double(Door.Alpha)*Door.Alpha*(3.-2.*Door.Alpha);
        }
    }
    const auto* Client=GetWorld()->GetGameViewport();
    const FIntPoint Pixels=Client && Client->Viewport ? Client->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
    struct FResponseArgs{FString Descriptor;};
    FResponseArgs Args;
    Args.Descriptor=FString::Printf(TEXT("{\"kind\":\"qilan\",\"key\":\"%s\",\"hour\":%.4f,\"season\":%d,\"auto\":%d,\"fly\":%d,\"pace\":%.2f,\"ev\":%.2f,\"fov\":%.2f,\"xyz\":[%.3f,%.3f,%.3f],\"yaw\":%.2f,\"pitch\":%.2f,\"wind\":%.3f,\"bounce\":%d,\"panels\":%d,\"motion\":%.3f,\"pin\":%.4f,\"door\":[%.3f,%.4f],\"display\":[%d,%d,%d]}"),
        *Stations[Station].Name,Hour,Season,int32(bAnimate),int32(bFly),Pace,ExposureTrim,LensTarget,P.X,P.Y,P.Z,R.Yaw,R.Pitch,WindTarget,int32(bBounce),Cloth->Active,Cloth->TravelMM,Cloth->PinError,FMath::Sqrt(NearDoor)*.01,Open,Pixels.X,Pixels.Y,RequestedHeight);
    // Expose the four transport states in the same packet as the power mask.
    Args.Descriptor.LeftChopInline(1);
    if(VisitSerial>0)Args.Descriptor.Appendf(TEXT(",\"visit\":%d"),VisitSerial);
    if(Office)Args.Descriptor+=Office->Status();
    if(RoomLink)Args.Descriptor+=RoomLink->Report();
    if(Remote)Args.Descriptor+=Remote->Status();
    // Camera FOV interpolates towards the zoom control. Report the lens used
    // to hit the KTV tablet, without moving the visitor's target slider.
    if(Lens && QilanReportsPadLens(P))
        Args.Descriptor+=FString::Printf(TEXT(",\"padFov\":%.3f"),double(Lens->FieldOfView));
    if(Galley)Args.Descriptor+=TEXT(",\"kitchen\":")+Galley->Status();
    if(Ice)Args.Descriptor+=TEXT(",\"ice\":")+Ice->Status();
    if(Espresso)Args.Descriptor+=TEXT(",\"espresso\":")+Espresso->Status();
    if(LocalLamps)Args.Descriptor+=LocalLamps->Status();
    if(River)Args.Descriptor+=TEXT(",\"river\":")+River->Status();
    if(Jade)Args.Descriptor+=TEXT(",\"jade\":")+Jade->Status();
    if(CueTable)Args.Descriptor+=TEXT(",\"cue\":")+CueTable->Status();
    if(Finder)Args.Descriptor+=TEXT(",\"finder\":")+Finder->Status();
    if(Stride)Args.Descriptor+=Stride->Status();
    if(Rally)Args.Descriptor+=Rally->Status();
    if(Residents)Args.Descriptor+=Residents->Status();
    if(MusicRoom)Args.Descriptor+=MusicRoom->Status();
    if(StudyDesk)Args.Descriptor+=TEXT(",\"desk\":")+StudyDesk->Status();
    if(Irrigation)Args.Descriptor+=TEXT(",\"lawn\":")+Irrigation->Status();
    if(Weather)Args.Descriptor+=TEXT(",\"weather\":")+Weather->Status()+Weather->Atmosphere();
    if(Irrigation)Args.Descriptor+=TEXT(",\"turf\":")+Irrigation->Pressure();
    if(TaskOptics)Args.Descriptor+=TaskOptics->Status();
    if(GrandTour)Args.Descriptor+=GrandTour->Status();
    if(Feeder)Args.Descriptor+=Feeder->Status();
    Args.Descriptor+=TransitStatus()+(Cloth?Cloth->Status()+Cloth->WindReport():FString())+Hands->Status()+SystemsStatus()+Water->Status()+Plumbing->Status()+Showers->Status()+Dew->Status()+Portals->Status()+LaundryStatus()+TEXT("}");
    Stream->ProcessEvent(Fn,&Args);
}
void AQilanPawn::CaptureTick()
{
    if(ShotNames.IsEmpty() || FScreenshotRequest::IsScreenshotRequested())return;
#if WITH_EDITOR
    if(GShaderCompilingManager && GShaderCompilingManager->IsCompiling()){SettleFrames=0;return;}
#endif
    if(++SettleFrames<20)return;
    bool bGlide=false;
#if !UE_BUILD_SHIPPING
    const TCHAR* GlideCLI=FCommandLine::Get();
    bGlide=StreamFPS==0&&SequenceLength>=24&&FParse::Param(GlideCLI,TEXT("QTraverse60"))&&
        FParse::Param(GlideCLI,TEXT("Unattended"))&&FParse::Param(GlideCLI,TEXT("RenderOffscreen"))&&
        !FCString::Strifind(GlideCLI,TEXT("URL="));
#endif
    if(ShotFrame<0)
    {
        if(++ShotIndex>=ShotNames.Num())
        {
            UE_LOG(LogQilan,Display,TEXT("QILAN_CAPTURE_COMPLETE count=%d"),ShotNames.Num());
            ShotNames.Reset();FPlatformMisc::RequestExit(false);return;
        }
        TArray<FString> V;
        ShotNames[ShotIndex].ParseIntoArray(V,TEXT("~"),true);
        if(V.Num()>1)Hour=QSite::Wrap(FCString::Atof(*V[1]));
        if(V.Num()>2)Season=FMath::Clamp(FCString::Atoi(*V[2]),0,3);
        if(V.Num()>4)SetBounce(FCString::Atoi(*V[4])!=0);
        if(V.Num()>3)ExposureTrim=FMath::Clamp(FCString::Atof(*V[3]),-3.f,3.f);
        const int32 LensIndex=V.IsEmpty() ? INDEX_NONE : Stations.IndexOfByPredicate(
            [&](const FStation& Candidate){return Candidate.Name.Equals(V[0],ESearchCase::IgnoreCase);});
        if(LensIndex==INDEX_NONE)
        {
            UE_LOG(LogQilan,Error,TEXT("QILAN_UNKNOWN_SHOT %s"),*ShotNames[ShotIndex]);
            ShotNames.Reset();
            FPlatformMisc::RequestExitWithStatus(false,3);
            return;
        }
        LightRatio=(V.Num()==6 || V.Num()==7)?FMath::Clamp(FCString::Atof(*V[5]),0.f,1.55f):.84f;
        GoTo(LensIndex,true);
        // Optional review-camera coordinates from an exported still. This parser is
        // restricted to the local offline shot list, never Pixel Streaming input.
        if(V.Num()==12 || V.Num()==13 || V.Num()==19 || V.Num()==22 || (bGlide && V.Num()==17))
        {
            const FVector Eye=100.*FVector(FCString::Atod(*V[5]),FCString::Atod(*V[6]),FCString::Atod(*V[7]));
            const FRotator Aim(FMath::Clamp(FCString::Atod(*V[9]),-87.,87.),FCString::Atod(*V[8]),V.Num()==13?FMath::Clamp(FCString::Atod(*V[12]),-89.,89.):0.);
            if(!Eye.ContainsNaN() && Eye.GetAbsMax()<100000. && !Aim.ContainsNaN())
            {
                SetActorLocationAndRotation(Eye,Aim);
                bFly=true; SlideDoors(0,true);
                LensTarget=FMath::Clamp(FCString::Atof(*V[10]),QSite::MinLens,QSite::MaxLens);
                Lens->SetFieldOfView(LensTarget);
                WindGain=WindTarget=FMath::Clamp(FCString::Atof(*V[11]),0.f,2.f);UpdateWind();
                UE_LOG(LogQilan,Display,TEXT("QILAN_REPEAT eye=%s angle=%s fov=%.2f"),*Eye.ToString(),*Aim.ToString(),LensTarget);
            }
        }
        ApplySeason();
        // Local QA exposures can name a weather preset after LightRatio.
        // Existing pose, photometric and cloud study formats are unchanged.
        if(V.Num()==7 && Weather)
        {
            const int32 Front=FCString::Atoi(*V[6]);
            if(!Weather->Forecast(Front))
            {
                UE_LOG(LogQilan,Error,TEXT("QILAN_UNKNOWN_FRONT %s"),*ShotNames[ShotIndex]);
                ShotNames.Reset();FPlatformMisc::RequestExitWithStatus(false,3);return;
            }
        }
        if(V.Num()==19 || V.Num()==22)
            SetCloudStudy(FCString::Atof(*V[12]),FCString::Atof(*V[13]),FCString::Atof(*V[14]),
                FCString::Atof(*V[15]),FCString::Atof(*V[16]),FCString::Atof(*V[17]),FCString::Atof(*V[18]));
        TestGain=V.Num()==22?FMath::Clamp(FCString::Atof(*V[21]),0.f,3.f):SoffitGain;
        if(ExteriorLite.IsValid())
        {
            ExteriorLite->SetScalarParameterValue(TEXT("Finish"),V.Num()==22?FMath::Clamp(FCString::Atof(*V[19]),0.f,1.f):.0165f);
            ExteriorLite->SetScalarParameterValue(TEXT("DustFilm"),V.Num()==22?FMath::Clamp(FCString::Atof(*V[20]),0.f,.35f):.011f);
        }
        TickSystems(0.f,true);
        Clock(0,true);UpdateExposure(0,true);
        SequenceIndex=0;
        if(bGustTake){WindTarget=WindGain=0.f;UpdateWind();}
        if(bDipTake && Water)Water->Reset();
        UE_LOG(LogQilan,Display,TEXT("QILAN_FRAMING %s %.2f season=%d"),*Stations[Station].Name,Hour,Season);
        ShotFrame=0;
    }
    ++ShotFrame;
#if !UE_BUILD_SHIPPING
    if(ShotFrame<ShotDelay&&MusicRoom)MusicRoom->Film();
#endif
    if(ShotFrame>=ShotDelay)
    {
#if !UE_BUILD_SHIPPING
        // Record the actual lamp at capture time, even on frames without a dimmer update.
        if(!StreamFPS && FParse::Param(FCommandLine::Get(),TEXT("QWarmAudit")) && SequenceIndex==0)
        {
            if(Stations.IsValidIndex(Station))ML56Print::Page(Stations[Station].Name,Skins,false,true,ShotIndex);
            for(const FFixture& Reader56:Lamps)
            {
                const bool IsGate56=Reader56.Role==TEXT("gateWash56");
                const bool IsRack56=Reader56.Role==TEXT("badgeBar56");
                const bool IsConsole56=Reader56.Role==TEXT("consoleCove56");
                const bool IsCarpet56=Reader56.Role==TEXT("localReturn56") && Reader56.Zone==TEXT("Ktv") &&
                    Reader56.Circuit==10 && Reader56.Layer==2;
                if(!IsGate56 && !IsRack56 && !IsConsole56 && !IsCarpet56)continue;
                const TCHAR* Driver56=IsGate56?TEXT("gateWash56"):IsRack56?TEXT("badgeBar56"):
                    IsConsole56?TEXT("consoleCove56"):TEXT("carpet56");
                const auto* Active56=Reader56.Light.Get();
                if(!Active56)continue;
                UE_LOG(LogTemp,Display,TEXT("ML56_SUPPLY shot=%d role=%s live=%d line=%d layer=%d lamp=%.6f rated=%.6f"),
                    ShotIndex,Driver56,int32(Active56->IsVisible()),
                    Reader56.Circuit,Reader56.Layer,double(Active56->Intensity),double(Reader56.Power));
            }
        }
        if(bGlide)
        {
            TArray<FString> Track;
            ShotNames[ShotIndex].ParseIntoArray(Track,TEXT("~"),true);
            auto InvalidTrack=[this]()
            {
                UE_LOG(LogQilan,Error,TEXT("QILAN_INVALID_TRACK %d"),ShotIndex);
                ShotNames.Reset();FPlatformMisc::RequestExitWithStatus(false,4);
            };
            if(Track.Num()!=17){InvalidTrack();return;}
            auto At=[&Track](int32 I){return FCString::Atod(*Track[I]);};
            const FVector P0(At(5)*100.,At(6)*100.,At(7)*100.);
            const FVector P1(At(12)*100.,At(13)*100.,At(14)*100.);
            if(P0.ContainsNaN()||P1.ContainsNaN()||P0.GetAbsMax()>100000.||P1.GetAbsMax()>100000.||
               (P1-P0).SizeSquared()>250.*250.||!FMath::IsFinite(At(8))||!FMath::IsFinite(At(9))||
               !FMath::IsFinite(At(15))||!FMath::IsFinite(At(16)))
            {
                InvalidTrack();return;
            }
            // Eight samples at either endpoint. Match the opposite direction by index.
            const double Alpha=FMath::Clamp((double(SequenceIndex)-7.)/(double(SequenceLength)-15.),0.,1.);
            const double Blend=Alpha*Alpha*(3.-2.*Alpha);
            const FVector Position=FMath::Lerp(P0,P1,Blend);
            const double Heading=At(8)+Blend*FMath::FindDeltaAngleDegrees(At(8),At(15));
            const double TrackPitch=FMath::Clamp(FMath::Lerp(At(9),At(16),Blend),-87.,87.);
            SetActorLocationAndRotation(Position,FRotator(TrackPitch,Heading,0.));
            const FVector Measured=Lens->GetComponentLocation();
            const FRotator Axes=Lens->GetComponentRotation();
            UE_LOG(LogQilan,Display,TEXT("QILAN_TRAVERSE shot=%d i=%d m=%.7f,%.7f,%.7f deg=%.6f,%.6f fov=%.5f frame=%llu dt=%.8f"),
                ShotIndex,SequenceIndex,Measured.X*.01,Measured.Y*.01,Measured.Z*.01,Axes.Yaw,Axes.Pitch,
                Lens->FieldOfView,(unsigned long long)GFrameCounter,FApp::GetFixedDeltaTime());
        }
        if(MusicRoom)MusicRoom->Film();
#endif
        FString Leaf=FPaths::MakeValidFileName(ShotNames[ShotIndex]);
        if(SequenceLength>1)
        {
            Leaf+=FString::Printf(TEXT("_%04d"),SequenceIndex);
            if(bGustTake)
            {
                if(SequenceIndex==SequenceLength/6)WindTarget=1.67f;
                if(SequenceIndex==SequenceLength*3/4)WindTarget=0.f;
            }
            if(bDipTake && SequenceIndex==SequenceLength/6)
            {
                // Project the click through the same physical picking path
                // as a mouse, including walls, rim, moving tube and dry cells.
                UseCommand(FString::Printf(TEXT("pick_%d_%d"),FMath::RoundToInt(DipX*1000.f),FMath::RoundToInt(DipY*1000.f)));
                UseCommand(TEXT("end"));
            }
        }
        FString File=ShotFolder/(Leaf+TEXT(".png"));
        FScreenshotRequest::RequestScreenshot(File,false,false);
        UE_LOG(LogQilan,Display,TEXT("QILAN_CAPTURE %s active=%d travel=%.2fmm pin=%.4fmm"),*File,Cloth->Active,Cloth->TravelMM,Cloth->PinError);
        if(++SequenceIndex>=SequenceLength){ShotFrame=-1;SettleFrames=17;}
    }
}
// Resize the actual offscreen viewport. A station change, travel and weather are independent.
void AQilanPawn::UpdateStreamSize(double Now)
{
    if(RequestedHeight==StreamHeight || Now<NextResize || Now<LastSizeRequest+.15)return;
    const int32 H=RequestedHeight, W=H*16/9;
    StreamHeight=H;
    NextResize=Now+1.25;
    bRateDirty=true;
    // Cap TSR history at roughly the 4K budget of the normal 1080p mode.
    if(auto* SP=IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
        SP->Set(H>=2160 ? 100.f : H>=1440 ? 118.f : 132.f,ECVF_SetByConsole);
    if(auto* History=IConsoleManager::Get().FindConsoleVariable(TEXT("r.TSR.History.ScreenPercentage")))
        History->Set(H>=2160 ? 100.f : H>=1440 ? 150.f : 200.f,ECVF_SetByConsole);
    MirrorViewport56::Settings(H);
    FSystemResolution::RequestResolutionChange(W,H,EWindowMode::Windowed);
    UE_LOG(LogQilan,Display,TEXT("QILAN_DISPLAY request=%dx%d"),W,H);
    NextSignal=0;
}
void AQilanPawn::ManageStreamRate(){}
void AQilanPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // In UE 5.9, kinematic teleports queue a replication snapshot per physics
    // substep. Let Chaos recycle old batches when no network driver reads them.
    if (UWorld* World = GetWorld(); World && IsInGameThread() && World->IsGameWorld() &&
        World->GetNetMode() == NM_Standalone && !World->GetNetDriver() && !World->GetDemoNetDriver())
    {
        if (auto* Scene = World->GetPhysicsScene())
        {
            // The physics-object overload drains completed updates without registering a body.
            int ServerFrame = 0;
            Scene->GetStateFromReplicationCache(static_cast<Chaos::FPhysicsObjectHandle>(nullptr), ServerFrame);
        }
    }
    ManageStreamRate();
    if(!bReady)return;
    const float Dt=FMath::Min(DeltaSeconds,.10f);
    Phase+=Dt;
    if(Weather)Weather->Evolve(DeltaSeconds);
    const float WindGoal=Climate.Breeze(WindTarget);
    if(WindGain!=WindGoal)
    {
        WindGain=FMath::Lerp(WindGain,WindGoal,1.f-FMath::Exp(-4.7f*Dt));
        if(FMath::Abs(WindGain-WindGoal)<.002f)WindGain=WindGoal;
        UpdateWind();
    }
    else if(QYardAir::Changing(Phase,Dt,WindGain,WindTarget,Climate.Gust,QYardAir::Automatic()))
    {
        UpdateWind();
    }
#if !UE_BUILD_SHIPPING
    static const bool bObserveAir=FParse::Param(FCommandLine::Get(),TEXT("QGardenMeter"));
    if(bObserveAir && !bIdleStream && FMath::FloorToInt(Phase*4.f)!=FMath::FloorToInt((Phase-Dt)*4.f))
    {
        const bool AutomaticAir=QYardAir::Automatic();
        const auto AirNow=QYardAir::Sample(Phase,WindGain,WindTarget,Climate.Gust,AutomaticAir);
        UE_LOG(LogQilan,Display,TEXT("QILAN_AIR time=%.3f auto=%d target=%.3f gain=%.3f gust=%.3f tree=%.4f shrub=%.4f lawn=%.4f water=%.4f"),
            Phase,int32(AutomaticAir),WindTarget,WindGain,Climate.Gust,AirNow.Wood,AirNow.Shrubs,AirNow.Grass,AirNow.Surface);
    }
#endif
    UpdateCar(Dt);
    PoolSeason(DeltaSeconds);
    UpdateCamera(Dt);
    if(Office && Office->Active())
    {
        Office->Tick(DeltaSeconds);
        if(Office->Active())NextSignal=FMath::Min(NextSignal,.095f);
    }
    Hands->Tick(Dt,DeltaSeconds);
    SlideDoors(Dt);
    TickSystems(Dt);
    if(Plumbing)Plumbing->Tick(Dt);
    if(Showers)Showers->Tick(Dt);
    if(Dew)Dew->Tick(Dt);
    if(Weather)Weather->Tick(DeltaSeconds);
    if(Irrigation)Irrigation->Tick(DeltaSeconds);
    if(GrandTour)GrandTour->Tick(DeltaSeconds);
    Facilities->Tick(Dt);
    Galley->Tick(DeltaSeconds);
    if(Espresso)Espresso->Tick(DeltaSeconds);
    if(River)River->Tick(DeltaSeconds);
    if(Jade)Jade->Tick(DeltaSeconds);
    if(CueTable)CueTable->Tick(DeltaSeconds);
    TickWorkFans(DeltaSeconds);
    if(Stride)Stride->Tick(DeltaSeconds);
    if(Rally)Rally->Tick(DeltaSeconds);
    if(Residents)Residents->Step(DeltaSeconds);
    if(MusicRoom)MusicRoom->Tick(DeltaSeconds);
    if(StudyDesk)StudyDesk->Advance(DeltaSeconds);
    if(Finder)Finder->Tick(DeltaSeconds);
    if(LaundryRoom)LaundryRoom->Tick(DeltaSeconds);
    if(TaskOptics && TaskOptics->Advance(DeltaSeconds,false))NextLamps=FMath::Min(NextLamps,.042f);
    Clock(Dt);
    if(Remote)Remote->Tick(DeltaSeconds);
    if(RoomLink)RoomLink->Advance(DeltaSeconds);
    MoveGarden(Dt);
    UpdateExposure(Dt,false);
    if(Cloth)
    {
        if(Cloth->InMotion())for(auto& Prop:Hands->Items)
            if(auto* Box=Prop.Shape.Get();Box&&!Prop.Broken)Cloth->Obstacle(Box->Bounds.Origin,Box->Bounds.BoxExtent);
        Cloth->Tick(Dt,GetActorLocation(),GetWorld()->GetTimeSeconds(),Facilities->Ventilation(),MEP.Main?Circuits:0,Lens->GetForwardVector(),!bFly && !bSeated && !bInCar);
    }
    MEP.Frame.LightW=InstalledLightingW;
    MEP.Frame.ShadeW=Cloth?Cloth->DriveWatts():0.;
    Utilities->Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING
    if(MusicRoom&&MusicRoom->Probe())return;
    if(QilanOfflineVisitCheck() && !bStreaming && !StreamFPS && ShotNames.IsEmpty())
    {
#include "VisitorCheck58.inl"
    }
#endif
    CaptureTick();
    if(bStreaming && !bIdleStream && bViewerConfirmed)
    {
        NextSignal-=Dt;
        if(NextSignal<=0){Report();NextSignal=((MusicRoom&&MusicRoom->Reporting()) || Hands->Busy() || (CueTable&&CueTable->Reporting()) || (GrandTour && GrandTour->Active()) || (Feeder && Feeder->Active()) || (Portals && Portals->Active()) || (Cloth && Cloth->InMotion()) || bAdjusting || CarState!=0 || InsideCar() || AtLift()>=0 || Leap>0.)?.098f:.43f;}
    }
}
bool AQilanPawn::ManualHint() const
{
    if(!bStreaming && ShotNames.IsEmpty() && bReady && Stations.IsValidIndex(Station) && !bMoved){
        const auto& Name=Stations[Station].Name;
        if(Name==TEXT("Go2Meadow") || Name==TEXT("RoofDrone") || Name==TEXT("CleanRun") ||
           Name==TEXT("G1Kettle") || Name==TEXT("GalbotRally"))return true;
    }
    if(!bStreaming && Residents && Residents->Cockpit())return true;
    return !bStreaming && ((MusicRoom&&MusicRoom->Playing()) || (CueTable&&CueTable->Playing()) || (Hands&&Hands->Busy()));
}
FString AQilanPawn::StatusLine() const
{
    if(!bReady)return TEXT("Scene unavailable. See the local Qilan log.");
    if(Residents && Residents->Cockpit())return TEXT("Xiaoman   WASD fly   Drag to steer   Q / E altitude   Shift boost   N return");
    if(Stations.IsValidIndex(Station) && !(Hands && Hands->Busy()) && !bSeated){
        const FString& Name=Stations[Station].Name;
        if(Name==TEXT("RoofDrone"))return TEXT("Xiaoman     N   Pilot drone     R   Follow");
        if(Name==TEXT("G1Kettle"))return TEXT("Amu     N   Sip tea when ready");
        if(Name==TEXT("Go2Meadow"))return TEXT("Niangao     R   Follow dog     Drag to look around");
        if(Name==TEXT("CleanRun"))return TEXT("Zhima     N   Return / pause / resume      Shift + N   Automatic cleaning");
        if(Name==TEXT("GalbotRally"))return TEXT("Lailai and Huihui     N   Join the match");
    }
    if(CueTable&&CueTable->Playing())return CueTable->Line();
    if(MusicRoom&&MusicRoom->InRoom()&&!(Hands&&Hands->Busy()))
    {
        const FString Message=MusicRoom->Line();
        if(!Message.IsEmpty())return Message;
    }
    if(Hands && Hands->Busy())return Hands->Hint();
    if(InsideCar())return AtThreshold()?TEXT("Move clear of the threshold"):TEXT("0 (B2) / B (B1) / 1 / 2 / 3 (RF)   Choose floor       V   Face doors       C   Open       K   Close");
    if(AtLift()>=0)return TEXT("C   Call lift     /     Walk inside and select 0, B, 1, 2 or 3");
    if(bSeated && Remote && ActiveAV()>=0 && ActiveAV()<4 && AVSupply(ActiveAV()))
        return TEXT("Y  Stand     U  Screen power     O  Play / pause     , .  Programme     Drag  Look around");
    if(bSeated && ActiveAV()>=0)
        return AVSupply(ActiveAV())?TEXT("Y  /  Space   Stand up       U   Screen power       Drag   Look around"):
                           TEXT("Y  /  Space   Stand up       AV supply off");
    if(Rally && Rally->Player())return TEXT("J   Serve or return     Arrows   Place the ball     Y   Step away");
    if(Rally && Rally->Nearby() && Rally->Accessible())return TEXT("Y   Play table tennis");
    if(Stride && Stride->Aboard())return TEXT("X   Treadmill controls     Y   Brake and step off");
    if(Stride && Stride->Near() && Stride->Able())return TEXT("Y   Step on the treadmill");
    if(bSeated)return TEXT("Y  /  Space   Stand up       Drag   Look around");
    if(NearSeat()!=INDEX_NONE)return TEXT("Y   Sit down");
    int32 Time=FMath::RoundToInt(Hour*60)%1440;
    return FString::Printf(TEXT("MirrorLife     /     %s       %02d:%02d       %s       %s"),*Stations[Station].Name,Time/60,Time%60,*QSite::Month(Season),bFly?TEXT("FLY"):TEXT("WALK"));
}
void AQilanHUD::DrawHUD()
{
    Super::DrawHUD();
    AQilanPawn* P=Cast<AQilanPawn>(GetOwningPawn());
    if(!P || !Canvas)return;
    if(P->FrontDoor && P->FrontDoor->Render(*this,Canvas->SizeX,Canvas->SizeY))return;
    if(P->Finder && P->Finder->Overlay(*this,Canvas->SizeX,Canvas->SizeY))return;
    if(P->Utilities)P->Utilities->Overlay(*this,Canvas->SizeX,Canvas->SizeY);
    // Keep local game prompts away from the blade, the shot exporter and
    // the streaming overlay. The hand tool retains its normal target hint.
    if(!P->FrontDoor && !P->bStreaming && P->ShotNames.IsEmpty() && !FScreenshotRequest::IsScreenshotRequested()
        && P->Rally && P->Rally->Player() && (!P->Hands || !P->Hands->Busy()))
    {
        const FString Lines[]={
            P->Rally->NativeScore(),P->Rally->NativeChoice(),
            P->bHelp?TEXT("J center  Left/Right  Y exit  H less"):TEXT("J center  Left/Right  Y exit  H help"),
            TEXT("P pause  B speed  N new  I lights"),
            TEXT("Spin on returns when timing allows."),
            TEXT("Hold X and click a table control.")
        };
        const int32 Count=P->bHelp?6:4;
        auto* CourtFont=GEngine->GetMediumFont();
        float Wide=1.f,Tall=1.f;
        for(int32 K=0;K<Count;++K)
        {
            float W=0.f,H=0.f;
            GetTextSize(Lines[K],W,H,CourtFont,1.f);
            Wide=FMath::Max(Wide,W);Tall=FMath::Max(Tall,H);
        }
        const float S=FMath::Clamp(Canvas->SizeY/800.f,.94f,1.6f);
        const float Pad=9.f*S;
        const float PanelW=FMath::Min(414.f*S,Canvas->SizeX-2.f*Pad);
        const float FontScale=FMath::Min(16.f*S/Tall,(PanelW-3.f*Pad)/Wide);
        if(FontScale<=0.f)return;
        const float Step=FMath::Min(21.f*S,(Canvas->SizeY-4.f*Pad)/Count);
        if(Step<=0.f)return;
        const float PanelH=2.f*Pad+Step*Count;
        DrawRect(FLinearColor(.009f,.016f,.014f,.87f),Pad,Pad,PanelW,PanelH);
        DrawRect(FLinearColor(.91f,.72f,.44f,.91f),Pad,Pad,2.f*S,PanelH);
        for(int32 K=0;K<Count;++K)
            DrawText(Lines[K],K==1?FLinearColor(.98f,.81f,.46f,1.f):FLinearColor::White,
                     2.5f*Pad,2.f*Pad+K*Step,CourtFont,FMath::Min(FontScale,Step*.84f/Tall));
        return;
    }
    if(!P->bHelp)
    {
        if(P->ManualHint() && !(P->FrontDoor&&P->FrontDoor->HandlesHint())){
            const FString Info=P->StatusLine();
            float TW=0,TH=0;
            auto* HintFont=GEngine->GetMediumFont();
            GetTextSize(Info,TW,TH,HintFont,1.f);
            const float HintScale=FMath::Min(FMath::Clamp(float(Canvas->SizeX)/1120.f,.77f,1.65f),
                                               (Canvas->SizeX*.65f)/FMath::Max(1.f,TW));
            const float Hx=Canvas->SizeX*.034375f,Hy=Canvas->SizeY*.908f;
            DrawRect(FLinearColor(.009f,.015f,.020f,.84f),Hx,Hy-TH*HintScale*.50f-10,TW*HintScale+34,TH*HintScale+20);
            DrawText(Info,FLinearColor::White,Hx+17,Hy-TH*HintScale*.50f,HintFont,HintScale);
        }
        return;
    }
    const float Scale=FMath::Clamp(Canvas->SizeX/1536.f,.71f,1.5f);
    const float Pos=Canvas->SizeY-176*Scale;
    DrawRect(FLinearColor(.009f,.016f,.014f,.81f),26*Scale,Pos,752*Scale,149*Scale);
    DrawRect(FLinearColor(.91f,.72f,.44f,.91f),26*Scale,Pos,2*Scale,149*Scale);
    DrawText(P->StatusLine(),FLinearColor::White,48*Scale,Pos+12*Scale,GEngine->GetMediumFont(),1.14f*Scale);
    DrawText(TEXT("WASD move    Drag to look    Scroll zoom    F fly    Q / E descend / rise    Shift fast    Hold X to use    R reset"),
        FLinearColor::White,48*Scale,Pos+41*Scale,GEngine->GetSmallFont(),Scale);
    DrawText(TEXT("Tab next    1 - 9 views    [  ] time    Space jump    L play    C call / 0 B 1 2 3 ride    V turn    K shut    H hide"),
        FLinearColor::White,48*Scale,Pos+63*Scale,GEngine->GetSmallFont(),Scale);
    DrawText(TEXT("F1 - F4 seasons    Shift F4 tracks    F5 skies    F6 rain / snow    F7 storm    Shift F7 flash    F8 changing sky"),
        FLinearColor(.81f,.884f,.76f,1.f),48*Scale,Pos+85*Scale,GEngine->GetSmallFont(),Scale);
    DrawText(TEXT("Shift + 1-6    Dog    Piano    Tea    Cleaner    Drone    Rally       N    Interact"),
        FLinearColor(.76f,.66f,.51f,1.f),48*Scale,Pos+116*Scale,GEngine->GetSmallFont(),.94f*Scale);
    DrawText(TEXT("Terrain and aerial data © swisstopo  ·  swissALTI3D, SWISSIMAGE"),
        FLinearColor(.76f,.76f,.66f,1.f),48*Scale,Pos+132*Scale,GEngine->GetSmallFont(),.82f*Scale);
}


void AQilanPawn::SlideDoors(float Seconds, bool bInstant)
{
    if(Portals){Portals->Advance(Seconds,bInstant);return;}
    // Position and direction are in the jamb's coordinate system. Walking along the
    // hall shouldn't open all the bedrooms. Keep moving leaves clear at sprint speed.
    const FVector Eye=GetActorLocation();
    const FVector Look=GetActorForwardVector();
    for(FSlider& Door:Sliders)
    {
        if(!Door.Panel.IsValid())continue;
        const FVector P=Door.Closed.InverseTransformPosition(Eye);
        const FVector D=Door.Closed.InverseTransformVectorNoScale(Look);
        const bool bHere=P.Z>-6 && P.Z<Door.Height+17;
        const double Range=FMath::Abs(P.Y);
        const double Along=FMath::Abs(P.X);
        const bool bNear=bHere && Range<69 && Along<Door.HalfWidth+20;
        const bool bFace=bHere && D.Y*P.Y<0. && FMath::Abs(D.Y)>.62 &&
            Range<159. && Along<Door.HalfWidth+37 && FMath::Abs(P.X-P.Y*D.X/D.Y)<Door.HalfWidth+21;
        const bool bRequested=bNear || (bFace && (!bInstant || Range<116.));
        Door.Hold=bRequested?1.38f:(bInstant?0.f:FMath::Max(0.f,Door.Hold-Seconds));
        const bool bOpen=Door.Hold>0.f;
        const float Old=Door.Alpha;
        float New=bInstant?(bOpen?1.f:0.f):FMath::Clamp(Old+Seconds*(bOpen?1.48f:-.985f),0.f,1.f);
        if(bRequested && Along<Door.HalfWidth+12 && Range<117.)
        {
            const double Fraction=FMath::Clamp((117.-Range)/94.,0.,1.);
            New=FMath::Max(float(Fraction),New);
        }
        if(!bInstant && Old==New)continue;
        const double Amount=New*New*(3.-2.*New);
        const FVector Target=Door.Closed.TransformPosition(FVector(Amount*Door.Travel,0,0));
        if(Hands && !Hands->CheckPocket(int32(&Door-Sliders.GetData()),Target))continue;
        Door.Panel->SetRelativeLocation(Target);
        Door.Alpha=New;
        if(!bInstant && (New==0.f || New==1.f))
        {
            UE_LOG(LogQilan,Verbose,TEXT("QILAN_SLIDE %s open=%.0f"), *Door.Panel->GetName(),New);
        }
    }
}


void AQilanPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    if(FrontDoor && FSlateApplication::IsInitialized())FSlateApplication::Get().UnregisterInputPreProcessor(FrontDoor);
    FrontDoor.Reset();
    MirrorViewport56::End();
    if(Remote)Remote->SilenceShows();
    RoomLink.Reset();
    Residents.Reset();
    Super::EndPlay(Reason);
}
