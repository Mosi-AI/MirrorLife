#include "QilanDesk.h"
#include "QilanRoomLink.h"
#include "QilanPawn.h"
#include "QilanHome.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace QOffice
{
    static const FVector PanelCentre(2541.6876,347.4040,468.65);
    // The desk is turned 1.6 degrees. The display rolls backwards by 3.2
    // around its local x, then the assembly rotates around the room's z.
    static FQuat Roll(){return FQuat(FVector::UpVector,.02792526803190927)*FQuat(FVector::ForwardVector,.05585053606381855);}
    static int32 Rounded(double Value){return FMath::RoundToInt(Value);}
}

void FQilanDesk::Bind(FString Name,UMaterialInstanceDynamic* Material,UPrimitiveComponent* Body)
{
    if(Name==TEXT("DeskView")){Screen=Material;GlassMesh=Body;}
    if(Name==TEXT("WorkGauge"))Gauge=Material;
}

bool FQilanDesk::MonitorHit(const FVector& Eye,const FVector& Direction,double& Distance,double& U,double& V) const
{
    if(Owner.RoomLink && Owner.RoomLink->Desktop())return false;
    if(!Owner.UtilityOn(0) || !Screen.IsValid())return false;
    const FQuat Frame=QOffice::Roll();
    const FVector Local=Frame.UnrotateVector(Eye-QOffice::PanelCentre);
    const FVector Line=Frame.UnrotateVector(Direction);
    return QDrawing::Panel(Local.X,Local.Y,Local.Z,Line.X,Line.Y,Line.Z,Distance,U,V);
}

// Only the display's three-by-nine convex guards belong to this touch
// target. Keep the stand, foreground objects and rear faces blocking.
bool FQilanDesk::OwnGuard(int32 Code,const FVector& Center,const FVector& Half)const
{
    if(!Key(Code) || (Code>=QDrawing::Colour && Code<=QDrawing::Dimmer))return false;
    if(FMath::Abs(Half.X-5.301)>.008 || FMath::Abs(Half.Z-6.990)>.008 ||
       Half.Y<1.31 || Half.Y>3.19)return false;
    const FVector P=QOffice::Roll().UnrotateVector(Center-QOffice::PanelCentre);
    if(FMath::Abs(P.X)>42.6 || FMath::Abs(P.Z)>14.8)return false;
    const double R=QDrawing::Radius;
    const double Depth=FMath::Sqrt(FMath::Square(R-P.Y)+P.X*P.X)-R;
    return Depth>1.2 && Depth<3.45;
}

int32 FQilanDesk::Select(const FVector& Eye,const FVector& Direction,double& Distance)
{
    if(!Owner.UtilityOn(0))return INDEX_NONE;
    int32 Code=INDEX_NONE;
    double HitDistance=Distance,U=0.,V=0.;
    if(MonitorHit(Eye,Direction,HitDistance,U,V))
    {
        Code=QDrawing::Map(U,V);
        if(Code>=0){Distance=HitDistance;Aim=U;}
    }
    // Real cassette centres. Do not extend a hit through the glass to the
    // opposite side of the tower. The large power ring has its own switch.
    if(Direction.Y<-.13)
    {
        const double T=(379.052-Eye.Y)/Direction.Y;
        if(T>1. && T<Distance && T<133.)
        {
            const FVector P=Eye+T*Direction;
            if(FMath::Abs(P.X-2479.6)<1.05)
            {
                const int32 I=QOffice::Rounded((482.62-P.Z)/1.34);
                if(I>=0 && I<3 && FMath::Abs(P.Z-(482.62-1.34*I))<.62)
                {Distance=T;Code=QDrawing::Colour+I;}
            }
        }
    }
    return Code;
}

void FQilanDesk::SetTime(double U)
{
    Owner.Hour=float(QDrawing::Hour(U));
    Owner.bAnimate=false;
    Owner.NextSky=Owner.NextSignal=0.f;
    if(!Live)Dirty=true;
    Live=true;
}
void FQilanDesk::Track(const FVector& Eye,const FVector& Direction)
{
    if(!Scrub)return;
    double Distance=209.,U=0.,V=0.;
    if(MonitorHit(Eye,Direction,Distance,U,V) && V>.735 && V<.988)SetTime(U);
}

void FQilanDesk::Press(int32 K)
{
    if(!Key(K) || !Owner.UtilityOn(0))return;
    LastKey=K;
    Pulse=.16;
    switch(K)
    {
        case QDrawing::Time:Scrub=true;SetTime(Aim);break;
        case QDrawing::Play:Owner.bAnimate=!Owner.bAnimate;Live=true;break;
        case QDrawing::Month:Owner.Season=(Owner.Season+1)%4;Owner.ApplySeason();Live=true;break;
        case QDrawing::Preview:Live=!Live;break;
        case QDrawing::Perspective:View=(View+1)%3;Live=true;break;
        case QDrawing::Speed:Owner.Pace=Owner.Pace<1.f?1.f:Owner.Pace<2.f?2.f:Owner.Pace<4.f?4.f:.5f;break;
        case QDrawing::Colour:Hue=(Hue+1)%3;break;
        case QDrawing::Brighter:Step=FMath::Min(4,Step+1);break;
        case QDrawing::Dimmer:Step=FMath::Max(0,Step-1);break;
        default:return;
    }
    Dirty=true;
    Owner.NextLamps=Owner.NextSignal=0.f;
    UE_LOG(LogTemp,Display,TEXT("QILAN_DESK key=%d month=%d hour=%.3f survey=%d pose=%d gain=%d hue=%d"),
           K,Owner.Season,Owner.Hour,int32(Live),View,Step,Hue);
}

FLinearColor FQilanDesk::Tint() const
{
    return Hue==0?FLinearColor(1.f,.86f,.65f):Hue==1?FLinearColor(.71f,.89f,1.f):FLinearColor(.55f,1.f,.847f);
}


bool FQilanDesk::EnsureCapture()
{
    if(Owner.RoomLink && Owner.RoomLink->Desktop())return false;
    if(Display.IsValid() && Survey.IsValid())return true;
    if(!FApp::CanEverRender() || !Screen.IsValid() || !Owner.GetWorld() ||
       FParse::Param(FCommandLine::Get(),TEXT("QNoSurvey")))return false;
    auto* Cap=NewObject<USceneCaptureComponent2D>(&Owner);
    if(!Cap)return false;
    Cap->SetMobility(EComponentMobility::Movable);
    Cap->bCaptureEveryFrame=false;
    Cap->bCaptureOnMovement=false;
    // The LDR tonemapper needs a view state even for an occasional still.
    // Otherwise a secondary daylight capture can saturate at unit exposure.
    Cap->bAlwaysPersistRenderingState=true;
    Cap->ShowFlags.SetEyeAdaptation(true);
    Cap->ShowFlags.SetMotionBlur(false);
    Cap->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;
    Cap->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
    auto* Buffer=NewObject<UTextureRenderTarget2D>(Cap);
    if(!Buffer)return false;
    Buffer->ClearColor=FLinearColor(.013f,.02f,.025f);
    Buffer->RenderTargetFormat=RTF_RGBA8_SRGB;
    Buffer->bAutoGenerateMips=true;
    Buffer->InitAutoFormat(1384,600);
    Cap->TextureTarget=Buffer;
    if(GlassMesh.IsValid())Cap->HideComponent(GlassMesh.Get());
    Cap->RegisterComponent();
    Screen->SetTextureParameterValue(TEXT("SurveyFrame"),Buffer);
    Survey=Cap;
    Display=Buffer;
    return true;
}

void FQilanDesk::Acquire()
{
    if(!EnsureCapture())return;
    auto* C=Survey.Get();
    // Same sun, foliage, seasons, furnishings and shutters as the visitor.
    // The desk itself is excluded from the secondary view. No recursion.
    const FVector Views[]={{2237.,5110.,2392.},{3094.,2902.,346.},{1577.,2764.,181.}};
    const FVector Targets[]={{2230.,2037.,103.},{2346.,1459.,262.},{1763.,1327.,198.}};
    const float Widths[]={73.f,81.f,64.f};
    C->FOVAngle=Widths[View];
    C->SetWorldLocationAndRotation(Views[View],(Targets[View]-Views[View]).Rotation());
    C->bCameraCutThisFrame=true;
    C->PostProcessBlendWeight=1.f;
    FPostProcessSettings& Post=C->PostProcessSettings;
    const auto Ease=[](float U){U=FMath::Clamp(U,0.f,1.f);return U*U*(3.f-2.f*U);};
    const float E=Owner.Elevation;
    const float Twilight=Ease((E+.049f)/.222f),Zenith=Ease((E-.07f)/.71f);
    const float EV=FMath::Log2(13.92f+Twilight*(1162.f+5488.f*Zenith))-
                   (1.f-Ease((E-.027f)/.292f))*1.31f;
    Post.bOverride_AutoExposureMethod=true;Post.AutoExposureMethod=AEM_Manual;
    Post.bOverride_AutoExposureApplyPhysicalCameraExposure=true;Post.AutoExposureApplyPhysicalCameraExposure=false;
    Post.bOverride_AutoExposureMinBrightness=true;Post.AutoExposureMinBrightness=EV;
    Post.bOverride_AutoExposureMaxBrightness=true;Post.AutoExposureMaxBrightness=EV;
    Post.bOverride_AutoExposureBias=true;Post.AutoExposureBias=.085f-EV;
    Post.bOverride_LocalExposureHighlightContrastScale=true;Post.LocalExposureHighlightContrastScale=.78f;
    Post.bOverride_LocalExposureShadowContrastScale=true;Post.LocalExposureShadowContrastScale=.87f;
    Post.bOverride_BloomIntensity=true;Post.BloomIntensity=.043f;
    Post.bOverride_MotionBlurAmount=true;Post.MotionBlurAmount=0.f;
    Post.bOverride_VignetteIntensity=true;Post.VignetteIntensity=.112f;
    C->CaptureScene();
    ++FrameNo;Age=0.;Dirty=false;
    LastMonth=Owner.Season;LastHour=Owner.Hour;
}

void FQilanDesk::Advance(double Dt)
{
    const bool Active=Owner.UtilityOn(0);
    const double Air=Owner.Facilities?Owner.Facilities->RoomTemperature():24.;
    WaterLoop.Step(Dt,Active,Owner.WorkRotorSpeed,Air,Live && FrameNo>0);
    Age+=Dt;Pulse=FMath::Max(0.,Pulse-Dt);
    if(!Active)
    {
        if(LastActive){Release();Live=false;Dirty=true;}
        LastActive=false;return;
    }
    LastActive=true;
    auto* M=Screen.Get();auto* Dial=Gauge.Get();
    const FVector Eye=Owner.Lens->GetComponentLocation();
    if(FVector::DistSquared(Eye,QOffice::PanelCentre)>FMath::Square(718.))return;
    if(Dial)
    {
        const double Degree=QOffice::Rounded(WaterLoop.Coolant*10.)*.1;
        const double Rev=QOffice::Rounded(WaterLoop.RPM*.2)*5.;
        if(LastDegree!=Degree || LastRev!=Rev)
        {
            Dial->SetVectorParameterValue(TEXT("CircuitGauge"),FLinearColor(float(Degree),float(Rev),float(Owner.WorkRotorSpeed)));
            LastDegree=Degree;LastRev=Rev;
        }
    }
    if(!M)return;
    const double Facing=FVector::DotProduct((QOffice::PanelCentre-Eye).GetSafeNormal(),Owner.Lens->GetForwardVector());
    const bool InView=Facing>.35 && Eye.Y>QOffice::PanelCentre.Y;
    if(Live && InView && Age>.254 && (Dirty || LastMonth!=Owner.Season ||
         FMath::Abs(Owner.Hour-LastHour)>.0875 || Age>1.45))Acquire();
    // All telemetry follows native simulation time, including when a second
    // browser uses the time controls or the game changes seasons.
    const FLinearColor SunNow(Owner.Hour,Owner.Elevation,float(Owner.Season));
    const FLinearColor DialNow(Live && FrameNo>0?float(1+View):0.f,Owner.bAnimate?1.f:0.f,Owner.Pace);
    if(!SentSun.Equals(SunNow,.0007f))
    {
        SentSun=SunNow;M->SetVectorParameterValue(TEXT("SurveySun"),SunNow);
    }
    if(!SentDial.Equals(DialNow,.0001f))
    {
        SentDial=DialNow;M->SetVectorParameterValue(TEXT("SurveyDial"),DialNow);
    }
}
FString FQilanDesk::Identifier(int32 K) const
{
    static const TCHAR* const Values[]={TEXT("DeskHour"),TEXT("DeskPlay"),TEXT("DeskSeason"),
        TEXT("DeskSurvey"),TEXT("DeskTone"),TEXT("DeskRaise"),TEXT("DeskLower"),
        TEXT("DeskAngle"),TEXT("DeskPace")};
    return Key(K)?FString(Values[K-850]):FString();
}
FString FQilanDesk::Status() const
{
    return FString::Printf(TEXT("[%d,%d,%d,%d,%d,%.2f,%.1f,%d,%d,%d,%.4f]"),
            int32(Owner.UtilityOn(0)),int32(Live),View,Hue,Step,WaterLoop.Coolant,WaterLoop.RPM,
            int32(Scrub),FrameNo,Pulse>0?LastKey:-1,FMath::Max(0.,Owner.WorkRotorSpeed));
}
bool FQilanDesk::Command(const FString& Op)
{
    if(Op.Len()!=6 || !Op.StartsWith(TEXT("desk_")) || Op[5]<'1' || Op[5]>'8')return false;
    Press(850+int32(Op[5]-'0'));
    return true;
}

