// Included only by AQilanPawn::BuildLight, after the original fixture is bound.
// The right-hand pier is the wiring datum. It keeps its own unmodified optic.
if(Spot && !Always && !LocalOptic && Screen<0 && Zone==TEXT("Garden") &&
   FixtureRole==TEXT("ambient") && P.Equals(FVector(24.630,-.146,2.137),.002))
{
    FString WashSetting56;
    // The normal gate has one evening luminaire. The old entrance is kept
    // just for direct, matched-camera comparisons. Zero is unpowered hardware.
    if(!FParse::Value(FCommandLine::Get(),TEXT("QGateWash56="),WashSetting56))WashSetting56=TEXT("14");
    if(!FParse::Param(FCommandLine::Get(),TEXT("QGateClassic56")))
    {
        WashSetting56.RemoveFromEnd(TEXT("lm"),ESearchCase::IgnoreCase);
        const int32 WashLm56=WashSetting56==TEXT("22")?22:WashSetting56==TEXT("14")?14:
                             WashSetting56==TEXT("0")?0:-1;
        const FFixture Feed56=Lamps.Last();
        if(WashLm56<0)
        {
            UE_LOG(LogTemp,Warning,TEXT("QILAN_GATE56 invalid setting, expected 0, 14 or 22 lm"));
        }
        else if(Feed56.Light.Get()!=L || Feed56.Circuit!=7 || Feed56.Layer!=6 ||
                Feed56.LampSlot>=0 || Feed56.OpticSlot>=0 || Feed56.GTSlot>=0 ||
                Feed56.bMatchRibbon || Feed56.bDesk || Feed56.IsFill)
        {
            UE_LOG(LogTemp,Error,TEXT("QILAN_GATE56 original Garden 7/6 feed unavailable"));
        }
        else
        {
            const FVector GateCM56(2531.8,-11.,201.4);
            const FVector AimCM56(2531.8,10.4,140.);
            auto* Alloy56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_LampAurum.MI_LampAurum"));
            auto* Seal56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_OilBlackWire.MI_OilBlackWire"));
            auto* Opal56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_RailWhite.MI_RailWhite"));
            // Only the new fitting gets these two satin finishes. All three
            // donors are ordinary surface/base materials with no light output.
            auto Satin56=[&](FLinearColor Tint56, float Rough56, float Metal56)
            {
                auto* Surface56=Alloy56?UMaterialInstanceDynamic::Create(Alloy56,Site):nullptr;
                if(Surface56)
                {
                    Surface56->SetVectorParameterValue(TEXT("Pigment"),Tint56);
                    Surface56->SetScalarParameterValue(TEXT("Finish"),Rough56);
                    Surface56->SetScalarParameterValue(TEXT("Metal"),Metal56);
                    Surface56->SetScalarParameterValue(TEXT("NormalStrength"),.215f);
                    Surface56->SetScalarParameterValue(TEXT("Weathering"),.024f);
                }
                return Surface56;
            };
            auto* Copper56=Satin56(FLinearColor(.354f,.160f,.079f,1.f),.397f,.892f);
            auto* Edge56=Satin56(FLinearColor(.513f,.309f,.143f,1.f),.335f,.914f);
            auto* Head56=Component<UProceduralMeshComponent>(Site);
            Head56->SetRelativeLocation(GateCM56);
            Head56->bUseComplexAsSimpleCollision=false;
            Head56->bUseAsyncCooking=false;
            Head56->SetCanEverAffectNavigation(false);
            Head56->SetCollisionObjectType(ECC_WorldStatic);
            Head56->SetCollisionResponseToAllChannels(ECR_Block);
            Head56->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            int32 HullCount56=0;
            if(!RL56GateLampBody(Head56,Copper56,Edge56,Seal56,Opal56,HullCount56))
            {
                Head56->DestroyComponent();
                UE_LOG(LogTemp,Error,TEXT("QILAN_GATE56 missing fixture surface or invalid geometry"));
            }
            else
            {
                Head56->SetCastShadow(true);
                Head56->ComponentTags.Add(FName(TEXT("GateLightBody56")));
                Head56->RegisterComponent();
                if(WashLm56>0)
                {
                    auto* Lens56=Component<URectLightComponent>(Site);
                    Lens56->bAllowMegaLights=false;
                    Lens56->SetRelativeLocation(GateCM56);
                    Lens56->SetRelativeRotation(FRotationMatrix::MakeFromXY((AimCM56-GateCM56).GetSafeNormal(),
                                                                          FVector::ForwardVector).Rotator());
                    Lens56->SetSourceWidth(34.4f);
                    Lens56->SetSourceHeight(1.f);
                    Lens56->SetBarnDoorAngle(26.f);
                    Lens56->SetBarnDoorLength(3.1f);
                    Lens56->SetAttenuationRadius(112.f);
                    Lens56->SetUseTemperature(true);
                    Lens56->SetTemperature(2810.f);
                    Lens56->SetIntensityUnits(ELightUnits::Lumens);
                    Lens56->SetCastShadows(true);
                    Lens56->SetShadowBias(.26f);
                    Lens56->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
                    Lens56->SetAffectTranslucentLighting(false);
                    Lens56->SetVolumetricScatteringIntensity(0.f);
                    Lens56->SetIndirectLightingIntensity(0.f);
                    Lens56->SetSpecularScale(.58f);
                    Lens56->SetIntensity(0.f);
                    Lens56->SetVisibility(false);
                    Lens56->ComponentTags.Add(FName(TEXT("GateWash56")));
                    Lens56->RegisterComponent();
                    // A single parallel driver on the existing switched line.
                    // Use the normal lighting meter, including the evening fade.
                    FFixture GateDriver56=Feed56;
                    GateDriver56.Light=Lens56;
                    GateDriver56.Role=FName(TEXT("gateWash56"));
                    GateDriver56.Constant=false;
                    GateDriver56.Shadow=true;
                    GateDriver56.AdaptedGain=1.f;
                    GateDriver56.Kelvin=2810.f;
                    GateDriver56.Warmth=0.f;
                    GateDriver56.Power=float(WashLm56);
                    Lamps.Add(GateDriver56);
                }
                UE_LOG(LogTemp,Display,TEXT("QILAN_GATE56 line=%d layer=%d lm=%d temp=2810 mode=evening emitters=%d sections=%d hulls=%d"),
                    Feed56.Circuit,Feed56.Layer,WashLm56,WashLm56>0?1:0,Head56->GetNumSections(),HullCount56);
            }
        }
    }
}
