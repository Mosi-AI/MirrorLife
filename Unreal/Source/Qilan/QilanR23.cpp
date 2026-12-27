#include "QilanR23.h"

#include "Animation/AnimSequence.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "GroomAsset.h"
#include "GroomCache.h"
#include "GroomComponent.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "UObject/StrongObjectPtr.h"

namespace QixueR23
{
struct FPartSpec
{
    int32 Kind;
    const TCHAR *Label, *Model, *Main, *Intro, *Hair, *FirstHair;
    int32 Slots;
    const TCHAR* Materials[15];
};
struct FLampSpec
{
    bool Spot,Portrait,Shadow;
    FVector Position,Aim;
    float Width,Height,Power,Green,Blue,Radius,Emitter,Specular;
};
#include "QilanR23Cast.inl"
#include "QilanR23Lamps.inl"
constexpr int32 JointCount=UE_ARRAY_COUNT(Bones);
constexpr int32 PieceCount=UE_ARRAY_COUNT(Parts);
static_assert(JointCount==342 && PieceCount==26 && UE_ARRAY_COUNT(Parents)==JointCount);
struct FRot
{
    float X,Y,Z,W;
    FQuat Unit() const {return FQuat(X,Y,Z,W).GetNormalized();}
    bool Valid() const
    {
        const float D=X*X+Y*Y+Z*Z+W*W;
        return D>.999f && D<1.001f;
    }
};
struct FPose
{
    float X,Y,Z;
    FRot Q;
    float A,B,C;
    FTransform Transform() const {return FTransform(Q.Unit(),FVector(X,Y,Z),FVector(A,B,C));}
    bool Valid() const
    {
        return FMath::Abs(X)<400.f&&FMath::Abs(Y)<400.f&&FMath::Abs(Z)<400.f&&Q.Valid()&&
               A>.01f&&A<5.f&&B>.01f&&B<5.f&&C>.01f&&C<5.f;
    }
};
static_assert(sizeof(FRot)==16 && sizeof(FPose)==40);
struct FRead
{
    TArray<int32> Joints,Items;
    FPose Bind[JointCount],Offset[PieceCount];
    TArray<float> Clock;
    TArray<FRot> Rotation;
    TArray<FPose> Accessory;
    int32 End=0;
    bool Load(const FString& File,int32 DurationMs)
    {
        const int64 Length=IFileManager::Get().FileSize(*File);
        if(Length<32||Length>96*1024*1024)return false;
        TArray<uint8> Data;
        if(!FFileHelper::LoadFileToArray(Data,*File)||Data.Num()!=Length)return false;
        FMemoryReader Reader(Data);
        uint32 Magic=0;
        int32 Schema=0,N=0,B=0,P=0,J=0,I=0;
        Reader<<Magic<<Schema<<End<<N<<B<<P<<J<<I;
        // The file contains numeric transforms only. All asset paths, material
        // order and bone names are compiled from the checked original cast.
        if(Magic!=0x30365152u||Schema!=1||End!=DurationMs||End!=190480||N!=11430||
           B!=JointCount||P!=PieceCount||J<1||J>B||I<1||I>P)return false;
        if(Length!=32+4*(I+J)+(B+P)*40+int64(N)*(4+16*J+40*I))return false;
        Joints.SetNumUninitialized(J); Items.SetNumUninitialized(I);
        Reader.Serialize(Joints.GetData(),4*J);
        Reader.Serialize(Items.GetData(),4*I);
        Reader.Serialize(Bind,sizeof(Bind));
        Reader.Serialize(Offset,sizeof(Offset));
        Clock.SetNumUninitialized(N);
        Rotation.SetNumUninitialized(N*J);
        Accessory.SetNumUninitialized(N*I);
        Reader.Serialize(Clock.GetData(),4*N);
        Reader.Serialize(Rotation.GetData(),16*N*J);
        Reader.Serialize(Accessory.GetData(),40*N*I);
        if(Reader.IsError()||Reader.Tell()!=Length)return false;
        for(int32 K=0;K<J;K++)if(Joints[K]<0||Joints[K]>=B||(K>0&&Joints[K]<=Joints[K-1]))return false;
        for(int32 K=0;K<I;K++)if(Items[K]<0||Items[K]>=P||(K>0&&Items[K]<=Items[K-1]))return false;
        for(const FPose& V:Bind)if(!V.Valid())return false;
        for(const FPose& V:Offset)if(!V.Valid())return false;
        for(const FPose& V:Accessory)if(!V.Valid())return false;
        for(const FRot& R:Rotation)if(!R.Valid())return false;
        for(float T:Clock)if(!((T>=0.f&&T<=599.f)||(T<=-1.f&&T>=-241.f)))return false;
        return true;
    }
};
struct FPiece
{
    UMeshComponent* Item=nullptr;
    UPoseableMeshComponent* Rig=nullptr;
    USkeletalMeshComponent* Face=nullptr;
    UGroomComponent* Hair=nullptr;
    UAnimSequence* Clip[2]={};
    UGroomCache* Guides[2]={};
    TArray<int32> Index;
    int32 HandJoint=INDEX_NONE;
    FTransform HandOffset=FTransform::Identity;
    int32 Source=-1;
};
struct FReturn
{
    ULightComponent* Item;
    float Power;
    bool Portrait;
};
static float Scale(const TCHAR* Option)
{
    float V=1.f;
    FParse::Value(FCommandLine::Get(),Option,V);
    return FMath::IsFinite(V)?FMath::Clamp(V,0.f,3.f):1.f;
}
}

struct FR23State
{
    TWeakObjectPtr<AActor> Site;
    FTransform Piano=FTransform::Identity;
    QixueR23::FRead Motion;
    QixueR23::FPiece Pieces[QixueR23::PieceCount];
    TArray<TStrongObjectPtr<UObject>> Pinned;
    TArray<QixueR23::FReturn> Lamps;
    int32 Last=-1;
    bool Shown=false,WasClose=false;
    float Portrait=1.f,Room=1.f;
#if !UE_BUILD_SHIPPING
    int32 ProofPose=-1;
#endif

    template<class T> T* Asset(const TCHAR* Path)
    {
        if(!Path)return nullptr;
        T* Item=LoadObject<T>(nullptr,Path);
        if(Item)Pinned.Emplace(Item);
        else UE_LOG(LogTemp,Warning,TEXT("QILAN_R23 missing asset %s"),Path);
        return Item;
    }
    void Clear()
    {
        for(auto& P:Pieces)if(IsValid(P.Item))P.Item->DestroyComponent();
        for(auto& L:Lamps)if(IsValid(L.Item))L.Item->DestroyComponent();
        Lamps.Reset();
        Pinned.Reset();
    }

    bool Part(int32 Id)
    {
        using namespace QixueR23;
        AActor* Owner=Site.Get();
        const FPartSpec& Spec=Parts[Id];
        FPiece& P=Pieces[Id];
        if(!Spec.Model||Spec.Kind<0||Spec.Kind>3)return false;
        if(Spec.Kind==0)
        {
            USkeletalMesh* Model=Asset<USkeletalMesh>(Spec.Model);
            if(!Model)return false;
            P.Item=P.Rig=NewObject<UPoseableMeshComponent>(Owner);
            P.Rig->SetSkinnedAssetAndUpdate(Model);
            P.Rig->SetForcedLOD(1);
            const auto& Skeleton=Model->GetRefSkeleton();
            P.Index.Init(INDEX_NONE,JointCount);
            int32 Matched=0;
            for(int32 I=0;I<JointCount;++I)
            {
                const int32 B=Skeleton.FindBoneIndex(FName(Bones[I]));
                if(B==INDEX_NONE)continue;
                const int32 Parent=Parents[I]<0?INDEX_NONE:P.Index[Parents[I]];
                if(Skeleton.GetParentIndex(B)!=Parent)return false;
                P.Index[I]=B;
                ++Matched;
            }
            UE_LOG(LogTemp,Display,TEXT("QILAN_R23 joints %s matched=%d skeleton=%d"),Spec.Label,Matched,Skeleton.GetNum());
            if(Matched!=JointCount||P.Index[0]==INDEX_NONE)return false;
        }
        else if(Spec.Kind==1)
        {
            UStaticMesh* Model=Asset<UStaticMesh>(Spec.Model);
            if(!Model)return false;
            auto* Component=NewObject<UStaticMeshComponent>(Owner);
            Component->SetStaticMesh(Model);
            Component->SetForcedLodModel(1);
            P.Item=Component;
        }
        else if(Spec.Kind==2)
        {
            USkeletalMesh* Model=Asset<USkeletalMesh>(Spec.Model);
            P.Clip[0]=Asset<UAnimSequence>(Spec.Main);
            P.Clip[1]=Asset<UAnimSequence>(Spec.Intro);
            if(!Model||!P.Clip[0]||!P.Clip[1])return false;
            P.Item=P.Face=NewObject<USkeletalMeshComponent>(Owner);
            P.Face->SetSkeletalMeshAsset(Model);
            P.Face->SetForcedLOD(1);
            P.Face->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
            P.Face->bEnableUpdateRateOptimizations=false;
        }
        else
        {
            UGroomAsset* Model=Asset<UGroomAsset>(Spec.Model);
            if(!Model)return false;
            if(Spec.Hair)
            {
                P.Guides[0]=Asset<UGroomCache>(Spec.Hair);
                P.Guides[1]=Asset<UGroomCache>(Spec.FirstHair);
                if(!P.Guides[0]||!P.Guides[1])return false;
            }
            P.Item=P.Hair=NewObject<UGroomComponent>(Owner);
            P.Hair->SetGroomAsset(Model,nullptr,false);
            P.Hair->SetForcedLOD(0);
            if(P.Guides[1])P.Hair->SetGroomCache(P.Guides[1]);
            P.Hair->SetManualTick(true);
        }
        Owner->AddInstanceComponent(P.Item);
        P.Item->SetMobility(EComponentMobility::Movable);
        P.Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P.Item->SetGenerateOverlapEvents(false);
        P.Item->SetCanEverAffectNavigation(false);
        P.Item->SetCastShadow(true);
        P.Item->SetLightingChannels(true,true,false);
        P.Item->SetBoundsScale(2.f);
        P.Item->SetVisibility(false);
        P.Item->SetWorldTransform(Motion.Offset[Id].Transform()*Piano,false,nullptr,ETeleportType::TeleportPhysics);
        for(int32 Slot=0;Slot<Spec.Slots;++Slot)
        {
            if(!Spec.Materials[Slot])continue;
            auto* Mat=Asset<UMaterialInterface>(Spec.Materials[Slot]);
            if(!Mat)return false;
            P.Item->SetMaterial(Slot,Mat);
        }
        P.Item->RegisterComponent();
        if(P.Face)
        {
            P.Face->SetAnimationMode(EAnimationMode::AnimationSingleNode);
            P.Face->SetAnimation(P.Clip[1]);
            P.Face->SetPlayRate(0.f);
            P.Face->SetComponentTickEnabled(false);
        }
        if(P.Rig)
        {
            P.Rig->SetComponentTickEnabled(false);
            for(int32 J=0;J<JointCount;++J)
            {
                const int32 K=P.Index[J];
                if(K==INDEX_NONE)continue;
                if(!P.Rig->BoneSpaceTransforms.IsValidIndex(K))return false;
                P.Rig->BoneSpaceTransforms[K]=Motion.Bind[J].Transform();
            }
        }
        return true;
    }

    void Light(const QixueR23::FLampSpec& S)
    {
        AActor* Owner=Site.Get();
        ULocalLightComponent* L=nullptr;
        if(S.Spot)
        {
            auto* Beam=NewObject<USpotLightComponent>(Owner);
            Beam->SetUseInverseSquaredFalloff(true);
            Beam->SetIntensityUnits(ELightUnits::Candelas);
            Beam->SetOuterConeAngle(S.Height);
            Beam->SetInnerConeAngle(S.Width);
            Beam->SetSourceRadius(S.Emitter);
            L=Beam;
        }
        else
        {
            auto* Rect=NewObject<URectLightComponent>(Owner);
            Rect->SetSourceWidth(S.Width);
            Rect->SetSourceHeight(S.Height);
            L=Rect;
        }
        Owner->AddInstanceComponent(L);
        L->SetMobility(EComponentMobility::Movable);
        const FVector Direction=Piano.TransformVectorNoScale(S.Aim-S.Position);
        L->SetWorldLocationAndRotation(Piano.TransformPosition(S.Position),Direction.Rotation());
        L->SetCastShadows(S.Shadow);
        L->SetAttenuationRadius(S.Radius);
        L->SetLightingChannels(!S.Portrait,S.Portrait,false);
        if(S.Spot||S.Portrait)
        {
            L->SetAffectTranslucentLighting(false);
            L->SetIndirectLightingIntensity(0.f);
            L->SetVolumetricScatteringIntensity(0.f);
            L->SetSpecularScale(S.Specular);
        }
        L->SetLightColor(FLinearColor(1.f,S.Green,S.Blue));
        L->SetIntensity(0.f);
        L->RegisterComponent();
        Lamps.Add(QixueR23::FReturn{L,S.Power*(S.Portrait?Portrait:Room),S.Portrait});
    }
    // Evaluate the very same local pose as the body, after its joint slerps.
    // The two hand bones have a uniform 0.96 scale. Keep it for all child
    // translations, then remove it from the anchor. The original accessories
    // already carry their authored scale. Work in piano space until placement.
    FTransform HandAnchor(int32 Joint) const
    {
        const auto& Body=Pieces[0];
        FTransform Anchor=Body.Rig->BoneSpaceTransforms[Body.Index[Joint]];
        for(int32 J=QixueR23::Parents[Joint];J>=0;J=QixueR23::Parents[J])
            Anchor=Anchor*Body.Rig->BoneSpaceTransforms[Body.Index[J]];
        Anchor=Anchor*Motion.Offset[0].Transform();
        Anchor.SetScale3D(FVector::OneVector);
        return Anchor;
    }

    void BindHandProps()
    {
        // Part() has initialized all 342 body joints from the first sample.
        // Cache the offset once, before the first Draw, even on a late join.
        struct FMount { int32 Piece,Joint; };
        static constexpr FMount Mounts[] = {
            {10,257}, // Qixue | Bracelet -> lowerarm_twist_02_r
            {14,65}, // Nail_l_0 -> thumb_03_l
            {15,105}, // Nail_l_1 -> index_03_l
            {16,83}, // Nail_l_2 -> middle_03_l
            {17,44}, // Nail_l_3 -> ring_03_l
            {18,22}, // Nail_l_4 -> pinky_03_l
            {21,196}, // Nail_r_0 -> thumb_03_r
            {22,236}, // Nail_r_1 -> index_03_r
            {23,214}, // Nail_r_2 -> middle_03_r
            {24,175}, // Nail_r_3 -> ring_03_r
            {25,153}, // Nail_r_4 -> pinky_03_r
        };
        for(const auto& Mount:Mounts)
        {
            auto& P=Pieces[Mount.Piece];
            P.HandJoint=Mount.Joint;
            P.HandOffset=Motion.Offset[Mount.Piece].Transform().GetRelativeTransform(HandAnchor(Mount.Joint));
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_R23 bound hand props=%d"),int32(UE_ARRAY_COUNT(Mounts)));
    }

    void Draw(int32 Millis)
    {
        using namespace QixueR23;
        int32 Playhead=FMath::Clamp(Millis,0,Motion.End);
#if !UE_BUILD_SHIPPING
        // Optional controlled portraits for a local comparison. The score and
        // keyboard always keep their own clocks. Never use these for key tests.
        if(ProofPose>=0)Playhead=ProofPose;
#endif
        const double Frame=double(Playhead)*.06;
        const int32 A=FMath::Clamp(FMath::FloorToInt(Frame),0,Motion.Clock.Num()-2);
        const int32 B=A+1;
        // 190480 ms is not a whole number of 60 Hz samples. Sample the short
        // final interval explicitly to meet the first pose at the loop point.
        const double Fraction=FMath::Clamp((Frame-A)/(B+1==Motion.Clock.Num()?Motion.End*.06-A:1.),0.,1.);
        const float T0=Motion.Clock[A],T1=Motion.Clock[B];
        const float Phase=((T0<0)==(T1<0))?float(T0+(T1-T0)*Fraction):(Fraction<.5?T0:T1);
        const int32 Which=Phase<0.f?1:0;
        const float Time=(Which?(-Phase-1.f):Phase)/60.f;
        const ETeleportType Move=Last<0||Millis<Last||Millis-Last>160?ETeleportType::TeleportPhysics:ETeleportType::None;
        const int32 Count=Motion.Items.Num();
        for(int32 I=0;I<Count;++I)
        {
            if(Pieces[Motion.Items[I]].HandJoint!=INDEX_NONE)continue;
            UMeshComponent* Item=Pieces[Motion.Items[I]].Item;
            if(!Item)continue;
            FTransform Local;
            Local.Blend(Motion.Accessory[A*Count+I].Transform(),Motion.Accessory[B*Count+I].Transform(),Fraction);
            Item->SetWorldTransform(Local*Piano,false,nullptr,Move);
        }
        for(auto& P:Pieces)
        {
            if(!P.Item)continue;
            if(P.Rig)
            {
                const int32 N=Motion.Joints.Num();
                for(int32 I=0;I<N;++I)
                {
                    const int32 K=P.Index[Motion.Joints[I]];
                    if(K==INDEX_NONE)continue;
                    const FQuat X=Motion.Rotation[A*N+I].Unit();
                    const FQuat Y=Motion.Rotation[B*N+I].Unit();
                    P.Rig->BoneSpaceTransforms[K].SetRotation(FQuat::Slerp(X,Y,Fraction));
                }
                P.Rig->RefreshBoneTransforms();
            }
            if(P.Face)
            {
                if(P.Source!=Which)
                {
                    P.Face->SetAnimation(P.Clip[Which]);
                    P.Face->SetPlayRate(0.f);
                }
                P.Face->SetPosition(Time,false);
                P.Face->TickAnimation(0.f,false);
                P.Face->RefreshBoneTransforms();
                P.Face->UpdateComponentToWorld();
                P.Face->MarkRenderDynamicDataDirty();
            }
            if(P.Hair&&P.Guides[Which])
            {
                if(P.Source!=Which)P.Hair->SetGroomCache(P.Guides[Which]);
                // The two Keys caches already use a zero-time origin.
                P.Hair->TickAtThisTime(Time,true,false,false);
            }
            P.Source=Which;
        }
        // The mesh pivots are far from the hands. Never interpolate the
        // eleven world-space pivots independently of the body.
        for(const auto& P:Pieces)
        {
            if(P.HandJoint==INDEX_NONE)continue;
            const FTransform Local=P.HandOffset*HandAnchor(P.HandJoint);
            P.Item->SetWorldTransform(Local*Piano,false,nullptr,Move);
        }
        Last=Millis;
    }
};

TSharedPtr<FQilanR23> FQilanR23::TryLoad(AActor* Site,const FTransform& Piano,int32 DurationMs)
{
    const TCHAR* Cmd=FCommandLine::Get();
    if(!IsValid(Site))return {};
    const FString File=FPaths::ProjectContentDir()/TEXT("QilanData/QixueR23.bin");
    if(!IFileManager::Get().FileExists(*File))return {};
    const double Start=FPlatformTime::Seconds();
    TSharedPtr<FQilanR23> Actor=MakeShared<FQilanR23>();
    Actor->State=MakeShared<FR23State>();
    auto& S=*Actor->State;
    S.Piano=Piano;
    S.Site=Site;
    if(!S.Motion.Load(File,DurationMs))
    {
        UE_LOG(LogTemp,Warning,TEXT("QILAN_R23 invalid motion. Skipping this cast."));
        return {};
    }
    // The original residence has HairStrands, RigLogic, ACL and ControlRig.
    // Its frozen manifest predates the MetaHumanCharacter content mount.
    const auto EnsureContent=[](const TCHAR* Root,const TCHAR* Folder)
    {
        if(FPackageName::MountPointExists(Root))return true;
        const FString Content=FPaths::EnginePluginsDir()/Folder;
        const bool Ready=FPackageName::RegisterMountPoint(Root,Content).IsValid()&&FPackageName::MountPointExists(Root);
        UE_LOG(LogTemp,Display,TEXT("QILAN_R23 added root=%s ready=%d"),Root,int32(Ready));
        return Ready;
    };
    if(!EnsureContent(TEXT("/MetaHumanCharacter/"),TEXT("MetaHuman/MetaHumanCharacter/Content/"))||
       !EnsureContent(TEXT("/ACLPlugin/"),TEXT("Animation/ACLPlugin/Content/"))||
       !EnsureContent(TEXT("/ControlRig/"),TEXT("Animation/ControlRig/Content/")))
    {
        UE_LOG(LogTemp,Warning,TEXT("QILAN_R23 unable to mount character content"));
        return {};
    }
    for(int32 I=0;I<QixueR23::PieceCount;++I)
    {
        if(!S.Part(I))
        {
            UE_LOG(LogTemp,Warning,TEXT("QILAN_R23 rejected %s. Skipping this cast."),QixueR23::Parts[I].Label);
            S.Clear();
            return {};
        }
    }
    int32 Active=0;
    for(const auto& P:S.Pieces)if(P.Item)++Active;
    if(Active!=QixueR23::PieceCount){S.Clear();return {};}
    S.BindHandProps();
    S.Portrait=QixueR23::Scale(TEXT("QR23Face="));
    S.Room=QixueR23::Scale(TEXT("QR23Room="));
#if !UE_BUILD_SHIPPING
    if(FParse::Param(Cmd,TEXT("Unattended"))&&FParse::Param(Cmd,TEXT("RenderOffscreen"))&&
       FCString::Strifind(Cmd,TEXT("QShots="))&&!FCString::Strifind(Cmd,TEXT("URL="))&&
       FParse::Value(Cmd,TEXT("QR23PoseMs="),S.ProofPose))
    {
        S.ProofPose=FMath::Clamp(S.ProofPose,0,S.Motion.End);
        UE_LOG(LogTemp,Display,TEXT("QILAN_R23 local portrait ms=%d"),S.ProofPose);
    }
#endif
    for(const auto& Lamp:QixueR23::Lamps)
        if((Lamp.Portrait?S.Portrait:S.Room)>0.f)S.Light(Lamp);
    UE_LOG(LogTemp,Display,TEXT("QILAN_R23 ready parts=%d bones=%d frames=%d lights=%d face=%.3f room=%.3f elapsed=%.3f"),
           Active,QixueR23::JointCount,S.Motion.Clock.Num(),S.Lamps.Num(),S.Portrait,S.Room,FPlatformTime::Seconds()-Start);
    return Actor;
}

void FQilanR23::Show(int32 Millis,bool Visible,bool Close)
{
    auto& S=*State;
    if(!S.Site.IsValid())return;
    const bool Change=S.Shown!=Visible||S.WasClose!=Close;
    if(Visible&&(Change||S.Last<0||Millis<S.Last||Millis-S.Last>=(Close?16:125)))
        S.Draw(Millis);
    if(Change)
    {
        if(Visible!=S.Shown)
            for(auto& P:S.Pieces)if(P.Item)P.Item->SetVisibility(Visible);
        // The keyboard remains lit during manual play. Portrait lights are
        // restricted to channel 1 and never follow the camera around the villa.
        for(auto& L:S.Lamps)L.Item->SetIntensity(Close&&(!L.Portrait||Visible)?L.Power:0.f);
        S.Shown=Visible;
        S.WasClose=Close;
        if(!Visible)S.Last=-1;
        UE_LOG(LogTemp,Display,TEXT("QILAN_R23 show=%d near=%d ms=%d"),int32(Visible),int32(Close),Millis);
    }
}
