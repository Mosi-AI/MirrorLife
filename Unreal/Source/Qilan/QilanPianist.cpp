#include "QilanPianist.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"

bool FQilanPianist::Load(AActor* Site,const FTransform& Piano,int32 DurationMs)
{
    static_assert(sizeof(FVertex)==32&&sizeof(FSample)==14);
    if(!IsValid(Site)||!Site->GetRootComponent())return false;
    Anchor=Piano;
    const FString Path=FPaths::ProjectContentDir()/TEXT("QilanData/QixuePianist.bin");
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*Path)||Bytes.Num()<32||Bytes.Num()>32*1024*1024)return false;
    FMemoryReader Reader(Bytes);
    uint32 Magic=0;
    int32 Length=0,Frequency=0,Count=0,Joints=0;
    Reader<<Magic<<Length<<Frequency<<Count<<Joints;
    if(Magic!=0x31505851u||Length!=DurationMs||Frequency!=Rate||Count!=1+DurationMs/(1000/Rate)||Joints!=Bones)return false;
    Motion.SetNumUninitialized(Count*Bones);
    Reader.Serialize(Motion.GetData(),int64(Motion.Num())*sizeof(FSample));
    if(Reader.IsError())return false;
    for(const FSample& Sample:Motion)
    {
        double Norm=0.;
        for(const auto V:Sample.Rotation)Norm+=double(V)*V;
        if(Norm<1.07e9||Norm>1.08e9)return false;
    }
    int32 Triangles=0;
    for(int32 Part=0;Part<3;++Part)
    {
        auto& S=Surface[Part];
        int32 Vertices=0,Indices=0;
        Reader<<Vertices<<Indices;
        if(Reader.IsError()||Vertices<3||Vertices>180000||Indices<3||Indices>1080000||Indices%3)return false;
        const int64 Size=int64(Vertices)*sizeof(FVertex)+int64(Indices)*sizeof(int32);
        if(Reader.TotalSize()-Reader.Tell()<Size)return false;
        S.Vertices.SetNumUninitialized(Vertices);
        S.Indices.SetNumUninitialized(Indices);
        Reader.Serialize(S.Vertices.GetData(),int64(Vertices)*sizeof(FVertex));
        Reader.Serialize(S.Indices.GetData(),int64(Indices)*sizeof(int32));
        if(Reader.IsError())return false;
        for(int32 Index:S.Indices)if(!S.Vertices.IsValidIndex(Index))return false;
        for(const auto& V:S.Vertices)
        {
            for(float Value:V.Pos)if(!FMath::IsFinite(Value)||FMath::Abs(Value)>200.f)return false;
            int32 Sum=0;
            for(int32 K=0;K<4;++K)
            {
                if(V.Bone[K]>=Bones)return false;
                Sum+=V.Weight[K];
            }
            if(Sum!=255)return false;
        }
        Triangles+=Indices/3;
    }
    if(Reader.Tell()!=Reader.TotalSize())return false;
    // The skin samples contain the inverse bind transform. Measure each
    // arm and finger segment near its own vertices, in bind space.
    double Influence[Bones]{};
    for(FVector& Center:SkinCenters)Center=FVector::ZeroVector;
    for(const auto& V:Surface[2].Vertices)
    {
        const FVector P(V.Pos[0],V.Pos[1],V.Pos[2]);
        for(int32 K=0;K<4 && V.Weight[K];++K)
        {
            const int32 J=V.Bone[K];
            SkinCenters[J]+=P*double(V.Weight[K]);
            Influence[J]+=double(V.Weight[K]);
        }
    }
    for(int32 J=0;J<Bones;++J)
        if(Influence[J]>0.)SkinCenters[J]/=Influence[J];
    auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Masters/M_berrypress.M_berrypress"));
    if(!Paint)Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_BerryPress.MI_BerryPress"));
    if(!Paint)return false;
    for(auto& S:Surface)
    {
        auto* Mesh=NewObject<UProceduralMeshComponent>(Site);
        Site->AddInstanceComponent(Mesh);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetupAttachment(Site->GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(true);
        Mesh->SetMaterial(0,Paint);
        Mesh->RegisterComponent();
        S.Component=Mesh;
    }
    Pose(0,true);
    UE_LOG(LogTemp,Display,TEXT("QILAN_QIXUE frames=%d Hz=%d triangles=%d dynamic=%d bytes=%d"),Count,Rate,Triangles,Surface[2].Vertices.Num(),Bytes.Num());
    return true;
}

void FQilanPianist::Show(int32 Millis,bool Visible,bool Close)
{
    if(Visible!=Shown)
    {
        for(auto& S:Surface)if(auto* Mesh=S.Component.Get())Mesh->SetVisibility(Visible);
        LastDraw=-1;
        Shown=Visible;
    }
    if(!Visible)return;
    if(LastDraw>=0&&Millis>=LastDraw&&Millis-LastDraw<(Close?16:125))return;
    Pose(Millis,false);
}
void FQilanPianist::Pose(int32 Millis,bool Initial)
{
    LastDraw=Millis;
    constexpr int32 Period=1000/Rate;
    const int32 Frame=FMath::Clamp(Millis/Period,0,Motion.Num()/Bones-2);
    const double Alpha=FMath::Clamp(double(Millis-Frame*Period)/Period,0.,1.);
    // A short closure, a slower opening and an occasional double blink.
    // Eyelids, globes and lashes share the authored local morph.
    const int32 Phase=Millis%22860;
    double Blink=0.;
    for(const int32 At:{2730,8240,12380,12750,15970,19400})
    {
        const int32 Offset=Phase-At;
        if(Offset< -75||Offset>165)continue;
        const double T=FMath::Clamp(Offset<0?1.+double(Offset)/75.:double(165-Offset)/142.,0.,1.);
        Blink=T*T*(3.-2.*T);
    }
    FTransform Local[Bones];
    for(int32 J=0;J<Bones;++J)
    {
        auto Read=[](const FSample& Sample)
        {
            const auto* Q=Sample.Rotation;
            const auto* T=Sample.Translation;
            return FTransform(FQuat(Q[0],Q[1],Q[2],Q[3]).GetNormalized(),.01*FVector(T[0],T[1],T[2]));
        };
        const FTransform A=Read(Motion[Frame*Bones+J]);
        const FTransform B=Read(Motion[(Frame+1)*Bones+J]);
        Local[J].Blend(A,B,Alpha);
        // Blending baked translations around the piano origin can throw a
        // fingertip far off the keyboard between two valid 50 Hz samples.
        // Keep each segment rigid and interpolate its weighted center.
        // Joints 0 and 1 also drive rigid parts. Keep their exact motion.
        if(J>=2 && Alpha>0. && Alpha<1.)
        {
            const FVector& C=SkinCenters[J];
            const FVector Target=FMath::Lerp(A.TransformPosition(C),B.TransformPosition(C),Alpha);
            Local[J].SetTranslation(Target-Local[J].TransformVectorNoScale(C));
        }
    }
    for(int32 Part=Initial?0:1;Part<3;++Part)
    {
        auto& S=Surface[Part];
        auto* Mesh=S.Component.Get();
        if(!Mesh)continue;
        const bool Rigid=Part<2;
        if(Rigid)Mesh->SetWorldTransform(Local[Part]*Anchor);
        else if(Initial)Mesh->SetWorldTransform(Anchor);
        if(Rigid&&!Initial)continue;
        const int32 Count=S.Vertices.Num();
        if(Initial)
        {
            Points.SetNumUninitialized(Count);
            Normals.SetNumUninitialized(Count);
            UV.SetNumUninitialized(Count);
            Colors.SetNumUninitialized(Count);
        }
        for(int32 I=0;I<Count;++I)
        {
            const auto& V=S.Vertices[I];
            FVector P(V.Pos[0],V.Pos[1],V.Pos[2]);
            if(!Rigid&&V.Reserved&&Blink>0.)
            {
                const int32 Code=V.Reserved;
                P+=Blink*FVector(((Code&31)-16)*.021,(((Code>>5)&31)-16)*.021,((Code>>10)-54)*.029);
            }
            const FVector N=FVector(V.Normal[0],V.Normal[1],V.Normal[2])/32767.;
            if(Initial)
            {
                Colors[I]=FColor(V.Tint[0],V.Tint[1],V.Tint[2],255);
                UV[I]=FVector2D(double(V.Tint[3])/255.,.17);
            }
            if(Rigid){Points[I]=P;Normals[I]=N;continue;}
            FVector Point=FVector::ZeroVector,Normal=FVector::ZeroVector;
            for(int32 K=0;K<4&&V.Weight[K];++K)
            {
                const auto& Bone=Local[V.Bone[K]];
                const double Strength=double(V.Weight[K])/255.;
                Point+=Strength*Bone.TransformPosition(P);
                Normal+=Strength*Bone.TransformVectorNoScale(N);
            }
            Points[I]=Point;
            Normals[I]=Normal.GetSafeNormal();
        }
        if(Initial)
        {
            Mesh->CreateMeshSection(0,Points,S.Indices,Normals,UV,Colors,TArray<FProcMeshTangent>(),false);
            S.Indices.Empty();
            if(Rigid)S.Vertices.Empty();
        }
        else Mesh->UpdateMeshSection(0,Points,Normals,UV,Colors,TArray<FProcMeshTangent>());
    }
}
