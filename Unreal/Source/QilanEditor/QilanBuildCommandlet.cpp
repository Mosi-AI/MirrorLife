#include "QilanBuildCommandlet.h"
#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Misc/Crc.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogResidenceImport, Log, All);

UQilanBuildCommandlet::UQilanBuildCommandlet()
{
    IsEditor = true;
    IsClient = false;
    IsServer = false;
    LogToConsole = true;
    ShowErrorCount = true;
}

namespace QImport
{
    struct FSourceVertex
    {
        float X,Y,Z,NX,NY,NZ,U,V;
    };
    static_assert(sizeof(FSourceVertex)==32);
    using FDoc = TSharedPtr<FJsonObject>;
    using FEntry = TSharedPtr<FJsonValue>;

    static bool Commit(UStaticMesh* Asset, const FString& File)
    {
        FAssetCompilingManager::Get().FinishAllCompilation();
        if (Asset->GetNumLODs()==0 || Asset->GetNumTriangles(0)==0)
        {
            UE_LOG(LogResidenceImport,Error,TEXT("Empty mesh: %s"),*Asset->GetName());
            return false;
        }
        UPackage* Package = Asset->GetOutermost();
        Package->MarkPackageDirty();
        FSavePackageArgs Options;
        Options.TopLevelFlags = RF_Public | RF_Standalone;
        Options.SaveFlags = SAVE_NoError;
        return UPackage::SavePackage(Package, Asset, *File, Options);
    }

    static bool ImportAir(const FString& Directory,const FString& Cache)
    {
        // These two inputs are linear fields. The turbulence volume must
        // filter in z and wrap in all three axes, even across 3D mip levels.
        for (int32 I=0;I<2;++I)
        {
            const bool Volume=I==0;
            const int32 Size=Volume?128:2048;
            const int32 Depth=Volume?Size:1;
            const FString Key=Volume?TEXT("Entrainment"):TEXT("Moisture");
            const FString Name=TEXT("T_")+Key;
            const FString PackageName=TEXT("/Game/Qilan/Weather/")+Name;
            const FString File=FPackageName::LongPackageNameToFilename(PackageName,FPackageName::GetAssetPackageExtension());
            const FString Signature=Cache/(Name+TEXT(".txt"));
            TArray<uint8> Values;
            if(!FFileHelper::LoadFileToArray(Values,*(Directory/(Key+TEXT(".field")))) ||
                Values.Num()!=4*Size*Size*Depth)
            {
                UE_LOG(LogResidenceImport,Error,TEXT("Invalid atmosphere field %s"),*Key);
                return false;
            }
            const FString Stamp=FString::Printf(TEXT("air03:%08x"),FCrc::MemCrc32(Values.GetData(),Values.Num()));
            FString Old;
            if(FPaths::FileExists(File) && FFileHelper::LoadFileToString(Old,*Signature) && Old==Stamp)continue;
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true);
            UPackage* Package=CreatePackage(*PackageName);
            Package->FullyLoad();
            UTexture* Asset=Volume?
                static_cast<UTexture*>(NewObject<UVolumeTexture>(Package,*Name,RF_Public|RF_Standalone)):
                static_cast<UTexture*>(NewObject<UTexture2D>(Package,*Name,RF_Public|RF_Standalone));
            Asset->PreEditChange(nullptr);
            Asset->CompressionSettings=TC_VectorDisplacementmap;
            Asset->SRGB=false;
            Asset->NeverStream=true;
            Asset->MipGenSettings=TMGS_SimpleAverage;
            Asset->Filter=TF_Trilinear;
            Asset->Source.Init(Size,Size,Depth,1,TSF_BGRA8,Values.GetData());
            Asset->PostEditChange();
            FAssetRegistryModule::AssetCreated(Asset);
            FAssetCompilingManager::Get().FinishAllCompilation();
            Package->MarkPackageDirty();
            FSavePackageArgs Options;
            Options.TopLevelFlags=RF_Public | RF_Standalone;
            if(!UPackage::SavePackage(Package,Asset,*File,Options) ||
                !FFileHelper::SaveStringToFile(Stamp,*Signature,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
            UE_LOG(LogResidenceImport,Display,TEXT("QILAN_CLOUD_VOLUME %s %dx%dx%d"),*Key,Size,Size,Depth);
        }
        UE_LOG(LogResidenceImport,Display,TEXT("QILAN_AIR_READY"));
        return true;
    }

    static bool Import(const FDoc& Row,FArchive& Binary,FArchive* Contact,const FString& Cache,bool Force,bool bPreview)
    {
        const FString Name = TEXT("SM_") + Row->GetStringField(TEXT("name"));
        const FString PackageName = (bPreview?TEXT("/Game/MirrorLifeDev/Imports/"):TEXT("/Game/Qilan/Meshes/")) + Name;
        const FString File = FPackageName::LongPackageNameToFilename(PackageName,FPackageName::GetAssetPackageExtension());
        if(bPreview && FPaths::FileExists(File))
        {
            UE_LOG(LogResidenceImport,Error,TEXT("An imported asset already exists at %s. Move it in the Content Browser before reimporting."),*PackageName);
            return false;
        }
        const FString StampFile = Cache / (Name+TEXT(".txt"));
        const bool Rigid=Row->HasField(TEXT("robotLink")) && Row->GetBoolField(TEXT("robotLink"));
        bool bNanite=false;
        Row->TryGetBoolField(TEXT("nanite"),bNanite);
        const int32 NaniteGrid = Row->HasField(TEXT("nanitePrecision")) ? Row->GetIntegerField(TEXT("nanitePrecision")) : 5;
        const FString Prefix = bNanite ? (NaniteGrid==5 ? FString(TEXT("virtual03:")) : FString::Printf(TEXT("virtual04p%d:"),NaniteGrid)) : FString(TEXT("mesh06:"));
        bool KeepRootGeometry=false;
        Row->TryGetBoolField(TEXT("keepRootGeometry"),KeepRootGeometry);
        const FString Stamp = (bNanite&&KeepRootGeometry?FString(TEXT("resident01:")):FString())+
            Prefix+Row->GetStringField(TEXT("revision"));
        FString Prev;
        if (!Force && FPaths::FileExists(File) && FFileHelper::LoadFileToString(Prev,*StampFile) && Prev==Stamp) return true;
        UPackage* Pkg = CreatePackage(*PackageName);
        Pkg->FullyLoad();
        UStaticMesh* Asset = NewObject<UStaticMesh>(Pkg,*Name,RF_Public|RF_Standalone);
        if (bNanite)
        {
            FMeshNaniteSettings& N=Asset->GetNaniteSettings();
            N.bEnabled=true;
            N.bExplicitTangents=true;
            // Wall returns and recessed cabinets are visible on the first
            // frame of a camera cut. A coarse root can bridge an alcove.
            if(KeepRootGeometry)N.TargetMinimumResidencyInKB=MAX_uint32;
            N.PositionPrecision=NaniteGrid;
            N.NormalPrecision=11;
            N.TangentPrecision=10;
            N.FallbackTarget=ENaniteFallbackTarget::PercentTriangles;
            N.FallbackPercentTriangles=Rigid?.30f:1.f;
            N.FallbackRelativeError=Rigid?.20f:0.f;
        }
        Asset->InitResources();
        Asset->SetLightingGuid();
        FStaticMeshSourceModel& Model = Asset->AddSourceModel();
        Model.BuildSettings.bRecomputeNormals=false;
        Model.BuildSettings.bRecomputeTangents=false;
        Model.BuildSettings.bUseMikkTSpace=true;
        Model.BuildSettings.bRemoveDegenerates=true;
        Model.BuildSettings.bUseFullPrecisionUVs=true;
        Model.BuildSettings.bUseHighPrecisionTangentBasis=true;
        Model.BuildSettings.bGenerateLightmapUVs=false;
        Model.BuildSettings.bBuildReversedIndexBuffer=false;
        Asset->SetLightMapCoordinateIndex(0);
        FMeshDescription MD;
        FStaticMeshAttributes Attr(MD);
        Attr.Register();
        auto Positions=Attr.GetVertexPositions();
        auto Normals=Attr.GetVertexInstanceNormals();
        auto UVs=Attr.GetVertexInstanceUVs();
        auto Colors=Attr.GetVertexInstanceColors();
        auto Slots=Attr.GetPolygonGroupMaterialSlotNames();
        const TArray<FEntry>& Parts=Row->GetArrayField(TEXT("parts"));
        const bool bLightmap=Parts.ContainsByPredicate([](const FEntry& Part){return Part->AsObject()->HasField(TEXT("contact"));});
        const bool bStalks=Row->HasField(TEXT("blades")) && Row->GetBoolField(TEXT("blades"));
        if(bStalks && (bLightmap || Rigid))return false;
        // Robotic links have a per-vertex auxiliary stream even without a contact chart.
        UVs.SetNumChannels(bStalks?4:((Rigid || bLightmap)?2:1));
        int32 VertCount=0,FaceCount=0;
        for(const FEntry& Value:Parts)
        {
            const FDoc& Part=Value->AsObject();
            VertCount+=Part->GetIntegerField(TEXT("verts"));
            FaceCount+=Part->GetIntegerField(TEXT("faces"));
        }
        MD.ReserveNewVertices(VertCount);
        MD.ReserveNewVertexInstances(3*FaceCount);
        MD.ReserveNewEdges(2*FaceCount);
        MD.ReserveNewTriangles(FaceCount);
        MD.ReserveNewPolygons(FaceCount);
        MD.ReserveNewPolygonGroups(Parts.Num());
        // Preserve the painted microfinish of split static sections.
        const FString BatchName=Row->HasField(TEXT("castSeed")) ? TEXT("SM_")+Row->GetStringField(TEXT("castSeed")) : Name;
        for(const FEntry& Value:Parts)
        {
            const FDoc& Part=Value->AsObject();
            const int32 NV=Part->GetIntegerField(TEXT("verts"));
            const int32 NT=Part->GetIntegerField(TEXT("faces"));
            const int64 Start=static_cast<int64>(Part->GetNumberField(TEXT("offset")));
            if(NV<=0 || NT<=0 || NT>MAX_int32/3 || Start<0 || Start>Binary.TotalSize()-32LL*NV-12LL*NT) return false;
            Binary.Seek(Start);
            TArray<FSourceVertex> V;
            TArray<uint32> I;
            V.SetNumUninitialized(NV); I.SetNumUninitialized(NT*3);
            Binary.Serialize(V.GetData(),32LL*NV);
            Binary.Serialize(I.GetData(),12LL*NT);
            if(Binary.IsError()) return false;
            TArray<FVector2f> Atlas;
            if(Rigid){
                // The first coordinates are in body-fixed mm. Preserve signed
                // depth and the material classifier exactly, including negatives.
                if(Binary.Tell()+8LL*NV>Binary.TotalSize())return false;
                Atlas.SetNumUninitialized(NV);
                Binary.Serialize(Atlas.GetData(),8LL*NV);
                if(Binary.IsError())return false;
            }
            else if(Part->HasField(TEXT("contact")))
            {
                const int64 Offset=static_cast<int64>(Part->GetNumberField(TEXT("contact")));
                if(!Contact || Offset<0 || Offset>Contact->TotalSize()-24LL*NT)return false;
                Atlas.SetNumUninitialized(3*NT);
                Contact->Seek(Offset);
                Contact->Serialize(Atlas.GetData(),24LL*NT);
                if(Contact->IsError())return false;
            }
            if(bStalks)
            {
                if(NV%5!=0 || NT!=(NV/5)*3)return false;
                for(int32 Base=0;Base<NV;Base+=5)
                {
                    // Two root, two elbow and one apex. Never infer roots on a
                    // generic imported foliage section from vertex proximity.
                    if(V[Base].V>.08f || V[Base+1].V>.08f || V[Base+2].V<.20f || V[Base+3].V<.20f || V[Base+4].V<.45f)return false;
                    for(int32 Index=0;Index<9;++Index)
                        if(int32(I[(Base/5)*9+Index]/5)!=Base/5)return false;
                }
            }
            const FString Key=Part->GetStringField(TEXT("mat"));
            const float BatchSeed=(1.f+float(GetTypeHash(BatchName+TEXT("|")+Key)%253))/255.f;
            const TArray<FEntry>* Cuts=nullptr;
            TArray<uint16> Block;
            if(Part->TryGetArrayField(TEXT("cuts"),Cuts) && Cuts)
            {
                Block.Init(MAX_uint16,NV);
                for(const auto& Entry:*Cuts)
                {
                    const auto& Interval=Entry->AsArray();
                    if(Interval.Num()!=3)return false;
                    const int32 StartVertex=Interval[0]->AsNumber(), EndVertex=Interval[1]->AsNumber(), Lot=Interval[2]->AsNumber();
                    if(StartVertex<0 || StartVertex>=EndVertex || EndVertex>NV || Lot<0 || Lot>=65024)return false;
                    for(int32 Corner=StartVertex;Corner<EndVertex;++Corner)
                    {
                        if(Block[Corner]!=MAX_uint16)return false;
                        Block[Corner]=uint16(Lot);
                    }
                }
            }
            const TArray<FEntry>* Socket=nullptr;
            const bool Bend=Part->TryGetArrayField(TEXT("socket"),Socket);
            FVector3f Root=FVector3f::ZeroVector;
            float Reach=0,Tip=0,Ratio=0;
            if(Bend)
            {
                if(!Socket || Socket->Num()!=6)return false;
                auto Reading=[Socket](int32 K){return float((*Socket)[K]->AsNumber());};
                Root=FVector3f(Reading(0),Reading(1),Reading(2));
                Reach=Reading(3);Tip=Reading(4);Ratio=Reading(5);
                if(Reach<.01f || Tip<0.f || Tip>3.f)return false;
            }
            const FString MatName=TEXT("MI_")+Key;
            const FString Path=TEXT("/Game/Qilan/Materials/")+MatName+TEXT(".")+MatName;
            UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,*Path);
            if(!Mat)
            {
                UE_LOG(LogResidenceImport,Error,TEXT("Missing material %s for %s"),*Key,*Name);
                return false;
            }
            const FName Slot(*Key);
            Asset->GetStaticMaterials().Add(FStaticMaterial(Mat,Slot,Slot));
            const FPolygonGroupID Group=MD.CreatePolygonGroup();
            Slots[Group]=Slot;
            TArray<FVertexID> VIDs;
            VIDs.Reserve(NV);
            for(const FSourceVertex& Src:V)
            {
                const FVertexID ID=MD.CreateVertex();
                VIDs.Add(ID);
                Positions[ID]=FVector3f(Src.X,Src.Y,Src.Z)*100.0f;
            }
            // The input cross product points outwards. Unreal uses clockwise faces.
            for(int32 Tri=0; Tri<NT; ++Tri)
            {
                const uint32 A=I[Tri*3],B=I[Tri*3+1],C=I[Tri*3+2];
                if(A>=uint32(NV) || B>=uint32(NV) || C>=uint32(NV)) return false;
                if(A==B || A==C || B==C) continue;
                const uint32 Order[]={A,C,B};
                const FVector3f PA=Positions[VIDs[A]];
                const FVector3f PN=FVector3f::CrossProduct(Positions[VIDs[B]]-PA,Positions[VIDs[C]]-PA);
                if(PN.SizeSquared()<1.e-10f) continue;
                TArray<FVertexInstanceID,TInlineAllocator<3>> Corners;
                for(uint32 Index:Order)
                {
                    const FSourceVertex& S=V[Index];
                    const FVertexInstanceID VI=MD.CreateVertexInstance(VIDs[Index]);
                    FVector3f N(S.NX,S.NY,S.NZ);
                    if(!N.Normalize()) N=PN.GetSafeNormal(1.e-14f);
                    Normals[VI]=N;
                    UVs.Set(VI,0,FVector2f(S.U,S.V));
                    if(bStalks)
                    {
                        const int32 StartOfBlade=int32(Index/5)*5;
                        const FVector3f Heel=(Positions[VIDs[StartOfBlade]]+Positions[VIDs[StartOfBlade+1]])*.5f;
                        const FVector3f Knuckle=(Positions[VIDs[StartOfBlade+2]]+Positions[VIDs[StartOfBlade+3]])*.5f;
                        UVs.Set(VI,1,FVector2f(Heel.X,Heel.Y));
                        UVs.Set(VI,2,FVector2f(Knuckle.X,Knuckle.Y));
                        UVs.Set(VI,3,FVector2f(Heel.Z,Knuckle.Z));
                    }
                    bool bCovered=false;
                    float LocalVisibility=1.f;
                    if(Rigid)UVs.Set(VI,1,Atlas[Index]);
                    else if(bLightmap)
                    {
                        const int32 Point=Index==A?0:Index==B?1:2;
                        const FVector2f U=Atlas.Num()?Atlas[3*Tri+Point]:FVector2f::ZeroVector;
                        // Planar charts use positive UVs. At uncharted corners of curved
                        // receivers the contact baker stores -hemispherical visibility.
                        if (U.X<0.f) LocalVisibility=FMath::Clamp(-U.X,.01f,1.f);
                        UVs.Set(VI,1,U.X<0.f ? FVector2f::ZeroVector : U);
                        bCovered=U.X>0 && U.Y>0;
                    }
                    float BendWeight=1.f;
                    if(Bend)
                    {
                        const FVector3f Offset=FVector3f(S.X,S.Y,S.Z)-Root;
                        const float Arm=FMath::Sqrt(FMath::Square(FMath::Max(0.f,Offset.Z))+
                            Ratio*Ratio*(Offset.X*Offset.X+Offset.Y*Offset.Y));
                        float T=FMath::Clamp((Arm-.012f)/Reach,0.f,1.f);
                        if(Offset.Z<-.04f || Arm>Reach*1.85f)T=0.f;
                        BendWeight=Tip*T*T*(1.56f-.56f*T)/3.f;
                    }
                    // The two free channels carry a stable individual cut code on stone.
                    // Vegetation retains the precomputed root weight, cloth has its own vertex factory.
                    float FinishSeed=BatchSeed;
                    if(!Block.IsEmpty() && Block[Index]!=MAX_uint16)
                    {
                        BendWeight=float(Block[Index]>>8)/255.f;
                        FinishSeed=float(Block[Index]&255)/255.f;
                    }
                    // Turf never uses the Red socket coefficient reserved for vase stems.
                    // Mark apices explicitly so a very short end is still a real segment.
                    if(bStalks)BendWeight=(Index%5)==4?1.f:0.f;
                    Colors[VI]=FVector4f(BendWeight,FinishSeed,LocalVisibility,bCovered?0.f:1.f);
                    Corners.Add(VI);
                }
                MD.CreateTriangle(Group,Corners);
            }
        }
        // Mikk supplies per-corner tangent vectors, including mirrored islands. On tiny
        // poles and unwrapped end caps the UV derivatives can be singular. Only repair
        // invalid frames and remove any residual component along the authored normal.
        FStaticMeshOperations::ComputeMikktTangents(MD,true);
        auto Tangents=Attr.GetVertexInstanceTangents();
        auto Signs=Attr.GetVertexInstanceBinormalSigns();
        int32 Repaired=0;
        for(FVertexInstanceID Corner:MD.VertexInstances().GetElementIDs())
        {
            const FVector3f N=Normals[Corner];
            if(N.ContainsNaN() || N.SizeSquared()<0.9f)return false;
            FVector3f T=Tangents[Corner];
            T-=N*FVector3f::DotProduct(T,N);
            if(T.ContainsNaN() || !T.Normalize(1.e-7f))
            {
                const FVector3f Axis=FMath::Abs(N.Z)<.886f ? FVector3f(0,0,1) : FVector3f(0,1,0);
                T=FVector3f::CrossProduct(Axis,N).GetSafeNormal();
                ++Repaired;
            }
            Tangents[Corner]=T;
            Signs[Corner]=Signs[Corner]<0.f?-1.f:1.f;
        }
        if(Repaired>0)UE_LOG(LogResidenceImport,Display,TEXT("QILAN_FRAME %s repaired=%d of %d"),*Name,Repaired,MD.VertexInstances().Num());
        Asset->CreateMeshDescription(0,MoveTemp(MD));
        Asset->CommitMeshDescription(0);
        Asset->Build(false);
        FAssetRegistryModule::AssetCreated(Asset);
        if(!Commit(Asset,File))
        {
            UE_LOG(LogResidenceImport,Error,TEXT("Could not write %s"),*File);
            return false;
        }
        return FFileHelper::SaveStringToFile(Stamp,*StampFile,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
}

int32 UQilanBuildCommandlet::Main(const FString& Params)
{
    using namespace QImport;
    const bool Machine=FParse::Param(*Params,TEXT("RobotLifeParts"));
    FString Folder;
    if(!FParse::Value(*Params,TEXT("MLSourceDir="),Folder) || Folder.IsEmpty())
    {
        UE_LOG(LogResidenceImport,Error,TEXT("Supply -MLSourceDir=<Authoring directory> -Only=<mesh name>. See Unreal/README.md."));
        return 2;
    }
    const FString Root=FPaths::ConvertRelativePathToFull(Folder);
    const bool bPreview=FPaths::FileExists(Root/TEXT("mesh-index.json"));
    // Mesh identities belong to this project even when UE resolves
    // its global Saved directory before project registration.
    const FString Cache=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("Saved/QilanBuild/Stamp"));
    IFileManager::Get().MakeDirectory(*Cache,true);
    FString Text;
    FDoc Scene;
    if(FParse::Param(*Params,TEXT("WeatherFields")))
        return ImportAir(Root,Cache)?0:7;
    const FString IndexFile=Root/(bPreview?TEXT("mesh-index.json"):TEXT("build.json"));
    if(!FFileHelper::LoadFileToString(Text,*IndexFile) ||
       !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Scene) || !Scene.IsValid())
    {
        UE_LOG(LogResidenceImport,Error,TEXT("Cannot read mesh index %s"),*IndexFile);
        return 2;
    }
    TUniquePtr<FArchive> Binary(IFileManager::Get().CreateFileReader(*(Root/TEXT("geometry.bin"))));
    if(!Binary || Scene->GetStringField(TEXT("unit"))!=TEXT("metre")) return 3;
    TUniquePtr<FArchive> Contact;
    if(bPreview || Scene->HasField(TEXT("contactAtlas")))
    {
        Contact.Reset(IFileManager::Get().CreateFileReader(*(Root/TEXT("contact.bin"))));
        if(!Contact)return 6;
        UE_LOG(LogResidenceImport,Display,TEXT("QILAN_CONTACT bytes=%lld"),Contact->TotalSize());
    }
    FString Only;
    FParse::Value(*Params,TEXT("Only="),Only);
    if(bPreview)
    {
        // The exported directory contains local-space streams, indexed by mesh
        // name. A development import never overwrites a playable source mesh.
        const FDoc* Meshes=nullptr;
        const FDoc* Found=nullptr;
        if(Only.IsEmpty() || Only.Len()>128 || !Scene->TryGetObjectField(TEXT("meshes"),Meshes) ||
           !Meshes || !Meshes->IsValid() || !(*Meshes)->TryGetObjectField(Only,Found) || !Found || !Found->IsValid())
        {
            UE_LOG(LogResidenceImport,Error,TEXT("Pass an exact mesh key with -Only, for example -Only=ClubTower."));
            return 2;
        }
        for(const TCHAR C:Only)if(!(FChar::IsAlnum(C) || C=='_'))return 2;
        const FDoc Selected=*Found;
        Selected->SetStringField(TEXT("name"),Only);
        Selected->SetStringField(TEXT("revision"),Selected->GetStringField(TEXT("asset_sha256")));
        if(!Import(Selected,*Binary,Contact.Get(),Cache,true,true))return 4;
        FAssetCompilingManager::Get().FinishAllCompilation();
        UE_LOG(LogResidenceImport,Display,TEXT("MIRRORLIFE_IMPORTED /Game/MirrorLifeDev/Imports/SM_%s"),*Only);
        return 0;
    }
    const TArray<FEntry>& Rows=Scene->GetArrayField(TEXT("meshes"));
    const bool Force=FParse::Param(*Params,TEXT("ForceMeshes"));
    int32 Num=0;
    for(const FEntry& Row:Rows)
    {
        const FDoc& Mesh=Row->AsObject();
        const FString Key=Mesh->GetStringField(TEXT("name"));
        if(!Only.IsEmpty() && !Key.Equals(Only,ESearchCase::IgnoreCase))continue;
        UE_LOG(LogResidenceImport,Display,TEXT("Static mesh %d/%d: %s"),++Num,Rows.Num(),*Key);
        if(!Import(Mesh,*Binary,Contact.Get(),Cache,Force,false)) return 4;
        if((Num%(Machine?6:24))==0) CollectGarbage(RF_NoFlags);
    }
    FAssetCompilingManager::Get().FinishAllCompilation();
    UE_LOG(LogResidenceImport,Display,TEXT("QILAN_GEOMETRY_READY %d"),Num);
    return Num?0:5;
}

