#include "Picnic.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"
#include "Sound/SoundWave.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogPicnic, Log, All);

namespace Picnic
{
// Enlarge the whole diorama, including the eye and focal distance, so thin
// petals and individual beads of condensation survive the near clip plane.
constexpr double Scale = 6.0;
const TCHAR* const Sections[] = {TEXT("Cloth"), TEXT("Lemon"),  TEXT("Scone"),   TEXT("Fruit"),
                                 TEXT("Mint"),  TEXT("Basket"), TEXT("Daisies"), TEXT("Meadow"),
                                 TEXT("Straw"), TEXT("Dew"),    TEXT("Crumb")};
} // namespace Picnic

APicnicMode::APicnicMode()
{
    DefaultPawnClass = APicnicPawn::StaticClass();
    HUDClass = APicnicHUD::StaticClass();
}

APicnicPawn::APicnicPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Lens = CreateDefaultSubobject<UCameraComponent>(TEXT("MacroLens"));
    Lens->bConstrainAspectRatio = false;
    Lens->bUsePawnControlRotation = false;
    Lens->SetFieldOfView(56.02f);
    Lens->PostProcessBlendWeight = 1;
    SetRootComponent(Lens);
    Ambience = CreateDefaultSubobject<UAudioComponent>(TEXT("SummerMeadow"));
    Ambience->bAutoActivate = false;
    Ambience->bAllowSpatialization = false;
}

bool APicnicPawn::LoadScene()
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectContentDir() / TEXT("PicnicData/Scene.bin"))))
        return false;
    FMemoryReader File(Bytes);
    uint32 Magic = 0, Keys = 0, Bodies = 0, Parts = 0;
    File << Magic << Keys << Bodies << Parts;
    if (Magic != 0x50494331 || Keys < 2 || Keys > 100 || Bodies > 1000 || Parts != UE_ARRAY_COUNT(Picnic::Sections))
        return false;
    YawKeys.SetNum(Keys);
    Solids.SetNum(Bodies);
    File.Serialize(YawKeys.GetData(), Keys * sizeof(FVector3f));
    File.Serialize(Solids.GetData(), Bodies * sizeof(FVector4f));
    if (File.IsError() || YawKeys[0].X != 0 || YawKeys.Last().X != 30)
        return false;
    for (const auto& Key : YawKeys)
        if (Key.ContainsNaN())
            return false;
    for (const auto& Solid : Solids)
        if (Solid.ContainsNaN() || Solid.Z <= 0.f)
            return false;
    for (int32 K = 1; K < YawKeys.Num(); ++K)
        if (YawKeys[K].X <= YawKeys[K - 1].X)
            return false;

    AActor* Set = GetWorld()->SpawnActor<AActor>();
    int32 Triangles = 0;
    for (uint32 Part = 0; Part < Parts; ++Part)
    {
        int32 Count = 0, Corners = 0;
        File << Count << Corners;
        if (Count <= 0 || Count > 1000000 || Corners <= 0 || Corners % 3 != 0 || Corners > 6000000 ||
            File.TotalSize() - File.Tell() < 48LL * Count + 4LL * Corners)
            return false;
        TArray<FVector> Points, Normals;
        TArray<FVector2D> UV;
        TArray<FLinearColor> Colors;
        TArray<FProcMeshTangent> Tangents;
        TArray<int32> Indices;
        Points.Reserve(Count);
        Normals.Reserve(Count);
        Colors.Reserve(Count);
        UV.Reserve(Count);
        Tangents.Reserve(Count);
        for (int32 J = 0; J < Count; ++J)
        {
            float V[12];
            File.Serialize(V, sizeof(V));
            for (float Value : V)
                if (!FMath::IsFinite(Value))
                    return false;
            Points.Add(FVector(V[0], V[1], V[2]) * Picnic::Scale);
            FVector N(V[3], V[4], V[5]);
            if (!N.Normalize())
                N = FVector::UpVector;
            Normals.Add(N);
            FVector Axis = FMath::Abs(N.Z) > .9 ? FVector::RightVector : FVector::UpVector;
            Tangents.Emplace(FVector::CrossProduct(Axis, N).GetSafeNormal(), false);
            UV.Emplace(V[6], V[7]);
            Colors.Emplace(V[8], V[9], V[10], V[11]);
        }
        Indices.SetNumUninitialized(Corners);
        File.Serialize(Indices.GetData(), Corners * sizeof(int32));
        if (File.IsError())
            return false;
        for (int32 I : Indices)
            if (I < 0 || I >= Count)
                return false;
        const FString Path = FString::Printf(TEXT("/Game/Picnic/M_Picnic_%s.M_Picnic_%s"), Picnic::Sections[Part],
                                             Picnic::Sections[Part]);
        UMaterialInterface* Surface = LoadObject<UMaterialInterface>(nullptr, *Path);
        if (!Surface)
            return false;
        UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Set, FName(Picnic::Sections[Part]));
        Set->AddInstanceComponent(Mesh);
        if (!Set->GetRootComponent())
            Set->SetRootComponent(Mesh);
        else
            Mesh->SetupAttachment(Set->GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(Part != 7 && Part != 9);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->CreateMeshSection_LinearColor(0, Points, Indices, Normals, UV, Colors, Tangents, false, false);
        if (Part == 6)
        {
            auto* Instance = UMaterialInstanceDynamic::Create(Surface, Mesh);
            Wind.Add(Instance);
            Surface = Instance;
        }
        Mesh->SetMaterial(0, Surface);
        Mesh->RegisterComponent();
        Triangles += Corners / 3;
    }
    UE_LOG(LogPicnic, Display, TEXT("PICNIC_READY sections=%d triangles=%d keys=%d"), Parts, Triangles, Keys);
    return File.AtEnd();
}

void APicnicPawn::Lighting()
{
    auto* Rig = GetWorld()->SpawnActor<AActor>();
    auto* Sun = NewObject<UDirectionalLightComponent>(Rig, TEXT("Afternoon"));
    Rig->SetRootComponent(Sun);
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetWorldRotation(FVector(-1.32, 1.29, -1).Rotation());
    Sun->SetLightColor(FLinearColor(1.f, .884f, .714f));
    Sun->SetIntensity(6.7f);
    Sun->SetCastShadows(true);
    Sun->SetShadowBias(.26f);
    Sun->SetLightSourceAngle(2.65f);
    Sun->SetDynamicShadowDistanceMovableLight(1100.f);
    Sun->RegisterComponent();

    FPostProcessSettings& P = Lens->PostProcessSettings;
#define PIC_SET(Name, Value)                                                                                       \
    P.bOverride_##Name = true;                                                                                     \
    P.Name = Value
    PIC_SET(AutoExposureMethod, AEM_Manual);
    PIC_SET(AutoExposureApplyPhysicalCameraExposure, false);
    PIC_SET(AutoExposureBias, .10f);
    PIC_SET(DynamicGlobalIlluminationMethod, EDynamicGlobalIlluminationMethod::None);
    PIC_SET(ReflectionMethod, EReflectionMethod::ScreenSpace);
    PIC_SET(AmbientOcclusionIntensity, .76f);
    PIC_SET(AmbientOcclusionRadius, 7.5f);
    PIC_SET(AmbientOcclusionRadiusInWS, true);
    PIC_SET(BloomIntensity, .41f);
    PIC_SET(BloomThreshold, .98f);
    PIC_SET(VignetteIntensity, .23f);
    PIC_SET(MotionBlurAmount, 0.f);
    PIC_SET(DepthOfFieldFocalDistance, 180.f);
    PIC_SET(DepthOfFieldSensorWidth, 36.f);
    PIC_SET(DepthOfFieldFstop, 1.65f);
    PIC_SET(DepthOfFieldMinFstop, 1.4f);
    PIC_SET(DepthOfFieldBladeCount, 9);
    PIC_SET(FilmSlope, .898f);
    PIC_SET(FilmToe, .486f);
    PIC_SET(FilmShoulder, .277f);
    PIC_SET(FilmBlackClip, 0.f);
    PIC_SET(FilmWhiteClip, .036f);
    PIC_SET(FilmGrainIntensity, .125f);
#undef PIC_SET
    FParse::Value(FCommandLine::Get(), TEXT("PicnicEV="), P.AutoExposureBias);
    FParse::Value(FCommandLine::Get(), TEXT("PicnicIris="), P.DepthOfFieldFstop);
}

void APicnicPawn::Follow(float T)
{
    int32 K = 1;
    while (K < YawKeys.Num() - 1 && T > YawKeys[K].X)
        ++K;
    const FVector3f A = YawKeys[K - 1], B = YawKeys[K];
    const float Interval = B.X - A.X;
    const float U = (T - A.X) / Interval;
    const float Yaw = FMath::CubicInterp(A.Y, A.Z * Interval, B.Y, B.Z * Interval, U);
    const float Advance = FMath::SmoothStep(0.f, 1.65f, T);
    const float End = FMath::SmoothStep(28.5f, 30.f, T);
    const float Lawn = FMath::SmoothStep(8.f, 12.f, T) * (1.f - FMath::SmoothStep(20.f, 23.5f, T));
    Eye = FVector(3.18f * Advance + 2.9f * End, 1.2f * End, 7.2);
    Aim = FRotator(FMath::RadiansToDegrees(-.121f + .009f * Advance + .003f * Lawn), Yaw, 0);
    Focus = 30.f - 2 * Advance - 2 * End + 19 * Lawn;
    Breeze = T;
}

void APicnicPawn::ApplyLens()
{
    SetActorLocationAndRotation(Eye * Picnic::Scale, Aim);
    Lens->PostProcessSettings.DepthOfFieldFocalDistance = Focus * Picnic::Scale;
    for (UMaterialInstanceDynamic* Mat : Wind)
        Mat->SetScalarParameterValue(TEXT("Breeze"), Breeze);
}

void APicnicPawn::BeginPlay()
{
    Super::BeginPlay();
    const TCHAR* Cmd = FCommandLine::Get();
    bTake = FParse::Param(Cmd, TEXT("PicnicTake"));
    bReview = FParse::Param(Cmd, TEXT("PicnicReview"));
    bPerf = FParse::Param(Cmd, TEXT("PicnicPerf"));
    bShowKeys = !FParse::Param(Cmd, TEXT("CleanPicnic"));
    bStill = FParse::Value(Cmd, TEXT("PicnicTime="), Clock);
    Clock = FMath::Clamp(Clock, 0.f, 30.f);
    bPlaying = !bStill;
    if (!LoadScene())
    {
        UE_LOG(LogPicnic, Error, TEXT("Invalid picnic mesh or missing material"));
        SetActorTickEnabled(false);
        FPlatformMisc::RequestExitWithStatus(false, 2);
        return;
    }
    Lighting();
    Follow(Clock);
    ApplyLens();
    if (bTake)
    {
        if (!FParse::Value(Cmd, TEXT("QFolder="), Folder))
            Folder = FPaths::ProjectSavedDir() / TEXT("Picnic");
        IFileManager::Get().MakeDirectory(*Folder, true);
        FParse::Value(Cmd, TEXT("PicnicFrames="), Frames);
        Frames = FMath::Clamp(Frames, 1, 900);
        if (bStill)
            Frames = 1;
#if WITH_EDITOR
        FAssetCompilingManager::Get().FinishAllCompilation();
#endif
    }
    else
    {
        auto* Wave = LoadObject<USoundWave>(nullptr, TEXT("/Game/Picnic/Garden.Garden"));
        if (Wave)
        {
            Wave->bLooping = true;
            Ambience->SetSound(Wave);
            Ambience->Play(Clock);
        }
        if (APlayerController* PC = Cast<APlayerController>(GetController()))
            PC->SetInputMode(FInputModeGameOnly());
    }
}

void APicnicPawn::Fly(APlayerController* PC, float Delta)
{
    auto Held = [PC](FKey Key) { return int(PC->IsInputKeyDown(Key)); };
    const float Turn = Held(EKeys::Right) - Held(EKeys::Left), Tilt = Held(EKeys::Up) - Held(EKeys::Down);
    const float Forward = Held(EKeys::W) - Held(EKeys::S), Side = Held(EKeys::D) - Held(EKeys::A);
    const float Lift = Held(EKeys::SpaceBar) - (Held(EKeys::LeftControl) || Held(EKeys::RightControl));
    float Mx = 0, My = 0;
    PC->GetInputMouseDelta(Mx, My);
    if (!bManual && !Turn && !Tilt && !Forward && !Side && !Lift && FMath::Abs(Mx) + FMath::Abs(My) < 1.5f)
        return;
    bManual = true;
    bPlaying = false;
    Aim.Yaw += Turn * 65.f * Delta + Mx * .115f;
    Aim.Pitch = FMath::Clamp(Aim.Pitch + Tilt * 50.f * Delta + My * .115f, -71., 44.);
    DX = FMath::Clamp(Turn + Mx * .06f, -1.f, 1.f);
    DY = FMath::Clamp(-Tilt - My * .06f, -1.f, 1.f);
    const float Speed = (Held(EKeys::LeftShift) || Held(EKeys::RightShift) ? 13.f : 5.f) * Delta;
    const FVector F = FRotator(0, Aim.Yaw, 0).Vector();
    const FVector R(-F.Y, F.X, 0);
    FVector Next = (Eye + (F * Forward + R * Side).GetSafeNormal() * Speed).GetClampedToMaxSize2D(36.);
    Next.Z = FMath::Clamp(Eye.Z + Lift * Speed, 2.7, 20.);
    for (const auto& O : Solids)
    {
        const FVector Offset(Next.X - O.X, Next.Y - O.Y, 0);
        const double Gap = O.Z + 2.55;
        if (Next.Z > O.W + 1.25 || Offset.SizeSquared() >= Gap * Gap)
            continue;
        if (Eye.Z > O.W + 1.25)
            Next.Z = O.W + 1.251;
        else
            Next = FVector(O.X, O.Y, Next.Z) + Offset.GetSafeNormal() * Gap;
    }
    for (const auto& O : Solids)
        if (Next.Z <= O.W + 1.25 && FVector::Dist2D(Next, FVector(O.X, O.Y, 0)) < O.Z + 2.549)
            return;
    if (Next.Size2D() <= 36.001)
        Eye = Next;
    double Depth = FMath::Clamp(51. - FVector::DotProduct(Eye, F), 15., 60.);
    const double Slope = FMath::Tan(FMath::DegreesToRadians(Aim.Pitch));
    if (Slope < -.24)
        Depth = FMath::Min(Depth, -Eye.Z / Slope);
    for (const auto& O : Solids)
    {
        const FVector Offset = FVector(O.X, O.Y, 0) - Eye;
        const double Range = Offset.Dot(F);
        if (Range > 0 && Eye.Z + Slope * Range < O.W + 2. && FMath::Abs(Offset.Dot(R)) < O.Z + 3.5)
            Depth = FMath::Min(Depth, Range - .6 * O.Z);
    }
    Focus = FMath::FInterpTo(Focus, float(FMath::Clamp(Depth, 3., 65.)), Delta, 5.f);
    Breeze += Delta;
}

void APicnicPawn::Tick(float Delta)
{
    Super::Tick(Delta);
    constexpr float Shots[] = {0.f, 3.25f, 7.5f, 12.f, 16.5f, 21.f, 25.5f, 30.f};
    if (bTake)
    {
        if (FScreenshotRequest::IsScreenshotRequested())
            return;
        if (bReview && Warmup == 20 && Step < int32(UE_ARRAY_COUNT(Shots)))
        {
            Clock = Shots[Step];
            Follow(Clock);
            ApplyLens();
        }
        if (Warmup-- > 0)
            return;
        if (Step >= (bReview ? int32(UE_ARRAY_COUNT(Shots)) : Frames))
        {
            UE_LOG(LogPicnic, Display, TEXT("PICNIC_TAKE frames=%d"), Step);
            SetActorTickEnabled(false);
            FPlatformMisc::RequestExit(false);
            return;
        }
        if (!bStill && !bReview)
        {
            const float Old = Aim.Yaw;
            Clock = Step / 30.f;
            Follow(Clock);
            DX = FMath::Clamp(float(Aim.Yaw - Old) * .65f, -.94f, .94f);
            ApplyLens();
        }
        const FString File = Folder / FString::Printf(TEXT("Picnic_%04d.png"), Step++);
        FScreenshotRequest::RequestScreenshot(File, false, false);
        if (bReview && Step < int32(UE_ARRAY_COUNT(Shots)))
            Warmup = 20;
        return;
    }

    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC)
        return;
    if (PC->WasInputKeyJustPressed(EKeys::Escape))
    {
        FPlatformMisc::RequestExit(false);
        return;
    }
    if (PC->WasInputKeyJustPressed(EKeys::H))
        bShowKeys = !bShowKeys;
    if (PC->WasInputKeyJustPressed(EKeys::M))
        Ambience->SetPaused(Ambience->GetPlayState() != EAudioComponentPlayState::Paused);
    if (PC->WasInputKeyJustPressed(EKeys::R))
    {
        bManual = false;
        bPlaying = false;
        Clock = DX = DY = 0.f;
        Follow(Clock);
        ApplyLens();
        return;
    }
    if (PC->WasInputKeyJustPressed(EKeys::K))
    {
        if (bManual || Clock >= 30.f)
            Clock = 0.f;
        bPlaying = bManual || !bPlaying;
        bManual = false;
    }
    if (bPerf)
    {
        if (Warmup-- > 0)
            return;
        if (!Step++)
            StartSeconds = FPlatformTime::Seconds();
        if (Clock >= 30.f)
        {
            const double Duration = FPlatformTime::Seconds() - StartSeconds;
            UE_LOG(LogPicnic, Display, TEXT("PICNIC_PERF %.2f fps (%d frames / %.2f real seconds)"),
                   (Step - 1) / Duration, Step - 1, Duration);
            SetActorTickEnabled(false);
            FPlatformMisc::RequestExit(false);
            return;
        }
    }
    else
        Fly(PC, FMath::Min(.08f, Delta));
    if (bPlaying)
    {
        const float Old = Aim.Yaw;
        Clock = FMath::Min(30.f, Clock + FMath::Min(.1f, Delta));
        Follow(Clock);
        DX = FMath::Clamp(float(Aim.Yaw - Old) / FMath::Max(.001f, Delta) * .022f, -.94f, .94f);
        DY = 0;
        if (Clock >= 30.f)
            bPlaying = false;
    }
    else if (!bManual)
        DX = DY = 0;
    ApplyLens();
}

void APicnicHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* P = PlayerOwner ? Cast<APicnicPawn>(PlayerOwner->GetPawn()) : nullptr;
    if (!Canvas || !P || !P->bShowKeys)
        return;
    const float S = FMath::Min(Canvas->SizeX / 2300.f, Canvas->SizeY / 1294.f);
    const float Y0 = Canvas->SizeY - 1294.f * S;
    const FLinearColor White(1.f, 1.f, 1.f, .91f), Shade(.022f, .023f, .028f, .38f);
    auto Box = [&](float X, float Y, float W, float H, float Radius, FLinearColor Ink) {
        DrawRect(Ink, X * S, Y0 + (Y + Radius) * S, W * S, (H - 2 * Radius) * S);
        for (int32 I = 0; I < 8; ++I)
        {
            const float Trim = Radius * (1 - FMath::Sqrt(1 - FMath::Square((I + .5f) / 8.f)));
            for (float Edge : {Y + Radius - (I + 1) * Radius / 8, Y + H - Radius + I * Radius / 8})
                DrawRect(Ink, (X + Trim) * S, Y0 + Edge * S, (W - 2 * Trim) * S, Radius * S / 8);
        }
    };
    auto Text = [&](const FString& T, float X, float Y, float Size) {
        FSlateFontInfo Font = GEngine->GetLargeFont()->GetLegacySlateFontInfo();
        Font.Size = FMath::Max(8, FMath::RoundToInt(Size * S * .59f));
        FCanvasTextItem Item(FVector2D(X * S, Y0 + Y * S), FText::FromString(T), Font, White);
        Item.bCentreX = Item.bCentreY = true;
        Canvas->DrawItem(Item);
    };
    auto Key = [&](const TCHAR* Label, FKey Code, float X, float Y, bool Wide = false, bool Auto = false) {
        const bool Down = P->bManual ? PlayerOwner->IsInputKeyDown(Code) : Auto;
        Box(X - (Wide ? 78 : 52), Y - (Wide ? 37 : 52), Wide ? 156 : 104, Wide ? 74 : 104, Wide ? 36 : 13,
            Down ? FLinearColor(.01, .32, .7, .97) : Shade);
        Text(Label, X, Y, Wide ? 43 : 58);
    };
    Key(TEXT("W"), EKeys::W, 248, 1001, false, P->Clock < 1.65f || P->Clock > 28.5f);
    Key(TEXT("A"), EKeys::A, 115, 1135);
    Key(TEXT("S"), EKeys::S, 248, 1135);
    Key(TEXT("D"), EKeys::D, 380, 1135, false, P->Clock > 28.5f);
    Key(TEXT("Shift"), EKeys::LeftShift, 556, 985, true);
    Key(TEXT("Ctrl"), EKeys::LeftControl, 556, 1069, true);
    Key(TEXT("Space"), EKeys::SpaceBar, 556, 1153, true);
    const float X0 = Canvas->SizeX / S - 406;
    Box(X0, 897, 342, 292, 18, Shade);
    for (int32 J = 1; J < 4; ++J)
    {
        const FLinearColor Line(1, 1, 1, .14f);
        DrawRect(Line, (X0 + J * 85.5f) * S, Y0 + 897 * S, S, 292 * S);
        DrawRect(Line, X0 * S, Y0 + (897 + 73 * J) * S, 342 * S, S);
    }
    const float X = X0 + 171 + P->DX * 128, Y = 1043 + P->DY * 96;
    auto Stroke = [&](float A, float B, float C, float D) {
        DrawLine((X + A) * S, Y0 + (Y + B) * S, (X + C) * S, Y0 + (Y + D) * S, White, 3.6f * S);
    };
    for (float Sign : {-1.f, 1.f})
    {
        Stroke(Sign * 28, -13, Sign * 28, 13);
        for (int32 J = 0; J < 20; ++J)
        {
            float A = J * PI / 20, B = (J + 1) * PI / 20;
            Stroke(28 * FMath::Cos(A), Sign * (13 + 28 * FMath::Sin(A)), 28 * FMath::Cos(B),
                   Sign * (13 + 28 * FMath::Sin(B)));
        }
    }
    Stroke(0, -21, 0, -4);
    Text(TEXT("Yaw"), X0 + 171, 1223, 31);
    Text(TEXT("Pitch"), X0 - 52, 1043, 31);
}
