#include "QilanPawn.h"
#include "QilanGardenBreeze.h"
#include "RallyCourtVolume.h"
#include "QilanSquall.h"
#include "HAL/IConsoleManager.h"
#include "RenderUtils.h"
#include "QilanGalley.h"
#include "QilanHandling.h"
#include "QilanLamplight.h"
#include "QilanRally.h"
#include "QilanTaskOptics.h"
#include "QilanDesk.h"
#include "QilanGT.h"
#include "QilanBasin.h"
#include "QilanPlumbing.h"
#include "Engine/World.h"
#include "SceneInterface.h"
#include "QilanRain.h"
#include "QilanFabrics.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/RectLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "Components/SpotLightComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Scene.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureLightProfile.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "QilanAerial.inl"
#include "RL56Shade.inl"
#include "RL56GateLamp.inl"
#include "ML56RailBody.inl"

namespace QLight
{
static bool SoftwareOcclusion(const UWorld* World)
{
#if RHI_RAYTRACING
    // The active scene can fall back even with HWRT enabled in the project.
    // Match the renderer's distance-field registration for this platform.
    static const IConsoleVariable* Hardware=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.HardwareRayTracing"));
    if(World && World->Scene && Hardware && Hardware->GetInt()!=0)
    {
        const EShaderPlatform Platform=World->Scene->GetShaderPlatform();
        return !(IsRayTracingEnabled(Platform) && CanUseInlineRayTracing(Platform));
    }
#endif
    return true;
}

// The thin stainless steel liner is below the mesh distance field resolution.
// Back its four walls and bed inside the island. Only indirect rays see this
// shell. The visible bowl, drain, tap, water and physics all retain their mesh.
static void BackIslandBasin(AActor* House,const FQilanPlumbing* Plumbing)
{
    if(!House || !Plumbing || !SoftwareOcclusion(House->GetWorld()) ||
       FParse::Param(FCommandLine::Get(),TEXT("QNoIslandBacking")))return;
    UStaticMeshComponent* Host=nullptr;
    for(UActorComponent* Member:House->GetComponents())
    {
        if(!Member)continue;
        if(Member->GetFName()==TEXT("Q_IslandBacking_0"))return;
        if(Member->GetFName()==TEXT("Q_IslandKitchen_CastCore"))
            Host=Cast<UStaticMeshComponent>(Member);
    }
    if(!Host || !Host->IsRegistered() || Host->IsA<UInstancedStaticMeshComponent>() ||
       Host->GetMobility()!=EComponentMobility::Static || !Host->GetStaticMesh() ||
       Host->GetStaticMesh()->GetPathName()!=TEXT("/Game/Qilan/Meshes/SM_IslandKitchen_CastCore.SM_IslandKitchen_CastCore") ||
       !Host->GetRelativeTransform().Equals(FTransform::Identity,1.e-5) ||
       !Host->GetComponentTransform().Equals(FTransform::Identity,1.e-5))
    {
        return;
    }
    const int32 Slot=Host->GetMaterialIndex(TEXT("Spoon"));
    UMaterialInterface* Steel=Slot==INDEX_NONE?nullptr:Host->GetMaterial(Slot);
    UStaticMesh* Block=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    if(!Steel || !Block || !Block->GetBounds().Origin.IsNearlyZero(.01) ||
       !Block->GetBounds().BoxExtent.Equals(FVector(50.,50.,50.),.01))
    {
        return;
    }

    // world.json Valve_Island.tap dimensions in cm. The actual rim is 94.644 cm.
    // Keep every panel behind its wall, below the rim, above the drawer,
    // within the closed cabinet, and out of the aperture and water domain.
    constexpr double CX=2962.6,CY=1060.8,HalfX=20.05,HalfY=28.75,ZBed=75.8;
    // A replacement world can reuse this mesh name. Check both sides of the
    // actual opening in the live water model before adding the hidden shell.
    constexpr double Rim=94.644,Tolerance=.1;
    const FVector Centre(CX,CY,(ZBed+Rim)*.5);
    for(const FVector& Edge : {FVector(HalfX,0.,0.),FVector(-HalfX,0.,0.),
                               FVector(0.,HalfY,0.),FVector(0.,-HalfY,0.)})
    {
        const FVector Margin=Edge.GetSafeNormal()*Tolerance;
        if(!Plumbing->Captures(Centre+Edge-Margin) || Plumbing->Captures(Centre+Edge+Margin))return;
    }
    if(!Plumbing->Captures(FVector(CX,CY,Rim)) || Plumbing->Captures(FVector(CX,CY,Rim+.5)) ||
       !Plumbing->Captures(FVector(CX,CY,ZBed)) || Plumbing->Captures(FVector(CX,CY,ZBed-1.5)))return;

    constexpr double Gap=1.5,Thick=6.0,Lo=ZBed-1.6,Hi=91.8;
    constexpr double X=HalfX+Gap,Y=HalfY+Gap,Cz=(Lo+Hi)*.5;
    struct FPiece { FVector C; FVector Size; };
    const FPiece Shell[]={
        {{CX-X-Thick*.5,CY,Cz},{Thick,2.*(Y+Thick),Hi-Lo}},
        {{CX+X+Thick*.5,CY,Cz},{Thick,2.*(Y+Thick),Hi-Lo}},
        {{CX,CY-Y-Thick*.5,Cz},{2.*X,Thick,Hi-Lo}},
        {{CX,CY+Y+Thick*.5,Cz},{2.*X,Thick,Hi-Lo}},
        {{CX,CY,Lo-Thick*.5},{2.*(X+Thick),2.*(Y+Thick),Thick}}
    };
    int32 Sequence=0;
    for(const FPiece& Piece:Shell)
    {
        const FName Label(*FString::Printf(TEXT("Q_IslandBacking_%d"),Sequence++));
        UStaticMeshComponent* Part=NewObject<UStaticMeshComponent>(House,Label,RF_Transient);
        House->AddInstanceComponent(Part);
        Part->SetupAttachment(Host);
        Part->SetMobility(EComponentMobility::Static);
        Part->SetStaticMesh(Block);
        Part->SetMaterial(0,Steel);
        Part->SetRelativeTransform(FTransform(FQuat::Identity,Piece.C,Piece.Size*.01));
        Part->SetCanEverAffectNavigation(false);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetVisibleInRayTracing(false);
        Part->SetHiddenInGame(true);
        // StaticMeshSceneProxy::HasDistanceFieldRepresentation requires
        // dynamic shadow capability. Hidden geometry casts no direct shadow
        // because CastHiddenShadow stays false.
        Part->SetCastShadow(true);
        Part->SetCastHiddenShadow(false);
        Part->SetAffectDistanceFieldLighting(true);
        Part->SetAffectDynamicIndirectLighting(true);
        Part->SetAffectIndirectLightingWhileHidden(true);
        Part->RegisterComponent();
    }
    UE_LOG(LogTemp,Display,TEXT("ML_BASIN registered %d software Lumen panels"),Sequence);
}

    // Smoothly change exposure, lamp response and the two atmosphere lights on either
    // side of the horizon. No hard boundary when the clock wraps at midnight.
    static float Ease(float X,float A,float B)
    {
        float T=FMath::Clamp((X-A)/(B-A),0.f,1.f);
        return T*T*(3-2*T);
    }
    // Distinguish the sheltered utility wing from the open vehicle court and stair.
    inline float ServicePocket(const FVector& P)
    {
        const float X=float(P.X), Y=float(P.Y), Z=float(P.Z);
        if (Z< -4.455f || Z>-.188f || X<12.145f || X>21.46f || Y<2.815f || Y>11.391f) return 0.f;
        const float Wing=Ease(X,12.145f,13.213f)*(1.f-Ease(X,21.018f,21.46f))
            *Ease(Y,2.815f,3.323f)*(1.f-Ease(Y,10.991f,11.391f));
        const float Stair=Ease(X,16.891f,17.411f)*(1.f-Ease(X,19.225f,19.719f))
            *(1.f-Ease(Y,6.833f,7.618f));
        const float Level=Ease(Z,-4.455f,-3.462f)*(1.f-Ease(Z,-1.076f,-.188f));
        return Wing*Level*(1.f-Stair);
    }
    // B1, Studio/house.py. The north partition at y=8.5 has two doors
    // to the water plant and workbench. Crossfade from the existing aisle
    // into both rooms with one weight, so the jambs never admit a sky slit.
    inline float ServiceEnclosure(const FVector& P)
    {
        const float X=float(P.X), Y=float(P.Y), Z=float(P.Z);
        if(X<=12.43f || X>=21.11f || Y<=5.76f || Y>=11.11f || Z<=-3.66f || Z>=-.277f)return 0.f;
        const float Along=Ease(X,13.52f,15.35f)*(1.f-Ease(X,17.83f,19.59f));
        const float Return=Ease(X,16.45f,17.12f);
        const float Front=Ease(Y,6.68f-.92f*Return,7.095f-.075f*Return);
        const float Level=Ease(Z,-3.64f,-3.20f)*(1.f-Ease(Z,-1.13f,-.31f));
        // Matched camera regression against the original B1 partition.
        static const bool bLegacyService56=FParse::Param(FCommandLine::Get(),TEXT("QOriginalBench56"));
        if(bLegacyService56)
        {
            if(X<=13.52f || X>=19.59f || Y<=5.76f || Y>=8.82f || Z<=-3.64f || Z>=-.31f)return 0.f;
            const float Width=Front*(1.f-Ease(Y,8.235f,8.82f));
            return Along*Width*Level;
        }
        const float Aisle=Along*Front*Level;
        // The common back wall and the east return are 22 cm thick. The
        // west wall toward the vehicle court is 14 cm. Fade in the slabs.
        const float Rooms=Ease(X,12.43f,12.57f)*(1.f-Ease(X,20.89f,21.11f))
            *(1.f-Ease(Y,10.89f,11.11f))*Ease(Z,-3.66f,-3.38f)*(1.f-Ease(Z,-.37f,-.277f));
        return FMath::Lerp(Aisle,Rooms,Ease(Y,8.235f,8.82f));
    }
    // The solar disk sets before the sky. Separate the civil and nautical tails
    // from the direct term for both hemispheres of the day and each declination.
    // These gains are a camera look, not a field measurement of moonlight.
    static float LateSky(float Altitude)
    {
        return (3.15f + 91.f*Ease(Altitude,-.121f,.042f) + 20.f*Ease(Altitude,-.198f,.017f))
            * (1.f-Ease(Altitude,-.025f,.119f));
    }
    // Render one occupied volume. The garage has an open south aperture and
    // keeps both the sky and the sun. Only the sealed second basement is below
    // every exterior opening. Ease through the return of the stair and the lift,
    // never through a hard switch tied to a named camera or a time of day.
    struct FEnvelope
    {
        float Sky=1.f,Air=1.f;
        explicit FEnvelope(const FVector& P)
        {
            if(P.Z>.96 || QLane::Outdoor(P.X*100.,P.Y*100.))return;
            const float Edge=FMath::Min(FMath::Min(float(P.X)-4.691f,35.305f-float(P.X)),
                FMath::Min(float(P.Y)-2.629f,18.371f-float(P.Y)));
            const float Building=Ease(Edge,-.062f,.199f);
            const float Covered=1.f-Ease(float(P.Z),-4.911f,-3.438f);
            Sky=1.f-Building*Covered;
            Sky*=1.f-ServiceEnclosure(P);
            // Prevent exterior fog from being integrated into mirror rays
            // and light shafts in sealed rooms. At the motor court only the
            // unroofed part of the ramp is open to the outdoor air.
            const float Ramp=(1.f-Ease(float(P.X),10.96f,12.66f))*Ease(float(P.Y),8.15f,12.642f);
            const float Lower=1.f-Ease(float(P.Z),-.961f,.655f);
            Air=1.f-Building*Lower*(1.f-Ramp*(1.f-Covered));
            const float CourtOutside=1.f-QRallyCourt::Weight(float(P.X),float(P.Y),float(P.Z));
            Sky*=CourtOutside;
            Air*=CourtOutside;
            // The billiards and river rooms share a second-basement extension.
            // Overlap the original shell at the doorway. Fade within the masonry.
            if(P.Z < -3.62 && P.Y > 17.85 && P.Y < 25.55){
                const float X=float(P.X),Y=float(P.Y),Z=float(P.Z);
                const float XY=FMath::Min(FMath::Min(X-12.5f,23.5f-X),FMath::Min(Y-18.05f,25.38f-Y));
                const float Volume=FMath::Min(XY,FMath::Min(Z+7.03f,-3.775f-Z));
                const float Outside=1.f-Ease(Volume,-.09f,0.f);
                Sky*=Outside;
                Air*=Outside;
            }
            // B2 east wing, in metres. Its two ceilings and outer lintel
            // sit at different heights. Union their interiors before the
            // fade so neither doorway opens a slit of sun or exterior fog.
            if(P.X>34.8 && P.X<43.0 && P.Z < -2.70 && P.Z > -7.20)
            {
                const float X=float(P.X), Y=float(P.Y), Z=float(P.Z);
                const float Gate=FMath::Min(FMath::Min(X-35.f,-4.513f-Z),FMath::Min(Y-7.342f,8.958f-Y));
                const float Foyer=FMath::Min(FMath::Min(X-35.4f,-3.78f-Z),FMath::Min(Y-5.9f,9.36f-Y));
                const float Hall=FMath::Min(FMath::Min(X-35.45f,-2.83f-Z),FMath::Min(Y-9.36f,23.06f-Y));
                const float Inner=FMath::Min(FMath::Min(42.8f-X,Z+7.03f),FMath::Max(Gate,FMath::Max(Foyer,Hall)));
                const float Outside=1.f-Ease(Inner,-.10f,0.f);
                Sky*=Outside;
                Air*=Outside;
            }
        }
    };
    template<class T>
    static T* Component(AActor* Owner)
    {
        T* C=NewObject<T>(Owner);
        Owner->AddInstanceComponent(C);
        C->SetupAttachment(Owner->GetRootComponent());
        C->SetMobility(EComponentMobility::Movable);
        return C;
    }
    static FVector Position(const TSharedPtr<FJsonObject>& J,const TCHAR* Key)
    {
        const auto& A=J->GetArrayField(Key);
        return FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber());
    }
}

void AQilanPawn::BuildLight(const TSharedPtr<FJsonObject>& Data)
{
    using namespace QLight;
    const FVector P=Position(Data,TEXT("at"));
    const FString Kind=Data->GetStringField(TEXT("kind"));
    const bool Spot=Kind==TEXT("spot");
    const bool Panel=Kind==TEXT("rect");
    const bool Always=Data->GetStringField(TEXT("mode"))==TEXT("always");
    const float Power=Data->GetNumberField(TEXT("lm"));
    const float Size=Data->GetNumberField(TEXT("size"));
    float Radius=Data->GetNumberField(TEXT("radius"));
    const FVector Forward=Position(Data,TEXT("direction")).GetSafeNormal();
    // A light looking straight down needs a second axis to keep the strip parallel to the joinery.
    const FRotator Aim=Panel && Data->HasField(TEXT("span"))
        ? FRotationMatrix::MakeFromXY(Forward,Position(Data,TEXT("span"))).Rotator()
        : Forward.Rotation();
    FString Optic,FixtureRole,Zone;
    Data->TryGetStringField(TEXT("zone"),Zone);
    Data->TryGetStringField(TEXT("optic"),Optic);
    Data->TryGetStringField(TEXT("role"),FixtureRole);
    const int32 OpticSlot=Data->HasField(TEXT("opticSlot"))?Data->GetIntegerField(TEXT("opticSlot")):INDEX_NONE;
    const bool DeskSource=FixtureRole==TEXT("caseLED");
    const int32 Coupe=Data->HasField(TEXT("gtSlot"))?Data->GetIntegerField(TEXT("gtSlot")):INDEX_NONE;
    const bool LocalOptic=QOptic::Valid(OpticSlot) && TaskOptics.IsValid();
    // The effective luminous surface of a picture is also the source for
    // the reflected screen light. Screen state is independent of room dimmers.
    int32 Screen=Data->HasField(TEXT("device"))?Data->GetIntegerField(TEXT("device")):-1;
    if(Screen<0 && Panel && FixtureRole==TEXT("cinema") && Power==179.f)Screen=2;
    if(Screen<0 && Panel && FixtureRole==TEXT("karaoke") && Power==111.f)Screen=3;
    if(Screen==2)Radius=7.925f;
    if(Screen==3)Radius=5.243f;
    ULocalLightComponent* L=nullptr;
    if(Panel)
    {
        URectLightComponent* Area=Component<URectLightComponent>(Site);
        Area->SetSourceWidth(float(Data->GetNumberField(TEXT("width")))*100);
        Area->SetSourceHeight(float(Data->GetNumberField(TEXT("height")))*100);
        Area->SetBarnDoorAngle(FixtureRole==TEXT("shelf")?48.f:74.f);
        Area->SetBarnDoorLength(FixtureRole==TEXT("shelf")?5.f:9.f);
        L=Area;
    }
    else
    {
        UPointLightComponent* Luminaire=nullptr;
        if(Spot)
        {
            USpotLightComponent* Down=Component<USpotLightComponent>(Site);
            const float Cone=Data->GetNumberField(TEXT("cone"));
            Down->SetOuterConeAngle(Cone);
            Down->SetInnerConeAngle(Cone*(Optic.IsEmpty()?.34f:.69f));
            Luminaire=Down;
        }
        else Luminaire=Component<UPointLightComponent>(Site);
        Luminaire->SetSourceRadius(Size*100.f);
        L=Luminaire;
        if(!Optic.IsEmpty())
        {
            const FString Resource=FString::Printf(TEXT("/Game/Qilan/Optics/LP_%s.LP_%s"),*Optic,*Optic);
            if(UTextureLightProfile* Profile=LoadObject<UTextureLightProfile>(nullptr,*Resource))
            {
                L->SetIESTexture(Profile);
                L->SetUseIESBrightness(false);
            }
            else UE_LOG(LogTemp,Warning,TEXT("QILAN_OPTIC_MISSING %s"),*Optic);
        }
    }
    L->SetRelativeRotation(Aim);
    L->SetRelativeLocation(P*100.);
    if(FixtureRole==TEXT("lift"))
    {
        CarLamp=L;CarLampHome=P*100.;
        // The isolated constant-current car and its two lighting channels
        // must not acquire temporal noise from the street or the landings.
        L->bAllowMegaLights=false;
        // A constant-current driver travels with the car. Keep the default
        // channel too so carried objects are lit and the panel lights the sill.
        L->SetLightingChannels(true,true,false);
        L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(true);
    }
    L->SetIntensityUnits(ELightUnits::Lumens);
    const bool bCourtRect=Panel && Zone==TEXT("Gym") && Data->HasField(TEXT("rallyRibbon"));
    const bool bCourtReturn=bCourtRect && Data->HasField(TEXT("rallyReturn"));
    const bool bRailStrip=bCourtRect && !bCourtReturn && FMath::Abs(P.Z+6.373)<.002 &&
        FMath::Abs(Power-61.f)<.01f && FMath::Abs(Radius-1.187f)<.002f;
    const bool bSideReturn=bCourtReturn && FMath::Abs(P.X-24.83)<.002 &&
        FMath::Abs(FMath::Abs(P.Y-.56)-1.302)<.002 && FMath::Abs(P.Z+6.981)<.002;
    const bool bBatReturn=bCourtReturn && P.Equals(FVector(26.691,.606,-6.987),.002);
    // Reach the scoreboard and the opposite slatted recess with the
    // existing shadowed apertures. Reduce their flux below so the net,
    // centre line and two rubbers retain their original values.
    const bool bCourtOverhead=bCourtRect && !bCourtReturn && FMath::Abs(P.Z+3.959)<.002 &&
        FMath::Abs(P.X-24.75)<.002 && FMath::Abs(FMath::Abs(P.Y-.56)-1.06)<.002;
    const bool bScoreSide=P.Y<.56;
    if(bCourtOverhead)Radius=bScoreSide?5.13f:4.95f;
    // Aim the two warm recessed end strips slightly inward. Their
    // falloffs overlap on the welded rubber under the net, ending
    // inside the court walls without a new point source or fill.
    if(bRailStrip)
    {
        constexpr double AimX=.526;
        const FVector IntoCourt(FMath::Sign(Forward.X)*AimX,0.,-FMath::Sqrt(1.-AimX*AimX));
        L->SetRelativeRotation(FRotationMatrix::MakeFromXY(IntoCourt,FVector::RightVector).Rotator());
        Radius=2.30f;
    }
    L->SetAttenuationRadius(Radius*100.f);
    const bool Botanical=FixtureRole==TEXT("flower");
    // Narrow LED diffusers in the hood and in the two cabinet reveals. These
    // are not the adjacent warmer paper shades or the cold cabinet lights.
    const bool CounterLED=Panel && Zone==TEXT("Kitchen") && FixtureRole==TEXT("kitchen")
        && Size<.014f && Radius<2.0f && !FParse::Param(FCommandLine::Get(),TEXT("QTaskLegacy"));
    const bool HoodLED=CounterLED && Power>81.f;
    // Existing joinery channels. The hood has its own switched emitter and
    // daylight compensation in FQilanGalley::LampScale. Never drive it twice.
    static const bool bTaskPhotometry=!FParse::Param(FCommandLine::Get(),TEXT("QOldTaskPhotometry"));
    const bool bKitchenStrip=bTaskPhotometry && Always && CounterLED && !HoodLED;
    const bool bCupboardEast=bKitchenStrip && P.Equals(FVector(30.450,8.902,1.689),.002);
    const bool bCupboardWest=bKitchenStrip && P.Equals(FVector(28.851,8.902,1.689),.002);
    const bool bUnderCabinet=bCupboardEast || bCupboardWest;
    const bool bAisleDiffuser=bTaskPhotometry && Panel && Always && Zone==TEXT("Study") &&
        FixtureRole==TEXT("utility") && P.Equals(FVector(25.489,5.143,3.214),.002);
    // Optional comparison on the fixed evening-only roof downlight.
    const bool bDeckLens=bTaskPhotometry && Spot && !Always && FixtureRole==TEXT("eave") &&
        P.Equals(FVector(21.272,9.246,9.949),.002) && FParse::Param(FCommandLine::Get(),TEXT("QDeckLens"));
    if(bUnderCabinet)
    {
        // Rotate a 24 mm diffuser around its long X axis. The physical
        // aperture stays wholly inside the 32 mm wide joinery recess.
        const FVector ToCounter(0.,bCupboardEast?.625:.375,-1.);
        L->SetRelativeRotation(FRotationMatrix::MakeFromXY(ToCounter.GetSafeNormal(),FVector::ForwardVector).Rotator());
        auto* StripLens=CastChecked<URectLightComponent>(L);
        StripLens->SetBarnDoorLength(1.45f);
        StripLens->SetBarnDoorAngle(77.f);
        Radius=bCupboardEast?2.18f:1.89f;
        L->bAllowMegaLights=false;
    }
    if(bAisleDiffuser)Radius=5.32f;
    if(bDeckLens)
    {
        L->SetRelativeRotation(FVector(-.218,.436,-1.).Rotation());
        CastChecked<USpotLightComponent>(L)->SetInnerConeAngle(24.f);
        Radius=4.32f;
    }
    if(bUnderCabinet || bAisleDiffuser || bDeckLens)L->SetAttenuationRadius(Radius*100.f);
    // Opt-in check on the two existing downlights closest to the KTV cabinet.
    // Keep their actual luminous flux, cast flags, CCT, and dimmer paths.
    if(Spot && Always && Zone==TEXT("Ktv") && FixtureRole==TEXT("karaoke") &&
        Screen<0 && Optic.IsEmpty() && FMath::IsNearlyEqual(Power,182.f,.01f) &&
        Data->HasField(TEXT("circuit")) && Data->GetIntegerField(TEXT("circuit"))==10 &&
        Data->HasField(TEXT("layer")) && Data->GetIntegerField(TEXT("layer"))==0 &&
        FParse::Param(FCommandLine::Get(),TEXT("QBadgeLens56")))
    {
        const bool bNear=P.Equals(FVector(6.901,6.653,-3.833),.002);
        const bool bFar=P.Equals(FVector(7.765,3.425,-3.833),.002);
        if(bNear || bFar)
        {
            const FVector Axis=bNear?FVector(-.16,-.18,-1.):FVector(-.238,.116,-1.);
            L->SetRelativeRotation(Axis.Rotation());
            UE_LOG(LogTemp,Display,TEXT("QILAN_BADGE56 ktv line=10 layer=0 at=%s axis=%s"),*P.ToString(),*Axis.GetSafeNormal().ToString());
        }
    }
    // Keep a contact-scale projection under the reading lights. Their
    // VSM pages are invalidated by the WPO of stems and flowers.
    // Interior downlights and the stair wash use virtual shadow maps. Keep ray
    // traced visibility on the large panels where the source width is visible.
    const bool Outdoors=Zone==TEXT("Garden");
    if(!Panel || Botanical || Power<128.f || FixtureRole==TEXT("garage"))
        L->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    if(Botanical || (Spot && !Outdoors && Power>88.f))
    {
        L->ContactShadowLengthInWS=true;
        L->ContactShadowLength=Botanical?4.2f:2.9f;
        L->ContactShadowCastingIntensity=Botanical?.65f:.48f;
    }
    // Resolve the small gap between the kettle and its trivet at the hob.
    if(HoodLED)
    {
        L->ContactShadowLengthInWS=true;
        L->ContactShadowLength=1.24f;
        L->ContactShadowCastingIntensity=.49f;
    }
    L->SetShadowBias(bUnderCabinet?.26f:.36f);
    L->SetUseTemperature(true);
    // Differentiate the task optic from the 2,650 K pendant light. Preserve
    // the calibrated flux curve, scene white balance and all circuit trims.
    const float Kelvin=Screen==2?5930.f:Screen==3?5480.f:
        float(Data->GetNumberField(TEXT("temp")))+(CounterLED?(HoodLED?412.f:237.f):0.f);
    L->SetTemperature(Kelvin);
    // Keep each pendant local to its counter or table. The visible paper
    // shade is wider than the bulb that casts the contact shadow underneath.
    const bool bIsland=Zone==TEXT("Kitchen");
    const bool bPendant=!Panel && !Spot && FixtureRole==TEXT("paper") &&
        Optic==TEXT("Washi") && (bIsland || Zone==TEXT("Dining")) && Data->HasField(TEXT("handLamp"));
    if(bPendant)
    {
        auto* Bulb=CastChecked<UPointLightComponent>(L);
        Bulb->bAllowMegaLights=false;
        Bulb->SetSourceRadius(bIsland?6.f:12.f);
        Bulb->SetSoftSourceRadius(bIsland?10.f:17.f);
        Bulb->SetAttenuationRadius(bIsland?182.f:238.f);
    }
    L->SetCastShadows(bPendant || bUnderCabinet || FixtureRole==TEXT("lift"));
    // The broad diffuse fill has no corresponding emitter in a mirror.
    const bool Fill=FixtureRole==TEXT("fill") || (!Panel && !Spot && Size>=.24f && FixtureRole==TEXT("ambient"));
    const bool Strip=FixtureRole==TEXT("inspect") || FixtureRole==TEXT("garage");
    // For an enclosed shade the visible emitter in the reflection is the
    // fabric itself. A second analytic highlight would pass through the shade.
    const bool Covered=FixtureRole==TEXT("ribPaper") || FixtureRole==TEXT("opalTable")
        || FixtureRole==TEXT("deskCone") || FixtureRole==TEXT("linenLamp")
        || FixtureRole==TEXT("paper") || FixtureRole==TEXT("fabric");
    if(Covered && !bPendant)
    {
        if(UPointLightComponent* Bulb=Cast<UPointLightComponent>(L))
            Bulb->SetSoftSourceRadius(FMath::Max(Size*100.f,FixtureRole==TEXT("paper") ? 19.f : 13.f));
    }
    L->SetSpecularScale(Fill?0.f:Covered?.083f:Strip?.283f:Panel?.261f:FixtureRole==TEXT("water")?.344f:Size>.36f?.13f:.63f);
    if(CounterLED)L->SetSpecularScale(HoodLED?.304f:.281f);
    if(bUnderCabinet)L->SetSpecularScale(bCupboardEast?.435f:.342f);
    if(bAisleDiffuser)L->SetSpecularScale(.495f);
    L->SetIndirectLightingIntensity(Strip?.681f:Panel?.784f:.974f);
    L->SetVolumetricScatteringIntensity(FixtureRole==TEXT("grove")?.187f:.068f);
    // Short, diffuse floor bounce. Limit to the frame; never propagate
    // a second artificial reflection or add a volumetric light source.
    if(Data->HasField(TEXT("rallyReturn")))
    {
        L->SetSpecularScale(bSideReturn?.129f:.064f);
        L->SetIndirectLightingIntensity(0.f);
        L->SetVolumetricScatteringIntensity(0.f);
    }
    if(FixtureRole==TEXT("lift"))
    {
        L->SetIndirectLightingIntensity(0.f);
        L->SetVolumetricScatteringIntensity(0.f);
        // Keep the factory CCT from the car fixture, independent of landing presets.
        L->SetSpecularScale(.218f);
    }
    L->SetIntensity(Always && !Fill && Coupe<0?Power:0);
    if(Fill || Coupe>=0)L->SetVisibility(false);
    if(Coupe>=0)
    {
        if(Coupe==1)L->SetLightColor(FLinearColor(1.f,.047f,.012f));
        L->SetVolumetricScatteringIntensity(.018f);
        L->SetIndirectLightingIntensity(Coupe==0?.62f:.16f);
        if(Coupe==3)
        {
            // The hidden aperture is light-linked to the leather returns.
            // No VSM pages, volumetric halo, reflected sky or side-glass light.
            L->SetLightingChannels(false,false,true);
            L->SetAffectTranslucentLighting(false);
            L->SetIndirectLightingIntensity(0.f);
            L->SetVolumetricScatteringIntensity(0.f);
            L->SetSpecularScale(.18f);
        }
        if(GrandTour)GrandTour->Bind(Coupe,L);
    }
    L->RegisterComponent();
    // Preserve the transition from outdoor luminance to the narrow north-facing hall.
    // Accent and art lighting have an independent day circuit and night dimmer.
    const bool Entry=P.X>21.1 && P.X<23.97 && P.Y>3.11 && P.Y<6.96 && P.Z>.12 && P.Z<3.47;
    const bool Reveal=FixtureRole==TEXT("shelf");
    float AdaptedGain=Entry && Always ? (Reveal ? (P.Z<1?14.3f:P.Y>6.6?4.7f:13.4f)
        : Fill?8.2f:Spot?6.8f:2.27f) : 1.f;
    float Night=Entry && Always ? (Reveal?.656f:Fill?.371f:.736f) : 1.f;
    // Per-luminaire photometry for lights seen inside bright rooms. A sheltered
    // shelf needs a different daylight compensation than a window-facing lamp.
    double Bright=1.,Dark=1.;
    if(Always && Data->TryGetNumberField(TEXT("dayScale"),Bright))
        AdaptedGain=FMath::Clamp(float(Bright),.04f,28.f);
    if(Always && Data->TryGetNumberField(TEXT("nightScale"),Dark))
        Night=FMath::Clamp(float(Dark),.04f,4.f);
    // Allocation favours nearby modelling lights. A broad luminous shade
    // must not steal the shadow map from the small spot grazing the wall.
    const bool ShadowEligible=bPendant || (!Fill && !Covered && (bUnderCabinet || LocalOptic || DeskSource || Botanical || Power>81.f || (Spot && Radius>1.8f)
        || (Panel && !bRailStrip && Radius>2.12f && !Reveal) || FixtureRole==TEXT("lift")));
    const float Importance=FixtureRole==TEXT("lift")?2.8f:Botanical?2.06f:Optic.Len()>0?1.54f:Panel?1.28f:1.f;
    const bool Broad=Fill || (!Panel && !Spot && Size>.248f && FixtureRole.IsEmpty());
    // Fixed stage colour temperature. Local scene presets still control the cue.
    const float Warmth=Outdoors || Strip || Zone==TEXT("Plant") || Zone==TEXT("Lift") || Zone==TEXT("Music") ? 0.f :
        Zone==TEXT("Kitchen") || Zone==TEXT("Bath") || Zone==TEXT("Studio") ? 128.f :
        Zone==TEXT("Suite") || Zone==TEXT("Guest") || Zone==TEXT("Landing") ? 201.f : 163.f;
    float Installed=bPendant?Power*.955f:Power;
    if(Screen==2)Installed=816.f;
    else if(Screen==3)Installed=318.f;
    else if(Zone==TEXT("Cinema"))Installed*=1.61f;
    else if(Zone==TEXT("Ktv"))Installed*=1.51f;
    else if(Zone==TEXT("Music"))Installed*=1.46f;
    else if(Zone==TEXT("Spa") && FixtureRole==TEXT("poolBeam"))Installed*=1.74f;
    else if(Zone==TEXT("Spa") && Panel && FixtureRole!=TEXT("poolGrazing"))Installed*=1.42f;
    else if(Zone==TEXT("Gym") || Zone==TEXT("Club"))Installed*=1.33f;
    if(bCourtOverhead)Installed*=bScoreSide?.842f:.858f;
    if(bRailStrip)Installed*=.85721f;
    // Nominal flux at the two ends of the existing continuous daylight
    // curve. UpdateFixtures still applies the user's circuit and dimmer,
    // temperature presets, power metering and the real housing occlusion.
    if(bUnderCabinet || bAisleDiffuser)
    {
        const float DayLm=bAisleDiffuser?2440.f:bCupboardEast?282.f:158.f;
        Installed=bAisleDiffuser?842.f:bCupboardEast?94.f:76.f;
        Night=1.f;AdaptedGain=DayLm/Installed;
    }
    if(bDeckLens)Installed=264.f;
    Lamps.Add(FFixture{L,Installed*Night,Always,ShadowEligible,AdaptedGain/Night,Broad,Importance,
        FName(*Zone),FName(*FixtureRole),Kelvin,Warmth,
        Data->HasField(TEXT("circuit"))?Data->GetIntegerField(TEXT("circuit")):-1,
        Data->HasField(TEXT("layer"))?Data->GetIntegerField(TEXT("layer")):0,
        Screen,LocalLamps?LocalLamps->Fixture(Data):INDEX_NONE});
    Lamps.Last().bDesk=DeskSource;
    Lamps.Last().bMatchRibbon=Data->HasField(TEXT("rallyRibbon"));
    Lamps.Last().GTSlot=Coupe;
    if(!LocalOptic && (bSideReturn || bBatReturn))
    {
        // Short, diffuse returns from the sports floor at the player's end.
        // Use the existing driver so breaker, colour, dimmer and fade agree.
        // The bat's own lobe has an isolated receiver. Keep it off skin,
        // sleeves and the playing surface, and extinguish it on leaving.
        FFixture MatDriver=Lamps.Last();
        const bool RightRail=P.Y<.56;
        // A tilted backhand can face away from the floor and all three
        // overhead apertures. Bound two returns from the end wall to the
        // same receiver. Their extents cover the two full strokes without
        // illuminating the table, the ball, the fingers or other courts.
        const int32 Count=bBatReturn?3:1;
        for(int32 Index=0;Index<Count;++Index)
        {
            const bool Rear=Index!=0;
            const FVector Centre=Rear?FVector(27.73,Index==1?-.40:1.52,-5.78):
                (bBatReturn ? P+FVector(.093,-.898,0.) :
                P+FVector(RightRail?1.65:1.76,RightRail?.072:-.102,0.));
            const FVector Along=bBatReturn?-FVector::RightVector:FVector::ForwardVector;
            const FVector Outward=Rear?-FVector::ForwardVector:FVector::UpVector;
            auto* Mat=Component<URectLightComponent>(Site);
            Mat->bAllowMegaLights=false;
            Mat->SetRelativeLocation(Centre*100.);
            Mat->SetRelativeRotation(FRotationMatrix::MakeFromXY(Outward,Along).Rotator());
            Mat->SetSourceWidth(Rear?114.f:(bBatReturn?58.8f:62.f));
            Mat->SetSourceHeight(Rear?64.f:(bBatReturn?35.4f:39.f));
            Mat->SetBarnDoorAngle(88.f);
            Mat->SetBarnDoorLength(.001f);
            Mat->SetLightingChannels(!bBatReturn,false,bBatReturn);
            Mat->SetIntensityUnits(ELightUnits::Lumens);
            Mat->SetAttenuationRadius(Rear?220.f:(bBatReturn?171.f:137.f));
            Mat->SetSpecularScale(Rear?.46f:(bBatReturn?.74f:.32f));
            Mat->SetCastShadows(false);
            Mat->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
            Mat->SetAffectReflection(false);
            Mat->SetAffectGlobalIllumination(false);
            Mat->SetAffectTranslucentLighting(false);
            Mat->SetIndirectLightingIntensity(0.f);
            Mat->SetVolumetricScatteringIntensity(0.f);
            Mat->SetUseTemperature(true);
            FFixture Driver=MatDriver;
            Driver.Light=Mat;
            Driver.Role=FName(bBatReturn?TEXT("gumReturn"):TEXT("railReturn"));
            if(Rear)
            {
                Driver.Power=228.f;
                Driver.Kelvin=Index==1?4970.f:5540.f;
            }
            else
            {
                Driver.Power*=bBatReturn?.80f*(.588f*.354f)/(1.412f*.398f):(RightRail?.815f:1.f);
                Driver.Kelvin=bBatReturn?FMath::Lerp(Kelvin,6150.f,.825f):FMath::Lerp(Kelvin,4175.f,.75f);
            }
            Driver.Shadow=false;
            Mat->SetTemperature(Driver.Kelvin);
            Mat->SetIntensity(0.f);
            Mat->SetVisibility(false);
            Mat->RegisterComponent();
            Lamps.Add(Driver);
        }
    }
    if(LocalOptic)
    {
        Lamps.Last().OpticSlot=OpticSlot;
        TaskOptics->Bind(OpticSlot);
        // A masked instrument reflection is independent of the garage
        // dimmer. Inherit the car's reading-light driver and distance fade
        // from slot zero. Only the inner trim and the headliner receive it.
        if(OpticSlot==0 && Panel && Data->HasField(TEXT("mapReturns")))
        {
            float ReturnScale=1.f;
            FParse::Value(FCommandLine::Get(),TEXT("QGTMapReturn="),ReturnScale);
            ReturnScale=FMath::Clamp(ReturnScale,0.f,1.75f);
            const FFixture MapDriver=Lamps.Last();
            for(const auto& Element:Data->GetArrayField(TEXT("mapReturns")))
            {
                if(ReturnScale<=0.f)break;
                const auto Reflector=Element->AsObject();
                const FVector SourceMM=Position(Reflector,TEXT("at"));
                ULocalLightComponent* ReturnLamp=nullptr;
                if(Reflector->HasField(TEXT("width")))
                {
                    auto* ReturnArea=Component<URectLightComponent>(Site);
                    ReturnArea->SetSourceWidth(float(Reflector->GetNumberField(TEXT("width")))*.1f);
                    ReturnArea->SetSourceHeight(float(Reflector->GetNumberField(TEXT("height")))*.1f);
                    ReturnArea->SetBarnDoorAngle(88.f);
                    ReturnArea->SetBarnDoorLength(.001f);
                    const FVector Facing=Position(Reflector,TEXT("direction")).GetSafeNormal();
                    ReturnArea->SetRelativeRotation(FRotationMatrix::MakeFromXY(Facing,FVector::ForwardVector).Rotator());
                    ReturnLamp=ReturnArea;
                }
                else
                {
                    auto* Rim=Component<UPointLightComponent>(Site);
                    Rim->SetSourceRadius(float(Reflector->GetNumberField(TEXT("source")))*.1f);
                    Rim->SetSoftSourceRadius(float(Reflector->GetNumberField(TEXT("soft")))*.1f);
                    ReturnLamp=Rim;
                }
                // Reconstruct the fixed mounting datum from the reading light.
                ReturnLamp->SetRelativeLocation(P*100.+(SourceMM-FVector(0.,2.,-31.45))*.1);
                ReturnLamp->SetLightingChannels(false,true,false);
                ReturnLamp->SetAffectTranslucentLighting(false);
                ReturnLamp->SetIndirectLightingIntensity(0.f);
                ReturnLamp->SetVolumetricScatteringIntensity(0.f);
                ReturnLamp->SetCastShadows(false);
                ReturnLamp->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
                ReturnLamp->SetIntensityUnits(ELightUnits::Lumens);
                ReturnLamp->SetAttenuationRadius(float(Reflector->GetNumberField(TEXT("radius")))*.1f);
                ReturnLamp->SetSpecularScale(float(Reflector->GetNumberField(TEXT("spec"))));
                ReturnLamp->SetUseTemperature(true);
                FFixture ReturnCircuit=MapDriver;
                ReturnCircuit.Light=ReturnLamp;
                ReturnCircuit.Role=FName(TEXT("mapReturn"));
                ReturnCircuit.Kelvin=float(Reflector->GetNumberField(TEXT("kelvin")));
                ReturnCircuit.Power=Night*ReturnScale*float(Reflector->GetNumberField(TEXT("lm")));
                ReturnCircuit.Shadow=false;
                ReturnLamp->SetTemperature(ReturnCircuit.Kelvin);
                ReturnLamp->SetIntensity(0.f);
                ReturnLamp->SetVisibility(false);
                ReturnLamp->RegisterComponent();
                Lamps.Add(ReturnCircuit);
            }
        }
    }
#include "BuildWarmZones.inl"
#include "GateWash56.inl"
#include "ML56RailDriver.inl"
}

void AQilanPawn::BuildWeather()
{
    QLight::BackIslandBasin(Site.Get(),Plumbing.Get());
    using namespace QLight;
    // This property has hundreds of photometric emitters in closed rooms.
    // Preserve their cast flags when seen through the garden facade. Request
    // full-resolution sampling for local lights on both native and RTC views.
    // The sun, moon and sealed car keep their original independent shadows.
    if(IsRunningGame() && !FParse::Param(FCommandLine::Get(),TEXT("QTraditionalLamps")))
    {
        auto SetFeature=[](const TCHAR* Name,int32 Value)
        {
            IConsoleVariable* Setting=IConsoleManager::Get().FindConsoleVariable(Name);
            if(!Setting)return -1;
            Setting->Set(Value,ECVF_SetByCode);
            return Setting->GetInt();
        };
        const int32 Density=SetFeature(TEXT("r.MegaLights.DownsampleMode"),0);
        const int32 Samples=SetFeature(TEXT("r.MegaLights.NumSamplesPerPixel"),4);
        const int32 LocalLighting=SetFeature(TEXT("r.MegaLights.EnableForProject"),1);
        UE_LOG(LogTemp,Display,TEXT("QILAN_OPTICS megalights=%d downsample=%d spp=%d"),LocalLighting,Density,Samples);
    }
    USkyAtmosphereComponent* Air=Component<USkyAtmosphereComponent>(Site);
    Atmosphere=Air;
    Air->SetMieScatteringScale(.0038f);
    Air->SetMieAnisotropy(.803f);
    Air->SetRayleighScatteringScale(.031f);
    Air->RegisterComponent();
    UMaterialInterface* CoverLayer=FParse::Param(FCommandLine::Get(),TEXT("QLegacySky"))?nullptr:
        LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Weather/M_AlpenAir.M_AlpenAir"));
    if(CoverLayer && !CoverLayer->GetUsageByFlag(MATUSAGE_VolumetricCloud))
    {
        UE_LOG(LogTemp,Error,TEXT("QILAN_UNUSABLE_SKY: missing volumetric cloud permutation"));
        CoverLayer=nullptr;
    }
#if WITH_EDITOR
    // Finish the cloud permutation before the first real-time sky capture.
    // A surface fallback cannot write the skylight's six low-res faces.
    if(CoverLayer && GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
    bAlpineClouds=CoverLayer!=nullptr;
    if(!CoverLayer)CoverLayer=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
    if(UMaterialInterface* M=CoverLayer)
    {
        UVolumetricCloudComponent* Cloud=Component<UVolumetricCloudComponent>(Site);
        Cloud->SetLayerBottomAltitude(bAlpineClouds?1.49f:1.72f);
        Cloud->SetLayerHeight(bAlpineClouds?4.36f:3.7f);
        Cloud->SetViewSampleCountScale(bAlpineClouds?1.96f:1.17f);
        if(bAlpineClouds)
        {
            Cloud->SetTracingStartMaxDistance(160.f);
            Cloud->SetTracingMaxDistance(44.f);
            Cloud->SetbUsePerSampleAtmosphericLightTransmittance(true);
            Cloud->SetReflectionViewSampleCountScale(.614f);
            Cloud->SetShadowViewSampleCountScale(1.16f);
            Cloud->SetShadowReflectionViewSampleCountScale(.411f);
            Cloud->SetShadowTracingDistance(8.3f);
            Cloud->SetStopTracingTransmittanceThreshold(.007f);
            Cloud->SetSkyLightCloudBottomOcclusion(.583f);
            UE_LOG(LogTemp,Display,TEXT("QILAN_ALPEN_AIR moisture=2048 volume=128"));
        }
        UMaterialInstanceDynamic* CloudLayer=UMaterialInstanceDynamic::Create(M,Site);
        Vapour=CloudLayer;
        CloudLayer->SetVectorParameterValue(TEXT("Layout_WindControls"),FLinearColor(.146f,.092f,.5f,.333333f));
        Cloud->SetMaterial(CloudLayer);Cloud->RegisterComponent();
    }
    else UE_LOG(LogTemp,Warning,TEXT("QILAN_CLOUD unavailable"));
    Sun=Component<UDirectionalLightComponent>(Site);
    Sun->SetAtmosphereSunLight(true);
    Sun->SetAtmosphereSunLightIndex(0);
    Sun->SetDynamicShadowDistanceMovableLight(12500);
    float Disk=.531f;
    int32 Rays=2;
    FParse::Value(FCommandLine::Get(),TEXT("QSunAngle="),Disk);
    FParse::Value(FCommandLine::Get(),TEXT("QSunRays="),Rays);
    Sun->SetLightSourceAngle(FMath::Clamp(Disk,.1f,2.f));
    Sun->SetLightSourceSoftAngle(.042f);
    Sun->SetSamplesPerPixel(FMath::Clamp(Rays,1,6));
    Sun->SetUseTemperature(true);
    Sun->SetCastShadows(true);
    Sun->SetCastVolumetricShadow(true);
    // The sun projects against the current displaced canopy, not a static
    // far-field ray-tracing proxy. Keep RT for the close local fixtures.
    if(!FParse::Param(FCommandLine::Get(),TEXT("QStaticCanopy")))
        Sun->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    // The multiple scattering approximation underestimates light in the edge
    // of a cumulus. Keep the compensation isolated from ground illumination.
    if(bAlpineClouds)
    {
        Sun->bCastCloudShadows=true;
        Sun->CloudShadowStrength=.767f;
        Sun->CloudShadowOnSurfaceStrength=.557f;
        Sun->CloudShadowOnAtmosphereStrength=.861f;
        Sun->CloudShadowExtent=12.f;
        Sun->CloudShadowMapResolutionScale=1.6f;
        Sun->CloudShadowRaySampleCountScale=1.31f;
        Sun->CloudScatteredLuminanceScale=FLinearColor(1.61f,1.699f,1.807f,1.f);
        Sun->SetAtmosphereSunDiskColorScale(FLinearColor(4.37f,4.12f,3.631f));
    }
    else Sun->CloudScatteredLuminanceScale=FLinearColor(2.33f,2.51f,2.681f,1.f);
    Sun->SetIndirectLightingIntensity(1.095f);
    Sun->RegisterComponent();
    Moon=Component<UDirectionalLightComponent>(Site);
    Moon->SetAtmosphereSunLight(true);
    Moon->SetAtmosphereSunLightIndex(1);
    Moon->SetLightSourceAngle(.59f);
    Moon->SetAtmosphereSunDiskColorScale(FLinearColor(.052f,.075f,.13f));
    Moon->SetLightColor(FLinearColor(.46f,.62f,1.f));
    Moon->SetCastShadows(true);
    Moon->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    Moon->SetDynamicShadowDistanceMovableLight(7500);
    Moon->RegisterComponent();
    StormBeam=Component<UDirectionalLightComponent>(Site);
    StormBeam->SetAtmosphereSunLight(false);
    StormBeam->SetVisibility(false);
    StormBeam->SetIntensity(0.f);
    StormBeam->SetLightSourceAngle(4.25f);
    StormBeam->SetLightSourceSoftAngle(.82f);
    StormBeam->SetCastShadows(true);
    StormBeam->SetCastVolumetricShadow(false);
    StormBeam->SetVolumetricScatteringIntensity(.13f);
    StormBeam->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    StormBeam->SetDynamicShadowDistanceMovableLight(7600.f);
    StormBeam->SetLightColor(FLinearColor(.667f,.799f,1.f),false);
    StormBeam->SetIndirectLightingIntensity(0.f);
    StormBeam->RegisterComponent();
    Sky=Component<USkyLightComponent>(Site);
    Sky->SetRealTimeCapture(true);
    Sky->SetLowerHemisphereColor(FLinearColor::Black);
    Sky->SetRelativeLocation(FVector(2200,2100,1180));
    Sky->SetIntensity(1.f);
    Sky->RegisterComponent();
    Mist=Component<UExponentialHeightFogComponent>(Site);
    Mist->SetRelativeLocation(FVector(0,0,-45));
    Mist->SetFogHeightFalloff(.167f);
    Mist->SetStartDistance(450.f);
    Mist->SetFogMaxOpacity(.77f);
    Mist->SetFogInscatteringColor(FLinearColor(0,0,0));
    Mist->SetDirectionalInscatteringColor(FLinearColor(0,0,0));
    Mist->SetVolumetricFog(true);
    // Keep the first rows of froxels out of occupied rooms. The sunshafts
    // belong beyond the glazing, especially with ray-traced local shadows.
    Mist->SetVolumetricFogStartDistance(349.f);
    Mist->SetVolumetricFogNearFadeInDistance(296.f);
    Mist->SetVolumetricFogDistance(10900.f);
    Mist->SetVolumetricFogScatteringDistribution(.51f);
    Mist->SetVolumetricFogExtinctionScale(.86f);
    Mist->RegisterComponent();
    FPostProcessSettings& P=Lens->PostProcessSettings;
#define QSET(Field,Value) P.bOverride_##Field=true; P.Field=Value
    QSET(ReflectionMethod,EReflectionMethod::Lumen);
    QSET(DynamicGlobalIlluminationMethod,EDynamicGlobalIlluminationMethod::Lumen);
    QSET(LumenRayLightingMode,ELumenRayLightingModeOverride::HitLightingForReflections);
    QSET(LumenSceneLightingQuality,4.f);
    QSET(LumenReflectionsScreenTraces,true);
    QSET(LumenSceneDetail,3.5f);
    QSET(LumenSceneViewDistance,15500.f);
    QSET(LumenReflectionQuality,2.5f);
    QSET(LumenFrontLayerTranslucencyReflections,true);
    QSET(LumenMaxReflectionBounces,2);
    QSET(LumenSceneLightingUpdateSpeed,2.f);
    QSET(LumenFinalGatherLightingUpdateSpeed,2.f);
    QSET(LumenFinalGatherQuality,2.05f);
    QSET(LumenDiffuseColorBoost,1.f);
    // Scene-linear filmic curve. Keep the shoulder soft enough for daylight
    // through the south glazing and peak reflections on glazed porcelain.
    QSET(FilmSlope,.898f);
    QSET(FilmToe,.518f);
    QSET(FilmShoulder,.277f);
    QSET(FilmBlackClip,0.f);
    QSET(FilmWhiteClip,.036f);
    // The default Marcie stock is sampled in the tonemapper after TSR.
    // Reserve the grain for mid tones. A fixed fine grain level in near-black
    // areas absorbs too much of the browser's bit budget for wood and foliage.
    QSET(FilmGrainIntensity,.138f);
    QSET(FilmGrainIntensityShadows,.52f);
    QSET(FilmGrainIntensityMidtones,1.f);
    QSET(FilmGrainIntensityHighlights,.31f);
    QSET(FilmGrainShadowsMax,.106f);
    QSET(FilmGrainHighlightsMin,.537f);
    QSET(FilmGrainHighlightsMax,.923f);
    QSET(AutoExposureMethod,AEM_Histogram);
    QSET(AutoExposureApplyPhysicalCameraExposure,false);
    QSET(AutoExposureBias,.06f);
    QSET(AutoExposureMinBrightness,1.4f);
    QSET(AutoExposureMaxBrightness,15.2f);
    QSET(AutoExposureLowPercent,55.f);
    QSET(AutoExposureHighPercent,84.f);
    QSET(AutoExposureSpeedUp,5.2f);
    QSET(AutoExposureSpeedDown,3.5f);
    QSET(LocalExposureHighlightContrastScale,.617f);
    QSET(LocalExposureShadowContrastScale,.774f);
    QSET(LocalExposureDetailStrength,.96f);
    QSET(LocalExposureBlurredLuminanceBlend,.49f);
    QSET(BloomIntensity,.146f);
    QSET(DepthOfFieldSensorWidth,36.f);
    QSET(DepthOfFieldFocalDistance,0.f);
    QSET(DepthOfFieldFstop,5.6f);
    QSET(DepthOfFieldMinFstop,2.f);
    QSET(DepthOfFieldBladeCount,9);
    QSET(LensFlareIntensity,0.f);
    QSET(VignetteIntensity,.216f);
    QSET(MotionBlurAmount,0.f);
    QSET(WhiteTemp,6280.f);
    QSET(ColorSaturation,FVector4(.963,.942,.927,.979));
#undef QSET
}
// The cloud material is rendered into the atmosphere and real-time sky capture.
// Optical adjustments are shared by both faces of the large panes, never by objects.
void AQilanPawn::SetCloudStudy(float Coverage,float Size,float Density,float Radiance,float Coating,float OriginX,float OriginY)
{
    const float Sheet=bAlpineClouds?QAerial::Profile(Climate,0.f).Sheet:0.f;
    if(Vapour.IsValid())
    {
        Vapour->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"),FMath::Clamp(Coverage,-1.f,1.f));
        Vapour->SetScalarParameterValue(TEXT("Layout_CloudGlobalScale"),FMath::Clamp(Size,1.f,720.f));
        Vapour->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"),FMath::Clamp(Density,0.f,.2f));
        Vapour->SetVectorParameterValue(TEXT("Layout_GlobalTexturePlacement"),FLinearColor(OriginX,OriginY,Sheet,0.f));
    }
    for(const FDisplayMaterial& M:Skins)
    {
        if(!M.Item.IsValid() || (!M.Name.StartsWith(TEXT("Alpine")) && M.Name!=TEXT("Saddle")))continue;
        M.Item->SetVectorParameterValue(TEXT("AirSystem"),FLinearColor(Size,Coverage,bAlpineClouds?Density:0.f,1.f));
        M.Item->SetVectorParameterValue(TEXT("AirOrigin"),FLinearColor(OriginX,OriginY,Sheet,1.f));
    }
    if(Atmosphere.IsValid())
    {
        const float L=FMath::Clamp(Radiance,.5f,3.5f);
        Atmosphere->SetSkyLuminanceFactor(FLinearColor(L*.941f,L*1.029f,L*1.224f,1.f));
    }
    if(ExteriorLite.IsValid())
    {
        ExteriorLite->SetScalarParameterValue(TEXT("Coating"),FMath::Clamp(Coating,.25f,1.f));
        ExteriorLite->SetScalarParameterValue(TEXT("Finish"),.0165f);
        ExteriorLite->SetScalarParameterValue(TEXT("DustFilm"),.011f);
    }
}
void AQilanPawn::WeatherClouds()
{
    const auto Fronts=QAerial::Profile(Climate,Weather?Weather->Load():0.f);
    const float Front=Fronts.Load;
    const float Soft=Front*(.68f+.32f*Front);
    const float CloudCover[]={-.321f,-.285f,-.298f,-.247f};
    const float CloudSize[]={24.1f,31.5f,21.22f,45.15f};
    const float CloudDensity[]={.016f,.021f,.014f,.018f};
    if(bAlpineClouds)
    {
        // Weather systems follow the same season as the garden and ridge.
        constexpr float Coverage[]={-.402f,-.522f,-.557f,-.488f};
        constexpr float Radius[]={43.2f,43.7f,43.4f,38.7f};
        constexpr float Thickness[]={.0174f,.0239f,.0294f,.0198f};
        constexpr float CirrusIce[]={.213f,.142f,.184f,.225f};
        constexpr float X[]={.154f,.254f,.046f,-.178f};
        constexpr float Y[]={.177f,-.023f,-.011f,.275f};
        const auto Layer=QAerial::Layer(Climate,Fronts,Radius[Season],Coverage[Season],
            Thickness[Season],CirrusIce[Season],X[Season],Y[Season]);
        SetCloudStudy(Layer.Coverage,Radius[Season],Layer.Density,
            1.486f-.266f*Front,.593f-.087f*Front,Layer.U,Layer.V);
        if(Vapour.IsValid())
        {
            Vapour->SetScalarParameterValue(TEXT("IceVeil"),Layer.Ice);
            const float Wet=Fronts.Wet;
            Vapour->SetVectorParameterValue(TEXT("Droplets"),FLinearColor(.992f-.016f*Wet,.996f-.011f*Wet,1.f-.007f*Wet));
        }
    }
    else SetCloudStudy(FMath::Lerp(CloudCover[Season],.19f,Front),CloudSize[Season],
        CloudDensity[Season]+.022f*Soft,1.786f-.53f*Front,.593f,0.f,0.f);
    if(Sun)Sun->SetLightSourceSoftAngle(.042f+.54f*Soft+.83f*Fronts.Sheet);
    if(Atmosphere.IsValid())
    {
        Atmosphere->SetMieScatteringScale(.0038f+.0031f*Fronts.Mist+.0018f*Fronts.Wet);
        Atmosphere->SetMieAnisotropy(.803f-.067f*Fronts.Mist-.032f*Fronts.Wet);
    }
    // A separate inversion layer occupies the orchard floor. Both densities
    // are gated by the existing air envelope below, including the closed car.
    if(Mist)
    {
        // Expiring frost can outlive the cloud and fog transitions that
        // invalidate the solar clock. Recheck just the air envelope.
        if(LastAir>=0.f && Mist->SecondFogData.FogDensity!=Fronts.Shelf*LastAir)LastAir=-1.f;
        Mist->SetSecondFogHeightFalloff(Fronts.Shelf>0.f?1.63f:.2f);
        Mist->SetSecondFogHeightOffset(Fronts.Shelf>0.f?94.f:0.f);
        Mist->SetFogMaxOpacity(.77f+.084f*Fronts.Mist);
        Mist->SetVolumetricFogExtinctionScale(.86f+.18f*Fronts.Mist);
        Mist->SetVolumetricFogScatteringDistribution(.51f-.08f*Fronts.Mist);
    }
}
void AQilanPawn::ApplySeason()
{
    WeatherClouds();
    const TCHAR* Seasons[]={TEXT("spring"),TEXT("summer"),TEXT("autumn"),TEXT("winter")};
    if(PondSurface.IsValid())PondSurface->SetScalarParameterValue(TEXT("WaterFeed"),Season==3?0.f:Flow);
    for(const FSeasonGroup& G:Seasonal)
        if(G.Primitive.IsValid())G.Primitive->SetVisibility(G.Months.Contains(Seasons[Season]));
    for(const FDisplayMaterial& D:Skins)
    {
        if(!D.Item.IsValid() || D.Luminous)continue;
        if(D.Transfer)
        {
            D.Item->SetScalarParameterValue(TEXT("LeafOff"),Season==3 ? 1.f : Season==0 ? .19f : Season==2 ? .28f : 0.f);
            D.Item->SetScalarParameterValue(TEXT("GardenGain"),GardenGain);
        }
        // Solar tint updates independently throughout the day. Preserve the
        // season signal for slopes, conifers, snowline, clifftops and meadow.
        if(D.Name.StartsWith(TEXT("Alpine")) || D.Name==TEXT("Saddle")
            || D.Name==TEXT("Foothills") || D.Name.StartsWith(TEXT("Berner")) || D.Name==TEXT("Soil"))
        {
            D.Item->SetScalarParameterValue(TEXT("SeasonPhase"),float(Season));
            continue;
        }
        const FString& K=D.Family;
        if(K.IsEmpty())continue;
        const bool Grass=K==TEXT("lawn") || K==TEXT("garden");
        const bool Pine=K==TEXT("evergreen");
        const bool Red=K==TEXT("maple");
        const bool Leaf=K==TEXT("leaf");
        FLinearColor Tint=FLinearColor::White;
        if(Season==0)
        {
            if(Grass)Tint=FLinearColor(1.19f,1.24f,.978f);
            else if(Pine)Tint=FLinearColor(1.091f,1.143f,.926f);
            else if(Leaf)Tint=D.Name==TEXT("HighlandBirch")?FLinearColor(1.92f,1.62f,.834f):FLinearColor(1.568f,1.405f,.786f);
            else if(Red)Tint=FLinearColor(.92f,1.25f,1.08f);
            else Tint=FLinearColor(1.32f,1.29f,.82f);
        }
        else if(Season==2)
        {
            if(Red)Tint=FLinearColor(1.71f,.65f,.46f);
            else if(Leaf)Tint=D.Name.Contains(TEXT("Deep"))?FLinearColor(2.67f,1.02f,.426f):FLinearColor(3.36f,.768f,.23f);
            else if(Grass)Tint=FLinearColor(1.28f,.914f,.774f);
            else if(!Pine)Tint=FLinearColor(1.38f,.867f,.679f);
        }
        else if(Season==3)
        {
            Tint=Pine?FLinearColor(.946f,.658f,.837f):FLinearColor(.802f,.708f,.76f);
            if(Grass)Tint=FLinearColor(1.712f,1.83f,1.958f);
        }
        D.Item->SetVectorParameterValue(TEXT("SeasonTint"),Tint);
        // Irrigation::WinterMap owns the persistent snow load, including resets.
    }
    LastHour=-2;NextSky=0;
    UE_LOG(LogTemp,Display,TEXT("QILAN_SEASON %s"),Seasons[Season]);
}

UMaterialInterface* AQilanPawn::FlowSurface(bool Film)
{
    auto& Item=Film?FilmSkin:FluidSkin;
    if(!Item)
    {
        const TCHAR* Path=Film?TEXT("/Game/Qilan/Materials/MI_WaterFilm.MI_WaterFilm"):
            TEXT("/Game/Qilan/Materials/MI_WaterThread.MI_WaterThread");
        auto* Parent=LoadObject<UMaterialInterface>(nullptr,Path);
        if(!Parent){UE_LOG(LogTemp,Error,TEXT("Missing liquid shader %s"),Path);return nullptr;}
        Item=UMaterialInstanceDynamic::Create(Parent,Site);
    }
    return Item.Get();
}

void AQilanPawn::Clock(float Dt,bool Force)
{
    using namespace QLight;
    if(bAnimate)Hour=FMath::Fmod(Hour+Dt*(24.f/320.f)*Pace,24.f);
    if(Hands)Hands->SetDials(double(Hour));
    NextSky-=Dt;NextLamps-=Dt;
    // Lumen updates its surface cache per rendered frame. Pay for a larger
    // budget only after a large, discontinuous change of incident daylight.
    // This affects convergence, never the brightness of a light or exposure.
    auto& SceneSpeed=Lens->PostProcessSettings.LumenSceneLightingUpdateSpeed;
    if(Dt>0.f && SceneSpeed>2.f)
        SceneSpeed=FMath::Max(2.f,SceneSpeed-1.f/32.f);
    const bool SolarUpdated=Force || (NextSky<=0.f && FMath::Abs(LastHour-Hour)>.002f);
    if(SolarUpdated)
    {
        LastHour=Hour;
        NextSky=.042f;
        // Analytical solar altitude. The garden faces +Y south, with east at +X.
        constexpr double Lat=46.26*UE_PI/180.;
        const double Decs[]={10.1,22.7,-4.98,-21.31};
        const double Dec=FMath::DegreesToRadians(Decs[Season]);
        const double H=(Hour-12.)*UE_PI/12.;
        FVector ToSun(-FMath::Cos(Dec)*FMath::Sin(H),
                      FMath::Sin(Lat)*FMath::Cos(Dec)*FMath::Cos(H)-FMath::Cos(Lat)*FMath::Sin(Dec),
                      FMath::Sin(Lat)*FMath::Sin(Dec)+FMath::Cos(Lat)*FMath::Cos(Dec)*FMath::Cos(H));
        ToSun=ToSun.RotateAngleAxis(-SiteNorth,FVector::UpVector);
        Elevation=ToSun.Z;
        const float Morning=1.f-Ease(Elevation,-.135f,.19f);
        const float Direct=Ease(Elevation,-.047f,.195f);
        const float Zenith=Ease(Elevation,.03f,.78f);
        const float Stars=1.f-Ease(Elevation,-.154f,.026f);
        const float Tail=LateSky(Elevation);
        const float Cool=1.f-Ease(Elevation,-.038f,.028f);
        // Keep low-angle sunlight out of the two-sided blades once the disk is below ground.
        const float Disk=Ease(Elevation,-.011f,.028f);
        // Keep time-of-day and the mass of the weather front independent.
        // The overcast attenuates direct light much more than diffuse sky.
        const auto WeatherOptics=QAerial::Profile(Climate,Weather?Weather->Load():0.f);
        const float Cloud=WeatherOptics.Load;
        const float Transmit=(1.f-.871f*Cloud)*(1.f-.324f*Cloud)*(1.f-.21f*WeatherOptics.Mist);
        const float Diffuse=1.f-.408f*Cloud;
        const float Lux=Transmit*FMath::Lerp(12100.f,39300.f,Zenith)*Direct*(Season==3?.743f:1.f)*Disk*(1.f+LightRatio*.27f);
        // Three independently oriented banks. South-facing glass receives the
        // most shading in summer. At dusk the bedrooms regain their privacy.
        if(SolarScreens.Num())
        {
            const float Projected=Ease(ToSun.Y,.055f,.62f)*Ease(Elevation,.18f,.719f);
            const float Heat[]={14.32f,22.6f,14.94f,5.36f};
            const float BayTrim[]={-3.5f,4.72f,.94f};
            const float Core=FMath::Lerp(-58.4f,-11.6f-Heat[Season]*Projected,Ease(Elevation,-.046f,.207f));
            for(auto& Rack:SolarScreens)
            {
                if(!Rack.Blades.IsValid())continue;
                const float Yaw=FMath::Clamp(Core+BayTrim[Rack.Bay],-63.f,-6.5f);
                if(FMath::Abs(Yaw-Rack.Yaw)<.102f)continue;
                const FQuat Turn=FRotator(0.,Yaw,0.).Quaternion();
                for(auto& P:Rack.Pivots)P.SetRotation(Turn);
                if(Rack.Blades->BatchUpdateInstancesTransforms(0,Rack.Pivots,false,true,true))Rack.Yaw=Yaw;
            }
            if(Force)UE_LOG(LogTemp,Display,TEXT("QILAN_SOLAR time=%.3f slats=%.2f"),Hour,Core);
        }
        Sun->SetWorldRotation((-ToSun).Rotation());
        Sun->SetTemperature(FMath::Lerp(3630.f,5610.f,Ease(Elevation,-.013f,.49f)));
        FVector Lunar(-ToSun.Y,-ToSun.X,FMath::Max(.24,-ToSun.Z*.76));
        Moon->SetWorldRotation((-Lunar).Rotation());
        Daylight=Direct;
        // The precomputed transfer contains neither the solar disc nor artificial lights.
        // Fade it with the available sky radiance, including over the sunset boundary.
        const float Flux=bBounce?Direct*Diffuse*(1.f-LightRatio*.302f)*(1850.f+4870.f*Zenith)*(Season==3?.805f:1.f):0.f;
        const FLinearColor Warm=FMath::Lerp(FLinearColor(.989f,.962f,1.035f),
            FLinearColor(.887f,.987f,1.218f),Ease(Elevation,.004f,.38f));
        const FLinearColor Indigo=FMath::Lerp(FLinearColor(.59f,.79f,1.275f),
            FLinearColor(.389f,.581f,.926f),Stars);
        const FLinearColor Irradiance=FMath::Lerp(Warm,Indigo,Cool*.859f)*Flux+
            Indigo*(bBounce?Tail:0.f);
        for(const auto& Surface:Refracted)if(Surface.IsValid())
            Surface->SetScalarParameterValue(TEXT("CausticSun"),Transmit*Direct*(.3f+.7f*Zenith));
        if(Cloth)Cloth->UpdateDaylight(Irradiance);
        // Same sky transfer field as the house, before any camera exposure.
        // Scale the indirect term only. A zero value reproduces the old look.
        static const float QResidentSkyGain=[]()
        {
            float Gain=.68f;
            FParse::Value(FCommandLine::Get(),TEXT("QResidentSky="),Gain);
            return FMath::Clamp(Gain,0.f,1.1f);
        }();
        const FLinearColor IncomingSky=Irradiance*QResidentSkyGain;
        if(!ResidentSkyFlux.Equals(IncomingSky,.0001f))
        {
            ResidentSkyFlux=IncomingSky;
            for(const auto& Pair:ResidentSkySkins)
                if(UMaterialInstanceDynamic* Coat=Pair.Value.Get())
                    Coat->SetVectorParameterValue(TEXT("SkyFlux"),ResidentSkyFlux);
        }
        for(auto* Wet:{FluidSkin.Get(),FilmSkin.Get()})if(Wet)
        {
            Wet->SetVectorParameterValue(TEXT("WaterSky"),Irradiance);
            Wet->SetVectorParameterValue(TEXT("WaterSun"),FLinearColor(ToSun.X,ToSun.Y,ToSun.Z,1.f));
        }
        for(const FDisplayMaterial& M:Skins)
        {
            if(!M.Item.IsValid())continue;
            // Lumen already solves diffuse skylight through the windows. A second
            // sky term in the room materials also lit sealed and shaded surfaces.
            if(M.Transfer)M.Item->SetVectorParameterValue(TEXT("SkyFlux"),FLinearColor::Transparent);
            if(M.Name.StartsWith(TEXT("Hinoki")))
            {
                // Only these boards are atlas receivers. Respect a diagnostic
                // rotation of site north by fading out the directional term.
                const float Knot=32.f*Season+FMath::Clamp((Hour-4.5f)*2.f,0.f,31.f);
                const float Active=bBounce?1.f-Ease(FMath::Abs(SiteNorth-58.f),.1f,5.f):0.f;
                const auto Color=FMath::Lerp(FLinearColor(1.17f,.825f,.588f),FLinearColor(1.037f,.992f,.927f),Ease(Elevation,.074f,.55f));
                M.Item->SetScalarParameterValue(TEXT("SunKnot"),Knot);
                M.Item->SetVectorParameterValue(TEXT("ReflectedSun"),Color*(Active*Lux*TestGain));
            }
            const bool South=M.Name==TEXT("AlpineSud");
            const bool Belt=M.Name==TEXT("Saddle");
            if(!M.Name.StartsWith(TEXT("Alpine")) && !Belt)continue;
            // The unlit ridge sees the open sky after sunset. Fade its radiance
            // in two smooth stages without changing the meter or the sun tint.
            const float DuskGain=FMath::Lerp(Belt?.54f:.37f,Belt?.68f:.38f,Ease(Elevation,-.166f,-.035f));
            const float RidgeGain=FMath::Lerp(DuskGain,1.f,Ease(Elevation,-.015f,.085f));
            const float AirPath=(Belt?.054f:.127f)*WeatherOptics.Mist+.063f*WeatherOptics.Sheet;
            const float Haze=Diffuse*FMath::Lerp(.778f,13900.f,Direct)*(.41f+.59f*Zenith)*(1.f-AirPath)+.642f*Tail;
            M.Item->SetVectorParameterValue(TEXT("AlpineSun"),FLinearColor(ToSun.X,ToSun.Y,ToSun.Z,1.f));
            M.Item->SetScalarParameterValue(TEXT("HorizonLux"),Haze*RidgeGain*(Belt?.654f:South?.902f:.941f));
            const FLinearColor SkyTint=FMath::Lerp(FLinearColor(1.79f,.727f,.416f),FLinearColor(.937f,1.f,1.079f),Ease(Elevation,.018f,.43f));
            M.Item->SetVectorParameterValue(TEXT("SeasonTint"),FMath::Lerp(SkyTint,FLinearColor(.525f,.648f,.876f),Cool));
        }
        const float Densities[]={.018f,.013f,.015f,.021f};
        // The previous sun can be zero at night. A small lux floor ignores
        // normal changes close to the horizon and small weather adjustments.
        if(bReady && FMath::Max(SunLux,Lux)>4.f*(FMath::Min(SunLux,Lux)+150.f))
            SceneSpeed=8.f;
        SunLux=Lux;
        LunarLux=Stars*2.94f*(1.f-.651f*Cloud);
        // The captured sky follows sun altitude and cloud cover down to zero.
        // Distance fields leak more sky through thin walls than hardware rays.
        const float SkyGain=QLight::SoftwareOcclusion(GetWorld())?.265f:1.19f;
        SkyLevel=SkyGain*1.109f*(1.f-.261f*LightRatio)*Ease(Elevation,-.035f,.246f);
        SkyLevel*=1.f-.149f*Cloud;
        AirDensity=(Season==3?.053f:.031f)*Cloud+Densities[Season]+.011f*Morning+(Hour<11?.009f:0.f)*Morning
            +.033f*WeatherOptics.Mist;
        // A low scatter term keeps the distant silhouette separate from the near trees.
        Mist->SetFogInscatteringColor(FLinearColor(.064f,.114f,.231f)*Tail);
        Mist->SetVolumetricFogEmissive(FLinearColor(.000051f,.000091f,.00018f)*Stars);
        LastAir=LastSky=-1.f;
    }
    // Air and exterior incident light move independently of the clock. Do not
    // advance the sun, modify indoor fixtures, or flush the material atlas when
    // a visitor crosses a landing. Avoid changing render state at rest.
    FEnvelope Zone(GetActorLocation()*.01);
    if(InsideCar())
    {
        // Closed opaque cabin. The exterior sky and fog do not belong in
        // an enclosed shaft. Retain the full lobby once the leaves part.
        const float Slot=Ease(float(CarDoor),0.f,1.f);
        const float Through=Ease(Slot,.001f,.109f);
        Zone.Sky*=Through;
        Zone.Air*=Through;
    }
    if(LastSky!=Zone.Sky)
    {
        LastSky=Zone.Sky;
        const float Scale=Zone.Sky*Zone.Sky;
        Sun->SetIntensity(SunLux*Scale);
        Sun->SetVisibility(SunLux*Scale>.001f);
        Moon->SetIntensity(LunarLux*Scale);
        Moon->SetVisibility(LunarLux*Scale>.001f);
        Sky->SetIntensity(SkyLevel*Scale);
        // An illuminated patch of the cloud base produces a brief, soft
        // directional key. The shaft, closed car and lower rooms share the
        // same exterior mask as the sun. Do not pulse exposure, GI or lamps.
        if(StormBeam)
        {
            const auto& C=Climate;
            if(C.Active&&C.ShowFlash&&C.Flash>.002f&&Scale>.0001f)
            {
                const double X=double(C.BoltDistanceM)*FMath::Cos(C.BoltAzimuth);
                const double Y=double(C.BoltDistanceM)*FMath::Sin(C.BoltAzimuth);
                const float Decay=FMath::Clamp(3060.f/C.BoltDistanceM,.61f,1.47f);
                const float Incidence=.97f+Ease(Elevation,-.052f,.284f)*1643.f+SunLux*.063f;
                StormBeam->SetWorldRotation(FVector(-X,-Y,-1590.).Rotation());
                StormBeam->SetIntensity(Incidence*C.Energy*C.Flash*Scale*Decay);
                StormBeam->SetVisibility(true);
            }
            else if(StormBeam->IsVisible())
            {
                StormBeam->SetVisibility(false);
                StormBeam->SetIntensity(0.f);
            }
        }
        if(bAlpineClouds && Vapour.IsValid())
        {
            // The output is in the cloud volume only. Never pulse the exposure,
            // local lights, solar disc or the cabin. Reset to zero at pulse end.
            const float Front=QAerial::Profile(Climate,0.f).Load;
            const float Key=13.92f+Ease(Elevation,-.049f,.173f)*(1.f-.436f*Front)
                *(1162.f+5488.f*Ease(Elevation,.07f,.78f))+LateSky(Elevation)*.424f;
            Vapour->SetVectorParameterValue(TEXT("LightningCell"),QAerial::Lightning(Climate,Scale,Key));
        }
    }
    if(LastAir!=Zone.Air)
    {
        LastAir=Zone.Air;
        Mist->SetFogDensity(AirDensity*Zone.Air);
        Mist->SetSecondFogDensity(QAerial::Profile(Climate,0.f).Shelf*Zone.Air);
        Mist->SetVolumetricFogStartDistance(FMath::Lerp(3500.f,349.f,Zone.Air));
        Mist->SetStartDistance(FMath::Lerp(3500.f,450.f,Zone.Air));
        Mist->SetVisibility(Zone.Air>.0001f);
    }
    // Keep the fixtures and their visible bulbs on the same solar sample
    // when the visitor scrubs time manually as well as during playback.
    if(SolarUpdated || NextLamps<=0.f)
    {
        const float Dim=1.f-Ease(Elevation,.012f,.261f);
        NextLamps=bAnimate?.0667f:.1667f;
        UpdateFixtures(Dim,Force);
        UpdateSurfaces(Dim);
    }
}

void AQilanPawn::UpdateFixtures(float Blend,bool Force)
{
    const FVector Eye=GetActorLocation();
    // A camera-dependent winner list caused abruptly missing blotches of shade
    // at doorway crossings. Only retain ranking for explicit regression captures.
    static const bool CompareBudget=FParse::Param(FCommandLine::Get(),TEXT("QilanBudgetLight"));
    const float Warm=1.f-QLight::Ease(Elevation,-.095f,.401f);
    struct FCandidate{int32 Id; double Score;};
    TArray<FCandidate> Ranked;
    const bool DimChanged=Force || FMath::Abs(LastDim-Blend)>.002f;
    // Local reflected lamp colour follows the actual dimmer, breaker, mood
    // and fixture temperature. Leave direct illumination to the renderer.
    InstalledLightingW=0.;
    FLinearColor RoomPower[4]={FLinearColor::Black,FLinearColor::Black,FLinearColor::Black,FLinearColor::Black};
    // Return patches follow the immediately preceding real luminaire including
    // its switch, breaker, fade, and colour temperature. Never use camera exposure.
    static const FName RoomReturnName56(TEXT("localReturn56"));
    // Spread newly enabled light proxies over frames at dusk and after
    // restoring mains power. Off commands and existing dimmers stay immediate.
    int32 NewSourcesThisPass=0;
    float OpticalDemand56=0.f;
    float OpticalShift56=0.f;
    int32 OpticalCircuit56=INDEX_NONE;
    for(int32 I=0;I<Lamps.Num();++I)
    {
        const FFixture& F=Lamps[I];
        const bool bLocalReturn56=F.Role==RoomReturnName56;
        if(!bLocalReturn56)OpticalCircuit56=INDEX_NONE;
        if(!F.Light.IsValid())continue;
        ULocalLightComponent* L=F.Light.Get();
        if(L==CarLamp.Get())
        {
            if(!L->IsVisible())L->SetVisibility(true);
            if(FMath::Abs(L->Intensity-875.f)>.01f)L->SetIntensity(875.f);
            if(!L->CastShadows)L->SetCastShadows(true);
            continue;
        }
        const FVector Delta=L->GetComponentLocation()-Eye;
        const float Distance=Delta.Size();
        constexpr float Visibility=1.f; // Camera cuts do not toggle physical fixtures.
        const float Diurnal=Daylight*(.184f+.816f*QLight::Ease(Elevation,.012f,.61f));
        // Broad, unmotivated fill sources stay disconnected in every clock
        // state. Keep their metadata for matching historical camera tests.
        const float Balance=F.IsFill?0.f:Visibility;
        const float Adapt=F.Constant?FMath::Lerp(1.f,F.AdaptedGain,Diurnal):1.f;
        float Demand=F.Device>=0?(DeviceOn(F.Device)?1.f:0.f):Gain(F.Circuit,F.Layer,F.Zone,F.Constant,Blend);
        float Target=FMath::Max(2050.f,F.Kelvin+F.Warmth*(.42f-Warm)+TintOffset(F.Circuit,F.Layer));
        if(F.LampSlot>=0 && LocalLamps)LocalLamps->Supply(F.LampSlot,Blend,Demand,Target);
        if(bLocalReturn56)
        {
            Demand=OpticalCircuit56==F.Circuit?OpticalDemand56:0.f;
            Target=FMath::Clamp(F.Kelvin+OpticalShift56,2200.f,4350.f);
        }
        else
        {
            OpticalCircuit56=F.Circuit;
            OpticalDemand56=Demand;
            OpticalShift56=Target-F.Kelvin;
        }
        if(F.bMatchRibbon && Rally)Demand*=Rally->Gain();
        // Use the electrical dimmer command before camera falloff. Neither
        // bounce proxies, car lamps nor a switched portable lamp get charged
        // a second time when a different room comes into view.
        if(!bLocalReturn56&&!F.IsFill&&F.Circuit>=0&&F.Circuit<12&&F.Device<0&&F.LampSlot<0&&
           F.OpticSlot<0&&F.GTSlot<0&&!F.bDesk&&!F.bMatchRibbon&&Powered(F.Circuit))
            InstalledLightingW+=FMath::Clamp(double(F.Power*Demand*Adapt)/89.,0.,53.);
        const bool bGumReturn=F.bMatchRibbon && F.Role==TEXT("gumReturn");
        const bool bRailReturn=F.bMatchRibbon && F.Role==TEXT("railReturn");
        if(bGumReturn && (!Rally || !Rally->Player()))Demand=0.f;
        if(F.bDesk && StudyDesk)
        {
            Demand=UtilityOn(0)?StudyDesk->Gain()*(1.f-QLight::Ease(Distance,730.f,965.f)):0.f;
            if(Demand>0.f)L->SetLightColor(StudyDesk->Tint());
            Target=5700.f;
        }
        if(F.OpticSlot==0 && TaskOptics && GrandTour && GrandTour->Mounted())
        {
            Demand=TaskOptics->Level(0,Distance);
            Target=F.Kelvin;
        }
        else if(F.OpticSlot>=0 && TaskOptics)Demand*=TaskOptics->Level(F.OpticSlot,Distance);
        if(F.GTSlot>=0)
        {
            if(F.GTSlot==3 && GrandTour)
            {
                FLinearColor Tint=FLinearColor::White;
                Demand=GrandTour->Footwell(Tint)*(1.f-QLight::Ease(Distance,281.f,406.f));
                if(Demand>.0001f)
                {
                    // Decompose the HDR colour multiplier before conversion
                    // to the unit-range LED package colour.
                    const float Peak=FMath::Max(1.f,Tint.GetMax());
                    Demand*=Peak;
                    L->SetLightColor(FLinearColor(Tint.R/Peak,Tint.G/Peak,Tint.B/Peak));
                }
            }
            else Demand=GrandTour?GrandTour->Flux(F.GTSlot,Distance):0.f;
            Target=F.Kelvin;
        }
        const float Scale=Balance*Demand*Adapt*(Galley && F.Zone==TEXT("Kitchen")?Galley->LampScale(L->GetComponentLocation()):1.f);
        const bool On=Scale>.004f;
        const bool Engaging=On && F.Power>0.f && (!L->IsVisible() || L->Intensity<=0.f);
        if(bReady && Engaging && ++NewSourcesThisPass>10)
        {
            // Re-read the live switch state next frame instead of queueing
            // stale work if a player flips the breaker again mid-transition.
            NextLamps=0.f;
            continue;
        }
        if(On && FMath::Abs(Target-L->Temperature)>4.5f)L->SetTemperature(Target);
        if(L->IsVisible()!=On)L->SetVisibility(On);
        const bool MapReturn=F.OpticSlot==0 && F.Role==TEXT("mapReturn");
        const float Tolerance=F.Role==TEXT("badgeBar56")?.0001f:
            (bLocalReturn56 || MapReturn || bGumReturn || bRailReturn)?.0006f:(F.OpticSlot>=0 || F.bDesk || F.GTSlot>=0)?.018f:.65f;
        if(Engaging || DimChanged || (On && FMath::Abs(L->Intensity-F.Power*Scale)>Tolerance))L->SetIntensity(F.Power*Scale);
#if !UE_BUILD_SHIPPING
        if(!StreamFPS && !ShotNames.IsEmpty() && ShotFrame+1==ShotDelay &&
           (F.Role==TEXT("badgeBar56") || F.Role==TEXT("gateWash56")) &&
           FParse::Param(FCommandLine::Get(),TEXT("QWarmAudit")))
        {
            UE_LOG(LogTemp,Display,TEXT("ML56_POWER shot=%d role=%s live=%d line=%d layer=%d lamp=%.5f demand=%.5f"),
                ShotIndex,*F.Role.ToString(),int32(L->IsVisible()),F.Circuit,F.Layer,double(L->Intensity),double(Demand));
        }
#endif
        if(MapReturn || bGumReturn || bRailReturn)continue;
        if(On && !F.IsFill && !bLocalReturn56)
        {
            const FVector Here=L->GetComponentLocation();
            const int32 Zone=Here.Z<0.?3:Here.Z>365.?2:Here.X>2670.?1:0;
            const auto Tint=FLinearColor::MakeFromColorTemperature(Target);
            if(F.GTSlot<0 && Here.Y<1370. && Here.Y>400. && Here.X>700. && Here.X<3180. && Here.Z<731.)
                RoomPower[Zone]+=Tint*float(.00058*Scale*FMath::Min(float(F.Power),1600.f));
        }
        if(!CompareBudget)
        {
            if(bool(L->CastShadows)!=F.Shadow)L->SetCastShadows(F.Shadow);
            continue;
        }
        if(On && F.Shadow)
        {
            const double Flux=F.Power*FMath::Clamp(Scale,.25f,2.05f);
            const double History=L->CastShadows?.792:1.;
            const double Score=(Delta.SizeSquared()+Delta.Z*Delta.Z*3.1+16000.)*History/(Flux*F.Importance);
            if(Score<5250.)Ranked.Add(FCandidate{I,Score});
        }
    }
    static const FName KeyNames[]={TEXT("WaterSalon"),TEXT("WaterGalley"),TEXT("WaterUpper"),TEXT("WaterLower")};
    for(int32 J=0;J<4;++J)
    {
        // A small part of the luminous flux returns from the room. The
        // shader gates this by the luminance at the individual pixel.
        auto& Room=RoomPower[J];
        Room*=1.f/(1.f+Room.GetLuminance()*.106f);
        for(auto* Wet:{FluidSkin.Get(),FilmSkin.Get()})if(Wet)Wet->SetVectorParameterValue(KeyNames[J],Room);
    }
    if(!CompareBudget){LastDim=Blend;return;}
    Ranked.Sort([](const FCandidate& A,const FCandidate& B){return A.Score<B.Score;});
    TSet<int32> Keys;
    for(int32 I=0;I<FMath::Min(Ranked.Num(),20);++I)Keys.Add(Ranked[I].Id);
    for(int32 I=0;I<Lamps.Num();++I)
        if(Lamps[I].Light.IsValid())Lamps[I].Light->SetCastShadows(Keys.Contains(I));
    if(DimChanged)
    {
        LastDim=Blend;
    }
}

float AQilanPawn::DaylightAllowance(const FVector& Metres) const
{
    if(DaylightMeter.IsEmpty())return 0.f;
    // Same cell-centred axes as the two-bounce transfer volume, in exposure stops.
    const FVector U((Metres.X-7.)*4.-.5, Metres.Y*6.4-.5, (Metres.Z+4.)*5.-.5);
    if(U.X<0||U.Y<0||U.Z<0||U.X>=127||U.Y>=127||U.Z>=63)return 0.f;
    const int32 X=FMath::FloorToInt(U.X),Y=FMath::FloorToInt(U.Y),Z=FMath::FloorToInt(U.Z);
    const int32 Base=X+128*Y+16384*Z;
    const float a=float(U.X-X),b=float(U.Y-Y),c=float(U.Z-Z);
    auto Pair=[&](int32 I){return FMath::Lerp(float(DaylightMeter[I]),float(DaylightMeter[I+1]),a);};
    auto Layer=[&](int32 I){return FMath::Lerp(Pair(I),Pair(I+128),b);};
    return FMath::Lerp(Layer(Base),Layer(Base+16384),c)/85.f;
}

void AQilanPawn::UpdateExposure(float Dt,bool Reset)
{
    using namespace QLight;
    const FVector P=GetActorLocation()*.01;
    const float Basement=QLane::Outdoor(P.X*100.,P.Y*100.)?0.f:1-Ease(P.Z,-.972f,.7f);
    const float Upper=Ease(P.Z,3.1f,4.1f);
    const float StartX=FMath::Lerp(11.f,12.07f,Upper);
    const float EndX=FMath::Lerp(35.1f,28.1f,Upper);
    const float Edge=FMath::Min(FMath::Min(float(P.X)-StartX,EndX-float(P.X)),FMath::Min(float(P.Y)-3,13.13f-float(P.Y)));
    const float RoofEdge=FMath::Min(FMath::Min(float(P.X)-16.925f,21.65f-float(P.X)),
        FMath::Min(float(P.Y)-2.90f,8.73f-float(P.Y)));
    const float RoofHall=Ease(RoofEdge,-.35f,.95f)*Ease(float(P.Z),6.36f,6.81f)*(1-Ease(float(P.Z),10.18f,10.49f));
    const float Inside=FMath::Max(RoofHall,FMath::Max(Basement,Ease(Edge,-.74f,1.23f)*(1-Ease(P.Z,6.76f,7.16f))));
    Indoor=Reset?Inside:FMath::FInterpTo(Indoor,Inside,Dt,3.4f);
    const float Day=Ease(Elevation,-.063f,.377f);
    FPostProcessSettings& Pp=Lens->PostProcessSettings;
    // Trace the actual triangles near a mirror. In particular the edge of a tap
    // leaves the viewport before its reflection does at the vanity.
    const bool NearMirrors=(P.Y<7.67 && P.Y>2.67 && P.Z>0. &&
        ((P.X>10.94 && P.X<17.34) || (P.X>18.12 && P.X<22.82 && P.Z>3.6) || (P.X>31.08 && P.X<35.37)));
    const bool InCab=InsideCar();
    // Continue tracing off-screen fittings in the two B2 mirrors.
    // Bound the extra work to the locker vanity and the exercise wall.
    const bool LowerMirror=P.Z>-7.09 && P.Z< -3.77 && P.Y>2.89 &&
        ((P.X>25.76 && P.X<28.51 && P.Y<7.27) || (P.X>28.76 && P.X<32.11 && P.Y<5.99));
    Pp.LumenReflectionsScreenTraces=InCab || !((NearMirrors || LowerMirror) && LightRatio>.01f);
    Pp.LumenDiffuseColorBoost=1.f;
    const float CourtInterior=QRallyCourt::Weight(float(P.X),float(P.Y),float(P.Z));
    const float Enclosed=FMath::Max(CourtInterior,1.f-QLight::Ease(float(P.Z),-5.28f,-2.92f));
    const float Shoulder=(.618f+.382f*Day*(1.f-Enclosed))*LightRatio;
    const float SunAngle=FVector::DotProduct(Lens->GetForwardVector(),-Sun->GetForwardVector());
    Pp.BloomIntensity=.146f+.082f*(1.f-.62f*Indoor)*Ease(SunAngle,.574f,.984f)*Ease(Elevation,-.022f,.101f);
    Pp.LocalExposureHighlightContrastScale=.617f+.083f*Shoulder-.038f*Indoor*Day*(1.f-Enclosed);
    Pp.LocalExposureShadowContrastScale=.774f+.161f*Shoulder;
    Pp.LocalExposureDetailStrength=1.008f+.092f*Shoulder;
    Pp.LocalExposureBlurredLuminanceBlend=.49f-.12f*Shoulder;
    if(Stations.IsValidIndex(Station))
    {
        const FStation& Mark=Stations[Station];
        // A real lens at a measured still-life distance. Move focus continuously to
        // keep the flower sharp, then close the iris as the observer leaves the mark.
        // There is no autofocus trace through moving foliage or glazing.
        const FVector Eye=GetActorLocation();
        const FVector Axis=Lens->GetForwardVector();
        const FVector Offset=Eye-Mark.Eye;
        // The release tab and socket lettering are at 21.42 / 24.29 cm.
        // Balance their defocus in dioptres on the macro inspection camera.
        const bool LanInspection=Mark.Name==TEXT("StudioLAN");
        const double SubjectCm=LanInspection ? 22.76 : double(Mark.FocusCm);
        const FVector Subject=Mark.Aim.Vector()*SubjectCm-Offset;
        const float Plane=float(Axis.Dot(Subject));
        const float Range=FMath::Max(27.f,Mark.FocusCm*.42f);
        const float Position=1.f-Ease(float(Offset.Size()),Range*.055f,Range);
        const float Direction=Ease(float(Axis.Dot(Mark.Aim.Vector())),.934f,.997f);
        const float Goal=Mark.FStop>0 && Plane>17.f ? Position*Direction : 0.f;
        IrisMix=Reset?Goal:FMath::FInterpTo(IrisMix,Goal,Dt,10.f);
        const bool Enabled=Mark.FStop>0 && IrisMix>.054f && Plane>14.f;
        Pp.DepthOfFieldFocalDistance=Enabled?Plane:0.f;
        Pp.DepthOfFieldFstop=Enabled?FMath::Clamp((LanInspection?64.f:Mark.FStop)/IrisMix,2.f,64.f):22.f;
    }
    const float Twilight=Ease(Elevation,-.049f,.173f);
    const float SunLevel=Ease(Elevation,.07f,.78f);
    const float WeatherEV=QAerial::Profile(Climate,Weather?Weather->Load():0.f).Load;
    const float Exposure=FMath::Log2(13.92f+Twilight*(1.f-.436f*WeatherEV)*(1162.f+5488.f*SunLevel)+LateSky(Elevation)*.424f);
    const float OutsideDusk=(1.f-Indoor*.79f)*(1.f-Ease(Elevation,.027f,.319f));
    const float IndoorEV=Exposure-OutsideDusk*1.478f-Indoor*(.46f+1.84f*Day);
    // Meter the installed light and the contribution of the court in linear units.
    // Subtracting an EV correction proportional to solar elevation used to make
    // the underground rooms much darker at dusk than they were at midnight.
    const float SealedService=ServiceEnclosure(P);
    // The court meter would otherwise still reach the plant's west wall.
    const float Garage=(1.f-Ease(P.X,11.36f,13.38f))*Ease(P.Y,3.19f,9.61f)*(1.f-SealedService);
    const float Service=FMath::Max(ServicePocket(P),SealedService);
    const float ServiceEV=FMath::Log2(21.f+Daylight*(1.f-Service)*(9.5f+12.f*SunLevel));
    const float BayEV=FMath::Log2(16.4f+Daylight*(24.5f+84.f*SunLevel));
    const float LookOut=Ease(float(Lens->GetForwardVector().Y),.04f,.83f);
    const float Court=FMath::Max(Ease(P.Y,11.68f,14.87f),1.f-Ease(P.X,3.14f,5.13f));
    const float Aperture=Garage*FMath::Max(Court,LookOut*Ease(P.Y,5.12f,11.4f));
    const float Shaded=FMath::Lerp(ServiceEV,BayEV,Garage);
    const float GarageEV=FMath::Lerp(Shaded,FMath::Max(Shaded,Exposure-1.38f),Aperture);
    const float B2=Enclosed;
    const float Independent=FMath::Max(Service,B2);
    // Independent of the court above, including at the rear of the screening room.
    const float Pool=Ease(float(P.X),18.31f,19.11f)*Ease(float(P.Y),8.97f,10.31f);
    const float Theatre=(1.f-Ease(float(P.X),11.88f,12.81f))*Ease(float(P.Y),8.941f,10.118f);
    const float ClubEV=3.83f+.391f*Pool-.892f*Theatre;
    const float LowerEV=FMath::Lerp(GarageEV,ClubEV,B2);
    // Ease the lens into shade at the threshold, before crossing the pivot.
    const float Forecourt=(1-Ease(float(FMath::Abs(P.X-22.53)),.79f,1.43f))
        *(1-Ease(float(FMath::Abs(P.Y-2.989)),.23f,.924f))*(1-Ease(float(P.Z),2.36f,3.45f))*LookOut;
    const float EV=FMath::Lerp(IndoorEV-.863f*Forecourt*Day,LowerEV,Basement);
    // Do not double compensate the independently metered underground floor.
    const float Probe=DaylightAllowance(P);
    const float DayWeight=Day*Indoor*(1.f-Basement);
    const float Meter=Probe*DayWeight;
    // A diffuse probe on the lit side of the room overstates the daylight
    // on the shower controls. Meter the actual return only at close range.
    // Keep the original meter state for the next glance through the glass.
    static const bool OriginalWetMeter=FParse::Param(FCommandLine::Get(),TEXT("QOriginalWetMeter"));
    float Recess=0.f;
    if(!OriginalWetMeter && Showers && DayWeight>0.f && Probe<2.05f && P.Z>0. && P.Z<6.6)
    {
        const float Spot=Showers->WetFaceWeight(GetActorLocation(),Lens->GetForwardVector());
        const float Detail=1.f-Ease(Lens->FieldOfView,77.f,115.f);
        Recess=.93f*(2.05f-Probe)*DayWeight*Spot*Detail;
    }
    Adaptation=Reset?Meter:FMath::FInterpTo(Adaptation,Meter,Dt,Meter>Adaptation?2.34f:4.8f);
    // A consistent meter for both enamel and dark metal. The local
    // circuit dimmers, exposure trim and adjacent open stair stay live.
    const float MeterHalfSpan=.26f*(1.f-SealedService);
    Pp.AutoExposureMinBrightness=EV-MeterHalfSpan-Adaptation*1.16f-Recess;
    Pp.AutoExposureMaxBrightness=EV+MeterHalfSpan-Adaptation*.71f-Recess;
    Pp.AutoExposureBias=ExposureTrim+FMath::Lerp(-.093f,.219f,Day*(1.f-Independent))+.205f*Indoor*(1.f-.691f*Basement);
    Pp.WhiteTemp=FMath::Lerp(FMath::Lerp(5760.f,6370.f,Day)+Indoor*82.f,5270.f+200.f*Pool*B2+114.f*Service*(1.f-B2),Independent);
    // All camera heights share the B2 meter in the sealed table-tennis
    // room. Preserve ExposureTrim and the actual local lamp dimmer.
    if(CourtInterior>0.f){
        Pp.AutoExposureMinBrightness=FMath::Lerp(Pp.AutoExposureMinBrightness,ClubEV,CourtInterior);
        Pp.AutoExposureMaxBrightness=FMath::Lerp(Pp.AutoExposureMaxBrightness,ClubEV,CourtInterior);
    }
    // Meter the pale worktops by the kitchen window in daylight. Blend
    // spatially even in free flight. Leave night settings and the user's
    // exposure trim intact.
    const float CounterDay=DayWeight*
        (1.f-Ease(float(FMath::Abs(P.X-29.6)),1.25f,3.65f))*
        (1.f-Ease(float(FMath::Abs(P.Y-9.2)),1.52f,3.62f))*
        (1.f-Ease(float(FMath::Abs(P.Z-1.51)),.95f,1.83f));
    // The dark hob and brass kettle sit under a deep hood. Keep the
    // meter on the hands as the camera crosses the white island.
    const float HobDay=CounterDay*(1.f-Ease(float(FMath::Abs(P.Y-8.92)),.74f,2.29f));
    const float PorchDay=Day*(1.f-Basement)*(1.f-Ease(float(FMath::Abs(P.X-22.53)),.78f,1.39f))*
        (1.f-Ease(float(FMath::Abs(P.Y-2.99)),.64f,1.58f))*(1.f-Ease(float(P.Z),2.36f,3.45f));
    Pp.AutoExposureBias+=.21f*CounterDay+.53f*HobDay+.46f*PorchDay;
    Pp.WhiteTemp-=1220.f*CounterDay;
    // Maintain the separate lobby meter behind the scenes. Closed cabin
    // exposure, white point, tone curve and fill are invariant to floor, time
    // and camera heading. Preserve the user's explicit EV adjustment.
    const float Open=InCab?Ease(float(CarDoor),0.f,1.f):1.f;
    const float Closed=1.f-Ease(Open,.002f,.68f);
    Pp.bOverride_IndirectLightingIntensity=true;
    Pp.IndirectLightingIntensity=bBounce?1.f-Closed:0.f;
    // Software Lumen resolves less occlusion at the deep window reveals.
    // Meter the additional daylight only in above-ground rooms, easing out
    // through open doors. Never alter the independent basement or lift meter.
    const bool SoftwareSky=QLight::SoftwareOcclusion(GetWorld());
    // Expose for the hands under the hood when looking across the kitchen
    // toward the windows. Fade the correction as the camera leaves the hob.
    if(!SoftwareSky && bBounce && !InCab && HobDay>0.f)
    {
        const float LookingAcross=Ease(float(-Lens->GetForwardVector().X),.18f,.78f);
        const float NearHob=1.f-Ease(float(FMath::Abs(P.X-30.72)),.28f,1.12f);
        Pp.AutoExposureBias+=.62f*HobDay*LookingAcross*NearHob;
    }
    if(SoftwareSky && bBounce && !InCab && (DayWeight>0.f || PorchDay>0.f))
    {
        // The recessed entrance is shaded even on the outside of the
        // door pivot. Fade on both sides so a moving eye never jumps.
        const float WindowLight=FMath::Max(DayWeight,PorchDay)*(1.f-Independent);
        float Trim=1.25f, SkyBalance=2700.f, Skylight=.62f;
#if !UE_BUILD_SHIPPING
        FParse::Value(FCommandLine::Get(),TEXT("MLSoftEV="),Trim);
        FParse::Value(FCommandLine::Get(),TEXT("MLSoftWarm="),SkyBalance);
        FParse::Value(FCommandLine::Get(),TEXT("MLSoftGI="),Skylight);
#endif
        Pp.AutoExposureBias-=FMath::Clamp(Trim,0.f,2.5f)*WindowLight;
        Pp.WhiteTemp+=FMath::Clamp(SkyBalance,0.f,3400.f)*WindowLight+2260.f*CounterDay;
        Pp.AutoExposureBias-=.24f*HobDay;
        Pp.IndirectLightingIntensity*=FMath::Lerp(1.f,FMath::Clamp(Skylight,0.f,1.f),WindowLight);
    }
    if(SoftwareSky && bBounce && !InCab && B2>0.f)
    {
        // Indirect light from the ceiling coves falls off early in the
        // lower corridor in software Lumen. Keep the theatre and pool
        // meters independent and leave a dark, unlit corridor dark.
        const float Passage=B2*Ease(float(P.X),15.24f,17.12f)*(1.f-Ease(float(P.X),25.41f,27.08f))*
            (1.f-Ease(float(FMath::Abs(P.Y-8.12)),.51f,1.13f));
        Pp.AutoExposureBias+=.59f*Passage;
    }
    if(InCab)
    {
        const float Depth=1.f-Ease(float(P.Y),4.67f,5.176f);
        const float Through=Ease(float(Lens->GetForwardVector().Y),-.241f,.818f)*Ease(Open,.005f,.941f);
        const float Weight=FMath::Lerp(Depth*(1.f-Through),1.f,Closed);
        // The steel shell still blocks most secondary sky at the back of
        // the car even with the doors wide open on the sunlit roof.
        if(bBounce)Pp.IndirectLightingIntensity*=(1.f-.862f*Weight);
        auto Blend=[Weight](float& A,float B){A=FMath::Lerp(A,B,Weight);};
        Blend(Pp.AutoExposureMinBrightness,4.615f);
        Blend(Pp.AutoExposureMaxBrightness,4.615f);
        Blend(Pp.AutoExposureBias,ExposureTrim+.017f);
        Blend(Pp.WhiteTemp,4490.f);
        Blend(Pp.LocalExposureHighlightContrastScale,.786f);
        Blend(Pp.LocalExposureShadowContrastScale,.868f);
        Blend(Pp.LocalExposureDetailStrength,1.014f);
        Blend(Pp.LocalExposureBlurredLuminanceBlend,.41f);
        Blend(Pp.BloomIntensity,.119f);
        if(Closed>.999f){Pp.DepthOfFieldFocalDistance=0.f;Pp.DepthOfFieldFstop=22.f;}
    }
    SwimExposure(Dt,Reset);
}


void AQilanPawn::UpdateWind()
{
    const auto Courtyard=QYardAir::Sample(Phase,WindGain,WindTarget,Climate.Gust,QYardAir::Automatic());
    for(const FDisplayMaterial& M:Skins)if(M.Windy && M.Item.IsValid())
    {
        const auto Band=QYardAir::Select(M.Name,M.Family);
        M.Item->SetScalarParameterValue(TEXT("WindGain"),Courtyard.For(Band));
    }
}
void AQilanPawn::SetBounce(bool bNew)
{
    bBounce=bNew;
    FPostProcessSettings& Pp=Lens->PostProcessSettings;
    Pp.bOverride_IndirectLightingIntensity=true;
    Pp.IndirectLightingIntensity=bBounce?1.f:0.f;
    LastHour=-2;NextSky=0;
}

