// Called after attaching the sole physical driver. These short, shadowed
// lobes approximate diffusion through silk and reflection from local surfaces.
// They are fixed in metres in the house and never follow a subject or viewer.
{
    const bool bSilk = Zone==TEXT("Salon") && Panel && FixtureRole==TEXT("interior")
        && P.Equals(FVector(15.514,10.367,2.685),.003);
    const bool bKeys = Zone==TEXT("Music") && Spot && FixtureRole==TEXT("gallery")
        && P.Equals(FVector(40.390,16.569290,-3.432433),.003);
    const bool bStone = Zone==TEXT("Study") && Panel && FixtureRole==TEXT("shelf")
        && P.Equals(FVector(26.35326,3.97675,2.55697),.003);
    if((bSilk || bKeys || bStone) && Always && !LocalOptic && Lamps.Last().Light.Get()==L)
    {
        const FFixture ParentLamp=Lamps.Last();
        auto ReadGain56=[](const TCHAR* Flag)
        {
            float Value=1.f;
            FParse::Value(FCommandLine::Get(),Flag,Value);
            return FMath::IsFinite(Value)?FMath::Clamp(Value,0.f,2.25f):1.f;
        };
        const TCHAR* Control=bSilk?TEXT("QWarmSalon="):bKeys?TEXT("QWarmPiano="):TEXT("QWarmDock=");
        const float ReturnScale56=FMath::Min(2.25f,ReadGain56(TEXT("QWarmZones="))*ReadGain56(Control));
        auto Reflect56=[&](const TCHAR* PatchName,const FVector& OriginM,const FVector& AimM,const FVector& LongAxis,
                         float WidthCM,float HeightCM,float ReachCM,float ShadowSpec,float TempK,float NightLm,float DayLm)
        {
            if(ReturnScale56<=0.f)return;
            auto* Emitter56=Component<URectLightComponent>(Site);
            Emitter56->bAllowMegaLights=false;
            Emitter56->SetMobility(EComponentMobility::Movable);
            Emitter56->SetRelativeLocation(OriginM*100.);
            Emitter56->SetRelativeRotation(FRotationMatrix::MakeFromXY((AimM-OriginM).GetSafeNormal(),LongAxis).Rotator());
            Emitter56->SetSourceWidth(WidthCM);
            Emitter56->SetSourceHeight(HeightCM);
            Emitter56->SetBarnDoorAngle(78.f);
            Emitter56->SetBarnDoorLength(2.8f);
            Emitter56->SetAttenuationRadius(ReachCM);
            Emitter56->SetIntensityUnits(ELightUnits::Lumens);
            Emitter56->SetUseTemperature(true);
            Emitter56->SetTemperature(TempK);
            Emitter56->SetCastShadows(true);
            Emitter56->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
            Emitter56->SetAffectTranslucentLighting(false);
            Emitter56->SetVolumetricScatteringIntensity(0.f);
            Emitter56->SetIndirectLightingIntensity(0.f);
            Emitter56->SetSpecularScale(ShadowSpec);
            Emitter56->SetIntensity(0.f);
            Emitter56->SetVisibility(false);
            Emitter56->RegisterComponent();
            FFixture Bounce56=ParentLamp;
            Bounce56.Light=Emitter56;
            Bounce56.Role=FName(TEXT("localReturn56"));
            Bounce56.IsFill=false;
            Bounce56.Shadow=true;
            Bounce56.Kelvin=TempK;
            Bounce56.Power=NightLm*ReturnScale56;
            Bounce56.AdaptedGain=DayLm/NightLm;
            // The immediately preceding physical circuit already ran Supply().
            // Never re-drive a dial, a lens or an independent electricity meter.
            Bounce56.LampSlot=INDEX_NONE;
            Lamps.Add(Bounce56);
            if(FParse::Param(FCommandLine::Get(),TEXT("QWarmAudit")))
                UE_LOG(LogTemp,Display,TEXT("QILAN_WARM patch=%s line=%d layer=%d day=%.2f night=%.2f temp=%.0f shadow=1"),
                       PatchName,Bounce56.Circuit,Bounce56.Layer,DayLm*ReturnScale56,Bounce56.Power,TempK);
        };
        if(bSilk)
        {
            // The side of the suspended shade faces the seating group. A cool window
            // key still lights the far side of the furniture and the tall glass doors.
            Reflect56(TEXT("silk"),P+FVector(.182,.118,-.028),FVector(16.206,11.678,1.156),FVector::ForwardVector,
                      67.f,33.f,319.f,.19f,3070.f,87.f,905.f);
        }
        else if(bKeys)
        {
            // Underside of the gallery canopy and a low diffuse return from the
            // stage. Keep the latter off the lacquer's direct specular lobe.
            Reflect56(TEXT("canopy"),FVector(39.705,16.273,-3.541),FVector(39.935,16.557,-6.238),FVector(.243,.970,0.),
                      89.f,41.f,395.f,.236f,3120.f,291.f,291.f);
            Reflect56(TEXT("stage"),FVector(39.535,15.974,-6.971),FVector(39.545,16.065,-5.946),FVector(.970,-.243,0.),
                      65.f,38.f,188.f,.044f,2990.f,33.f,33.f);
        }
        else
        {
            // The inside face of the stone reveal is y=3.1075. Aim from
            // that jamb into the recess, clear of the upper case and contacts.
            Reflect56(TEXT("jamb"),FVector(26.235,3.146,.339),FVector(26.261,3.746,.223),FVector::ForwardVector,
                      28.f,17.f,89.f,.23f,3220.f,4.05f,37.8f);
        }
#include "HangLamp.inl"
    }
}
