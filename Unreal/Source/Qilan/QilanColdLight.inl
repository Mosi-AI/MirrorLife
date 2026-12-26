// Local cabinet lights sit slightly proud of the moulded diffusers. Dimensions
// are in world centimetres. Never turn these into room-filling point sources.
namespace QCold
{
struct FStrip
{
    FVector P,Axis;
    float Width,Height,Reach,Flux,Kelvin;
};
static const FStrip Bars[]={
    {{3365.48,893.20,123.60},{ 1.,-.24,-.105},1.79f,97.8f,93.f,54.f,4120.f},
    {{3442.72,893.20,123.60},{-1.,-.24,-.105},1.79f,97.8f,93.f,54.f,4120.f},
    {{3404.10,904.10,181.65},{0.,-.38,-1.},54.8f,2.1f,75.f,43.f,3940.f},
    {{3404.10,912.60, 57.34},{0., .63,-1.},54.6f,1.6f,58.f,37.f,4340.f}
};
static float Ramp(double Amount)
{
    const float T=FMath::Clamp(float((Amount-.008)/.116),0.f,1.f);
    return T*T*(3.f-2.f*T);
}
}

void FQilanGalley::InstallCaseLights()
{
    static_assert(UE_ARRAY_COUNT(QCold::Bars)==UE_ARRAY_COUNT(ColdEmitters));
    for(int32 I=0;I<UE_ARRAY_COUNT(QCold::Bars);++I)
    {
        const auto& Bar=QCold::Bars[I];
        auto* L=NewObject<URectLightComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(L);
        L->SetMobility(EComponentMobility::Movable);
        L->SetupAttachment(Owner.Site->GetRootComponent());
        L->SetRelativeLocation(Bar.P);
        L->SetRelativeRotation(I<2?FRotationMatrix::MakeFromXZ(Bar.Axis,FVector::UpVector).Rotator():
                                   FRotationMatrix::MakeFromXY(Bar.Axis,FVector::ForwardVector).Rotator());
        L->SetSourceWidth(Bar.Width);L->SetSourceHeight(Bar.Height);
        L->SetBarnDoorAngle(I==3?55.f:70.f);L->SetBarnDoorLength(I==3?2.5f:1.7f);
        L->SetIntensityUnits(ELightUnits::Lumens);L->SetIntensity(0.f);
        L->SetAttenuationRadius(Bar.Reach);L->SetSpecularScale(.68f);
        L->SetUseTemperature(true);L->SetTemperature(Bar.Kelvin);
        L->SetCastShadows(true);L->SetVolumetricScatteringIntensity(0.f);
        L->SetIndirectLightingIntensity(.24f);
        L->SetVisibility(false);L->RegisterComponent();
        ColdEmitters[I]=L;
    }
}

void FQilanGalley::UpdateCaseLights()
{
    const auto& A=Sim.U[QKitchen::Cold];
    // A manually selected interior light only reaches an open compartment.
    // The interlock measures actual travel even when a loose object blocks it.
    const float Upper=A.On() ? QCold::Ramp(A.Door)*(A.Light?1.23f:1.f) : 0.f;
    const float Lower=A.On() ? QCold::Ramp(A.OtherDoor)*(A.Light?1.18f:1.f) : 0.f;
    const float Day=Owner.Daylight*(.25f+.75f*FMath::SmoothStep(.041f,.69f,Owner.Elevation));
    const bool Changed=FMath::Abs(Day-DoorAdapt)>.016f;
    if(Upper==CabinetGain && Lower==BinGain && !Changed)return;
    if(Changed)DoorAdapt=Day;
    for(int32 I=0;I<UE_ARRAY_COUNT(QCold::Bars);++I)
    {
        const float Gain=I==3?Lower:Upper;
        if(Gain==(I==3?BinGain:CabinetGain)&&!Changed)continue;
        if(auto* L=ColdEmitters[I].Get())
        {
            const float Task=I==3?3.71f:I<2?9.42f:6.21f;
            L->SetIntensity(Gain*QCold::Bars[I].Flux*(1.f+Task*DoorAdapt));
            if(L->IsVisible()!=(Gain>.0001f))L->SetVisibility(Gain>.0001f);
        }
    }
    CabinetGain=Upper;BinGain=Lower;Owner.NextLamps=0.f;
}

