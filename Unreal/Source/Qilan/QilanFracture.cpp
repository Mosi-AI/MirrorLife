#include "QilanFracture.h"
#include "QilanDrinks.h"
#include "QilanEnvelope.h"
#include "QilanFabrics.h"
#include "QilanHandling.h"
#include "QilanPawn.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"

namespace QChips
{
    FString Stock(){return FPaths::ProjectContentDir()/TEXT("QilanData/fragments.bin");}
    struct FSection
    {
        TArray<FVector> V,N;
        TArray<FVector2D> UV;
        TArray<FColor> White;
        TArray<FProcMeshTangent> T;
        TArray<int32> Faces;
        UMaterialInterface* Finish=nullptr;
    };
    struct FPiece
    {
        double Fraction=0.;
        bool Whole=false;
        int32 Primary=0,Most=0;
        FVector Center=FVector::ZeroVector;
        FVector Half=FVector::ZeroVector;
        TArray<TArray<FVector>> Hull;
        TArray<FSection> Sections;
    };
    // Endian-stable packet: float positions/normals and original UVs. Decode
    // in one pass, validating all buffers before mutating any intact vessel.
    struct FReader
    {
        const uint8* At;
        const uint8* End;
        bool Ok=true;
        template<class T> T Scalar()
        {
            if(End-At<static_cast<ptrdiff_t>(sizeof(T))){Ok=false;return T(0);}
            T X;
            FMemory::Memcpy(&X,At,sizeof(T));At+=sizeof(T);return X;
        }
        double Value()
        {
            const float A=Scalar<float>();
            if(!FMath::IsFinite(A)){Ok=false;return 0.;}
            return A;
        }
        int32 Count(int32 High)
        {
            const int32 N=Scalar<int32>();
            if(N<0||N>High){Ok=false;return 0;}
            return N;
        }
        FVector Point()
        {
            const double X=Value(),Y=Value(),Z=Value();
            return FVector(X,Y,Z);
        }
        bool Decode(FPiece& R,const TArray<UMaterialInterface*>& Mat)
        {
            R.Center=Point();R.Fraction=Value();
            const int32 NH=Count(128),NS=Count(48);
            R.Whole=Count(1)!=0;
            if(!Ok||R.Fraction<1.e-6||R.Fraction>1.||R.Center.GetAbsMax()>160.||NH<4||NS<1)return false;
            auto& Hull=R.Hull.AddDefaulted_GetRef();Hull.Reserve(NH);
            for(int32 I=0;I<NH;++I)
            {
                FVector P=Point();
                if(P.GetAbsMax()>92.)return false;
                R.Half=R.Half.ComponentMax(P.GetAbs());
                Hull.Add(P);
            }
            for(int32 I=0;I<NS;++I)
            {
                const int32 Slot=Count(Mat.Num()-1),NV=Count(400000),NI=Count(2000000);
                if(!Ok||NV<3||NI<3||NI%3||End-At<NV*32+NI*4||!Mat.IsValidIndex(Slot))return false;
                auto& S=R.Sections.AddDefaulted_GetRef();
                S.Finish=Mat[Slot];
            if(NI>R.Most){R.Most=NI;R.Primary=Slot;}
                S.V.Reserve(NV);S.N.Reserve(NV);S.UV.Reserve(NV);S.T.Reserve(NV);
                S.White.Init(FColor::White,NV);
                for(int32 J=0;J<NV;++J)
                {
                    const FVector P=Point(),Normal=Point().GetSafeNormal(1.e-10,FVector::UpVector);
                    if(P.GetAbsMax()>92.)return false;
                    const double U=Value(),V=Value();
                    S.V.Add(P);S.N.Add(Normal);S.UV.Add(FVector2D(U,V));
                }
                S.Faces.SetNumUninitialized(NI);FMemory::Memcpy(S.Faces.GetData(),At,NI*4);At+=NI*4;
                TArray<FVector> Tan,Bitan;Tan.Init(FVector::ZeroVector,NV);Bitan.Init(FVector::ZeroVector,NV);
                for(int32 J=0;J<NI;J+=3)
                {
                    const int32 A=S.Faces[J],B=S.Faces[J+1],C=S.Faces[J+2];
                    if(!S.V.IsValidIndex(A)||!S.V.IsValidIndex(B)||!S.V.IsValidIndex(C))return false;
                    const FVector E=S.V[B]-S.V[A],H=S.V[C]-S.V[A];
                    const FVector2D B1=S.UV[B]-S.UV[A],B2=S.UV[C]-S.UV[A];
                    const double D=B1.X*B2.Y-B1.Y*B2.X;
                    if(FMath::Abs(D)<1.e-12)continue;
                    const double W=FVector::CrossProduct(E,H).Size();
                    const FVector T=((E*B2.Y-H*B1.Y)/D).GetSafeNormal(1.e-14)*W;
                    const FVector Y=((H*B1.X-E*B2.X)/D).GetSafeNormal(1.e-14)*W;
                    for(int32 K:{A,B,C}){Tan[K]+=T;Bitan[K]+=Y;}
                }
                for(int32 J=0;J<NV;++J)
                {
                    const FVector& N=S.N[J];
                    FVector T=FVector::VectorPlaneProject(Tan[J],N);
                    if(!T.Normalize(1.e-18))
                    {
                        FVector Other;
                        N.FindBestAxisVectors(T,Other);
                    }
                    S.T.Emplace(T,FVector::DotProduct(FVector::CrossProduct(N,T),Bitan[J])<0.);
                }
            }
            return Ok;
        }
    };
}

FQilanFracture::FQilanFracture(FQilanHands& Controller):Hands(Controller),Owner(Controller.Owner){}
bool FQilanFracture::Setup(const TSharedPtr<FJsonObject>& World)
{
    if(!World->HasField(TEXT("fractureStock")))return true;
    const auto& Bank=World->GetObjectField(TEXT("fractureStock"));
    Packet=Bank->GetIntegerField(TEXT("bytes"));
    if(Packet<4096||Bank->GetIntegerField(TEXT("version"))!=1||IFileManager::Get().FileSize(*QChips::Stock())!=Packet)return false;
    for(const auto& Entry:Bank->GetArrayField(TEXT("bodies")))
    {
        const auto& Row=Entry->AsObject();
        const FString Key=Row->GetStringField(TEXT("key"));
        const int32 I=Hands.Items.IndexOfByPredicate([&](const auto& V){return V.ID==Key;});
        if(!Hands.Items.IsValidIndex(I)||!Hands.Items[I].Shape.IsValid())return false;
        auto& S=Sources.AddDefaulted_GetRef();
        S.Index=I;S.Kind=Row->GetIntegerField(TEXT("kind"));
        S.Tolerance=.948+(FCrc::StrCrc32(*Key)%1501)*.000071;
        for(const auto& V:Row->GetArrayField(TEXT("mats")))S.Finish.Add(V->AsString());
        for(const auto& V:Row->GetArrayField(TEXT("variants")))
        {
            const auto& R=V->AsObject();
            const auto& P=R->GetArrayField(TEXT("point"));
            if(P.Num()!=3)return false;
            FPattern A;
            A.Witness=FVector(P[0]->AsNumber(),P[1]->AsNumber(),P[2]->AsNumber());
            A.Offset=R->GetIntegerField(TEXT("at"));
            A.Bytes=R->GetIntegerField(TEXT("bytes"));A.Grade=R->GetIntegerField(TEXT("grade"));A.Count=R->GetIntegerField(TEXT("pieces"));
            if(A.Offset<8||A.Bytes<120||A.Bytes>24*1024*1024||A.Offset>Packet-A.Bytes||A.Count<4||A.Count>48)return false;
            S.Modes.Add(A);
        }
        if(S.Kind<0||S.Kind>2||S.Modes.Num()<2||S.Finish.IsEmpty())return false;
    }
    for(int32 J=0;J<Sources.Num();++J)
    {
        auto& S=Sources[J];
        UBoxComponent* C=Hands.Items[S.Index].Shape.Get();
        if(Rigid.Contains(C))return false;
        Rigid.Add(C,J);
        C->SetNotifyRigidBodyCollision(true);
        C->OnComponentHit.AddUniqueDynamic(&Owner,&AQilanPawn::VesselContact);
    }
#if !UE_BUILD_SHIPPING
    const TCHAR* Cmd=FCommandLine::Get();
    if(FParse::Param(Cmd,TEXT("unattended"))&&!FCString::Strifind(Cmd,TEXT("PixelStreamingURL=")))
    {
        Probe.Enabled=FParse::Param(Cmd,TEXT("nullrhi"))&&FParse::Param(Cmd,TEXT("QWareProbe"));
        if(FParse::Param(Cmd,TEXT("RenderOffscreen"))&&FCString::Strifind(Cmd,TEXT("QShots="))&&
            FParse::Value(Cmd,TEXT("QWareObject="),Probe.Object)&&!Probe.Object.IsEmpty())Probe.Enabled=true;
    }
#endif
    UE_LOG(LogTemp,Display,TEXT("QILAN_FRAGILE registered=%d packet=%d"),Sources.Num(),Packet);
    return true;
}

void AQilanPawn::VesselContact(UPrimitiveComponent* Vessel,AActor* Counterparty,UPrimitiveComponent* Opposite,
    FVector NormalImpulse,const FHitResult& Hit)
{
    if(Hands&&Hands->Fracture&&!Hands->TestingDrops)
        Hands->Fracture->Hit(Vessel,Opposite,NormalImpulse,Hit);
}

void FQilanFracture::Hit(UPrimitiveComponent* C,UPrimitiveComponent* Other,FVector Impulse,const FHitResult& Event)
{
    const int32* J=Rigid.Find(C);
    if(!J||!Other||Other==C||Impulse.ContainsNaN()||Impulse.SizeSquared()<.0001)return;
    auto& S=Sources[*J];
    const auto& V=Hands.Items[S.Index];
    if(V.Broken||Hands.Holding==S.Index)return;
    const FVector P=Event.ImpactPoint;
    if(P.ContainsNaN())return;
    FVector N=Event.ImpactNormal.GetSafeNormal();
    if(N.IsNearlyZero())N=Impulse.GetSafeNormal();
    if(N.IsNearlyZero())return;
    const FVector Center=V.Active?C->GetCenterOfMass():C->GetComponentLocation();
    if(FVector::DotProduct(Center-P,N)<0.)N=-N;
    // ComponentHit reports post-solve velocity. Recover the incoming velocity
    // at the contact patch from the previous physics sample, including spin.
    const FVector Rel=P-Center;
    FVector Closing=S.Sampled?S.Velocity+FVector::CrossProduct(S.Spin,Rel):FVector::ZeroVector;
    QBrittle::Strike In;
    const bool OtherMoves=Other->IsSimulatingPhysics();
    if(!V.Active&&!OtherMoves)return;
    In.Kg=V.Kg;
    In.Condition=S.Tolerance;
    In.Family=S.Kind;
    In.Impulse=.01*FMath::Abs(FVector::DotProduct(Impulse,N));
    if(OtherMoves)
    {
        In.Other=Other->GetMass();
        if(const int32* Index=Rigid.Find(Other);Index&&Sources[*Index].Sampled)
        {
            const auto& O=Sources[*Index];
            Closing-=O.Velocity+FVector::CrossProduct(O.Spin,P-O.Center);
        }
        else Closing-=Other->GetPhysicsLinearVelocityAtPoint(P);
    }
    const double DV=In.Impulse/FMath::Max(.012,V.Kg);
    const double Approach=-.01*FVector::DotProduct(Closing,N);
    // A toss may travel all the way from the hand to the floor before
    // the first post-release velocity sample, particularly at low frame rate.
    const bool Launched=S.Gather>0.;
    In.Normal=FMath::Max(Approach,Launched||OtherMoves ? FMath::Min(8.,DV*.84) : 0.);
    In.Floor=0;
    auto* Surface=Event.PhysMaterial.Get();
    if(!Surface)if(auto* BI=Other->GetBodyInstance())Surface=BI->GetSimplePhysicalMaterial();
    if(Surface)for(int32 I=0;I<int32(UE_ARRAY_COUNT(Hands.Materials));++I)
        if(Hands.Materials[I].Get()==Surface){In.Floor=I;break;}
    In.Wet=V.Wet;
    const FVector Local=C->GetComponentTransform().InverseTransformPosition(P);
    In.Rim=FMath::Clamp((Local.Z/FMath::Max(.25,V.Half.Z)-.39)*1.74,0.,1.);
    const auto Out=QBrittle::Evaluate(In);
#if !UE_BUILD_SHIPPING
    if(Probe.Enabled&&Probe.Running)
    {
        ++Probe.Hits;
        if(Out.Ratio>Probe.Ratio)
        {
            Probe.Ratio=Out.Ratio;Probe.Joules=Out.Joules;Probe.Floor=In.Floor;
        }
    }
#endif
    if(Out.Loudness<.023 || Out.Ratio<=S.Next.Response.Ratio)return;
    S.Next.Point=P;S.Next.Normal=N;
    S.Next.OnSlab=false;
    S.Next.Support.Reset();
    if(!OtherMoves && N.Z>.92 && Other->GetMobility()==EComponentMobility::Static &&
        Other->GetClass()==UBoxComponent::StaticClass())
    {
        auto* Support=CastChecked<UBoxComponent>(Other);
        const FVector Axis=Support->GetComponentQuat().UnrotateVector(FVector::UpVector).GetAbs();
        if(Axis.GetMax()>.999999)
        {
            const double Top=Support->GetComponentLocation().Z+FVector::DotProduct(Axis,Support->GetScaledBoxExtent());
            if(FMath::Abs(P.Z-Top)<2.7)
            {
                S.Next.SupportZ=Top;
                S.Next.OnSlab=true;
                S.Next.Support=Support;
            }
        }
    }
    S.Next.Incoming=S.Sampled?S.Velocity:Closing;
    S.Next.Response=Out;S.Next.Floor=In.Floor;
}
void FQilanFracture::Audio(FSource& S,bool Failure)
{
    if(!Failure&&(S.SoundAt>Time || S.Next.Response.Loudness<.044))return;
    S.SoundAt=Time+.112;
    FRing R;R.Serial=++No;R.Kind=S.Kind;R.At=S.Next.Point;R.Shatter=Failure;
    R.Time=Time;R.Weight=S.Next.Response.Loudness;
    R.Pitch=FMath::Clamp(Hands.Items[S.Index].Half.Size()/7.35,.51,1.79);
    Events.Add(R);
    if(Events.Num()>10)Events.RemoveAt(0,Events.Num()-10,EAllowShrinking::No);
    Owner.NextSignal=0.f;
}
void FQilanFracture::Begin(double Dt)
{
    Time+=FMath::Clamp(Dt,0.,.5);
    for(auto& S:Sources)
    {
        if(!S.Next.Response.Loudness)continue;
        auto& V=Hands.Items[S.Index];
        if(!V.Broken&&V.Shape.IsValid()&&Hands.Holding!=S.Index)
        {
            const bool Broke=S.Next.Response.Failed&&Shatter(S);
            Audio(S,Broke);
        }
        S.Next={};
    }
    Wear(Dt);
    if(!Events.IsEmpty())Events.RemoveAll([&](const FRing& R){return R.Time+1.12<Time;});
}
#include "QilanWareProbe.inl"

void FQilanFracture::Observe(double Dt)
{
#if !UE_BUILD_SHIPPING
    if(Probe.Enabled)Measure(Dt);
#endif
    for(auto& S:Sources)
    {
        auto& V=Hands.Items[S.Index];
        auto* C=V.Shape.Get();
        S.Gather=FMath::Max(0.,S.Gather-Dt);
        if(V.Broken||!V.Active||!C){S.Sampled=false;continue;}
        S.Center=C->GetCenterOfMass();
        S.Velocity=C->GetPhysicsLinearVelocity();
        S.Spin=C->GetPhysicsAngularVelocityInRadians();
        S.Sampled=true;
        if(Hands.Holding==S.Index)S.Gather=.185;
    }
}
UMaterialInterface* FQilanFracture::Material(const FString& Key)
{
    if(auto* M=Finishes.Find(Key);M&&M->IsValid())return M->Get();
    const FString Path=FString::Printf(TEXT("/Game/Qilan/Materials/MI_%s.MI_%s"),*Key,*Key);
    auto* Instance=LoadObject<UMaterialInterface>(nullptr,*Path);
    if(Instance)Finishes.Add(Key,Instance);
    return Instance;
}
bool FQilanFracture::Shatter(FSource& S)
{
    auto& V=Hands.Items[S.Index];
    const FVector Point=V.Shape->GetComponentTransform().InverseTransformPosition(S.Next.Point);
    double Cost=DBL_MAX;
    const FPattern* Pick=nullptr;
    for(const FPattern& A:S.Modes)
    {
        const double D=FVector::DistSquared(A.Witness,Point)+(A.Grade==S.Next.Response.Grade?0.:100000.);
        if(D<Cost){Pick=&A;Cost=D;}
    }
    if(!Pick || !Read(S,*Pick))
    {
        UE_LOG(LogTemp,Error,TEXT("QILAN_SHARDS invalid stock %s"),*V.ID);
        return false;
    }
    MostRecent=S.Index;
    ++Set;
    UE_LOG(LogTemp,Display,TEXT("QILAN_SHARDS %s finish=%d speed=%.3f m/s energy=%.4f J ratio=%.3f grade=%d pieces=%d"),
        *V.ID,S.Next.Floor,S.Next.Response.Speed,S.Next.Response.Joules,S.Next.Response.Ratio,Pick->Grade,Pick->Count);
    return true;
}

bool FQilanFracture::Read(FSource& S,const FPattern& P)
{
    auto& Item=Hands.Items[S.Index];
    auto* Original=Item.Shape.Get();
    if(Item.Broken||!Original||Hands.Holding==S.Index||Hands.Stowed==S.Index)return false;
    TArray<uint8> Bytes;
    Bytes.SetNumUninitialized(P.Bytes);
    {
        TUniquePtr<FArchive> Stock(IFileManager::Get().CreateFileReader(*QChips::Stock()));
        if(!Stock||Stock->TotalSize()!=Packet)return false;
        Stock->Seek(P.Offset);
        Stock->Serialize(Bytes.GetData(),P.Bytes);
        if(Stock->IsError())return false;
    }
    TArray<UMaterialInterface*> Mat;
    for(const FString& Key:S.Finish)
    {
        UMaterialInterface* M=Material(Key);
        if(!M)return false;
        Mat.Add(M);
    }
    TArray<QChips::FPiece> Pieces;
    QChips::FReader B{Bytes.GetData(),Bytes.GetData()+Bytes.Num()};
    if(B.Scalar<uint32>()!=0x31534851||B.Count(48)!=P.Count)return false;
    double Sum=0.;
    for(int32 I=0;I<P.Count;++I)
    {
        auto& R=Pieces.AddDefaulted_GetRef();
        if(!B.Decode(R,Mat))return false;
        Sum+=R.Fraction;
    }
    if(!B.Ok||B.At!=B.End||FMath::Abs(Sum-1.)>.0001)return false;
    const FTransform Shape=Original->GetComponentTransform();
    FQuat Rotation=Shape.GetRotation();
    // RackTumbler is authored inverted in the upper rack. Its two signs
    // form a proper rotation, never a mirrored convex collision mesh.
    const FVector Scale=Shape.GetScale3D();
    if(Scale.Y<0.&&Scale.Z<0.)Rotation=Rotation*FQuat(FVector::ForwardVector,UE_PI);
    const FVector N=S.Next.Normal;
    const FVector Speed=S.Next.Incoming.GetClampedToMaxSize(783.);
    const double Closing=FMath::Min(752.,S.Next.Response.Speed*100.);
    const FVector Skid=FVector::VectorPlaneProject(Speed,N);
    const FVector Impact=S.Next.Point;
    // At the seam between a baked finish and its bearing, Chaos can report
    // the finish triangle instead of the physics-only box. Recover the finite
    // support once at breakage, never by snapping loose pieces to a global Z.
    if(N.Z>.69)
    {
        for(const auto& Weak:Hands.Colliders)
        {
            auto* Plate=Weak.Get();
            if(!Plate||Plate->GetClass()!=UBoxComponent::StaticClass()||
               Plate->GetMobility()!=EComponentMobility::Static||
               Plate->GetCollisionEnabled()!=ECollisionEnabled::PhysicsOnly)continue;
            const FVector E=Plate->GetScaledBoxExtent();
            if(E.X<3.||E.Y<3.)continue;
            const FVector O=Plate->GetComponentLocation();
            const double Z=O.Z+E.Z;
            // A CCD contact may already be between the two faces of a
            // finish. Accept the top of that same layer, not a lower shelf
            // or a higher unrelated ledge behind the impact.
            if((S.Next.OnSlab&&Z<=S.Next.SupportZ)||Impact.Z-Z>.86||
               Z-Impact.Z>FMath::Min(2.7,E.Z*2.+.06))continue;
            const FQuat Basis=Plate->GetComponentQuat();
            if(FMath::Abs(Basis.GetAxisZ().Z)<.999999)continue;
            const FVector Q=Basis.UnrotateVector(Impact-O).GetAbs();
            if(Q.X>E.X||Q.Y>E.Y)continue;
            S.Next.Support=Plate;S.Next.OnSlab=true;S.Next.SupportZ=Z;
        }
    }
#if !UE_BUILD_SHIPPING
    if(Probe.Enabled)UE_LOG(LogTemp,Display,TEXT("QILAN_BREAK_BASE %s n=%.3f at=%.3f slab=%d z=%.3f"),
        *Item.ID,N.Z,Impact.Z,int32(S.Next.OnSlab),S.Next.SupportZ);
#endif
    const FVector Spin=S.Spin.GetClampedToMaxSize(25.);
    const FVector COM=S.Center;
    Item.Broken=true;
    if(Item.Active)
    {
        Original->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Original->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        Original->SetSimulatePhysics(false);
    }
    Item.Active=false;Item.Wet=0.;
    Original->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    // The lid, painted preserves, kernels, ice and liquid are separate
    // attachments. Keep their original hidden flags across a replacement.
    TArray<USceneComponent*> Children;
    Original->GetChildrenComponents(true,Children);
    S.Covered.Reset();
    for(auto* Part:Children)
    {
        if(!Part||Part->bHiddenInGame)continue;
        S.Covered.Add(Part);
        Part->SetHiddenInGame(true,false);
    }
    Hands.Colliders.RemoveSingleSwap(Item.Shape,EAllowShrinking::No);
    if(Hands.LastBody==S.Index)Hands.LastBody=INDEX_NONE;
    Hands.Markers.Reset();
    if(Hands.Picked==S.Index)Hands.Picked=INDEX_NONE;
    if(Hands.Drinks)Hands.Drinks->BreakVessel(S.Index,Impact,N,Speed);
    // Analytic constraints (the car, lift, curtains, sprayers and tray)
    // also read component transforms. Park the intact, disabled shell far
    // outside the house only after the liquid sampled the actual impact.
    Original->SetWorldLocation(FVector(-2750.-64.*S.Index,-2920.,-1950.),false,nullptr,ETeleportType::TeleportPhysics);
    const double DryKg=Item.Kg;
    // UE clamps each rigid body to at least one gram. Reallocate that small
    // deficit from the other chips, proportionally, before budgeting energy.
    // This never charges the detached liquid to the broken wall.
    const double MinShare=.001/DryKg;
    double Fixed=0.,ScaleMass=1./Sum;
    for(int32 Step=0;Step<Pieces.Num();++Step)
    {
        double Remainder=0.;
        int32 Bound=0;
        for(const auto& R:Pieces)
        {
            if(R.Fraction*ScaleMass<MinShare)++Bound;
            else Remainder+=R.Fraction;
        }
        const double Current=MinShare*Bound;
        if(Current==Fixed||Remainder<=0.||Current>=1.)break;
        Fixed=Current;
        ScaleMass=(1.-Fixed)/Remainder;
    }
    for(auto& R:Pieces)R.Fraction=FMath::Max(MinShare,ScaleMass*R.Fraction);
    // The authored envelope and the individual cut hulls may disagree at
    // a narrow foot. Keep the pieces together when resolving that contact.
    double Raise=0.;
    if(S.Next.OnSlab)
    {
        const FVector Axis=Rotation.UnrotateVector(FVector::UpVector);
        for(const auto& R:Pieces)
        {
            const double Level=Shape.TransformPosition(R.Center).Z-S.Next.SupportZ;
            for(const auto& Cell:R.Hull)
                for(const FVector& V:Cell)Raise=FMath::Max(Raise,-Level-FVector::DotProduct(Axis,V));
        }
        Raise=FMath::Min(Raise,2.7);
    }
    FRandomStream Rand(int32(FCrc::StrCrc32(*Item.ID)^uint32(P.Offset)^uint32(Set*377)));
    // Keep the entire collision response bounded by the incident energy.
    // A small share goes to opening the break, the rest to damping, sliding
    // and tumbling. The cut faces start exactly where the old wall was.
    double Available=.5*DryKg*(.193*Closing*Closing+.317*Skid.SizeSquared());
    double Kinetic=0.;
    TArray<FVector> Linear,Angular;
    for(const auto& R:Pieces)
    {
        const FVector C=Shape.TransformPosition(R.Center);
        const FVector Spread=FVector::VectorPlaneProject(C-Impact,N);
        const double Scatter=(R.Whole?.42:1.)*FMath::Clamp(.62/std::sqrt(6.*R.Fraction+.008),.60,1.56);
        const FVector Radial=(Spread+Rand.VRand()*1.3).GetSafeNormal();
        const FVector Axis=FVector::VectorPlaneProject(Radial,N).GetSafeNormal();
        const double Bounce=Rand.FRandRange(.064f,.202f)*Scatter;
        FVector V=Skid*.51+FVector::CrossProduct(Spin,C-COM)*.26;
        V=FVector::VectorPlaneProject(V,N)+Closing*(N*Bounce+Axis*Scatter*Rand.FRandRange(.108f,.383f));
        FVector W=Spin*.41+Rand.VRand()*Rand.FRandRange(3.f,18.f)*Scatter;
        W=W.GetClampedToMaxSize(27.);
        const double I=R.Half.SizeSquared()*.25;
        Kinetic+=.5*DryKg*R.Fraction*(V.SizeSquared()+I*W.SizeSquared());
        Linear.Add(V);Angular.Add(W);
    }
    const double Share=Kinetic>Available?FMath::Sqrt(Available/FMath::Max(Kinetic,.001)):1.;
    for(int32 I=0;I<Pieces.Num();++I)
    {
        auto& R=Pieces[I];
        const FVector C=Shape.TransformPosition(R.Center);
        const FVector Slide=FVector::VectorPlaneProject(C-Impact,N).GetSafeNormal();
        const FTransform Transform(Rotation,C+N*.083+Slide*.046+FVector::UpVector*Raise);
        UBoxComponent* Body=Hands.Box(R.Half,Transform,true,true,&R.Hull);
        int32 ContactType=S.Kind?6:8;
        if(R.Whole)
        {
            // Loose contents, lid hardware, fibre and cork are not glaze.
            const FString& Face=S.Finish[R.Primary];
            const FString& Key=Item.ID;
            if(Key==TEXT("ReserveBail")||Key==TEXT("BoxSeatCup")||Key.StartsWith(TEXT("Cold"))||
               Face.Contains(TEXT("Steel"))||Face.Contains(TEXT("EnamelLid"))||Face.Contains(TEXT("Bronzed")))ContactType=2;
            else if(Face.Contains(TEXT("Cotton"))||Face.Contains(TEXT("Cord")))ContactType=7;
            else if(Key==TEXT("DiningBerries")||Key==TEXT("DiningCroissant")||Key==TEXT("DiningOrange"))ContactType=14;
            else if(Face.Contains(TEXT("Gasket"))||Face.Contains(TEXT("Cork")))ContactType=10;
            else if(Key==TEXT("VanityCup"))ContactType=11;
            else ContactType=1;
        }
        Body->SetPhysMaterialOverride(Hands.Finish(ContactType));
        Body->SetUseCCD(true);
        Body->SetLinearDamping(.64f);
        Body->SetAngularDamping(2.64f);
        UProceduralMeshComponent* Visual=NewObject<UProceduralMeshComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(Visual);
        Visual->SetMobility(EComponentMobility::Movable);
        Visual->SetupAttachment(Body);
        Visual->SetCanEverAffectNavigation(false);
        Visual->SetGenerateOverlapEvents(false);
        Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Visual->SetCastShadow(true);
        Visual->SetAffectDistanceFieldLighting(false);
        for(int32 J=0;J<R.Sections.Num();++J)
        {
            auto& Layer=R.Sections[J];
            Visual->SetMaterial(J,Layer.Finish);
            Visual->CreateMeshSection(J,Layer.V,Layer.Faces,Layer.N,Layer.UV,Layer.White,Layer.T,false);
        }
        Visual->RegisterComponent();
        Body->SetSimulatePhysics(true);
        Body->SetMassOverrideInKg(NAME_None,float(DryKg*R.Fraction),true);
        Body->SetPhysicsLinearVelocity(Linear[I]*Share);
        Body->SetPhysicsAngularVelocityInRadians(Angular[I]*Share);
        Body->WakeAllRigidBodies();
        auto& F=Chips.AddDefaulted_GetRef();
        F.Parent=S.Index;F.Body=Body;F.Mesh=Visual;
        F.Support=S.Next.Support;
        if(const auto* Hull=Cast<UQilanEnvelope>(Body))F.LastBase=Transform.GetLocation().Z-Hull->LowerExtent();
    }
    return true;
}

void FQilanFracture::Clear(int32 Index)
{
    for(int32 J=Chips.Num()-1;J>=0;--J)
    {
        const auto& F=Chips[J];
        if(Index!=INDEX_NONE&&Index!=F.Parent)continue;
        if(auto* M=F.Mesh.Get())M->DestroyComponent();
        if(auto* Body=F.Body.Get())
        {
            Hands.Colliders.RemoveSingleSwap(F.Body,EAllowShrinking::No);
            Body->DestroyComponent();
        }
        Chips.RemoveAtSwap(J,1,EAllowShrinking::No);
    }
}
void FQilanFracture::Restore(int32 Index)
{
    if(!Hands.Items.IsValidIndex(Index))return;
    auto& Item=Hands.Items[Index];
    if(!Item.Broken||!Item.Shape.IsValid())return;
    Clear(Index);
    Item.Broken=false;
    Hands.Reset(Item);
    Item.Shape->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Hands.Colliders.AddUnique(Item.Shape);
    if(Hands.Drinks)Hands.Drinks->ReturnVessel(Index);
    for(auto& S:Sources)if(S.Index==Index)
    {
        S.Next={};S.Sampled=false;S.Gather=0.;
        S.Spin=S.Velocity=FVector::ZeroVector;
        for(auto& Weak:S.Covered)if(auto* Component=Weak.Get())Component->SetHiddenInGame(false,false);
        S.Covered.Reset();
    }
}
void FQilanFracture::Wear(double Dt)
{
    for(auto& Chip:Chips)
    {
        auto* C=Chip.Body.Get();if(!C)continue;
        Chip.Age+=Dt;
        if(!C->IsAnyRigidBodyAwake())continue;
        // Rotating, thin arcs can cross a static panel in the last angular
        // fraction of a substep even with CCD. Enforce the unilateral contact
        // only on the particular finite surface that broke this object. Once
        // clear of its edge, the chip must remain free to drop to a lower floor.
        if(auto* Slab=Chip.Support.Get())
        {
            if(const auto* Arc=Cast<UQilanEnvelope>(C))
            {
                const FVector O=Slab->GetComponentLocation();
                const FVector Half=Slab->GetScaledBoxExtent();
                const FQuat Basis=Slab->GetComponentQuat();
                const FVector Axis=Basis.UnrotateVector(FVector::UpVector).GetAbs();
                const double Top=O.Z+FVector::DotProduct(Axis,Half);
                const double Lowest=C->GetComponentLocation().Z-Arc->LowerExtent();
                const double Over=Top-Lowest;
                if(Over>.048 && Chip.LastBase>=Top-.09)
                {
                    const FVector Foot=Arc->Sole();
                    const FVector Local=Basis.UnrotateVector(FVector(Foot.X,Foot.Y,Top)-O).GetAbs();
                    if(Local.X<=Half.X+.0001 && Local.Y<=Half.Y+.0001 && Local.Z<=Half.Z+.0001)
                    {
                        // Positional stabilization only. No tangential impulse
                        // and no additional restitution after the Chaos solve.
                        C->SetWorldLocation(C->GetComponentLocation()+FVector(0.,0.,Over-.018),false,nullptr,ETeleportType::TeleportPhysics);
#if !UE_BUILD_SHIPPING
                        if(Probe.Enabled&&Over>.35)
                            UE_LOG(LogTemp,Display,TEXT("QILAN_BREAK_SWEPT age=%.3f sink=%.3f after=%.3f"),
                                Chip.Age,Over,Top+Arc->LowerExtent()-C->GetComponentLocation().Z);
#endif
                        const FVector Incoming=C->GetPhysicsLinearVelocity();
                        if(Incoming.Z<-.5)C->SetPhysicsLinearVelocity(FVector(Incoming.X,Incoming.Y,0.));
                    }
                    else Chip.Support.Reset();
                }
                Chip.LastBase=C->GetComponentLocation().Z-Arc->LowerExtent();
                if(Chip.LastBase<Top-.25)Chip.Support.Reset();
            }
        }
        FVector V=C->GetPhysicsLinearVelocity(),W=C->GetPhysicsAngularVelocityInRadians();
        if(V.SizeSquared()>FMath::Square(1020.))C->SetPhysicsLinearVelocity(V.GetClampedToMaxSize(1020.));
        if(W.SizeSquared()>FMath::Square(37.))C->SetPhysicsAngularVelocityInRadians(W.GetClampedToMaxSize(37.));
        Chip.Quiet=V.SizeSquared()<3.1&&W.SizeSquared()<.77?Chip.Quiet+Dt:0.;
        if(Chip.Quiet>.56)
        {
            C->PutAllRigidBodiesToSleep();
            Chip.Quiet=0.;
        }
    }
    // Bound the number of detached bodies for unattended sessions. Preserve
    // the broken state and all spills even when retiring the oldest debris.
    while(Chips.Num()>156)
    {
        int32 First=0;
        for(int32 K=1;K<Chips.Num();++K)if(Chips[K].Age>Chips[First].Age)First=K;
        Clear(Chips[First].Parent);
    }
}
void FQilanFracture::Reset()
{
    Clear(INDEX_NONE);
    for(auto& S:Sources)
    {
        Restore(S.Index);
        S.Sampled=false;S.Next={};S.Gather=0.;
    }
    MostRecent=INDEX_NONE;Conflict=INDEX_NONE;
    Events.Reset();Owner.NextSignal=0.f;
}
bool FQilanFracture::Input(const FString& Op)
{
    if(Op==TEXT("frag_sweep"))Clear(INDEX_NONE);
    else if(Op==TEXT("frag_home"))
    {
        if(Hands.Holding>=0||Hands.TestingDrops||Hands.Pull.Active())return true;
        Clear(INDEX_NONE);
        Conflict=INDEX_NONE;
        MostRecent=INDEX_NONE;
        ++Report;
        for(auto& S:Sources)
        {
            if(!Hands.Items[S.Index].Broken)continue;
            const int32 Other=Hands.ReturnConflict(S.Index);
            if(Other>=0)
            {
                Conflict=Other;
                MostRecent=S.Index;
                continue;
            }
            Restore(S.Index);
        }
    }
    else return false;
    Owner.NextSignal=0.f;
    return true;
}
FString FQilanFracture::Status(int32 Tracking)const
{
    if(Sources.IsEmpty())return FString();
    bool Fragile=false;
    int32 Missing=0;
    for(const auto& S:Sources)
    {
        if(Hands.Items[S.Index].Broken)++Missing;
        Fragile|=Tracking==S.Index;
    }
    const FString Last=Hands.Items.IsValidIndex(MostRecent)?Hands.Items[MostRecent].ID:FString();
    const FString Blocker=Hands.Items.IsValidIndex(Conflict)?Hands.Items[Conflict].ID:FString();
    FString Text=FString::Printf(TEXT(",\"frag\":{\"request\":%d,\"blocked\":\"%s\",\"t\":%d,\"lost\":%d,\"chips\":%d,\"set\":%d,\"last\":\"%s\",\"s\":["),
        Report,*Blocker,int32(Fragile),Missing,Chips.Num(),Set,*Last);
    for(int32 I=0;I<Events.Num();++I)
    {
        const auto& A=Events[I];
        if(I)Text+=TEXT(",");
        Text+=FString::Printf(TEXT("[%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.2f,%.3f]"),
            A.Serial,A.Kind,int32(A.Shatter),A.Weight,A.At.X*.01,A.At.Y*.01,A.At.Z*.01,A.Pitch,Time-A.Time);
    }
    Text+=TEXT("],\"c\":[");
    FVector At;float Force,Wet;
    if(Owner.Cloth&&Owner.Cloth->GripSignal(At,Force,Wet))
        Text+=FString::Printf(TEXT("%.3f,%.3f,%.3f,%.3f,%.3f"),At.X*.01,At.Y*.01,At.Z*.01,Force,Wet);
    return Text+TEXT("]}");
}
