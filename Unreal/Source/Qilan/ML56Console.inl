// The walnut console already contains a 2361 x 14 x 8 mm luminous strip.
// The analytic aperture is just below that existing diffuser. Only this
// source consumes power. Two soft return patches sample its floor spill.
{
    float CoveGain56=1.f;
    if(FParse::Value(FCommandLine::Get(),TEXT("QCoveGain56="),CoveGain56))
        CoveGain56=FMath::IsFinite(CoveGain56)?FMath::Clamp(CoveGain56,0.f,2.f):0.f;
    const bool UseCarpet56=!FParse::Param(FCommandLine::Get(),TEXT("QNoCoveReturn56"));
    if(CoveGain56>0.f)
    {
        const auto CoveSource56=[&](const FVector& Location56,const FVector& Normal56,
            float Wide56,float Deep56,float Radius56,float Temperature56,float Flux56,bool Bounce56)
        {
            auto* Source56=Component<URectLightComponent>(Site);
            Source56->bAllowMegaLights=false;
            Source56->SetMobility(EComponentMobility::Movable);
            Source56->SetRelativeLocation(Location56);
            Source56->SetRelativeRotation(FRotationMatrix::MakeFromXY(Normal56,FVector::RightVector).Rotator());
            Source56->SetSourceWidth(Wide56);
            Source56->SetSourceHeight(Deep56);
            Source56->SetBarnDoorLength(Bounce56?.7f:2.4f);
            Source56->SetBarnDoorAngle(Bounce56?88.f:73.f);
            Source56->SetAttenuationRadius(Radius56);
            Source56->SetIntensityUnits(ELightUnits::Lumens);
            Source56->SetUseTemperature(true);
            Source56->SetTemperature(Temperature56);
            Source56->SetCastShadows(true);
            Source56->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
            Source56->SetAffectTranslucentLighting(false);
            Source56->SetVolumetricScatteringIntensity(0.f);
            Source56->SetIndirectLightingIntensity(Bounce56?0.f:.36f);
            Source56->SetSpecularScale(Bounce56?.36f:.22f);
            Source56->SetIntensity(0.f);
            Source56->SetVisibility(false);
            Source56->RegisterComponent();
            FFixture Port56=Branch56;
            Port56.Light=Source56;
            Port56.Power=Flux56*CoveGain56;
            Port56.Role=FName(Bounce56?TEXT("localReturn56"):TEXT("consoleCove56"));
            Port56.Constant=true;Port56.Shadow=true;Port56.IsFill=false;
            Port56.AdaptedGain=1.f;Port56.Kelvin=Temperature56;Port56.Warmth=0.f;
            Lamps.Add(Port56);
            UE_LOG(LogTemp,Display,TEXT("ML56_HALO bounce=%d line=%d layer=%d lumens=%.4f temp=%.0f position=%s"),
                int32(Bounce56),Port56.Circuit,Port56.Layer,Port56.Power,Port56.Kelvin,*Location56.ToString());
        };
        CoveSource56({548.90,505.,-684.65},FVector(.54,0.,-.842).GetSafeNormal(),235.f,1.12f,187.f,2820.f,62.f,false);
        if(UseCarpet56)
        {
            // Both outer patches together return 6 percent of the measured
            // strip flux. Keep the falloff local to the carpet and the
            // front plinth. The display is well beyond either radius.
            for(const double Sign56:{-1.,1.})
                CoveSource56({605.8,505.+Sign56*136.5,-701.65},
                    FVector(-.15,Sign56*.13,.98).GetSafeNormal(),52.f,40.f,88.f,2530.f,1.86f,true);
        }
    }
}
