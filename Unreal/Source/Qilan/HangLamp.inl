// Salon lamp hanging from the cedar soffit at the outside arm. Do not add
// its electrical load until the four actual surfaces have been registered.
if(bSilk && ReturnScale56>0.f && ReadGain56(TEXT("QWarmShade="))>0.f)
{
    const FVector CentreCM56(1753.5,1190.5,257.);
    // The underside of the cedar, excluding its bevel, is 327.1+.05-1.35.
    const double Drop56=325.8-CentreCM56.Z;
    const float Level56=FMath::Min(2.25f,ReturnScale56*ReadGain56(TEXT("QWarmShade=")));
    UMaterialInterface* Silk56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_LampSalonSilk.MI_LampSalonSilk"));
    UMaterialInterface* Frost56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_LampSalonFrost.MI_LampSalonFrost"));
    UMaterialInterface* Collar56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_LampAurum.MI_LampAurum"));
    UMaterialInterface* Braid56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_OilBlackWire.MI_OilBlackWire"));
    auto* SilkMID56=Silk56?UMaterialInstanceDynamic::Create(Silk56,Site):nullptr;
    auto* FrostMID56=Frost56?UMaterialInstanceDynamic::Create(Frost56,Site):nullptr;
    auto* RimMID56=Collar56?UMaterialInstanceDynamic::Create(Collar56,Site):nullptr;
    if(RimMID56)
    {
        // A satin brass housing from the matching lounge family. The exposed
        // terrace metal has corrosion and water maps that do not belong here.
        RimMID56->SetVectorParameterValue(TEXT("Pigment"),FLinearColor(.463f,.274f,.138f,1.f));
        RimMID56->SetScalarParameterValue(TEXT("Finish"),.382f);
        RimMID56->SetScalarParameterValue(TEXT("Metal"),.881f);
        RimMID56->SetScalarParameterValue(TEXT("NormalStrength"),.246f);
        RimMID56->SetScalarParameterValue(TEXT("Weathering"),.015f);
    }
    if(SilkMID56)
    {
        // M_shade compares an emitter in metres to AbsoluteWorldPosition.
        // The internal light sits inside this diffuser, never at the donor
        // position. This controls transmission, not the room's photometry.
        const FVector Bulb56=CentreCM56*.01-FVector(0.,0.,.014);
        SilkMID56->SetVectorParameterValue(TEXT("EmitterMetres"),
            FLinearColor(float(Bulb56.X),float(Bulb56.Y),float(Bulb56.Z),1.f));
        SilkMID56->SetScalarParameterValue(TEXT("LightRadius"),.166f);
        SilkMID56->SetScalarParameterValue(TEXT("NormalStrength"),.197f);
    }
    auto* Lantern56=Component<UProceduralMeshComponent>(Site);
    Lantern56->SetRelativeLocation(CentreCM56);
    Lantern56->bUseComplexAsSimpleCollision=false;
    Lantern56->bUseAsyncCooking=false;
    Lantern56->SetCanEverAffectNavigation(false);
    if(RL56BuildShade(Lantern56,SilkMID56,FrostMID56,RimMID56,Braid56,Drop56))
    {
        // A physical support plus a rounded convex shell leave no invisible
        // square corners to hit when a free prop brushes past the shade.
        auto Ring56=[](TArray<FVector>& Hull,double Z,double R)
        {
            for(int32 N=0;N<24;++N)
            {
                const double Rad=2.*UE_DOUBLE_PI*double(N)/24.;
                Hull.Emplace(R*FMath::Cos(Rad),R*FMath::Sin(Rad),Z);
            }
        };
        TArray<FVector> Body56,Neck56,Wire56,Mount56;
        Ring56(Body56,-11.52,18.60);
        Ring56(Body56,-9.30,21.40);
        Ring56(Body56,-4.57,24.40);
        Ring56(Body56,-0.92,24.70);
        Ring56(Body56,2.60,23.20);
        Ring56(Body56,6.00,19.90);
        Ring56(Body56,8.47,15.20);
        Ring56(Body56,10.08,10.40);
        Ring56(Body56,11.29,5.00);
        Ring56(Body56,11.52,2.40);
        Ring56(Neck56,11.52,2.40);
        Ring56(Neck56,11.70,1.65);
        Ring56(Neck56,12.10,1.50);
        Ring56(Neck56,13.05,1.20);
        Ring56(Neck56,14.17,.60);
        Ring56(Neck56,14.80,.24);
        Ring56(Wire56,14.71,.18);
        Ring56(Wire56,Drop56-3.05,.18);
        Ring56(Mount56,Drop56-3.24,1.06);
        Ring56(Mount56,Drop56-2.06,5.22);
        Ring56(Mount56,Drop56,5.22);
        Lantern56->SetCollisionObjectType(ECC_WorldStatic);
        Lantern56->SetCollisionResponseToAllChannels(ECR_Block);
        Lantern56->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        const TArray<TArray<FVector>> Hulls56={Body56,Neck56,Wire56,Mount56};
        Lantern56->SetCollisionConvexMeshes(Hulls56);
        Lantern56->SetCastShadow(true);
        Lantern56->ComponentTags.Add(FName(TEXT("SalonPendant56")));
        Lantern56->RegisterComponent();
        if(FParse::Param(FCommandLine::Get(),TEXT("QWarmAudit")))
        {
            FLinearColor Internal56;
            float Radius56=0.f;
            const bool bCenter56=SilkMID56->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("EmitterMetres")),Internal56);
            const bool bRadius56=SilkMID56->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("LightRadius")),Radius56);
            const FVector Target56=CentreCM56*.01-FVector(0.,0.,.014);
            if(!bCenter56 || !bRadius56 || !FVector(Internal56.R,Internal56.G,Internal56.B).Equals(Target56,.0001)
                || !FMath::IsNearlyEqual(Radius56,.166f,.0001f))
            {
                UE_LOG(LogTemp,Error,TEXT("RL_SHADE56 internal source mismatch"));
            }
            else
            {
                UE_LOG(LogTemp,Display,TEXT("RL_SHADE56 bulb=%.4f,%.4f,%.4f radius=%.4f folds=116 rim=%s"),
                    Internal56.R,Internal56.G,Internal56.B,Radius56,*Collar56->GetName());
            }
        }
        auto RegisterLens56=[&](UMaterialInstanceDynamic* Material56,const TCHAR* Label56,float Transmission56)
        {
            FDisplayMaterial& ShadeSkin56=Skins.AddDefaulted_GetRef();
            ShadeSkin56.Item=Material56;
            ShadeSkin56.Name=Label56;
            ShadeSkin56.Luminous=true;
            ShadeSkin56.Transfer=false;
            ShadeSkin56.Windy=false;
            ShadeSkin56.Zone=ParentLamp.Zone;
            ShadeSkin56.Mode=FName(TEXT("always"));
            ShadeSkin56.Circuit=ParentLamp.Circuit;
            ShadeSkin56.Layer=ParentLamp.Layer;
            // Colour temperature correction relative to the 2720 K donor lamp.
            Material56->SetVectorParameterValue(TEXT("LampSpectrum"),FLinearColor(.97f,1.061f,1.248f,1.f)*(Transmission56*Level56));
            Material56->SetScalarParameterValue(TEXT("Dimmer"),0.f);
        };
        RegisterLens56(SilkMID56,TEXT("LampReadingSilk"),.483f);
        RegisterLens56(FrostMID56,TEXT("LampReadingFrost"),.81f);
        auto* Pool56=Component<URectLightComponent>(Site);
        Pool56->bAllowMegaLights=false;
        Pool56->SetRelativeLocation(CentreCM56-FVector(0.,0.,11.85));
        Pool56->SetRelativeRotation(FRotationMatrix::MakeFromXY(-FVector::UpVector,FVector::ForwardVector).Rotator());
        Pool56->SetSourceWidth(22.80f);
        Pool56->SetSourceHeight(22.80f);
        Pool56->SetBarnDoorAngle(82.f);
        Pool56->SetBarnDoorLength(1.35f);
        Pool56->SetAttenuationRadius(305.f);
        Pool56->SetIntensityUnits(ELightUnits::Lumens);
        Pool56->SetUseTemperature(true);
        Pool56->SetTemperature(3040.f);
        Pool56->SetCastShadows(true);
        Pool56->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
        Pool56->SetAffectTranslucentLighting(false);
        Pool56->SetVolumetricScatteringIntensity(.028f);
        Pool56->SetIndirectLightingIntensity(.61f);
        Pool56->SetSpecularScale(.287f);
        Pool56->SetIntensity(0.f);
        Pool56->SetVisibility(false);
        Pool56->RegisterComponent();
        FFixture Reading56=ParentLamp;
        Reading56.Light=Pool56;
        Reading56.Role=FName(TEXT("readingPendant56"));
        Reading56.Kelvin=3040.f;
        Reading56.Warmth=102.f;
        Reading56.Shadow=true;
        Reading56.IsFill=false;
        Reading56.Power=193.f*Level56;
        Reading56.AdaptedGain=814.f/193.f;
        Reading56.LampSlot=INDEX_NONE;
        Lamps.Add(Reading56);
        if(FParse::Param(FCommandLine::Get(),TEXT("QWarmAudit")))
            UE_LOG(LogTemp,Display,TEXT("QILAN_WARM patch=lantern line=%d layer=%d day=%.2f night=%.2f temp=3040 shadow=1 rise=%.2f sections=%d hulls=%d"),
                Reading56.Circuit,Reading56.Layer,814.f*Level56,Reading56.Power,Drop56,Lantern56->GetNumSections(),Hulls56.Num());
    }
    else
    {
        Lantern56->DestroyComponent();
        UE_LOG(LogTemp,Error,TEXT("QILAN_WARM_MISSING salon shade or materials"));
    }
}
