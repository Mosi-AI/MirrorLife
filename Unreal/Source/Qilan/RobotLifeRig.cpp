#include "RobotLifeRig.h"
#include "QilanPawn.h"
#include "QilanHome.h"
#include "QilanGalley.h"
#include "QilanHandling.h"
#include "QilanClearance.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CoreGlobals.h"
#include "PrimitiveSceneInfoData.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Rendering/NaniteStreamingManager.h"
#include "RenderingThread.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameters.h"
#include "GameFramework/Actor.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogRobotLife,Log,All);
namespace QResidents {
static bool SimpleStem(const FString& Name){
    if(Name.IsEmpty() || Name.Len()>64)return false;
    for(const TCHAR C:Name)if(!FChar::IsAlnum(C) && C!='_')return false;
    return true;
}
static FString Data(const FString& Name){return FPaths::ProjectContentDir()/TEXT("RobotLife")/Name;}
}

bool FRobotRig::Mount(AActor* Site,const TSharedPtr<FJsonObject>& Info,const FString& Label,bool Animated){
    if(!Site || !Info || !Parts.IsEmpty())return false;
    const TArray<TSharedPtr<FJsonValue>>* Names=nullptr;
    if(!Info->TryGetArrayField(Label,Names) || Names->IsEmpty() || Names->Num()>64)return false;
    if(Animated){
        TArray<uint8> Bin;
        if(!FFileHelper::LoadFileToArray(Bin,*QResidents::Data(Label+TEXT(".bin"))) ||
             Bin.Num()<16 || Bin.Num()>33554432)return false;
        uint32 H[4];
        FMemory::Memcpy(H,Bin.GetData(),sizeof H);
        if(H[0]!=0x31434c52u || H[1]!=uint32(Names->Num()) || H[2]<2 || H[2]>36000 ||
           (H[3]!=30 && H[3]!=60) || Bin.Num()!=16+28*int32(H[1])*int32(H[2]))return false;
        Rate=int32(H[3]);Frames=int32(H[2]);
        Samples.SetNumUninitialized((Bin.Num()-16)/4);
        FMemory::Memcpy(Samples.GetData(),Bin.GetData()+16,Bin.Num()-16);
        for(int32 I=0;I<Samples.Num();I+=7){
            const auto* P=&Samples[I];
            for(int32 J=0;J<7;++J)if(!FMath::IsFinite(P[J]) || FMath::Abs(P[J])>10000.f)return false;
            const double L=FQuat(P[3],P[4],P[5],P[6]).SizeSquared();
            if(L<.995 || L>1.005)return false;
        }
    }
    for(const auto& Item:*Names){
        FString Stem;
        if(!Item.IsValid() || !Item->TryGetString(Stem) || !QResidents::SimpleStem(Stem))return false;
        const FString Path=FString::Printf(TEXT("/Game/Qilan/Meshes/SM_RL_%s.SM_RL_%s"),*Stem,*Stem);
        UStaticMesh* Asset=LoadObject<UStaticMesh>(nullptr,*Path);
        if(!Asset){UE_LOG(LogRobotLife,Error,TEXT("Missing RobotLife body %s"),*Stem);return false;}
        auto* Mesh=NewObject<UStaticMeshComponent>(Site);
        Site->AddInstanceComponent(Mesh);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetupAttachment(Site->GetRootComponent());
        Mesh->SetStaticMesh(Asset);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(true);
        Mesh->SetVisibility(false);
        Mesh->SetHiddenInGame(true);
        Mesh->RegisterComponent();
        Parts.Add(Mesh);
        // The sweeper already has a segmented round rigid envelope fitted by
        // FQilanHome. Other links carry local moving bounds for hand-held props.
        const FBox Bounds=Asset->GetBoundingBox();
        FVector Extent=Bounds.GetExtent();
        if(Label!=TEXT("sweep") && Extent.GetMin()>.25 && Extent.GetMax()>1.05 &&
           !Stem.StartsWith(TEXT("arl_rotor"))){
            auto* Hit=NewObject<UBoxComponent>(Site);
            Site->AddInstanceComponent(Hit);
            Hit->SetMobility(EComponentMobility::Movable);
            Hit->SetupAttachment(Mesh);
            Hit->SetRelativeLocation(Bounds.GetCenter());
            Hit->SetBoxExtent(Extent*.86,false);
            Hit->SetHiddenInGame(true);
            Hit->SetVisibility(false);
            Hit->SetCanEverAffectNavigation(false);
            Hit->SetGenerateOverlapEvents(false);
            Hit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Hit->SetCollisionObjectType(ECC_WorldDynamic);
            Hit->SetCollisionResponseToAllChannels(ECR_Ignore);
            Hit->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
            Hit->RegisterComponent();
            Solids.Add(Hit);
        }
    }
    if(Animated){Pose(0.);Show(true);}
    UE_LOG(LogRobotLife,Display,TEXT("ROBOTLIFE_RIG %s links=%d hulls=%d samples=%d rate=%d"),
        *Label,Parts.Num(),Solids.Num(),Frames,Rate);
    return true;
}
FTransform FRobotRig::Frame(int32 Index,int32 Link)const{
    const float* P=Samples.GetData()+7*(Parts.Num()*Index+Link);
    const FQuat R=FQuat(P[3],P[4],P[5],P[6]).GetNormalized();
    return FTransform(R,FVector(P[0],P[1],P[2]));
}
void FRobotRig::Apply(int32 Part,const FTransform& World){
    if(!Parts.IsValidIndex(Part) || World.ContainsNaN())return;
    if(auto* Mesh=Parts[Part].Get()){
        const uint64 Now=GFrameCounter;
        // Latch a cut for the whole pose, even when the first link stays put.
        // The brewer can play backwards smoothly, so test absolute time gaps.
        if(!Shown || LastPoseFrame==MAX_uint64 || Now-LastPoseFrame>1 ||
           FMath::Abs(Time-LastPoseTime)>=.25)CutFrame=Now;
        LastPoseFrame=Now;
        LastPoseTime=Time;
        const FTransform& Previous=Mesh->GetComponentTransform();
        if(Previous.Equals(World,.000001))return;
        // UE 5.9 also marks render history invalid on a physics teleport.
        // Preserve the original move for all attached collision shapes. Only
        // undo this move's render flag on the visible mesh before end-of-frame
        // submission. Never cancel a pending cut or bridge a large relocation.
        const bool Continuous=CutFrame!=Now && !Mesh->GetSceneData().bRenderTransformTeleported &&
            FVector::DistSquared(Previous.GetLocation(),World.GetLocation())<64.*64.;
        Mesh->SetWorldTransform(World,false,nullptr,ETeleportType::TeleportPhysics);
        if(Continuous)Mesh->GetSceneData().bRenderTransformTeleported=false;
    }
}
void FRobotRig::Show(bool Visible){
    if(Shown==Visible)return;
    Shown=Visible;
    CutFrame=GFrameCounter;
    for(const auto& Item:Parts)if(auto* Mesh=Item.Get()){
        Mesh->SetVisibility(Visible);
        Mesh->SetHiddenInGame(!Visible);
    }
    for(const auto& Item:Solids)if(auto* Hit=Item.Get())
        Hit->SetCollisionEnabled(Visible?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
}
FVector FRobotRig::Anchor(int32 Part)const{
    return Parts.IsValidIndex(Part) && Parts[Part].IsValid()?Parts[Part]->GetComponentLocation():FVector::ZeroVector;
}
FTransform FRobotRig::Sample(double At,int32 Link)const{
    const double U=At*Rate;
    const int32 A=FMath::Min(Frames-1,int32(U)),B=(A+1)%Frames;
    const double T=U-A;
    const FTransform P=Frame(A,Link),Q=Frame(B,Link);
    return FTransform(FQuat::Slerp(P.GetRotation(),Q.GetRotation(),T).GetNormalized(),
                      FMath::Lerp(P.GetLocation(),Q.GetLocation(),T));
}
void FRobotRig::PlaceAt(double At,const FTransform& Offset){
    Time=At;
    for(int32 I=0;I<Parts.Num();++I)Apply(I,Sample(Time,I)*Offset);
}
void FRobotRig::Pose(double Delta){
    if(Frames<2 || !Rate)return;
    PlaceAt(FMath::Fmod(Time+FMath::Max(0.,Delta),double(Frames)/Rate),FTransform::Identity);
}
namespace QResidents {
// A capsule per resident, not one obstacle per animated finger or leg.
// These queries share no state and run only for genuine walking attempts.
struct FootXY {
    double X,Y;
    FootXY operator-(FootXY B)const{return {X-B.X,Y-B.Y};}
    FootXY operator+(FootXY B)const{return {X+B.X,Y+B.Y};}
    FootXY operator*(double S)const{return {X*S,Y*S};}
    double Dot(FootXY B)const{return X*B.X+Y*B.Y;}
    double Squared()const{return Dot(*this);}
};
static FootXY Residual(FootXY P,FootXY A,FootXY B){
    const auto Axis=B-A;
    const double Length2=Axis.Squared();
    if(Length2<1.e-10)return P-A;
    const double T=(P-A).Dot(Axis)/Length2;
    return P-(A+Axis*(T<=0.?0.:T>=1.?1.:T));
}
static bool PassBody(FootXY From,FootXY To,FootXY A,FootXY B,double Gap){
    const auto Step=To-From;
    const auto Start=Residual(From,A,B);
    // Distance to a convex segment cannot decrease after a nonnegative
    // directional derivative. This also lets a moving body release a visitor.
    // The two independently quantized hip pairs can disagree with the
    // baked root by a few microns. A visitor on the spine can leave.
    if(Start.Squared()<1.e-6 || Start.Dot(Step)>=-1.e-9)return true;
    const double Limit=Gap*Gap;
    if(Start.Squared()<Limit)return false;
    const auto End=Residual(To,A,B);
    if(End.Squared()<Limit)return false;
    if(End.Dot(Step)<=0.)return true;
    // Both ends are clear. Catch even a grazing chord on either round end.
    // Walk substeps are <=4.5 cm, shorter than the smallest contact radius.
    return Residual(A,From,To).Squared()>=Limit && Residual(B,From,To).Squared()>=Limit;
}
}

bool FRobotResidents::CanWalk(const FVector& From,const FVector& To,double Low,double High)const{
    using namespace QResidents;
    const FootXY Start{From.X,From.Y},End{To.X,To.Y};
    if((End-Start).Squared()<1.e-14)return true;
    const auto Near=[&](const FVector& C,double Below,double Above){
        return C.Z+Above>Low && C.Z-Below<=High &&
               (End-FootXY{C.X,C.Y}).Squared()<100.*100.;
    };
    const auto XY=[](const FVector& P){return FootXY{P.X,P.Y};};
    // Stable G1 hip pivots, independent of kettle, hands and elbows.
    // Side-on depth 10.5 + 10.5 cm in the 63.6 cm work aisle. The fixed
    // cabinet margins still use the original 17.2 cm pedestrian radius.
    if(Kettle.Visible() && Kettle.Links()==46 && Near(Kettle.Anchor(0),84.,51.)){
        const auto Left=XY(Kettle.Anchor(2)),Right=XY(Kettle.Anchor(8));
        const auto Centre=(Left+Right)*.5,Span=(Right-Left)*1.18;
        if(!PassBody(Start,End,Centre-Span,Centre+Span,21.))return false;
    }
    // Follow the front and rear hip pairs instead of swinging toes.
    if(Hound.Visible() && Hound.Links()==17 && Near(Hound.Anchor(0),36.,10.5)){
        const auto Front=(XY(Hound.Anchor(1))+XY(Hound.Anchor(5)))*.5;
        const auto Rear=(XY(Hound.Anchor(9))+XY(Hound.Anchor(13)))*.5;
        if(!PassBody(Start,End,Rear,Front,15.5+17.2))return false;
    }
    // Link 34 is the wheel carrier, not the racket. Its measured maximum
    // horizontal radius is 31.244 cm. A hidden player leaves no obstacle.
    for(const FRobotRig& Rig:Players)if(Rig.Visible() && Rig.Links()==35){
        const auto Axle=Rig.Anchor(34);
        if(Near(Axle,3.4,166.) && !PassBody(Start,End,XY(Axle),XY(Axle),31.3+17.2))return false;
    }
    return true;
}

// Bind the three RobotLife coat graphs once at load. Sky radiance is
// shared per coat, not per link. Hand props, the floor, and black tread
// stay on their existing materials. Old packages expose no SkyFlux and skip.
void AQilanPawn::BindResidentSky(AActor* Carrier)
{
    if(!Carrier)return;
    TArray<UStaticMeshComponent*> Links;
    Carrier->GetComponents(Links);
    // Warm only the first streamable Nanite clusters while the house is being
    // assembled. The engine caps this to 16 pages per distinct resource and
    // expires these requests after at most 30 render frames. No all-scene flush.
    const bool Prefetch=!FParse::Param(FCommandLine::Get(),TEXT("QSkipRigPrefetch"));
    TArray<const Nanite::FResources*> Early;
    int32 RoofResources=0;
    int32 Bound=0;
    for(UStaticMeshComponent* Link:Links)
    {
        const UStaticMesh* Geometry=Link?Link->GetStaticMesh():nullptr;
        if(!Geometry)continue;
        const FString ModelName=Geometry->GetName();
        const bool Robot=ModelName.StartsWith(TEXT("SM_RL_g1_")) || ModelName.StartsWith(TEXT("SM_RL_galbot_")) ||
            ModelName.StartsWith(TEXT("SM_RL_TripGo2_")) || ModelName==TEXT("SM_RL_create3_0");
        const bool Vestibule=ModelName==TEXT("SM_SkyVestibule_CastCore");
        const bool Aircraft=ModelName.StartsWith(TEXT("SM_RL_arl_"));
        if(Prefetch && (Robot || Aircraft || Vestibule)){
            const Nanite::FResources* Data=Link->GetNaniteResources();
            if(Data && Data->HasStreamingData()){
                Early.AddUnique(Data);
                if(Vestibule)++RoofResources;
            }
        }
        if(!Robot)continue;
        for(int32 Slot=0;Slot<Link->GetNumMaterials();++Slot)
        {
            UMaterialInterface* ParentCoat=Link->GetMaterial(Slot);
            if(!ParentCoat || ParentCoat->IsA<UMaterialInstanceDynamic>() ||
               !ParentCoat->GetName().StartsWith(TEXT("MI_RL_")))continue;
            const FName CoatName=ParentCoat->GetFName();
            UMaterialInstanceDynamic* Coat=ResidentSkySkins.FindRef(CoatName).Get();
            if(!Coat)
            {
                FLinearColor Existing;
                if(!ParentCoat->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("SkyFlux")),Existing))continue;
                Coat=UMaterialInstanceDynamic::Create(ParentCoat,this);
                if(!Coat)continue;
                ResidentSkySkins.Add(CoatName,Coat);
                Coat->SetVectorParameterValue(TEXT("SkyFlux"),ResidentSkyFlux);
            }
            Link->SetMaterial(Slot,Coat);
            ++Bound;
        }
    }
    UE_LOG(LogRobotLife,Display,TEXT("ROBOTLIFE_SKY slots=%d coats=%d"),Bound,ResidentSkySkins.Num());
    if(!Prefetch)return;
    // Only two shared, baked lighting atlases. Geometry and joint poses do
    // not depend on the atlas mip. Ordinary room textures keep their budgets.
    int32 Atlases=0;
    for(const auto& Pair:ResidentSkySkins){
        UMaterialInstanceDynamic* Sample=Pair.Value.Get();
        if(!Sample)continue;
        for(const FName Parameter:{FName(TEXT("TransferSky")),FName(TEXT("TransferVector"))}){
            UTexture* Map=Sample->K2_GetTextureParameterValue(Parameter);
            if(!Map)continue;
            if(!Map->IsFullyStreamedIn() && !Map->ShouldMipLevelsBeForcedResident())Map->SetForceMipLevelsToBeResident(7.f);
            ++Atlases;
        }
        break;
    }
    UE_LOG(LogRobotLife,Display,TEXT("ROBOTLIFE_PREFETCH resources=%d roof=%d atlases=%d"),Early.Num(),RoofResources,Atlases);
    if(!Early.IsEmpty()){
        ENQUEUE_RENDER_COMMAND(QilanResidentPages)(
            [Resources=MoveTemp(Early)](FRHICommandListImmediate&){
                int32 Count=0;
                for(const Nanite::FResources* Data:Resources){
                    if(Data->RuntimeResourceID==MAX_uint32)continue;
                    Nanite::GStreamingManager.PrefetchResource(Data,30u);
                    ++Count;
                }
                UE_LOG(LogRobotLife,Display,TEXT("ROBOTLIFE_PAGE_REQUESTS registered=%d"),Count);
            });
    }
}

bool FRobotResidents::Load(){
    FString Text;
    TSharedPtr<FJsonObject> Info;
    AActor* Site=Owner.Site.Get();
    if(!FFileHelper::LoadFileToString(Text,*QResidents::Data(TEXT("fleet.json"))) ||
       !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Info) || !Info.IsValid())return false;
    if(!Hound.Mount(Site,Info,TEXT("hound"),true) || !Flight.Mount(Site,Info,TEXT("flight"),true)
       || !Kettle.Mount(Site,Info,TEXT("kettle"),true) || !Floor.Mount(Site,Info,TEXT("sweep"),false)
       || !Players[0].Mount(Site,Info,TEXT("galbot"),false) || !Players[1].Mount(Site,Info,TEXT("galbot"),false))return false;
    Walk.Seed=uint32(FPlatformTime::Cycles64())|1u;
    int32 ReplaySeed=0;
    if(FParse::Value(FCommandLine::Get(),TEXT("QResidentSeed="),ReplaySeed) && ReplaySeed>0)Walk.Seed=uint32(ReplaySeed);
    Owner.BindResidentSky(Site);
    return true;
}
FRobotRig* AQilanPawn::TableRobot(int32 Side)const{return Residents?Residents->Court(Side):nullptr;}
void FRobotResidents::Attend(const FString& Key){
    // Match the camera cut in AQilanPawn::GoTo, including same-station jumps.
    for(FRobotRig* Rig:{&Hound,&Flight,&Kettle,&Floor,&Players[0],&Players[1]})
        Rig->CutFrame=GFrameCounter;
    ReturnHome();
    Lock=false;
    Follow=Key==TEXT("Go2Meadow") || Key==TEXT("RoofDrone") || Key==TEXT("CleanRun");
}
void FRobotResidents::QuietDrives(){
    ContactTrack.Suspend();
    for(auto& Drive:Drives)if(Drive.Primed || Drive.Active)Drive.Reset();
}
void FRobotResidents::MeasureDrives(double Dt){
    const FVector Ear=Owner.GetActorLocation();
    const FRobotRig* Rigs[]={&Hound,&Kettle,&Players[0],&Players[1]};
    bool Audible=false,Edge=false;
    for(int32 D=0;D<4;++D){
        const FRobotRig& Rig=*Rigs[D];
        auto& Meter=Drives[D];
        const bool Was=Meter.Active!=0;
        const FVector Center=Rig.Anchor(D<2?0:31);
        if(!Rig.Visible() || FMath::Abs(Center.Z-Ear.Z)>320. || FVector::DistSquared(Center,Ear)>940.*940.){
            if(Was || Meter.Primed)Meter.Reset();
        }else if(D<2){
            Meter.Baked(D==0,Rig.Samples.GetData(),Rig.Frames,Rig.Links(),Rig.Rate,Rig.Playhead(),D==0?GaitDelta:Dt);
            if(D==0)for(auto& Band:Meter.Channels)if(Band.Gain){
                const auto At=LawnOffset.TransformPosition(FVector(Band.X,Band.Y,Band.Z));
                Band.X=At.X;Band.Y=At.Y;Band.Z=At.Z;
                Band.Gain=FMath::Clamp(FMath::RoundToInt(Band.Gain*GaitDelta/Dt),0,255);
            }
        }else{
            QJoint56::FPart Pose[8]{};
            bool Complete=true;
            for(int32 K=0;K<8;++K){
                const int32 Id=QJoint56::FTrack::CourtIndices[K];
                const auto* Joint=Rig.Parts.IsValidIndex(Id)?Rig.Parts[Id].Get():nullptr;
                if(!Joint){Complete=false;break;}
                const FTransform& T=Joint->GetComponentTransform();
                const FVector P=T.GetLocation();
                const FQuat Q=T.GetRotation();
                Pose[K]={P.X,P.Y,P.Z,Q.X,Q.Y,Q.Z,Q.W};
            }
            if(Complete)Meter.Court(Pose,Dt);else Meter.Reset();
        }
        const bool Moving=Meter.Active!=0;
        Audible|=Moving;
        Edge|=Was!=Moving;
    }
    // Only new states or a nearby moving assembly shorten the idle heartbeat.
    if(Edge)Owner.NextSignal=0.f;
    else if(Audible)Owner.NextSignal=FMath::Min(Owner.NextSignal,.078f);
}
void FRobotResidents::Stroll(double Dt){
    if(Hound.Links()!=17 || !Hound.Rate){Hound.Pose(Dt);return;}
    const double Period=double(Hound.Frames)/Hound.Rate;
    GaitDelta=FMath::Min(.12,Walk.Interval(Dt));
    if(GaitDelta<=0.)return;
    // Finish a trot on four planted feet. Check every crossed sample so
    // a slow frame cannot miss the short double-support phase.
    if(Walk.Braking){
        const int32 Start=FMath::FloorToInt(Hound.Time*Hound.Rate);
        const int32 End=FMath::FloorToInt((Hound.Time+GaitDelta)*Hound.Rate);
        for(int32 N=Start+1;N<=End;++N){
            bool Flat=true;
            for(int32 J=4;J<=16;J+=4)Flat &= Hound.Frame(N%Hound.Frames,J).GetLocation().Z< -4.42;
            if(Flat){GaitDelta=double(N)/Hound.Rate-Hound.Time;Walk.Stand();break;}
        }
    }
    const double At=FMath::Fmod(Hound.Time+GaitDelta,Period);
    const FTransform Root=Hound.Sample(At,0);
    const FVector Ref=Root.GetLocation(),Eye=Owner.GetActorLocation();
    const bool Person=!Owner.bFly && Eye.Z>35. && Eye.Z<220.;
    const double Ds=FVector::Dist2D(Ref,Hound.Sample(Hound.Time,0).GetLocation());
    Walk.Step(Ds,Person?Eye.X:-1000.,Person?Eye.Y:-1000.);
    const FQuat Q(FVector::UpVector,Walk.Yaw-FMath::DegreesToRadians(Root.Rotator().Yaw));
    LawnOffset=FTransform(Q,FVector(Walk.X,Walk.Y,Ref.Z)-Q.RotateVector(Ref));
    Hound.PlaceAt(At,LawnOffset);
}
#include "VisitorFlight58.inl"
void FRobotResidents::Step(float Dt){
    const double Elapsed=FMath::Clamp(double(Dt),0.,.25);
    Stroll(Elapsed);
    if(Owner.Galley)Owner.Galley->StepBrewer(Kettle,Elapsed);else Kettle.Pose(Elapsed);
    Copter(Elapsed);
    if(Owner.Facilities){
        Floor.Apply(0,Owner.Facilities->CleanerBody());
        Floor.Show(true);
    }
    // Track support only for a nearby live listener. No arrivals are
    // synthesized at a camera jump or from an idle stream.
    if(Owner.bStreaming && Owner.bViewerConfirmed && !Owner.bIdleStream){
        const FVector Ear=Owner.GetActorLocation();
        const auto Close=[&](const FVector& P){
            return FMath::Abs(P.Z-Ear.Z)<290. && FVector::DistSquared(Ear,P)<650.*650.;
        };
        if(Hound.Visible() && Close(Hound.Anchor())){
            const uint32 Serial=ContactTrack.Serial;
            if(ContactTrack.Advance(Hound.Samples.GetData(),Hound.Frames,Hound.Links(),Hound.Rate,
                                    Hound.Playhead(),FPlatformTime::Seconds()))Owner.NextSignal=0.f;
            for(auto& Mark:ContactTrack.Ring)if(Mark.Serial>Serial){
                const auto At=LawnOffset.TransformPosition(FVector(Mark.X,Mark.Y,Mark.Z));
                Mark.X=At.X;Mark.Y=At.Y;
            }
        }else if(ContactTrack.Previous>=0)ContactTrack.Reset();
        if(ContactTrack.Brush(Owner.Facilities?Owner.Facilities->CleanerSpeed():0.) &&
           Floor.Visible() && Close(Floor.Anchor()))Owner.NextSignal=0.f;
        MeasureDrives(Elapsed);
    }else QuietDrives();
    if(Piloting || !Follow || Owner.bMoved || !Owner.bFly || !Owner.Stations.IsValidIndex(Owner.Station) || Owner.QueuedStation>=0)return;
    const FString& Name=Owner.Stations[Owner.Station].Name;
    const bool Dog=Name==TEXT("Go2Meadow"),UAV=Name==TEXT("RoofDrone");
    FVector Aim=Dog?Hound.Anchor():UAV?Flight.Anchor():Floor.Anchor()+FVector(0.,0.,4.8);
    FVector Eye=Owner.Stations[Owner.Station].Eye;
    if(Dog){
        // A lateral dolly stays inside the surveyed grass inset on both arcs.
        Eye=Aim+FVector(122.,122.,0.);
        Eye.Z=49.;Aim.Z=18.25;
    }else if(UAV){
        const double Rise=FMath::SmoothStep(815.,956.,Aim.Z);
        Eye=Aim+FVector(42.,-130.,47.-77.*Rise);
        Aim.Z+=3.;
    }else{
        // Keep the inspection lens in the aisle, clear of door panels at both ends.
        const double Turn=FMath::SmoothStep(2583.,2651.,Aim.X);
        Eye.X=FMath::Clamp(Aim.X-43.,2507.,2572.);
        Eye.Y=FMath::Clamp(Aim.Y+52.-34.*Turn,350.,618.);
        Eye.Z=71.5;
    }
    FollowEye=Lock?FMath::Lerp(FollowEye,Eye,1.-FMath::Exp(-Elapsed*16.)):Eye;
    Lock=true;
    const auto R=(Aim-FollowEye).Rotation();
    Owner.SetActorLocationAndRotation(FollowEye,R);
}
FString FRobotResidents::Status()const{
    const FVector Pet=Hound.Anchor(),Air=Flight.Anchor(),Bot=Floor.Anchor();
    FString DriveRows;
    for(int32 I=0;I<4;++I)if(Drives[I].Active){
        for(int32 K=0;K<8;++K){
            const auto& Meter=Drives[I].Channels[K];
            if(!Meter.Gain)continue;
            if(!DriveRows.IsEmpty())DriveRows+=TEXT(",");
            DriveRows+=FString::Printf(TEXT("[%d,%.0f,%.0f,%.0f,%d]"),
                8*I+K,Meter.X,Meter.Y,Meter.Z,Meter.Gain);
        }
    }
    FString Pads;
    ContactTrack.Read(FPlatformTime::Seconds(),[&Pads](const QFootfalls56::FMark& P,int Age){
        if(!Pads.IsEmpty())Pads+=TEXT(",");
        Pads+=FString::Printf(TEXT("[%u,%d,%.1f,%.1f,%.1f,%.3f,%d]"),
            P.Serial,P.Foot,P.X,P.Y,P.Z,P.Strength,Age);
    });
    return FString::Printf(TEXT(",\"robots\":{\"pilot\":%d,\"returning\":%d,\"roam\":%u,\"rest\":%.2f,\"links\":%d,\"follow\":%d,\"dog\":[%.1f,%.1f,%.1f],\"flight\":[%.1f,%.1f,%.1f],\"kettle\":%.2f,\"cleaner\":[%.1f,%.1f],\"court\":%d,\"sweepSpeed\":%.3f,\"pads\":[%s],\"drives\":[%s]}"),
        int(Piloting),int(Returning),Walk.Choices,Walk.Rest,
        Hound.Links()+Flight.Links()+Kettle.Links()+Floor.Links()+Players[0].Links()+Players[1].Links(),
        int(Follow && !Owner.bMoved),Pet.X,Pet.Y,Pet.Z,Air.X,Air.Y,Air.Z,Kettle.Playhead(),Bot.X,Bot.Y,
        int(Players[0].Visible())+2*int(Players[1].Visible()),ContactTrack.BrushSpeed,*Pads,*DriveRows);
}
