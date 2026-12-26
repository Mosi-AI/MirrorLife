// Only the cuff and the anatomical grip are rigid. The jersey terminates
// outside the seated field of view and does not create a second rigid body.
#include "QilanRallyArm.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInterface.h"

struct FQilanRallyGrip
{
    using V=QRally::V;
    using Path=QRally::SleevePath;
    TWeakObjectPtr<UStaticMeshComponent> Palm;
    TWeakObjectPtr<UProceduralMeshComponent> Jacket;
    static constexpr int32 Columns=40, Stride=Columns+1, Rows=Path::Stations, Count=Stride*Rows;
    TArray<FVector> Vertices,Normals;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> Tangents;
    TArray<FLinearColor> Tints;
    TArray<int32> Indices;
    bool FreeSide=false;
    bool Shown=false;
    bool Ready=false;
    bool Drew=false;
    V SavedBelow{},SavedPos{},SavedAxis{},SavedFace{};

    bool Pair()
    {
        UStaticMeshComponent* H=Palm.Get();
        if(!H||!H->GetOwner())return false;
        const int32 Slot=H->GetMaterialIndex(FName(TEXT("RallyDrape")));
        UMaterialInterface* Skin=Slot==INDEX_NONE?nullptr:H->GetMaterial(Slot);
        if(!Skin)return false;
        H->SetVisibility(false);
        H->SetGenerateOverlapEvents(false);
        H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        H->SetCanEverAffectNavigation(false);
        // Mirrors see the court, never a partial first-person silhouette.
        H->SetVisibleInRayTracing(false);
        AActor* Parent=H->GetOwner();
        auto* P=NewObject<UProceduralMeshComponent>(Parent);
        Parent->AddInstanceComponent(P);
        P->SetupAttachment(Parent->GetRootComponent());
        P->SetMobility(EComponentMobility::Movable);
        P->SetGenerateOverlapEvents(false);
        P->SetCanEverAffectNavigation(false);
        P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P->SetAffectDistanceFieldLighting(false);
        P->SetAffectDynamicIndirectLighting(false);
        P->SetVisibleInRayTracing(false);
        P->SetVisibility(false);
        P->SetMaterial(0,Skin);
        P->RegisterComponent();
        P->SetWorldTransform(FTransform(FRotator::ZeroRotator,QTennis::Site({})));
        Jacket=P;
        Vertices.SetNumUninitialized(Count);Normals.SetNumUninitialized(Count);
        UV.SetNumUninitialized(Count);Tangents.SetNum(Count);
        Tints.Init(FLinearColor::White,Count);
        Indices.Reserve(6*Columns*(Rows-1));
        for(int32 I=1;I<Rows;++I)
            for(int32 J=1;J<=Columns;++J)
            {
                const int32 K=I*Stride+J;
                Indices.Add(K-Stride-1);Indices.Add(K);Indices.Add(K-Stride);
                Indices.Add(K-Stride-1);Indices.Add(K-1);Indices.Add(K);
            }
        Ready=true;
        return true;
    }
    void Show(bool On)
    {
        if(Shown==On)return;
        if(Palm.IsValid())Palm->SetVisibility(On);
        if(Jacket.IsValid())Jacket->SetVisibility(On);
        Shown=On;
    }
    static V Fall(const FRotator& View,double WidthDegrees)
    {
        const auto Forward=QTennis::Vector(View.Vector());
        const auto Vertical=QTennis::Vector(FRotationMatrix(View).GetUnitAxis(EAxis::Z));
        return Path::bottom(Forward,Vertical,std::tan(WidthDegrees*.00872664625997)*.5625);
    }

    bool Changed(const QRally::Pose& Bat,V Below)const
    {
        return !Drew || (Bat.p-SavedPos).sq()>1.e-14 || (Bat.normal-SavedFace).sq()>1.e-13 ||
               (Bat.handle-SavedAxis).sq()>1.e-13 || (Below-SavedBelow).sq()>1.e-13;
    }
    static bool Framed(const QRally::Pose& Bat,V Below,bool Service=false)
    {
        // No cropped anatomy in free-look. Keep the ordinary spectator bat
        // while the upper seam could be visible from a downward inspection.
        const Path S(Bat,Below,Service);
        Path::Band Ring[Rows];S.bands(Ring);
        const auto& Last=Ring[Rows-4];
        const double Width=FMath::Max(Last.rx,Last.ry)*Last.width;
        const double D=Last.d.dot(Below);
        return (Last.p-QRally::Seat).dot(Below)>Width*std::sqrt(FMath::Max(0.,1.-D*D))+.008;
    }
    void Draw(const QRally::Pose& Bat,V Below,bool On)
    {
        auto* P=Jacket.Get();
        if(!Ready||!P||!Palm.IsValid()||!On){Show(false);return;}
        if(!Changed(Bat,Below)){Show(true);return;}
        QTennis::Place(Palm.Get(),Bat.p,Bat.handle,Bat.normal);
        const Path S(Bat,Below,FreeSide);
        Path::Band Ring[Rows];S.bands(Ring);
        constexpr double Angle=6.2831853071795864769/Columns;
        for(int32 I=0;I<Rows;++I)
        {
            const auto& B=Ring[I];
            for(int32 J=0;J<=Columns;++J)
            {
                const double T=Angle*J;
                const int32 K=I*Stride+J;
                Vertices[K]=QTennis::Axis(Path::vertex(B,std::cos(T),std::sin(T),T))*100.;
                UV[K]=FVector2D(double(J)/Columns,B.h*4.15);
            }
        }
        for(int32 I=0;I<Rows;++I)
            for(int32 J=0;J<=Columns;++J)
            {
                const int32 K=I*Stride+J;
                const FVector Tangent=(Vertices[I*Stride+(J+1)%Columns]-Vertices[I*Stride+(J+Columns-1)%Columns]).GetSafeNormal();
                const FVector Rise=Vertices[I+1<Rows?K+Stride:K]-Vertices[I>0?K-Stride:K];
                Normals[K]=FVector::CrossProduct(Tangent,Rise).GetSafeNormal();
                Tangents[K]=FProcMeshTangent(Tangent,false);
            }
        if(Drew)P->UpdateMeshSection_LinearColor(0,Vertices,Normals,UV,Tints,Tangents,false);
        else P->CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,UV,Tints,Tangents,false,false);
        SavedPos=Bat.p;SavedFace=Bat.normal;SavedAxis=Bat.handle;SavedBelow=Below;
        Drew=true;Show(true);
    }
};

