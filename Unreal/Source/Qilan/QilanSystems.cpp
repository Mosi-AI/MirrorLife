#include "QilanPawn.h"
#include "QilanScore.h"
#include "QilanGrid.h"
#include "QilanSquall.h"
#include "QilanGalley.h"
#include "QilanStudySeat.h"
#include "QilanLamplight.h"
#include "QilanRally.h"
#include "QilanStride.h"
#include "QilanTaskOptics.h"
#include "QilanHome.h"
#include "QilanWater.h"
#include "QilanIrrigation.h"
#include "QilanDesk.h"
#include "QilanFinder.h"
#include "QilanGT.h"
#include "QilanFeeder.h"
#include "Components/PrimitiveComponent.h"
#include "Components/LocalLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace QServices
{
    static int32 IndexOf(const FString& Op,const TCHAR* Prefix,int32 Max)
    {
        if(!Op.StartsWith(Prefix,ESearchCase::CaseSensitive))return -1;
        const FString S=Op.Mid(FCString::Strlen(Prefix));
        if(S.IsEmpty() || S.Len()>3)return -1;
        for(TCHAR C:S)if(C<'0' || C>'9')return -1;
        const int32 N=FCString::Atoi(*S);
        return N<=Max ? N : -1;
    }
    static float Ramp(float Start,float End,float Value)
    {
        const float Q=FMath::Clamp((Value-Start)/(End-Start),0.f,1.f);
        return Q*Q*(3.f-2.f*Q);
    }
}

bool AQilanPawn::Powered(int32 Line) const
{
    if(Line<0 || Line>=15)return true;
    return MEP.ZoneOn(Line) && (Line>=12 || (Circuits&(1<<14))!=0);
}
bool AQilanPawn::UtilityOn(int32 Id) const
{
    return Facilities && Facilities->On(Id);
}
bool AQilanPawn::AVSupply(int32 Device) const
{
    return Device<0 ? Powered(12) : Device<5 && MEP.Live(QSupply::PMedia0+Device);
}
bool AQilanPawn::DeviceOn(int32 Device) const
{
    return AVSupply(Device) && (Device<0 || (Device<5 && (Media&(1<<Device))!=0));
}
void AQilanPawn::SelectMedia(const FString& View)
{
    // The projection blind normally parks above the sightline. Once the resident
    // uses a switch we honour it across camera cuts and time/season changes.
    if(!(MediaOverride&2))
    {
        if(View==TEXT("Cinema") || View==TEXT("RemotePad") || View==TEXT("SuiteSeat"))Media|=2;
        else Media&=~2;
    }
    NextLamps=0.f;
}
bool AQilanPawn::SystemCommand(const FString& Op)
{
    using namespace QServices;
    if(Op.StartsWith(TEXT("net_"),ESearchCase::CaseSensitive))return Utilities && Utilities->Input(Op);
    if(Office && Op.StartsWith(TEXT("chair_"),ESearchCase::CaseSensitive))return Office->Input(Op);
    const int32 C=IndexOf(Op,TEXT("line"),14), M=IndexOf(Op,TEXT("mood"),4);
    const int32 A=IndexOf(Op,TEXT("media"),4), T=IndexOf(Op,TEXT("trim"),165);
    if(LocalLamps && Op.StartsWith(TEXT("lamp_"),ESearchCase::CaseSensitive))return LocalLamps->Input(Op);
    if(MusicRoom && Op.StartsWith(TEXT("music_"),ESearchCase::CaseSensitive))return MusicRoom->Input(Op);
    if(Rally && Op.StartsWith(TEXT("rally_"),ESearchCase::CaseSensitive))return Rally->Input(Op);
    if(Stride && Op.StartsWith(TEXT("stride_"),ESearchCase::CaseSensitive))return Stride->Input(Op);
    if(Galley && Galley->Input(Op))return true;
    if(Finder && Op.StartsWith(TEXT("finder_"),ESearchCase::CaseSensitive))return Finder->Command(Op);
    if(StudyDesk && Op.StartsWith(TEXT("desk_"),ESearchCase::CaseSensitive))return StudyDesk->Command(Op);
    if(Weather && Op.Len()==6 && Op.StartsWith(TEXT("clim_"),ESearchCase::CaseSensitive)
        && Op[5]>='0' && Op[5]<='8')return Weather->Forecast(int32(Op[5]-'0'));
    if(Weather && (Op==TEXT("powder_0")||Op==TEXT("powder_1")))return Weather->SetFastSnow(Op[7]=='1');
    if(Weather && (Op==TEXT("bolt_0")||Op==TEXT("bolt_1")))return Weather->PermitFlash(Op[5]=='1');
    if(Weather && Op.Len()==8 && Op.StartsWith(TEXT("squall_"),ESearchCase::CaseSensitive)
        && Op[7]>='0' && Op[7]<='2')return Weather->Request(int32(Op[7]-'0'));
    if(Irrigation && Op.StartsWith(TEXT("lawn_"),ESearchCase::CaseSensitive))return Irrigation->Command(Op);
    if(GrandTour && Op.StartsWith(TEXT("gt_"),ESearchCase::CaseSensitive))return GrandTour->Input(Op);
    if(Feeder && Op.StartsWith(TEXT("koi_"),ESearchCase::CaseSensitive))return Feeder->Input(Op);
    if(TaskOptics && Op.StartsWith(TEXT("optic_"),ESearchCase::CaseSensitive))return TaskOptics->Input(Op);
    if(Facilities && Facilities->Input(Op))return true;
    if(C>=0){Circuits^=1<<C;MEP.SetZone(Circuits);}
    else if(M>=0)Mood=M;
    else if(A>=0){if(!AVSupply(A))return false;MediaOverride|=1<<A;Media^=1<<A;}
    else if(T>=5)LightLevel=T*.01f;
    else if(Op==TEXT("energize"))
    {
        Circuits=0x7fff;MEP.SetZone(Circuits);LightLevel=1.f;MediaOverride=0;Media=29;Mood=0;
        if(LocalLamps)LocalLamps->Energize();
        if(Rally)Rally->Energize();
        if(TaskOptics)TaskOptics->Restore();
        if(Stations.IsValidIndex(Station))SelectMedia(Stations[Station].Name);
    }
    else return false;
    bAdjusting=true;NextLamps=NextSignal=0.f;
    UE_LOG(LogTemp,Display,TEXT("QILAN_CONTROL %s %s"),*Op,*SystemsStatus());
    return true;
}
FString AQilanPawn::SystemsStatus() const
{
    return FString::Printf(TEXT(",\"home\":[%d,%d,%d,%d,%.3f,%.3f],\"swim\":[%d,%.3f,%.3f,%d,%d]"),Circuits,Mood,Media,
        FMath::RoundToInt(100.f*LightLevel),Extension,Flow,WetLane,LaneDepth*.01,SurfaceDepth*.01,int32(bDiving),int32(bShore))+(Facilities?Facilities->Status():FString())+
        (Utilities?Utilities->Status():FString());
}
void AQilanPawn::TickSystems(float Dt,bool Reset)
{
    bool Changed=bAdjusting || Reset; bAdjusting=false;
    if(LocalLamps)Changed|=LocalLamps->Tick(Dt,Reset);
    if(Reset && TaskOptics)TaskOptics->Advance(0.f,true);
    auto Approach=[&](float& Value,float Goal,float Rate)
    {
        if(Value==Goal)return;
        Value=Reset?Goal:FMath::Lerp(Value,Goal,1.f-FMath::Exp(-Dt*Rate));
        if(FMath::Abs(Value-Goal)<.0006f)Value=Goal;
        bAdjusting|=Value!=Goal;Changed=true;
    };
    for(int32 I=0;I<15;++I)Approach(EnabledLines[I],(Circuits&(1<<I))?1.f:0.f,34.f);
    for(int32 I=0;I<5;++I)Approach(Presets[I],I==Mood?1.f:0.f,5.25f);
    Approach(TrimLevel,LightLevel,11.6f);
    const bool Circulate=MEP.Live(QSupply::PBasin);
    Approach(Flow,Circulate?1.f:0.f,Circulate?2.2f:3.6f);
    const float Before=Extension;
    if(AVSupply(1))
    {
        const float Target=DeviceOn(1)?1.f:0.f;
        Extension=Reset?Target:FMath::FInterpConstantTo(Extension,Target,Dt,.381f);
        bAdjusting|=Extension!=Target;
    }
    if(Reset || Before!=Extension)
    {
        const double Alpha=QServices::Ramp(0.f,1.f,Extension);
        for(const auto& Part:Blind)
        {
            auto* P=Part.Model.Get();if(!P)continue;
            FTransform X=Part.Home;
            if(Part.LowerBar)X.AddToTranslation(FVector(0.,0.,-Part.Stroke*Alpha));
            else
            {
                // The stored .001 Z is the folded preview pose. The web mesh
                // itself is full length. Keep its bottom paired with the bar.
                const FVector Web=Part.Home.GetScale3D();
                X.SetScale3D(FVector(Web.X,Web.Y,FMath::Max(.001,Alpha)));
                P->SetVisibility(Alpha>.002);
            }
            P->SetRelativeTransform(X);
        }
        if(!Reset && (Extension==1.f || Extension==0.f))
            UE_LOG(LogTemp,Display,TEXT("QILAN_BLIND travel=%.3f"),Extension);
        Changed=true;
    }
    if(Changed)
    {
        for(const auto& Part:WallSwitches)
        {
            auto* P=Part.Model.Get();if(!P)continue;
            const double Angle=(-1.+2.*EnabledLines[Part.Channel])*.4838;
            P->SetRelativeRotation(Part.Home.GetRotation()*FQuat(FVector::ForwardVector,Angle));
        }
        NextLamps=0.f;
    }
    if(Water)Water->Circulation=Flow;
    const float Feed=Season==3?0.f:Flow;
    for(const auto& R:Spouts)if(R.IsValid() && R->IsVisible()!=(Feed>.15f))R->SetVisibility(Feed>.15f);
    if(Changed && PondSurface.IsValid())PondSurface->SetScalarParameterValue(TEXT("WaterFeed"),Feed);
}
float AQilanPawn::Gain(int32 Line,int32 Layer,const FName& Zone,bool Always,float Night) const
{
    // Scales are defined on lamp layers. The aperture and analytic emitter share
    // this exact function. Never recompute a different circuit for a reflection.
    if(Line<0 || Line>11)return Always?1.f:Night;
    float Base=Always?1.f:Night;
    const float Supply=MEP.Main?EnabledLines[Line]*EnabledLines[14]:0.f;
    if(Zone==TEXT("Garden"))return Base*Supply;
    // General, working surface, grazing, path, decorative, underwater, garden, pilot
    static constexpr float Looks[5][8]={
        {1,1,1,1,1,1,1,1},
        {1.61f,1.73f,1.23f,1.39f,1.12f,1.17f,1,1},
        {.48f,.70f,1.09f,.72f,.96f,.84f,1,1},
        {.14f,.21f,.51f,.48f,.22f,.52f,1,1},
        {.031f,.085f,.17f,.31f,.083f,.16f,1,1}
    };
    float Out=0.f;
    for(int32 I=0;I<5;++I)
    {
        float Q=Looks[I][FMath::Clamp(Layer,0,7)];
        if(I==3 && Zone==TEXT("Music"))Q=Layer==2?.407f:.372f;
        if(I==3 && (Zone==TEXT("Cinema") || Zone==TEXT("Ktv")))Q=Layer==2?.209f:.061f;
        if(I==4 && (Zone==TEXT("Suite") || Zone==TEXT("Junior") || Zone==TEXT("Guest")))Q*=.56f;
        if(I==4 && Zone==TEXT("Stair"))Q=FMath::Max(Q,.287f);
        if(I==1 && (Zone==TEXT("Kitchen") || Zone==TEXT("Studio")))Q*=1.11f;
        // Bright can explicitly bring ceiling and task lighting up in the daytime.
        Out+=Presets[I]*Q*(I==1?1.f:Base);
    }
    return Supply*Out*TrimLevel;
}
float AQilanPawn::TintOffset(int32 Line,int32 Layer) const
{
    if(Line<0 || Line==7 || Layer==5)return 0.f;
    const float Offset=Presets[1]*(Layer==1?379.f:231.f)-Presets[2]*181.f-Presets[3]*263.f-Presets[4]*382.f;
    return Offset-146.f*FMath::Max(0.f,1.f-TrimLevel);
}


void AQilanPawn::UpdateSurfaces(float Blend)
{
    const float Zenith=QServices::Ramp(.03f,.78f,Elevation);
    const float WindowLight=Daylight*(.33f+.67f*Zenith);
    const float Below=Gain(11,5,TEXT("Spa"),true,Blend);
    const float FromAbove=Gain(11,0,TEXT("Spa"),true,Blend);
    for(const auto& Mat:LaneBed)
        if(Mat.IsValid())Mat->SetScalarParameterValue(TEXT("CausticSun"),FMath::Min(1.f,.563f*Below+.237f*FromAbove));
    for(const FDisplayMaterial& M:Skins)
    {
        if(!M.Luminous || !M.Item.IsValid())continue;
        const bool Deep=M.Zone==TEXT("Music") || M.Zone==TEXT("Cinema") || M.Zone==TEXT("Ktv") || M.Zone==TEXT("Spa") ||
            M.Zone==TEXT("Tea") || M.Zone==TEXT("Locker") || M.Zone==TEXT("Gym") ||
            M.Zone==TEXT("Club") || M.Zone==TEXT("Pantry") || M.Zone==TEXT("Plant");
        const float Day=Deep?0.f:WindowLight;
        bool Active=Powered(M.Circuit);
        float Out=0.f;
        if(M.Mode==TEXT("liftkey"))Out=LiftFeedback(M.Layer,WindowLight);
        else if(M.Zone==TEXT("InsideLift"))
        {
            // Panel and handrail strip stay on the same supply as the car.
            Out=M.Name==TEXT("CabDiffuser")?5.7f:M.Name==TEXT("CabDay")?3.27f:
                M.Name==TEXT("CabPoint")?1.37f:1.61f;
        }
        else if(M.Mode==TEXT("system") && Facilities)Out=Facilities->Emission(M.Name,Day);
        else if(M.Mode==TEXT("workstation"))
        {
            Active=UtilityOn(0);
            if(Active)Out=M.Name==TEXT("DeskView")?.82f+19.92f*Day:M.Name==TEXT("WorkGauge")?.64f+9.3f*Day:
                M.Name==TEXT("WorkButtonLED")?.89f+3.45f*Day:.63f+2.75f*Day;
            if(StudyDesk && (M.Name==TEXT("WorkMintLED") || M.Name==TEXT("WorkIceLED")))
            {
                Out*=StudyDesk->Gain();
                if(auto* WorkLED=M.Item.Get())WorkLED->SetVectorParameterValue(TEXT("LampSpectrum"),StudyDesk->Tint());
            }
        }
        else if(M.Mode==TEXT("rallyPilot"))
        {
            Active=MEP.Live(QSupply::PRally);
            Out=Active?(M.Name==TEXT("RallyPower")?.83f:1.871f):0.f;
        }
        else if(M.Mode==TEXT("tell"))
        {
            // Indicator monitors the load side. A closed branch goes dark with the master.
            if(M.Name==TEXT("OpalKeyPleat"))Active&=MEP.Live(QSupply::PPleat);
            if(M.Name==TEXT("OpalKeyNook"))Active&=MEP.Live(QSupply::PNook);
            Out=Active?.279f:0.f;
        }
        else if(M.Mode==TEXT("av") || M.Mode==TEXT("audio"))
        {
            Active=DeviceOn(M.Device) && (M.Device!=1 || Extension>.995f);
            if(Active)
            {
                if(M.Name==TEXT("SalonImage"))Out=1.182f+57.f*Day;
                else if(M.Name==TEXT("SuiteImage"))Out=.966f+14.f*Day;
                else if(M.Name==TEXT("ClubScope"))Out=.318f;
                else if(M.Name==TEXT("ClubSong"))Out=.304f;
                else if(M.Name==TEXT("FitnessLCD"))Out=1.67f;
                else Out=.593f+6.72f*Day;
            }
        }
        else if(M.Mode==TEXT("gtPark") && GrandTour)
        {
            FLinearColor Hue=FLinearColor::White;
            Out=GrandTour->Face(M.Name,Hue);
            Active=Out>.00001f;
            if(M.Name==TEXT("GTLAmbient") || M.Name==TEXT("GTLSole"))M.Item->SetVectorParameterValue(TEXT("LampSpectrum"),Hue);
        }
        else if(M.Mode==TEXT("taskOptic") && TaskOptics)
        {
            const bool Cabin=GrandTour && GrandTour->Mounted() && M.Name.StartsWith(TEXT("GTMap"));
            Out=TaskOptics->Emission(M.Name,Day)*(Cabin?1.f:Gain(M.Circuit,M.Layer,M.Zone,true,Blend));
            if(Cabin)Active=GrandTour->MapSupply();
        }
        else if(M.Mode==TEXT("pump")){Active=MEP.Live(QSupply::PBasin);Out=Active?.747f:0.f;}
        else if(M.Name==TEXT("CabDay"))
        {
            // Only the landing remains here. Retain the former calibrated
            // diffuser level at normal supply.
            Out=.987f*Gain(M.Circuit,M.Layer,M.Zone,true,Blend);
        }
        else if(M.Mode==TEXT("watch"))
        {
            const bool LandingReadout=M.Name==TEXT("LiftRead") || M.Name==TEXT("LiftArrow");
            Out=LandingReadout?1.39f:M.Name==TEXT("RailLight")?.487f:M.Name==TEXT("LiftStation")?.732f+2.f*WindowLight:.987f;
        }
        else
        {
            float Shade=18.f;
            if(M.Name==TEXT("Rice"))Shade=127.f;
            else if(M.Name==TEXT("Ruche"))Shade=149.f;
            else if(M.Name==TEXT("Pongee"))Shade=152.f;
            else if(M.Name==TEXT("MistPaper"))Shade=132.f;
            else if(M.Name==TEXT("AlmondVeil"))Shade=127.f;
            else if(M.Name==TEXT("CloudCone"))Shade=94.f;
            else if(M.Name==TEXT("OatCone"))Shade=118.f;
            else if(M.Name==TEXT("FlutedShade"))Shade=93.f;
            else if(M.Name==TEXT("WashiAmber"))Shade=117.f;
            else if(M.Name==TEXT("GlowSoft"))Shade=10.5f;
            else if(M.Name==TEXT("DeskView"))Shade=19.92f;
            else if(M.Name==TEXT("Daylight"))Shade=6.1f;
            else if(M.Name==TEXT("On"))Shade=21.f;
            else if(M.Name.StartsWith(TEXT("Lamp")) && M.Name.EndsWith(TEXT("Silk")))Shade=48.f;
            const float Nominal=M.Name==TEXT("Rice")?1.57f:M.Name==TEXT("Glow")?1.03f:
                M.Name==TEXT("SpaDiffuse")?2.43f:M.Name==TEXT("ClubOpal")?.768f:
                M.Name==TEXT("FitnessLens")?.837f:M.Name==TEXT("ClubDiffuser")?.399f:.82f;
            Out=Nominal+Shade*Day;
            if(M.Name==TEXT("RallyLens") && Rally)Out=1.732f*Rally->Gain();
            if(M.Name==TEXT("StripLens"))Out=9.68f;
            if(M.Name==TEXT("ScoopReflector"))Out=5.14f;
            if(M.Name==TEXT("WayfindingGlass"))Out=4.27f+13.8f*Day;
            if(M.LampSlot>=0 && LocalLamps)
            {
                FLinearColor Spectrum=FLinearColor::White;
                const float Demand=LocalLamps->Output(M.LampSlot,Spectrum);
                if(M.Name==TEXT("TapPilot"))Out=.26f+1.97f*Day;
                Out*=Demand;
                M.Item->SetVectorParameterValue(TEXT("LampSpectrum"),Spectrum);
            }
            else Out*=Gain(M.Circuit,M.Layer,M.Zone,M.Mode!=TEXT("evening"),Blend);
        }
        if(Galley && (M.Mode==TEXT("galley") || M.Name.StartsWith(TEXT("Gal"))))
        {
            const float Face=Galley->Dimmer(M.Name,Day);
            if(Face>=0.f){Out=Face;Active=Face>.0001f;}
        }
        if(M.Screen)M.Item->SetScalarParameterValue(TEXT("ScreenPower"),Active?1.f:0.f);
        M.Item->SetScalarParameterValue(TEXT("Dimmer"),Out);
    }
}

