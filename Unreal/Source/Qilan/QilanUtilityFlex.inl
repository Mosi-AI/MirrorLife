// Only the moving part of a lead needs a dynamic mesh. At rest the two
// authored contact poses retain their transport, tangents and full resolution.
struct FQilanGrid::FFlex
{
    TArray<FVector> Plugged,Parked,Curve,Vertices,Normal;
    TArray<FVector2D> UV;
    TArray<int32> Faces;
    TArray<FProcMeshTangent> Tangents;
    TArray<FLinearColor> Color;
    TWeakObjectPtr<UPrimitiveComponent> A,B;
    TWeakObjectPtr<UProceduralMeshComponent> Sleeve;
    double Radius=0.;
    QPin::Envelope Body;
    TArray<QPin::Hull> Fixed;
    TWeakObjectPtr<UBoxComponent> Contact[3];
    double LastPose=-1.;
    int32 Control=-1;
    bool Read(const TSharedPtr<FJsonObject>& Def)
    {
        auto Points=[&](const TCHAR* Name,TArray<FVector>& V)
        {
            for(const auto& Node:Def->GetArrayField(Name))
            {
                const auto& P=Node->AsArray();
                if(P.Num()!=3)return false;
                V.Add(FVector(P[0]->AsNumber(),P[1]->AsNumber(),P[2]->AsNumber())*100.);
            }
            return V.Num()>=6&&V.Num()<=256;
        };
        Radius=Def->GetNumberField(TEXT("radius"))*100.;
        if(Radius<.05||Radius>1.1||!Points(TEXT("a"),Plugged)||!Points(TEXT("b"),Parked))return false;
        return Plugged.Num()==Parked.Num()&&Plugged.Last().Equals(Parked.Last(),.05);
    }
    bool Bind(AActor* Site,const TArray<FPiece>& CablePieces)
    {
        for(const auto& P:CablePieces)
        {
            if(P.Terminal.Key!=CablePieces[Control].Terminal.Key)continue;
            if(P.Role==EPart::In)A=P.Mesh;
            if(P.Role==EPart::Out)B=P.Mesh;
        }
        if(!Site||!A.IsValid()||!B.IsValid())return false;
        auto* C=NewObject<UProceduralMeshComponent>(Site);
        Site->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Movable);
        C->SetupAttachment(Site->GetRootComponent());
        C->SetRelativeLocation(Plugged[0]);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(true);
        C->SetVisibleInRayTracing(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetAffectDynamicIndirectLighting(false);
        C->SetAffectDistanceFieldLighting(false);
        C->SetMaterial(0,A->GetMaterial(0));
        C->SetVisibility(false);C->RegisterComponent();
        Sleeve=C;
        // A dropped rigid prop can rest on the moulding in either detent.
        // Deliberately ignore pointer / camera traces and other kinematics.
        for(int32 I=0;I<3;++I)
        {
            const auto& H=Body.Parts[I];
            auto* HitBox=NewObject<UBoxComponent>(Site);
            Site->AddInstanceComponent(HitBox);
            HitBox->SetMobility(EComponentMobility::Movable);
            HitBox->SetupAttachment(Site->GetRootComponent());
            HitBox->SetRelativeLocation(FVector(H.At.X,H.At.Y,H.At.Z)*.1);
            HitBox->InitBoxExtent(FVector(H.Half.X,H.Half.Y,H.Half.Z)*.1);
            HitBox->SetCanEverAffectNavigation(false);
            HitBox->SetGenerateOverlapEvents(false);
            HitBox->SetVisibility(false);HitBox->SetHiddenInGame(true);
            HitBox->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
            HitBox->SetCollisionObjectType(ECC_WorldDynamic);
            HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
            HitBox->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
            HitBox->RegisterComponent();
            Contact[I]=HitBox;
        }
        return true;
    }
    void Apply(const FPiece& P)
    {
        auto* C=Sleeve.Get();
        if(!C||!A.IsValid()||!B.IsValid())return;
        const double V=P.State;
        if(V==LastPose)return;
        LastPose=V;
        const FVector Offset=P.Move*P.Slide+P.Axis*P.Lift;
        for(int32 I=0;I<3;++I)
            if(auto* Bx=Contact[I].Get())
            {
                const auto& At=Body.Parts[I].At;
                Bx->SetWorldLocation(FVector(At.X,At.Y,At.Z)*.1+Offset,false,nullptr,ETeleportType::None);
            }
        const bool Stretch=V>0.&&V<1.;
        if(A->IsVisible()!=(V<=0.))A->SetVisibility(V<=0.);
        if(B->IsVisible()!=(V>=1.))B->SetVisibility(V>=1.);
        if(!Stretch)
        {
            if(C->IsVisible())C->SetVisibility(false);
            return;
        }
        // Match the ferrule exactly on the way out, translate, then insert.
        // Flexure falls off with arclength. The appliance end stays fixed.
        const double Travel=P.Slide;
        const int32 Jack=P.Terminal.Slot;
        const double Slack=Jack==QSupply::PDock?14.:Jack==QSupply::PEspresso?12.5:
            (Jack==QSupply::PRice||Jack==QSupply::PAir)?11.:18.;
        // Mirrored cabinets turn the loose saddle as they change lanes.
        const bool Mirror=Jack==QSupply::PCold||Jack==QSupply::PWine||Jack==QSupply::PDish||
            Jack==QSupply::PDesk||Jack==QSupply::PJade;
        Curve.SetNumUninitialized(Plugged.Num());
        QPin::BendLead(Plugged.GetData(),Parked.GetData(),Curve.GetData(),Plugged.Num(),
            P.Home.GetLocation(),P.Axis,Radius,Travel,P.Lift,Mirror,Slack);
        double Length=0.;
        constexpr int32 Sides=10;
        const int32 Count=Curve.Num()*(Sides+1);
        Vertices.Reset(Count);Normal.Reset(Count);Tangents.Reset(Count);UV.Reset(Count);
        const bool Init=Faces.IsEmpty();
        FVector Side=FVector::ZeroVector;
        for(int32 I=0;I<Curve.Num();++I)
        {
            if(I)Length+=FVector::Dist(Curve[I],Curve[I-1]);
            const FVector T=(Curve[FMath::Min(I+1,Curve.Num()-1)]-Curve[FMath::Max(0,I-1)]).GetSafeNormal();
            if(!I)Side=FVector::CrossProduct(T,FMath::Abs(T.Z)<.87?FVector::UpVector:FVector::RightVector);
            Side=FVector::VectorPlaneProject(Side,T).GetSafeNormal();
            const FVector Up=FVector::CrossProduct(T,Side);
            for(int32 J=0;J<=Sides;++J)
            {
                const double Angle=6.283185307179586*J/Sides;
                const FVector N=Side*FMath::Cos(Angle)+Up*FMath::Sin(Angle);
                const int32 K=Vertices.Add(Curve[I]+N*Radius);
                Normal.Add(N);
                Tangents.Emplace(FVector::CrossProduct(T,N),false);
                UV.Emplace(Angle*Radius/8.5,-Length/8.5);
                if(Init&&I&&J)
                {
                    const int32 H=K-(Sides+1);
                    Faces.Add(H-1);Faces.Add(K-1);Faces.Add(K);
                    Faces.Add(H-1);Faces.Add(K);Faces.Add(H);
                }
            }
        }
        if(Init)C->CreateMeshSection_LinearColor(0,Vertices,Faces,Normal,UV,Color,Tangents,false,false);
        else C->UpdateMeshSection_LinearColor(0,Vertices,Normal,UV,Color,Tangents,false);
        if(!C->IsVisible())C->SetVisibility(true);
    }
};
