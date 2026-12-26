// Three rolled, surface-mounted bronze reading lights on the media console.
// All dimensions in cm. Local X is towards the edge, Y is along the cabinet.
#pragma once
static bool ML56RailBody(UProceduralMeshComponent* Mesh,UMaterialInterface* Metal,
    UMaterialInterface* Window,double Width,const FVector& Beam)
{
    if(!Mesh || !Metal || !Window || Width<2.0 || Beam.Z<=0.)return false;
    const FVector Left=FVector::RightVector;
    const FVector Along(Beam.Z,0.,-Beam.X);
    const FVector At(0.,0.,.20);
    const double Half=Width*.5;
    const double Lip=Width>4.? .35 : .31;
    const FVector Profile[]={
        {-.36,0.,0.},{-.36,0.,.036},At-Along*.14,
        At-Along*.067,At+Along*.067,At+Along*.14,
        {.247,0.,Lip-.015},{.30,0.,Lip},{.347,0.,Lip-.025},
        {.36,0.,.236},{.36,0.,.053},{.325,0.,0.}
    };
    using V3=FVector;
    TArray<V3> Hull;
    constexpr int32 N=UE_ARRAY_COUNT(Profile);
    for(const V3& A:Profile){Hull.Add(A+Left*Half);Hull.Add(A-Left*Half);}
    TArray<TArray<V3>> Collision;
    Collision.Add(MoveTemp(Hull));
    for(int Side=0;Side<2;++Side)
    {
        TArray<V3> Points,Normals;
        TArray<int32> Faces;
        TArray<FVector2D> UV;
        TArray<FProcMeshTangent> Tan;
        const TArray<FLinearColor> Colors;
        auto Tri=[&](const V3& A,const V3& B,const V3& C,const V3& Normal,const V3& U)
        {
            const V3 W=V3::CrossProduct(Normal,U);
            const int32 I=Points.Num();
            const bool Swap=V3::DotProduct(V3::CrossProduct(B-A,C-A),Normal)>0.;
            for(const V3& V:{A,B,C})
            {
                Points.Add(V);Normals.Add(Normal);Tan.Emplace(U,false);
                UV.Emplace(V3::DotProduct(V,U)*.05,V3::DotProduct(V,W)*.05);
            }
            Faces.Add(I);Faces.Add(I+(Swap?2:1));Faces.Add(I+(Swap?1:2));
        };
        for(int32 K=0;K<N;++K)
        {
            const V3 A=Profile[K],B=Profile[(K+1)%N];
            const V3 Normal=V3::CrossProduct(B-A,Left).GetSafeNormal();
            const V3 V=Left*Half;
            if((K==3)==(Side==1))
            {
                Tri(A-V,A+V,B+V,Normal,Left);
                Tri(B+V,B-V,A-V,Normal,Left);
            }
            if(Side==0)
            {
                const V3 Center(.124,0.,.115);
                Tri(Center+V,A+V,B+V,Left,V3::ForwardVector);
                Tri(Center-V,A-V,B-V,-Left,V3::ForwardVector);
            }
        }
        Mesh->SetMaterial(Side,Side?Window:Metal);
        Mesh->CreateMeshSection_LinearColor(Side,Points,Faces,Normals,UV,Colors,Tan,false,false);
    }
    Mesh->SetCollisionConvexMeshes(Collision);
    return Mesh->GetNumSections()==2;
}
