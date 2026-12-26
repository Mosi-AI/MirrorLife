// In FQilanRoomLink's public section. KitPart runs before Hands->Add.
    void ArrangeKit(TMap<FString,TArray<FTransform>>& Groups);
    void KitPart(const FString& Key,UStaticMeshComponent* Object,const TSharedPtr<FJsonObject>& Mesh);
    bool LoadKit();
    void KitView();
    void TickKit(float Dt);
