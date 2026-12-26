// A lip of stone extends 4.8 cm beyond the amp fronts. Individual lenses
// graze their own inscription. The media screen remains on its own breaker.
if(Panel && Always && Zone==TEXT("Ktv") && FixtureRole==TEXT("shelf") && Screen<0 && FMath::IsNearlyEqual(Power,122.f,.01f) &&
   P.Equals(FVector(7.884,6.71933,-5.482),.003))
{
    float Gain56=1.f;
    if(FParse::Value(FCommandLine::Get(),TEXT("QBadgeBar56="),Gain56))
        Gain56=FMath::IsFinite(Gain56)?FMath::Clamp(Gain56,0.f,6.f):0.f;
    const FFixture Branch56=Lamps.Last();
    if(Branch56.Light.Get()!=L || Branch56.Circuit!=10 || Branch56.Layer!=2 ||
       Branch56.Device>=0 || Branch56.LampSlot>=0 || Branch56.OpticSlot>=0 ||
       Branch56.GTSlot>=0 || Branch56.IsFill)
    {
        UE_LOG(LogTemp,Warning,TEXT("ML56_RACK invalid branch line=%d layer=%d"),Branch56.Circuit,Branch56.Layer);
    }
    else if(Gain56>0.f)
    {
        auto* Alloy56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_LampAurum.MI_LampAurum"));
        auto* Window56=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_RailWhite.MI_RailWhite"));
        auto* Bronze56=Alloy56?UMaterialInstanceDynamic::Create(Alloy56,Site):nullptr;
        if(Bronze56)
        {
            Bronze56->SetVectorParameterValue(TEXT("Pigment"),FLinearColor(.103f,.061f,.031f));
            Bronze56->SetScalarParameterValue(TEXT("Metal"),.742f);
            Bronze56->SetScalarParameterValue(TEXT("Finish"),.394f);
            Bronze56->SetScalarParameterValue(TEXT("NormalStrength"),.115f);
        }
        for(int32 K56=0;K56<3;++K56)
        {
            const bool Mid56=K56==2;
            const double PlaceY56=K56==0?586.418:K56==1?427.018:505.012;
            const FVector Base56(Mid56?556.41:556.25,PlaceY56,-652.25);
            const FVector Aperture56=Base56+FVector(0.,0.,.20);
            const FVector Badge56(Mid56?555.304:552.806,PlaceY56,Mid56?-648.40:-649.17);
            const FVector Direction56=(Badge56-Aperture56).GetSafeNormal();
            const float Span56=Mid56?2.7f:5.4f;
            auto* Case56=Component<UProceduralMeshComponent>(Site);
            Case56->SetRelativeLocation(Base56);
            Case56->bUseComplexAsSimpleCollision=false;
            Case56->bUseAsyncCooking=false;
            Case56->SetCanEverAffectNavigation(false);
            Case56->SetCollisionObjectType(ECC_WorldStatic);
            Case56->SetCollisionResponseToAllChannels(ECR_Block);
            Case56->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            if(!ML56RailBody(Case56,Bronze56,Window56,Span56+.12f,Direction56))
            {
                Case56->DestroyComponent();
                UE_LOG(LogTemp,Warning,TEXT("ML56_RACK no body %d"),K56);
                continue;
            }
            Case56->SetCastShadow(true);
            Case56->ComponentTags.Add(FName(TEXT("KtvReadingStrip")));
            Case56->RegisterComponent();
            auto* Edge56=Component<URectLightComponent>(Site);
            Edge56->bAllowMegaLights=false;
            Edge56->SetRelativeLocation(Aperture56+Direction56*.038);
            Edge56->SetRelativeRotation(FRotationMatrix::MakeFromXY(Direction56,FVector::RightVector).Rotator());
            Edge56->SetSourceWidth(Span56);
            Edge56->SetSourceHeight(.10f);
            Edge56->SetAttenuationRadius(Mid56?6.5f:8.f);
            Edge56->SetBarnDoorLength(.22f);
            Edge56->SetBarnDoorAngle(68.f);
            Edge56->SetUseTemperature(true);
            Edge56->SetTemperature(2920.f);
            Edge56->SetIntensityUnits(ELightUnits::Lumens);
            Edge56->SetIntensity(0.f);
            Edge56->SetCastShadows(true);
            Edge56->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
            Edge56->SetAffectTranslucentLighting(false);
            Edge56->SetShadowBias(.13f);
            Edge56->SetVolumetricScatteringIntensity(0.f);
            Edge56->SetIndirectLightingIntensity(0.f);
            Edge56->SetSpecularScale(.27f);
            Edge56->SetVisibility(false);
            Edge56->RegisterComponent();
            FFixture Supply56=Branch56;
            Supply56.Role=FName(TEXT("badgeBar56"));
            Supply56.Power=(Mid56?.22f:.10f)*Gain56;
            Supply56.Light=Edge56;Supply56.Constant=true;Supply56.Shadow=true;
            Supply56.AdaptedGain=1.f;Supply56.Kelvin=2920.f;Supply56.Warmth=0.f;
            Lamps.Add(Supply56);
            UE_LOG(LogTemp,Display,TEXT("ML56_RACK k=%d line=%d layer=%d lm=%.4f base=%s axis=%s"),
                K56,Supply56.Circuit,Supply56.Layer,Supply56.Power,*Base56.ToString(),*Direction56.ToString());
        }
#include "ML56Console.inl"
    }
}
