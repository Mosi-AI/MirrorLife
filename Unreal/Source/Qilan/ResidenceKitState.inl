// In FRoomState, after Gear, Ports and Dock. Site owns registered components.
    TWeakObjectPtr<UStaticMeshComponent> KitKeyboard,KitMouse;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> KitCase;
    TMap<FString,UMaterialInterface*> KitSurfaces;
    TWeakObjectPtr<URectLightComponent> KitRim,KitHood,KitService;
    TWeakObjectPtr<class UBoxComponent> KitCover;
    float KitAngle=-1.f;
    bool KitPrepared=false, KitClose=false, KitServiceView=false;
