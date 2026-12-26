#include "QilanFinder.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"

namespace QFinder
{
    constexpr int32 MaxPhotos=6;
    constexpr int32 FocalMM[]={35,50,75};
    constexpr float StopF[]={2.8f,4.f,8.f};
    // Local coordinates measured in centimetres from the hull, not the table.
    const FVector LensTip(-.83,4.70,-.421);
    const FVector Button[]={{3.70,-1.513,4.059},{1.51,-2.113,4.071},{5.23,-2.743,4.071},
        {5.20,-4.12,.929},{5.20,-4.17,-.671},{5.20,-4.12,-2.271},{5.20,-4.12,1.829}};
    constexpr double Radii[]={.85,1.23,1.05,.505,.943,.518,.425};
    UTextureRenderTarget2D* Buffer(UObject* Outer,int32 LongSide)
    {
        auto* RT=NewObject<UTextureRenderTarget2D>(Outer);
        RT->ClearColor=FLinearColor(.012f,.016f,.02f,1.f);
        RT->RenderTargetFormat=RTF_RGBA8_SRGB;
        RT->bAutoGenerateMips=true;
        RT->InitAutoFormat(LongSide,LongSide*2/3);
        return RT;
    }
}

FQilanFinder::FQilanFinder(AQilanPawn& Pawn):Owner(Pawn){}
FQilanFinder::~FQilanFinder()=default;

bool FQilanFinder::Part(UPrimitiveComponent* C,const FString& Tag)
{
    const int32 PartNo=Tag==TEXT("FinderPlunger")?0:Tag==TEXT("FinderCrop")?1:Tag==TEXT("FinderIris")?2:-1;
    if(PartNo<0)return false;
    FControl& Piece=Controls.AddDefaulted_GetRef();
    Piece.Part=C;
    Piece.Key=PartNo;
    return true;
}

void FQilanFinder::Bind(UMaterialInstanceDynamic* M)
{
    Screen=M;
    Screen->SetScalarParameterValue(TEXT("ScreenPower"),0.f);
}

void FQilanFinder::Attach()
{
    auto& All=Owner.Hands->Items;
    Body=All.IndexOfByPredicate([](const auto& Item){return Item.ID==TEXT("StudyCamera");});
    if(Body<0 || !All[Body].Shape.IsValid())return;
    for(auto& Piece:Controls)
    {
        auto* C=Piece.Part.Get();
        if(!C)continue;
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->AttachToComponent(All[Body].Shape.Get(),FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        All[Body].Coatings.AddUnique(C);
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_FINDER body=%d screen=%d moving=%d"),Body,int32(Screen.IsValid()),Controls.Num());
}

bool FQilanFinder::Held()const
{
    return Body>=0 && Owner.Hands->Holding==Body;
}

int32 FQilanFinder::Select(int32 Picked,const FVector& Eye,const FVector& Dir)const
{
    if(Body<0 || Body!=Picked || !Owner.Hands->Items[Body].Shape.IsValid())return -1;
    const FTransform& T=Owner.Hands->Items[Body].Shape->GetComponentTransform();
    const FVector P=T.InverseTransformPosition(Eye);
    const FVector D=T.InverseTransformVectorNoScale(Dir).GetSafeNormal();
    if(P.SizeSquared()>FMath::Square(140.))return -1;
    double Hit=151.;
    int32 Result=-1;
    for(int32 I=0;I<7;++I)
    {
        const FVector& B=QFinder::Button[I];
        const int32 Axis=I<3?2:1;
        if(I<3?(D.Z>-.125 || P.Z<=B.Z):(D.Y<.15 || P.Y>=B.Y || (P.Z>4.15 && D.Z<-.95)))continue;
        const double U=(B[Axis]-P[Axis])/D[Axis];
        if(U<=0. || U>=Hit)continue;
        if(FVector::DistSquared(P+D*U,B)>FMath::Square(QFinder::Radii[I]))continue;
        if(I>=3 && P.Z>4.1 && D.Z<-.1 && (P+D*((4.1-P.Z)/D.Z)).Y>-4.04)continue;
        Hit=U;Result=880+I;
    }
    return Result;
}

bool FQilanFinder::Ready()
{
    if(Glass.IsValid() && View.IsValid())return true;
    if(!FApp::CanEverRender() || !Screen.IsValid() || !Owner.GetWorld() || Body<0 ||
       FParse::Param(FCommandLine::Get(),TEXT("QNoFinder")))return false;
    auto* C=NewObject<USceneCaptureComponent2D>(&Owner);
    C->SetMobility(EComponentMobility::Movable);
    C->bCaptureEveryFrame=false;
    C->bCaptureOnMovement=false;
    // Keep a view state on intermittent captures. Otherwise the secondary
    // view clips bright exterior photos before the filmic curve is applied.
    C->bAlwaysPersistRenderingState=true;
    C->ShowFlags.SetEyeAdaptation(true);
    C->ShowFlags.SetMotionBlur(false);
    C->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;
    C->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
    C->bOverride_CustomNearClippingPlane=true;
    C->CustomNearClippingPlane=1.15f;
    View.Reset(QFinder::Buffer(C,864));
    C->TextureTarget=View.Get();
    for(const auto& Mesh:Owner.Hands->Items[Body].Coatings)if(Mesh.IsValid())C->HideComponent(Mesh.Get());
    C->RegisterComponent();
    Glass=C;
    return true;
}

UTextureRenderTarget2D* FQilanFinder::Display() const
{
    return Film.IsValidIndex(Selected)?Film[Selected].Image.Get():View.Get();
}

void FQilanFinder::Refresh()
{
    if(!Screen.IsValid())return;
    const bool Lit=Awakened && Display() && (Frame>0 || Selected>=0);
    if(Lit)
    {
        Screen->SetTextureParameterValue(TEXT("Albedo"),Display());
        // Daylight legibility and an OLED black level with a dim night setting.
        const float Sky=FMath::Clamp((Owner.Elevation+.05f)*2.55f,0.f,1.f);
        Screen->SetScalarParameterValue(TEXT("Luminance"),FMath::Lerp(.36f,2.13f,Sky));
        Screen->SetScalarParameterValue(TEXT("Dimmer"),1.f);
    }
    Screen->SetScalarParameterValue(TEXT("ScreenPower"),Lit?1.f:0.f);
}

bool FQilanFinder::Capture(bool Still)
{
    using namespace QFinder;
    if(!Ready())return false;
    auto& Device=Owner.Hands->Items[Body];
    if(!Device.Shape.IsValid() || Owner.Hands->Stowed==Body)return false;
    const FTransform Space=Device.Shape->GetComponentTransform();
    const FVector Start=Space.TransformPosition(LensTip);
    const FVector Direction=Space.GetUnitAxis(EAxis::Y);
    const FVector Up=Space.GetUnitAxis(EAxis::Z);
    auto* Sensor=Glass.Get();
    Sensor->SetWorldLocationAndRotation(Start,FRotationMatrix::MakeFromXZ(Direction,Up).ToQuat());
    Sensor->FOVAngle=FMath::RadiansToDegrees(2.f*FMath::Atan(18.f/FocalMM[Crop]));
    if(!Fixed)
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanAutofocus),true);
        Params.AddIgnoredComponent(Device.Shape.Get());
        // The foreground includes objects on physical supports and the hands of fitted cabinetry.
        double Focus=18000.;
        if(Owner.GetWorld()->LineTraceSingleByChannel(Hit,Start,Start+Direction*Focus,ECC_Visibility,Params))
            Focus=Hit.Distance;
        auto Try=[&](UPrimitiveComponent* C)
        {
            if(!C)return;
            const FVector V=C->Bounds.Origin-Start;
            const double Dist=V.Dot(Direction),R=C->Bounds.SphereRadius;
            if(Dist < -R || Dist>Focus+R || (V-Direction*Dist).SizeSquared()>R*R)return;
            if(C->LineTraceComponent(Hit,Start,Start+Direction*Focus,Params))Focus*=Hit.Time;
        };
        for(const auto& Subject:Owner.Hands->Items)if(&Subject!=&Device)Try(Subject.Shape.Get());
        for(const auto& J:Owner.Hands->Joints)
        {
            Try(J.Proxy.Get());
            for(const auto& Member:J.Tray)Try(Member.Panel.Get());
        }
        Plane=FMath::Clamp(Focus,21.,18000.);
    }
    Sensor->bCameraCutThisFrame=true;
    Sensor->PostProcessBlendWeight=1.f;
    // Meter the same light as the visitor, including the house's per-room and lift corrections.
    FPostProcessSettings& PP=Sensor->PostProcessSettings;
    PP=Owner.Lens->PostProcessSettings;
    PP.bOverride_AutoExposureMinBrightness=true;
    PP.bOverride_AutoExposureMaxBrightness=true;
    const float EV=FMath::Lerp(PP.AutoExposureMinBrightness,PP.AutoExposureMaxBrightness,.52f);
    PP.AutoExposureMinBrightness=EV;PP.AutoExposureMaxBrightness=EV;
    // A single shot must have the correct exposure on its first frame,
    // even if a previous picture on the roll was taken in the basement.
    PP.bOverride_AutoExposureMethod=true;PP.AutoExposureMethod=AEM_Manual;
    PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true;PP.AutoExposureApplyPhysicalCameraExposure=false;
    PP.bOverride_AutoExposureBias=true;PP.AutoExposureBias-=EV;
    PP.bOverride_DepthOfFieldFocalDistance=true;
    PP.DepthOfFieldFocalDistance=float(Plane);
    PP.bOverride_DepthOfFieldFstop=true;PP.DepthOfFieldFstop=StopF[Iris];
    PP.bOverride_DepthOfFieldBladeCount=true;PP.DepthOfFieldBladeCount=9;
    PP.bOverride_DepthOfFieldSensorWidth=true;PP.DepthOfFieldSensorWidth=36.f;
    PP.bOverride_MotionBlurAmount=true;PP.MotionBlurAmount=0.f;
    PP.bOverride_VignetteIntensity=true;PP.VignetteIntensity=.184f;
    if(Still)
    {
        if(Film.Num()==MaxPhotos)
        {
            FFrame Old=MoveTemp(Film[0]);
            Film.RemoveAt(0);
            Film.Add(MoveTemp(Old));
        }
        else Film.AddDefaulted();
        FFrame& P=Film.Last();
        if(!P.Image.IsValid())P.Image.Reset(Buffer(Sensor,1920));
        P.Id=++CaptureNo;P.Focal=Crop;P.Iris=Iris;P.Plane=Plane;
        Selected=Film.Num()-1;
        Sensor->TextureTarget=P.Image.Get();
        Reveal=.87;Pause=.38;
        UE_LOG(LogTemp,Display,TEXT("QILAN_EXPOSE %d at %.1f %.1f %.1f axis=%.3f,%.3f,%.3f mm=%d f=%.1f focus=%.2f EV=%.2f"),
            P.Id,Start.X,Start.Y,Start.Z,Direction.X,Direction.Y,Direction.Z,FocalMM[Crop],StopF[Iris],Plane,EV);
    }
    else
    {
        Sensor->TextureTarget=View.Get();
        ++Frame;
    }
    Sensor->CaptureScene();
    Refresh();
    if(Still)Owner.NextSignal=0.f;
    return true;
}

void FQilanFinder::Animate(double Dt)
{
    const double Last=Travel,A=Ring,B=Stop;
    Travel=FMath::FInterpConstantTo(Travel,Exposing?1.:0.,Dt,14.);
    if(Exposing && Travel>=.998)
    {
        Exposing=false;
        Capture(true);
    }
    Ring=FMath::FInterpConstantTo(Ring,double(Crop)*30.,Dt,246.);
    Stop=FMath::FInterpConstantTo(Stop,double(Iris)*36.,Dt,246.);
    if(Last==Travel && Ring==A && Stop==B)return;
    for(const auto& Knob:Controls)
    {
        if(!Knob.Part.IsValid())continue;
        const int32 I=Knob.Key;
        const FQuat Q(FVector::UpVector,FMath::DegreesToRadians(I==1?Ring:I==2?Stop:0.));
        const FVector Pivot=QFinder::Button[I];
        const FVector Delta=I==0?FVector(0.,0.,-.074*Travel):Pivot-Q.RotateVector(Pivot);
        Knob.Part->SetRelativeLocationAndRotation(Delta,Q);
    }
}

bool FQilanFinder::Press(int32 K)
{
    if(!Key(K) || Body<0 || Owner.Hands->Stowed==Body || Owner.Hands->TestingDrops)return false;
    if(Exposing)return false;
    if(K==886 && Awakened)
    {
        PutDown();
        Awakened=false;Selected=-1;Reveal=0.;Refresh();
        return true;
    }
    const bool Live=Awakened && Framing;
    const bool JustShot=Reveal>0.;
    Awakened=true;
    Time=0.;Show=20.;Reveal=0.;
    switch(K)
    {
        case 880:
            if(Pause>0.)return false;
            Exposing=true;
            break;
        case 881:Crop=(Crop+1)%3;Selected=-1;break;
        case 882:Iris=(Iris+1)%3;Selected=-1;break;
        case 883:
            if(!Film.IsEmpty())Selected=Selected>=0 && !JustShot && Live?-1:Film.Num()-1;
            Framing=Held();break;
        case 884:
            if(!Film.IsEmpty())Selected=Selected<=0?Film.Num()-1:Selected-1;
            Framing=Held();break;
        case 885:
            Selected=-1;Framing=Held() && !Live;
            break;
        case 886:Selected=-1;break;
        case 887:Fixed=!Fixed;Selected=-1;break;
    }
    Refresh();
    Owner.NextSignal=0.f;
    return true;
}


bool FQilanFinder::Guide(FVector& P,FRotator& R)const
{
    if(!Framing || !Held())return false;
    const auto* Rig=Owner.Lens.Get();
    // Keep hands in front of the viewer; swivel the real body around
    // its mass centre. MoveGrip performs the same convex sweep as normal.
    P=Rig->GetComponentLocation()+Rig->GetForwardVector()*35.5-Rig->GetUpVector()*4.1;
    R=FRotationMatrix::MakeFromYZ(Owner.Hands->Direction,FVector::UpVector).Rotator();
    return true;
}

void FQilanFinder::PutDown()
{
    Framing=false;
    Fixed=false;
}

void FQilanFinder::NewVisitor()
{
    Film.Reset();
    CaptureNo=0;
    Reset();
}
void FQilanFinder::Reset()
{
    PutDown();
    Awakened=Exposing=false;
    Selected=-1;
    Crop=Iris=Frame=0;
    Pause=Reveal=Time=Show=0.;
    // The ordinary reset affects the device, not previous exposures.
    Refresh();
}

bool FQilanFinder::Command(const FString& Op)
{
    if(!Held() || Op.Len()!=8 || !Op.StartsWith(TEXT("finder_"),ESearchCase::CaseSensitive) ||
       Op[7]<TCHAR('0') || Op[7]>TCHAR('7'))return false;
    return Press(880+(Op[7]-TCHAR('0')));
}

void FQilanFinder::Tick(double Dt)
{
    if(Body<0 || !Screen.IsValid())return;
    Pause=FMath::Max(0.,Pause-Dt);
    if(Framing && !Held())PutDown();
    if(Awakened && Owner.Hands->Stowed==Body)
    {
        PutDown();Exposing=false;Awakened=false;Reveal=0.;Selected=-1;Refresh();
    }
    Animate(Dt);
    if(!Awakened)return;
    if(Held())Show=20.;
    else if((Show-=Dt)<=0.)
    {
        Awakened=false;Refresh();return;
    }
    if(Reveal>0. && (Reveal-=Dt)<=0. && Framing)Selected=-1;
    if(Selected>=0 || Exposing)return;
    Time-=Dt;
    if(Time>0.)return;
    Time=Framing?.083:.225;
    const FVector D=Owner.Hands->Items[Body].Shape->GetComponentLocation()-Owner.Lens->GetComponentLocation();
    if(!Framing && (D.SizeSquared()>FMath::Square(178.) ||
        D.GetSafeNormal().Dot(Owner.Lens->GetForwardVector())<.41))return;
    Capture(false);
}

bool FQilanFinder::Overlay(AQilanHUD& Hud,int32 W,int32 H)const
{
    auto* Out=Display();
    if(!Held() || !Framing || !Out || (!Frame && Selected<0) || W<4 || H<4)return false;
    const bool Review=Film.IsValidIndex(Selected);
    const float Height=FMath::Min(H*.844f,W*.646f);
    const float Width=Height*1.5f, L=(W-Width)*.5f,T=(H-Height)*.5f;
    const float K=FMath::Clamp(Width/1170.f,.72f,2.48f);
    Hud.DrawRect(FLinearColor(.0028f,.0036f,.0041f,1.f),0.f,0.f,float(W),float(H));
    Hud.DrawTexture(Out,L,T,Width,Height,0.f,0.f,1.f,1.f,FLinearColor::White,BLEND_Opaque);
    const FLinearColor Text(.82f,.858f,.786f),Mark(.71f,.93f,.48f,.88f);
    if(!Review)
    {
        const float X=W*.5f,Y=H*.5f,R=Height*.044f;
        for(float SX:{-1.f,1.f})for(float SY:{-1.f,1.f})
        {
            const float U=X+SX*R,V=Y+SY*R;
            Hud.DrawLine(U,V,U-SX*R*.41f,V,Mark,1.24f*K);
            Hud.DrawLine(U,V,U,V-SY*R*.41f,Mark,1.24f*K);
        }
        if(Exposing)Hud.DrawRect(FLinearColor(0,0,0,.89f),L,T,Width,Height);
    }
    const int32 F=Review?Film[Selected].Focal:Crop;
    const int32 I=Review?Film[Selected].Iris:Iris;
    const double Z=Review?Film[Selected].Plane:Plane;
    const FString Mode=Review?FString::Printf(TEXT("PLAY    %02d / %02d"),Selected+1,Film.Num()):Fixed?TEXT("AF-L"):TEXT("AF-C");
    const FString Caption=FString::Printf(TEXT("%s       %d mm      F %.1f       %.2f m"),
            *Mode,QFinder::FocalMM[F],QFinder::StopF[I],Z*.01);
    Hud.DrawText(Caption,Text,L,FMath::Max(1.f,T-29.f*K),GEngine->GetMediumFont(),.86f*K);
    return true;
}

FString FQilanFinder::Status() const
{
    if(Body<0 || !Screen.IsValid())return TEXT("null");
    const auto* Shell=Owner.Hands->Items[Body].Shape.Get();
    const FVector Mount=Shell?Shell->GetComponentLocation()*.01:FVector(26.,3.69,4.52);
    return FString::Printf(TEXT("[%d,%d,%d,%.1f,%.3f,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f]"),
        int32(Awakened),int32(Framing),QFinder::FocalMM[Crop],QFinder::StopF[Iris],Plane*.01,
        int32(Fixed),int32(Exposing),CaptureNo,Film.Num(),Selected+1,Frame,
        Film.IsValidIndex(Selected)?Film[Selected].Id:0,int32(Reveal>0.),Mount.X,Mount.Y,Mount.Z);
}

