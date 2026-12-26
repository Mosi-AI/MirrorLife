#include "QilanDrinks.h"
#include "QilanIce.h"
#include "QilanSprig.h"
#include "QilanLids.h"
#include "QilanFirstMoment.h"
#include "QilanHandling.h"
#include "QilanGrip.h"
#include "QilanTartine.h"
#include "QilanPawn.h"
#include "QilanHome.h"
#include "QilanEnvelope.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace QTea
{
    FVector XYZ(const TSharedPtr<FJsonValue>& V)
    {
        const auto& R=V->AsArray();
        return FVector(R[0]->AsNumber(),R[1]->AsNumber(),R.Num()>2?R[2]->AsNumber():0.);
    }
    double Density(int32 Type,const QPour::Mix& Drink)
    {
        return QImmerse::FreshKgPerMl*(1.+Drink.Extra(Type)*Drink.Ratio());
    }
    FVector Flat(FVector V){V.Z=0.;return V.GetSafeNormal();}
}

FQilanDrinks::FQilanDrinks(FQilanHands& H):Hands(H),Owner(H.Owner){}
void FQilanDrinks::Add(int32 Body,const TSharedPtr<FJsonObject>& Data,const FVector& Correction)
{
    const auto& A=Data->GetArrayField(TEXT("vessel"));
    if(A.Num()<8 || !Hands.Items.IsValidIndex(Body) || Contains(Body))return;
    FCup C;
    C.Body=Body;C.Pivot=QTea::XYZ(A[0])-Correction;
    for(const auto& E:A[1]->AsArray())
    {
        const auto& Sample=E->AsArray();
        if(!C.Shape.Add(Sample[0]->AsNumber(),Sample[1]->AsNumber()))
        {
            UE_LOG(LogTemp,Error,TEXT("QILAN_VESSEL invalid cavity %s"),*Hands.Items[Body].ID);return;
        }
    }
    if(C.Shape.N<2)return;
    C.Start=FMath::Clamp(A[2]->AsNumber(),0.,C.Shape.Capacity);
    C.Dry=A[3]->AsNumber();C.Original=int32(A[4]->AsNumber());
    C.Spout=QTea::XYZ(A[5]);C.Shape.Orifice=A[6]->AsNumber();
    C.Handle=QTea::XYZ(A[7]);
    // Optional, versioned moment measured from this exact dry mesh. In
    // particular, the offset is already relative to the collision box.
    if(C.Shape.Orifice<=0. && A.Num()>8 && A[8].IsValid() && A[8]->Type==EJson::Array)
    {
        const auto& Record=A[8]->AsArray();
        const auto Numeric=[](const TSharedPtr<FJsonValue>& X)
        {return X.IsValid() && X->Type==EJson::Number && FMath::IsFinite(X->AsNumber());};
        if(Record.Num()==3 && Numeric(Record[0]) && Record[0]->AsNumber()==1. &&
           Numeric(Record[1]) && Record[2].IsValid() && Record[2]->Type==EJson::Array)
        {
            const auto& Offset=Record[2]->AsArray();
            if(Offset.Num()==3 && Numeric(Offset[0]) && Numeric(Offset[1]) && Numeric(Offset[2]))
            {
                const auto& Half=Hands.Items[Body].Half;
                const double CC=Record[1]->AsNumber();
                const FVector Local=QTea::XYZ(Record[2]);
                if(CC>0. && CC+C.Shape.Capacity<8.*Half.X*Half.Y*Half.Z &&
                   FMath::Abs(Local.X)<Half.X && FMath::Abs(Local.Y)<Half.Y && FMath::Abs(Local.Z)<Half.Z)
                {
                    C.SolidMl=CC;
                    C.EmptyCentre=Local;
                }
            }
        }
    }
    if(Data->HasField(TEXT("spoutLid")))C.Lid=FQilanLids::Read(Data);
    Cups.Add(MoveTemp(C));
}
void FQilanDrinks::AddArt(UPrimitiveComponent* Object,const FString& ID){Art.Add(ID,Object);}
FQilanDrinks::FCup* FQilanDrinks::Cup(int32 Body)
{
    return Cups.FindByPredicate([Body](const FCup& C){return C.Body==Body;});
}
#include "QilanSteamLink.inl"
#include "QilanTablecare.inl"

bool FQilanDrinks::Sample(int32 Body,FTransform& Base,double& DryKg,double& Ml,double& CapacityMl)const
{
    Base=FTransform::Identity;DryKg=Ml=CapacityMl=0.;
    if(!Hands.Items.IsValidIndex(Body) || Hands.Items[Body].Broken || !Hands.Items[Body].Shape.IsValid())return false;
    const auto* C=Cups.FindByPredicate([Body](const FCup& V){return V.Body==Body;});
    if(!C)return false;
    Base=Frame(*C);DryKg=C->Dry;Ml=C->Drink.Ml;CapacityMl=C->Shape.Capacity;
    return true;
}
int32 FQilanDrinks::CarryCheck(int32 Index)const
{
    const auto* V=Cups.FindByPredicate([Index](const FCup& C){return C.Body==Index;});
    if(!V)return 0;
    if(V->Lid && !V->Lid->Shut())return 4;
    if(V->Bath.Any() || (V->Drink.Ml>.01 && (!V->Lid || !V->Lid->Bottle())))return 6;
    if(V->Pouring || V->Incoming>Now)return 9;
    return 0;
}
bool FQilanDrinks::Contains(int32 Body)const
{
    return Body>=0&&Cups.ContainsByPredicate([Body](const FCup& C){return C.Body==Body;});
}
FTransform FQilanDrinks::Frame(const FCup& C)const
{
    return FTransform(C.Pivot)*Hands.Items[C.Body].Shape->GetComponentTransform();
}
void FQilanDrinks::Setup(const TSharedPtr<FJsonObject>& World)
{
    if(Cups.IsEmpty())return;
    GroundFit.Deck.clear();
    if(World && World->HasField(TEXT("floorFit")))
    {
        const auto& Fit=World->GetObjectField(TEXT("floorFit"));
        const int32 First=Fit->GetIntegerField(TEXT("first"));
        const int32 Count=Fit->GetIntegerField(TEXT("count"));
        if(Fit->GetIntegerField(TEXT("version"))==1 && First>=0 && Count>0 &&
           First<=Owner.HandSupports.Num()-Count)
        {
            for(int32 I=First;I<First+Count;++I)
            {
                const auto& B=Owner.HandSupports[I];
                GroundFit.Add(B.Center.X,B.Center.Y,B.Center.Z,B.Half.X,B.Half.Y,B.Half.Z,B.C,B.S);
            }
            GroundFit.Prepare();
            UE_LOG(LogTemp,Display,TEXT("QILAN_RUNOFF grade=%d"),int32(GroundFit.Deck.size()));
        }
    }
    int32 Count=0;
    for(auto& C:Cups)
    {
        const auto& Item=Hands.Items[C.Body];
        if(C.Lid && !C.Lid->Bind(Item.Shape.Get(),C.Pivot,Art)){
            UE_LOG(LogTemp,Error,TEXT("QILAN_LID missing layers %s"),*Item.ID);
            C.Lid.Reset();
        }
        Art.MultiFind(Item.ID,C.Artwork);
        for(auto& A:C.Artwork)if(A.IsValid()){
            A->AttachToComponent(Item.Shape.Get(),FAttachmentTransformRules::KeepWorldTransform);
            Count++;
        }
    }
    BindPumps();BindTable(World);
    Art.Empty();
    Rain=Drawable(false);Sheen=Drawable(true);
    Ready=Rain.IsValid()&&Sheen.IsValid();
    Reset();
    UE_LOG(LogTemp,Display,TEXT("QILAN_VESSELS count=%d layers=%d total=%.3f mL material=%d"),Cups.Num(),Count,Initial,int32(Ready));
}
void FQilanDrinks::Reset()
{
    Release();Grip(0.,true);Dry(0.,true);
    Film=QFilm::Grid();Queue.Reset();Air.Reset();Spouts.Reset();Edges.Reset();Splash.Reset();Drain={};Reservoir={};
    ResetPad();ResetPumps();ResetTea();
    if(Owner.Pots)Owner.Pots->Reset();
    Initial=Added=OnFloor=InAir=InCups=Error=Dumped=Received=0.;
    StepTime=DrawTime=LogTime=Now=Recently=0.;
    VesselVapourMl=0.;RetiredTea=0.;Sipped={};
    HasWater=false;Thread=0;Metered=0;
    if(Rain.IsValid())Rain->ClearAllMeshSections();
    if(Sheen.IsValid())Sheen->ClearAllMeshSections();
    for(auto& C:Cups)
    {
        if(C.Lid)C.Lid->Reset();
        C.Bath=QIce::Bath{};
        C.Oscillation={};C.Type=C.Original;C.Drink={};C.Drink.Add(C.Start,C.Type?C.Start:0.,C.Type);Initial+=C.Start;
        C.Boil.Reset(C.Dry);
        C.HeatView={};
        C.LastKg=C.Dry+C.Start*QTea::Density(C.Type,C.Drink);
        Hands.Items[C.Body].Kg=C.LastKg;
        Balance(C,Frame(C).InverseTransformVectorNoScale(FVector::UpVector),true);
        C.Ready=C.Live=C.Pouring=false;
        // This chilled serving has no baked duplicate. Its first visible
        // surface already uses the live vessel geometry and the reset ledger.
        if(Hands.Items[C.Body].ID==TEXT("RimeTumbler") && C.Start>.0)
            C.Ready=C.Live=true;
        C.Waterline={};C.Pocket={};C.bSampled=false;C.PeakWet=0.;
        C.LastPos=Frame(C).GetLocation();C.LastSpeed=C.Acceleration=FVector::ZeroVector;
        C.LastLevel=-1.;C.LastDye=-1.;C.Still=C.Angle=C.Incoming=C.Strong=0.;C.Stream=0;
        if(C.Surface.IsValid())C.Surface->ClearAllMeshSections();
        // Keep the same physical cap, foam, material and UV frame before
        // and after grabbing a prepared drink. Lids retain their own inserts.
        C.Prepared=Ready && !C.Lid && !C.Artwork.IsEmpty() && C.Start>.002 && C.Shape.Orifice<=0.;
        if(C.Prepared)
        {
            const FVector Up=Frame(C).InverseTransformVectorNoScale(FVector::UpVector).GetSafeNormal();
            C.Head=C.Shape.PlaneFor(Up.Z,C.Drink.Ml);C.Incoming=-1.;
            DrawFill(C,Up,C.Head);
            C.Prepared=C.Live=C.Surface.IsValid() && C.Surface->GetNumSections()>0;
            if(C.Live){C.LastN=Up;C.LastLevel=C.Drink.Ml;C.LastDye=C.Drink.Ratio();}
        }
        for(auto& A:C.Artwork)if(A.IsValid())A->SetVisibility(!C.Prepared);
    }
    InCups=Initial;ResetTable();
}

// Decant into the same parcel and film solver used by the faucets and pours.
// Released ice has a separate mass and must not be accounted as drink twice.
void FQilanDrinks::BreakVessel(int32 Index,const FVector& Point,const FVector& Normal,const FVector& Velocity)
{
    FCup* Vessel=Cup(Index);
    if(!Vessel)return;
    FCup& C=*Vessel;
    const FTransform Placement=Frame(C);
    if(Owner.Ice)Owner.Ice->Unseat(Index,Placement,Velocity,Normal);
    BreakTea(C,Placement,Velocity);
    const double OriginalMl=C.Drink.Ml;
    const int32 Total=FMath::Clamp(FMath::CeilToInt(OriginalMl/2.75),8,140);
    const FVector Basis=FVector::VectorPlaneProject(Velocity,Normal).GetClampedToMaxSize(517.);
    const FVector Up=Normal.GetSafeNormal(1.e-9,FVector::UpVector);
    FVector X,Y;Up.FindBestAxisVectors(X,Y);
    // Start each parcel on the free side of the impacted support. A downward
    // release preserves the correct floor even on shelves and tilted surfaces.
    const FVector Mid=Placement.GetLocation();
    const double Elevation=FMath::Max(.55,FVector::DotProduct(Mid-Point,Up));
    const FVector Base=Point+Up*Elevation;
    const double Throw=FMath::Clamp(.32*Velocity.Size(),24.,166.);
    const double Temperature=C.Bath.Heat.Celsius;
    FRandomStream Sequence(Index*1789+int32(OriginalMl*100.));
    for(int32 I=0;I<Total && C.Drink.Ml>1.e-8;++I)
    {
        const double Phi=2.39996323*I+.227*Index;
        const FVector Radial=X*FMath::Cos(Phi)+Y*FMath::Sin(Phi);
        const double Mass=C.Drink.Ml/(Total-I);
        const auto Liquid=C.Drink.Take(Mass);
        const FVector P=FMath::Lerp(Mid,Base,.32)+Radial*Sequence.FRandRange(.003f,1.12f);
        const FVector V=Basis*.43+Radial*(Throw*Sequence.FRandRange(.11f,1.08f))+
            Up*(Throw*Sequence.FRandRange(-.36f,.88f));
        Shoot(Index,C.Type,P,V,Liquid,FMath::Clamp(.24*std::cbrt(Mass),.083,.393),0,0,Temperature);
        Dumped+=Liquid.Ml;
    }
    RetiredTea+=C.Drink.Infusion;
    C.Drink={};C.Bath={};C.Waterline={};C.Pocket={};C.Oscillation={};
    C.LastKg=C.Dry;Hands.Items[Index].Kg=C.Dry;
    C.HeatView={};C.Ready=C.Live=C.Prepared=C.Pouring=false;
    C.bSampled=false;C.PeakWet=0.;C.Angle=0.;C.TrimMl=-1.;
    C.Strong=0.;C.Stream=0;C.Incoming=-1.;
    if(C.Surface.IsValid())C.Surface->ClearAllMeshSections();
    for(auto& A:C.Artwork)if(A.IsValid())A->SetVisibility(false);
    Recently=Now+2.23;DrawTime=0.;
    UE_LOG(LogTemp,Display,TEXT("QILAN_BURST %s released=%.5f mL"),*Hands.Items[Index].ID,OriginalMl);
}
void FQilanDrinks::ReturnVessel(int32 Index)
{
    auto* C=Cup(Index);if(!C)return;
    if(C->Lid)C->Lid->Reset();
    C->Ready=true;C->Live=true;C->LastLevel=C->LastDye=-1.;
    C->Incoming=-1.;C->Still=0.;C->LastPos=Frame(*C).GetLocation();
    C->LastSpeed=C->Acceleration=FVector::ZeroVector;
    RetiredTea+=C->Boil.TeaTrace;
    C->LastN=FVector::UpVector;C->Bath={};C->Boil.Reset(C->Dry);
    if(C->Surface.IsValid())C->Surface->ClearAllMeshSections();
    for(auto& A:C->Artwork)if(A.IsValid())A->SetVisibility(false);
    Balance(*C,Frame(*C).InverseTransformVectorNoScale(FVector::UpVector),true);
}

void FQilanDrinks::SetTilt(bool Down){Press(Down);Tip=Down && Contains(Hands.Holding);}
void FQilanDrinks::Release(){Press(false);Tilt=Aligned=0.;Tip=false;Moving=-1;TakeTime=1.;}

void FQilanDrinks::TakeSlack(const FVector& Offset)
{
    // The click ray starts on the glaze. Its normal stopping point is
    // nearer the observer. Remove that initial offset with a minimum-jerk
    // trajectory, without filtering subsequent intentional pointer travel.
    // Max lateral acceleration of this quintic is 5.774 * dx / T^2.
    GripDelta=Offset;
    TakeSpan=FMath::Clamp(FMath::Sqrt(5.774*Offset.Size2D()/114.),.45,.84);
    TakeTime=0.;
}

void FQilanDrinks::GuideLift(FVector& Grip,double Seconds)
{
    if(TakeTime>=1.)return;
    TakeTime=FMath::Min(1.,TakeTime+FMath::Clamp(Seconds,0.,.10)/TakeSpan);
    const double S=TakeTime;
    Grip+=GripDelta*(1.-S*S*S*(10.+S*(-15.+6.*S)));
}
FRotator FQilanDrinks::Wrist(const FRotator& Target,double Dt)
{
    FCup* C=Cup(Hands.Holding);
    if(!C)return Target;
    if(Moving!=C->Body){Moving=C->Body;Tilt=Aligned=0.;}
    // Aim to the right of the sight line so the cup does not hide the jet.
    // Turn by the short arc when a spout or a cup handle constrains the hand.
    const double Aim=Owner.GetActorRotation().Yaw+77.;
    const FVector Guide=C->Spout.IsNearlyZero()?-C->Handle:C->Spout;
    const double Turn=Guide.IsNearlyZero()?0.:FMath::FindDeltaAngleDegrees(Target.Yaw+Guide.Rotation().Yaw,Aim);
    const double Delta=FMath::FindDeltaAngleDegrees(Aligned,Turn);
    if(Tip || FMath::Abs(Aligned)>.001)Aligned+=FMath::Clamp(Delta,-173.*Dt,173.*Dt);
    const double Maximum=Tip?(C->Lid?C->Lid->Limit(C->Drink.Ml/C->Shape.Capacity):111.):0.;
    const double TurnRate=(Tip?(Tilt<42.?44.:66.):126.);
    if(!Tip || Guide.IsNearlyZero() || FMath::Abs(Delta)<33. || Tilt<4.)Tilt=FMath::FInterpConstantTo(Tilt,Maximum,Dt,TurnRate);
    // Right an overturned cup gently when it is lifted from the ground.
    const FQuat Yaw=FRotator(0.,Target.Yaw+Aligned,0.).Quaternion();
    const FQuat Righting=FRotator(0.,Target.Yaw,0.).Quaternion().Inverse()*Target.Quaternion();
    const FVector Away=FRotator(0.,Aim,0.).Vector();
    const FQuat TipQ(FVector::CrossProduct(FVector::UpVector,Away),FMath::DegreesToRadians(Tilt));
    FQuat Returned=FQuat::Slerp(Righting,FQuat::Identity,FMath::Min(1.,Dt*2.63));
    const FRotator Save=(FRotator(0.,Target.Yaw,0.).Quaternion()*Returned).Rotator();
    Hands.Initial.Pitch=Save.Pitch;Hands.Initial.Roll=Save.Roll;
    return (TipQ*Yaw*Returned).GetNormalized().Rotator();
}

FQilanDrinks::FRing FQilanDrinks::Intercept(const FVector& Start,const FVector& End,int32 Skip)const
{
    FRing Best;
    for(int32 I=0;I<Cups.Num();I++){
        const auto& C=Cups[I];
        if(Hands.Items[C.Body].Broken || C.Body==Skip || (C.Shape.Orifice>0. && (!C.Lid || !C.Lid->Open())))continue;
        if(C.Waterline.Open() && C.Waterline.Level>=C.Waterline.High)continue;
        const FTransform T=Frame(C);
        if(T.GetUnitAxis(EAxis::Z).Z<.13)continue;
        const auto& Lip=C.Shape.Rim();
        const FVector A=T.InverseTransformPosition(Start),B=T.InverseTransformPosition(End);
        if(A.Z<B.Z+.0001 || A.Z<Lip.H-.015 || B.Z>Lip.H)continue;
        const double U=FMath::Clamp((A.Z-Lip.H)/(A.Z-B.Z),0.,1.);
        if(U>=Best.Param)continue;
        const FVector L=A+(B-A)*U;
        if(L.SizeSquared2D()>FMath::Square(Lip.R-(C.Lid?.37:.066)))continue;
        if(C.Lid && C.Lid->Blocks(A,L))continue;
        Best.Index=I;Best.Param=U;Best.Position=T.TransformPosition(L);
    }
    return Best;
}
void FQilanDrinks::Fill(FCup& C,QPour::Mix Q,int32 Type,double Degrees)
{
    C.Ready=true;C.Still=0.;
    const double Pre=C.Drink.Ml;
    const double RinseFeed=Q.Dye<=Q.Ml*.04?Q.Ml-Q.Dye:0.;
    const double Remain=FMath::Max(0.,C.Shape.Capacity-C.Bath.Filled(Pre));
    auto Into=Q.Take(Remain);
    if(Owner.Ice)Owner.Ice->Incoming(C,Into,Type,Degrees);
    C.Drink.Add(Into);
    if(RinseFeed>0.)RinseInside(C,RinseFeed);
    if(Into.Ml>.001)C.Prepared=false;
    C.Type=C.Drink.Dominant(C.Drink.Ml>Into.Ml?C.Type:Type);C.Incoming=Now+.163;Received+=Into.Ml;
    // Tiny capillary waves where the incoming thread strikes the pool.
    C.Oscillation.U+=FMath::Clamp(Into.Ml*.019,0.,.16)*FMath::Cos(Now*31.);
    if(Q.Ml>0. && C.Waterline.Open())
    {
        Reservoir.Post({0.,Q});
        Recently=Now+1.7;
        return;
    }
    if(Q.Ml>.0){
        const FTransform T=Frame(C);
        FVector Low=QTea::Flat(-T.InverseTransformVectorNoScale(FVector::UpVector));
        if(Low.IsNearlyZero())Low=FVector(.83,.56,0.);
        FVector P=T.TransformPosition(Low*(C.Shape.Rim().R+.35)+FVector(0,0,C.Shape.Rim().H));
        Shoot(C.Body,Type,P,T.TransformVectorNoScale(Low)*23.+FVector(0,0,-7.),Q,.164,0,0,Degrees);
    }
    if(Q.Ml>0.)Dampen(C.Body,Frame(C).TransformPosition(FVector(0,0,C.Shape.Rim().H)),Q.Ml);
    Recently=Now+1.7;
}
bool FQilanDrinks::CatchWater(const FVector& RimSource,const FVector& BowlImpact,double RateMlPerSec,double Seconds,FVector& HitPoint)
{
    if(!Ready || RateMlPerSec<=0. || Seconds<=0.)return false;
    auto Hit=Intercept(RimSource,BowlImpact,-1);
    if(Hit.Index<0)return false;
    auto& C=Cups[Hit.Index];
    const double Feed=RateMlPerSec*Seconds;
    const double Before=C.Drink.Ml;
    Added+=Feed;Fill(C,{Feed,0.},0);
    if(C.TeaSlot>=0)
    {
        const double HeadCm=FMath::Max(0.,RimSource.Z-Hit.Position.Z);
        const auto Aim=(BowlImpact-RimSource).GetSafeNormal(1.e-9,-FVector::UpVector);
        TeaImpact(C,Hit.Position,Aim*FMath::Sqrt(2.*QPour::Gravity*HeadCm),C.Drink.Ml-Before,18.);
    }
    const FTransform T=Frame(C);
    const FVector N=T.InverseTransformVectorNoScale(FVector::UpVector);
    const FVector Lip=T.InverseTransformPosition(Hit.Position);
    // Hands tick before the taps. Use the tilted free surface already drawn
    // for this frame, avoiding a gap one feed increment high at low FPS.
    const bool Shown=C.Live && C.LastLevel>=.002 && FVector::DotProduct(C.LastN,N)>.5;
    const FVector Normal=Shown?C.LastN:N;
    const double D=Shown?C.Head:C.Shape.PlaneFor(N.Z,C.Bath.Filled(C.Drink.Ml));
    const double ToPool=(FVector::DotProduct(Normal,Lip)-D)/FVector::DotProduct(Normal,N);
    const double Depth=C.Shape.ThreadDepth(Lip.X,Lip.Y,Lip.Z,N.X,N.Y,N.Z,ToPool);
    HitPoint=Hit.Position-FVector(0,0,Depth);
    return true;
}

bool AQilanPawn::CatchWater(const FVector& RimSource,const FVector& BowlImpact,double RateMlPerSec,double Seconds,FVector& HitPoint)
{
    return Hands&&Hands->Drinks&&Hands->Drinks->CatchWater(RimSource,BowlImpact,RateMlPerSec,Seconds,HitPoint);
}

// First moments of the actual liquid below the hydrostatic plane.
// Fluid oscillations drive the shader and outlet separately. Feeding the
// spring acceleration back into the mass offset would excite the handle.
void FQilanDrinks::Balance(FCup& C,const FVector& N,bool bInitialize)
{
    if(C.SolidMl<=0.)return;
    auto& V=Hands.Items[C.Body];
    const double BoxMl=8.*V.Half.X*V.Half.Y*V.Half.Z;
    // Full external envelope for entry splash and drag only. Displace()
    // supplies actual sub-surface volume independently of the cup's mass.
    if(BoxMl>1.e-8)V.Volume=FMath::Clamp((C.SolidMl+C.Shape.Capacity)/BoxMl,0.,1.);
    if(!bInitialize)
    {
        if(C.Drink.Ml>.001 && Now<C.NextBalance)return;
        if(FMath::Abs(C.Drink.Ml-C.TrimMl)<.00001 &&
           (C.Drink.Ml<.001 || FVector::DistSquared(C.TrimN,N)<.000036))return;
    }
    C.NextBalance=Now+.042;
    C.TrimN=N;C.TrimMl=C.Drink.Ml;
    FVector Next=C.EmptyCentre;
    if(C.Drink.Ml>.00001)
    {
        const double Nz=FMath::Clamp(N.Z,-1.,1.);
        const double Head=C.Shape.PlaneFor(Nz,C.Bath.Filled(C.Drink.Ml));
        const auto L=QFirstMoment::Below(C.Shape,Nz,Head);
        const FVector InPlane=FVector(N.X,N.Y,0.).GetSafeNormal();
        const FVector Centre=C.Pivot+InPlane*L.Radial+FVector(0.,0.,L.Z);
        const double LiquidKg=C.Drink.Ml*QTea::Density(C.Type,C.Drink);
        Next=(C.EmptyCentre*C.Dry+Centre*LiquidKg)/(C.Dry+LiquidKg);
    }
    if(C.Bath.Grams>0.)
    {
        // Subtract displaced liquid at the immersed centroid before adding
        // the actual mass of the solid, including any dry ice above water.
        auto Point=[&](QIce::Point P){return C.Pivot+FVector(P.X,P.Y,P.Z);};
        const double Rho=QTea::Density(C.Type,C.Drink),IceKg=C.Bath.Grams*.001;
        const double Total=C.Dry+C.Drink.Ml*Rho,Offset=C.Bath.Displaced*Rho;
        if(C.Drink.Ml>.00001 && Offset>0.)
        {
            const FVector Centre=(Next*Total-C.EmptyCentre*C.Dry)/(C.Drink.Ml*Rho);
            Next+=(Centre-Point(C.Bath.Submerged))*(Offset/Total);
        }
        Next=(Next*Total+Point(C.Bath.Centre)*IceKg)/(Total+IceKg);
    }
    if(!bInitialize && V.Active && FVector::DistSquared(Next,V.MassShift)<.000064)return;
    V.MassShift=Next;
    if(V.Active && V.Shape.IsValid())
        V.Shape->SetCenterOfMass(Next-V.NaturalCentre);
}

// Called only for a submerged rigid item. A negative result leaves the
// original rigid-body calculation in place for unrelated objects and pots.
double FQilanDrinks::Displace(int32 Body,double LevelCm,double Covered)
{
    FCup* C=Ready?Cup(Body):nullptr;
    if(!C || C->SolidMl<=0. || C->Shape.Orifice>0.)return -1.;
    const FTransform T=Frame(*C);
    C->Waterline=QImmerse::Sample(C->Shape,C->SolidMl,Covered,T.GetUnitAxis(EAxis::Z).Z,
                                LevelCm-T.GetLocation().Z);
    C->bSampled=C->Waterline.Wet>0.;
    return C->bSampled?C->Waterline.Displaced:-1.;
}

void FQilanDrinks::Exchange(FCup& C,double Dt)
{
    const auto& V=Hands.Items[C.Body];
    if(!C.bSampled || !V.Active || V.Wet<=0.)C.Waterline={};
    C.bSampled=false;
    const auto& Line=C.Waterline;
    if(Line.Wet>0.)C.PeakWet=FMath::Max(C.PeakWet,Line.Wet);
    else if(C.PeakWet>0.)
    {
        // The existing finish/traction system owns the residual exterior
        // wetting. Do not put a second copy of it in the drink inventory.
        if(V.Active && C.PeakWet>.018)
        {
            const double Depth=C.Shape.Rim().H-C.Shape.P[0].H;
            const FVector Spot=Frame(C).TransformPosition(FVector(0,0,C.Shape.P[0].H+C.PeakWet*Depth*.5));
            Dampen(C.Body,Spot,1.45*C.PeakWet);
            if(auto* Patch=Spots.Find(C.Body))
                Patch->Radius=FMath::Max(Patch->Radius,C.Shape.Radius+.5*Depth*C.PeakWet);
            Recently=Now+1.4;
        }
        C.PeakWet=0.;
    }
    if(!Line.Open()){C.Pocket={};return;}
    auto Available=Line;
    Available.Inside=FMath::Max(0.,Available.Inside-C.Bath.Displaced);
    const auto Flow=QImmerse::Step(C.Shape,Available,C.Pocket,C.Drink,Dt);
    if(Flow.In<=0. && Flow.Out.Ml<=0.)return;
    Reservoir.Post(Flow);
    if(Flow.In>0.)
    {
        C.Bath.Heat.SoluteJ=QIce::Thermal::SolidHeat(C.Drink,C.Type);
        C.Bath.Heat.Feed(C.Drink.Ml-Flow.In,Flow.In,21.);
        if(C.Drink.Dye<=1.e-7)C.Type=0;
        C.Incoming=Now+.12;
    }
    C.Still=0.;Recently=Now+1.4;
}

void FQilanDrinks::StepCup(FCup& C,double Dt)
{
    auto& V=Hands.Items[C.Body];
    auto* Box=V.Shape.Get();
    if(!Box || (!V.Active && !C.Ready && C.Incoming<=0.))return;
    if(C.SolidMl>0.)Exchange(C,Dt);
    const FTransform T=Frame(C);
    const FVector P=T.GetLocation(),Up=T.GetUnitAxis(EAxis::Z);
    const double Run=FVector::Distance(P,C.LastPos);
    const bool Teleport=Run>78.;
    const FVector Speed=V.Active && !Teleport?Box->GetPhysicsLinearVelocityAtPoint(P):FVector::ZeroVector;
    const FVector Accel=Teleport?FVector::ZeroVector:(Speed-C.LastSpeed)/FMath::Max(.004,Dt);
    const double Weight=1.-FMath::Exp(-23.*Dt);
    C.Acceleration+=Weight*(Accel.GetClampedToMaxSize(1380.)-C.Acceleration);
    C.LastSpeed=Speed;C.LastPos=P;
    C.Angle=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Up.Z,-1.,1.)));
    const bool Still=!V.Active || (Run<.003 && Speed.SizeSquared()<.04 && C.Incoming<Now && C.Angle<.38);
    C.Still=Still?C.Still+Dt:0.;
    if(V.Active)C.Ready=true;
    if(C.Lid && !C.Lid->Raised())C.HeatView.Active=false;
    const bool ThermalFrame=C.HeatView.Active && Now>=C.HeatView.Next;
    if(!ThermalFrame && !C.Bath.Any() && C.Still>2.3 && !C.Pouring && C.LastLevel>=0. && FMath::Abs(C.LastLevel-C.Drink.Ml)<.00001)return;
    const double H0=C.Shape.Rim().H-C.Shape.P[0].H;
    C.Oscillation.Step(C.Acceleration.X,C.Acceleration.Y,C.Shape.Radius,H0*C.Drink.Ml/C.Shape.Capacity,Dt);
    const FVector TrueG=C.Waterline.Open()?FVector::UpVector:FVector(C.Oscillation.X,C.Oscillation.Y,1.).GetSafeNormal();
    const FVector N=T.InverseTransformVectorNoScale(TrueG).GetSafeNormal();
    if(C.Bath.Any() && Owner.Ice)Owner.Ice->InCup(C,T,N,Dt);
    FVector Low=QTea::Flat(-N);
    if(Low.IsNearlyZero())Low=FVector::ForwardVector;
    const auto& Rim=C.Shape.Rim();
    if(C.Lid && C.Lid->Bottle() && N.Z<-.65)
        Low*=FMath::SmoothStep(-1.,-.65,N.Z);
    FVector Point=Low*Rim.R+FVector(0,0,Rim.H);
    const bool ByRim=C.Lid && C.Lid->Raised() &&
        C.Shape.LowLip(N.Z)<FVector::DotProduct(C.Spout,N);
    if(C.Shape.Orifice>0. && !ByRim){
        Point=C.Spout;
        Low=QTea::Flat(Point);
    }else if(!ByRim && !C.Spout.IsNearlyZero()){
        const double Factor=FMath::SmoothStep(.77,1.,FVector::DotProduct(Low,QTea::Flat(C.Spout)));
        Point=FMath::Lerp(Point,C.Spout,Factor);
    }
    const FVector Lip=T.TransformPosition(Point);
    const double Edge=FVector::DotProduct(Point,N);
    QPour::Discharge D;
    if(!C.Waterline.Open()){
        if(C.Lid && C.Lid->Bottle()){
            if(!C.Lid->Sealed())D=QBore::Outlet(C.Shape,N.Z,C.Drink.Ml,Dt);
        }else if(ByRim){
            auto Bowl=C.Shape;Bowl.Orifice=0.;
            D=QPour::Outlet(Bowl,N.Z,C.Drink.Ml,Edge,Dt);
        }else if(C.Bath.Any())D=QIce::Flow(C.Shape,C.Bath,N.Z,C.Drink.Ml,Edge,Dt);
        else D=QPour::Outlet(C.Shape,N.Z,C.Drink.Ml,Edge,Dt);
    }
    // Reaching the rim is a flow condition. An upright cup with a few
    // centimetres of freeboard cannot be emptied by clicking a button.
    if(D.Amount>1.e-8){
        const auto Q=C.Drink.Take(D.Amount);Dumped+=Q.Ml;
        const FVector Out=T.TransformVectorNoScale(Low);
        const FVector Exit=(Out+Up*(C.Shape.Orifice>0. && !ByRim?.74:.64)).GetSafeNormal();
        FVector Carry=V.Active?Box->GetPhysicsLinearVelocityAtPoint(Lip).GetClampedToMaxSize(318.):FVector::ZeroVector;
        FVector Jet=Carry+Exit*FMath::Clamp(D.Speed,9.,255.)-FVector(0.,0.,6.+12.*QPour::Sat(-Up.Z));
        const double Radius=FMath::Clamp(FMath::Sqrt(Q.Ml/(Dt*QPour::Circle*FMath::Max(D.Speed,16.))),.052,1.15);
        if(!C.Pouring)C.Stream=++Thread;
        Dampen(C.Body,Lip,Q.Ml*.21);
        C.Lip=Lip+Out*.092;C.Flow=Jet;C.Strong=Radius;
        Shoot(C.Body,C.Type,C.Lip,Jet,Q,Radius,C.Stream,0,C.Bath.Heat.Celsius);
        Recently=Now+1.4;
    }
    if(C.Drink.Ml<.003 || C.Waterline.Open())C.Prepared=false;
    C.Pouring=D.Amount>1.e-8;
    if(C.TeaSlot>=0)C.TeaExit=D.Amount;
    if(!C.Live && (C.Bath.Any() || (C.Lid && C.Lid->Raised()) || FMath::Abs(C.Drink.Ml-C.Start)>.0002 || C.Angle>.28 ||
        FMath::Abs(C.Oscillation.X)+FMath::Abs(C.Oscillation.Y)>.008 || C.Incoming>Now)){
        C.Live=true;for(auto& A:C.Artwork)if(A.IsValid())A->SetVisibility(false);
    }
    const double Kg=C.Dry+C.Drink.Ml*QTea::Density(C.Type,C.Drink)+C.Bath.Grams*.001;
    if((C.Bath.Any() && FMath::Abs(Kg-V.Kg)>.00002) || FMath::Abs(Kg-C.LastKg)>.0028 || (!C.Pouring && FMath::Abs(Kg-C.LastKg)>.00001)){
        C.LastKg=V.Kg=Kg;
        if(V.Active){
            Box->SetMassOverrideInKg(NAME_None,float(Kg),true);
            if(C.Body==Hands.Holding && Hands.Hand.IsValid()){
                auto* Hand=Hands.Hand.Get();
                QGrip::Tune(*Hand,Kg);
            }
        }
    }
    Balance(C,T.InverseTransformVectorNoScale(FVector::UpVector),false);
    // A clear liquid already joined to the lake must not draw a second,
    // coincident water surface or a glass lining when completely flooded.
    if(C.Live && C.Waterline.Open() && C.Drink.Ratio()<.001 &&
       C.Drink.TeaDose()<.001*FMath::Max(.001,C.Drink.Ml) &&
       (FMath::Abs(C.Bath.Filled(C.Drink.Ml)-C.Waterline.Inside)<.02 || C.Shape.Capacity-C.Drink.Ml<.02))
    {
        if(C.LastLevel>=0. && C.Surface.IsValid())C.Surface->ClearAllMeshSections();
        C.LastLevel=-1.;C.HeatView.Active=false;
        return;
    }
    if(C.Live && (C.Shape.Orifice<=0. || (C.Lid && C.Lid->Raised())) && (ThermalFrame || C.LastLevel<0. || FMath::Abs(C.LastLevel-C.Bath.Filled(C.Drink.Ml))>(C.Bath.Any()?.018:.00002) ||
       FVector::DistSquared(C.LastN,N)>.00000032 || C.Incoming+.32>Now)){
        C.Head=C.Shape.PlaneFor(N.Z,C.Bath.Filled(C.Drink.Ml));
        // Keep the measured intercept plane exact. Only throttle a small,
        // steady evaporative change before submission to the render thread.
        if(C.HeatView.Active && !ThermalFrame && C.Bath.Stove && !C.Bath.Any() &&
           !C.Pouring && !C.Waterline.Open() && C.Drink.Ml>12. && C.Incoming+.32<Now &&
           (!C.Lid || C.Lid->Open()) && FVector::DistSquared(C.LastN,N)<.00000008 &&
           C.LastLevel>=C.Drink.Ml && C.LastLevel-C.Drink.Ml<1.1)return;
        DrawFill(C,N,C.Head);C.LastN=N;C.LastLevel=C.Bath.Filled(C.Drink.Ml);C.LastDye=C.Drink.Ratio();
    }
}
void FQilanDrinks::Shoot(int32 Skip,int32 Type,FVector P,FVector V,QPour::Mix Q,double Radius,uint32 Trail,int32 Hop,double Degrees)
{
    if(Q.Ml<=0.)return;
    FParcel D;D.P=P;D.V=V;D.From=Skip;D.Type=Type;D.Drink=Q;D.Radius=Radius;D.Thread=Trail;D.Bounces=Hop;
    D.Degrees=FMath::Clamp(Degrees,0.,100.);
    Queue.Add(D);
}
bool FQilanDrinks::Trace(const FVector& A,const FVector& B,FHitResult& Result,int32 Ignore,bool Ground)const
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanDrink),true);
    Params.bReturnPhysicalMaterial=true;Params.bFindInitialOverlaps=false;
    if(Ignore>=0 && Hands.Items.IsValidIndex(Ignore))Params.AddIgnoredComponent(Hands.Items[Ignore].Shape.Get());
    const bool Real=Owner.GetWorld()->LineTraceSingleByChannel(Result,A,B,Ground?ECC_Visibility:ECC_PhysicsBody,Params);
    const auto Grade=GroundFit.Trace(A.X,A.Y,A.Z,B.X,B.Y,B.Z,Real?Result.ImpactPoint.Z:-1.e9);
    if(Grade.Kind<0)return Real;
    const FVector Point=A+(B-A)*Grade.Time;
    // A handful of the dry bank bevels overhang the active pond cells.
    // Use the original basin grid, never the bounding rectangle of the pond.
    if(Owner.Water)
    {
        const int32 WaterId=Owner.Water->Select(Point+FVector(0.,0.,12.),FVector::DownVector).Index;
        if(WaterId==0 || WaterId==1)return Real;
    }
    Result=FHitResult(ForceInit);
    Result.bBlockingHit=true;
    Result.TraceStart=A;Result.TraceEnd=B;
    Result.Time=float(Grade.Time);
    Result.Location=Result.ImpactPoint=Point;
    Result.Normal=Result.ImpactNormal=FVector::UpVector;
    Result.Distance=float(FVector::Distance(A,Result.Location));
    // No component was hit. Keep the film response local to this private trace.
    Result.FaceIndex=-2-Grade.Kind;
    return true;
}
int32 FQilanDrinks::Kind(const FHitResult& Hit)const
{
    if(!Hit.GetComponent() && Hit.FaceIndex<=-2 && Hit.FaceIndex>=-10)return -2-Hit.FaceIndex;
    if(auto* M=Hit.PhysMaterial.Get())for(int32 I=0;I<8;I++)if(Hands.Materials[I].Get()==M)return I;
    return 0;
}
void FQilanDrinks::Contact(const FHitResult& Hit,FParcel& D)
{
    const FVector P=Hit.ImpactPoint;
    const FVector N=Hit.ImpactNormal.GetSafeNormal();
    const double Speed=FMath::Max(0.,-FVector::DotProduct(D.V,N));
    const int32 Hue=D.Type;
    const bool MovingHit=Hit.GetComponent()&&Hit.GetComponent()->Mobility==EComponentMobility::Movable;
    const int32 M=Kind(Hit);
    if(!MovingHit)RinseSoap(INDEX_NONE,P,FMath::Max(0.,D.Drink.Ml-D.Drink.Dye));
    // The splash beads are the visible spray of the impact, included in its
    // deposited mass. Falling rivulets from an edge are separate parcels.
    if(Speed>71. && D.Drink.Ml>.017 && Splash.Num()<144 && M!=7){
        const int32 Qty=FMath::Clamp(int32(FMath::Sqrt(D.Drink.Ml*.98)+Speed*.006),1,6);
        for(int32 I=0;I<Qty;I++){
            const double Theta=Random.FRand()*(2.*QPour::Circle);
            FBead B;B.P=P+N*.064;
            B.V=(N+FVector(FMath::Cos(Theta),FMath::Sin(Theta),0.)*Random.FRandRange(.7f,2.37f))*FMath::Clamp(Speed*Random.FRandRange(.057f,.263f),8.,67.);
            B.Life=FMath::Min(.216,FMath::Max(.036,1.97*B.V.Z/QPour::Gravity));B.Type=Hue;
            if(D.Drink.Infusion>0.)
            {
                const auto Visible=D.Drink.Optical();
                B.Type=Visible.Dominant(Hue); B.Tint=Visible.Ratio();
            }
            B.R=Random.FRandRange(.028f,.108f);Splash.Add(B);
        }
    }
    if(MovingHit && Hit.GetComponent()->GetCollisionObjectType()==ECC_PhysicsBody){
        const int32 Body=Hands.Items.IndexOfByPredicate([&](const auto& V){return V.Shape.Get()==Hit.GetComponent();});
        if(IsPad(Body)){
            D.Drink=Sponge(Body,P,D.Drink,Hue,LastStep);
            if(D.Drink.Ml<1.e-9){RetiredTea+=D.Drink.Infusion;return;}
        }else if(Body>=0){Dampen(Body,P,D.Drink.Ml);RinseOuter(Body,P,D.Drink.Ml,D.Drink.Dye,Hue);}
    }
    // Capture only on a verified aperture. The ordinary hand, tap,
    // fabric, rim and pavement paths continue to own every miss.
    if(!MovingHit && Owner.Pots && Owner.Pots->Receive(P,D.Drink))return;
    if(Owner.DrinkDrain(P)){
        Drain.Add(D.Drink);return;
    }
    if((MovingHit||N.Z<.51) && D.Bounces<4){
        // Smooth walls and moving bodies cannot hold a floating world-space
        // pool. Follow the downhill tangent to the next static bearing.
        int32 Obstacle=INDEX_NONE;
        for(int32 K=0;K<Hands.Items.Num();K++)if(Hands.Items[K].Shape.Get()==Hit.GetComponent()){Obstacle=K;break;}
        FVector Side=QTea::Flat(N);
        if(Side.IsNearlyZero())Side=QTea::Flat(D.V);
        if(Side.IsNearlyZero())Side=FVector::ForwardVector;
        FVector Slide=FVector::VectorPlaneProject(D.V,N)*.23+Side*17.+N*9.;
        Slide.Z=FMath::Min(Slide.Z,4.);
        FVector Next=P+N*.117+Side*.084;
        if(Obstacle>=0){
            const auto& V=Hands.Items[Obstacle];
            const auto Center=V.Shape->GetComponentLocation();
            const double Dist=FMath::Max(.65,V.Half.Size2D()+.47-FVector::Dist2D(Center,P));
            Next+=Side*Dist;
        }
        Shoot(Obstacle,Hue,Next,Slide,D.Drink,D.Radius*.73,0,D.Bounces+1,D.Degrees);return;
    }
    if(MovingHit||N.Z<.41){
        FHitResult Ground;
        if(Trace(P+FVector(0,0,-.63),P-FVector(0,0,615.),Ground,-1,true) && Ground.ImpactNormal.Z>.5){
            Film.Deposit(Ground.ImpactPoint.X,Ground.ImpactPoint.Y,{Ground.ImpactPoint.Z,Kind(Ground)},D.Drink,Hue);
        }else Drain.Add(D.Drink);
        return;
    }
    Film.Deposit(P.X,P.Y,{P.Z,M},D.Drink,Hue);
}
void FQilanDrinks::Fall(double Dt)
{
    Spouts.Reset();
    Air.Append(Queue);Queue.Reset();
    const int32 N=FMath::Clamp(FMath::CeilToInt(Dt*78.),1,10);
    const double Step=Dt/N;
    for(int32 I=Air.Num()-1;I>=0;--I){
        auto& D=Air[I];bool Done=false;
        for(int32 J=0;J<N && !Done;J++){
            const FVector Next=D.P+(D.V-FVector(0,0,.5*QPour::Gravity*Step))*Step;
            D.V.Z-=QPour::Gravity*Step;D.Age+=Step;
            auto Ring=Intercept(D.P,Next,D.From);
            FHitResult Hit;
            bool Touch=Trace(D.P,Next,Hit,D.From);
            if(Owner.Pots)Touch=Owner.Pots->Trace(D.P,Next,Touch,Hit);
            bool Mouth=Ring.Index>=0 && (!Touch || Hit.Time>=Ring.Param-.003);
            if(Touch && Ring.Index>=0 && Hit.GetComponent()==Hands.Items[Cups[Ring.Index].Body].Shape.Get())Mouth=true;
            // Convex rigid proxies close the cup at the brim. A downward
            // crossing on the inside of its bore is a catch, not a lid hit.
            if(Touch && !Mouth && D.V.Z<0.){
                for(int32 K=0;K<Cups.Num();K++){
                    const auto& C=Cups[K];
                    if(Hands.Items[C.Body].Broken || Hands.Items[C.Body].Shape.Get()!=Hit.GetComponent() ||
                       (C.Shape.Orifice>0. && (!C.Lid || !C.Lid->Open())))continue;
                    const FTransform T=Frame(C);
                    const FVector Q=T.InverseTransformPosition(Hit.ImpactPoint);
                    if(C.Lid && C.Lid->Blocks(T.InverseTransformPosition(D.P),Q))continue;
                    if(Q.Z>C.Shape.Rim().H-.73 && Q.Size2D()<C.Shape.Rim().R-(C.Lid?.37:.071) && T.GetUnitAxis(EAxis::Z).Z>.23){
                        Ring.Index=K;Mouth=true;
                    }
                    break;
                }
            }
            // Keep the youngest event at its fractional impact time. Once a
            // parcel has been deposited it no longer belongs in Air. Without
            // this endpoint there is a one-frame gap just above the table.
            if(D.Thread && (Mouth||Touch) &&
                !Spouts.ContainsByPredicate([&](const FContactSample& S){return S.Key==D.Thread;}))
            {
                const bool Cross=Mouth && Ring.Param>=0. && Ring.Param<=1.;
                const double Phase=Cross?Ring.Param:double(Hit.Time);
                const double Tail=Step*(1.-FMath::Clamp(Phase,0.,1.));
                FContactSample Sample;
                Sample.Key=D.Thread;
                Sample.Point=Cross?Ring.Position:Hit.ImpactPoint;
                Sample.Normal=Mouth?Frame(Cups[Ring.Index]).GetUnitAxis(EAxis::Z):Hit.ImpactNormal.GetSafeNormal();
                Sample.Velocity=D.V+FVector(0,0,QPour::Gravity*Tail);
                Sample.Time=D.Age-Tail;Sample.Radius=D.Radius;Sample.Vessel=Mouth;
                Spouts.Add(Sample);
            }
            if(Mouth)
            {
                auto& CupHit=Cups[Ring.Index];
                const double Before=CupHit.Drink.Ml;
                Fill(CupHit,D.Drink,D.Type,D.Degrees);
                if(CupHit.TeaSlot>=0)
                {
                    const bool Cross=Ring.Param>=0. && Ring.Param<=1.;
                    const double Tail=Step*(1.-FMath::Clamp(Cross?Ring.Param:double(Hit.Time),0.,1.));
                    TeaImpact(CupHit,Cross?Ring.Position:Hit.ImpactPoint,
                        D.V+FVector(0,0,QPour::Gravity*Tail),CupHit.Drink.Ml-Before,D.Degrees);
                }
                Done=true;
            }
            else if(Touch){Contact(Hit,D);Done=true;}
            else if(D.Age>2.76 || Next.Z< -1070. || D.Bounces>6){
                Drain.Add(D.Drink);Done=true;
            }else D.P=Next;
        }
        if(Done)Air.RemoveAt(I,1,EAllowShrinking::No);
    }
    for(int32 I=Splash.Num()-1;I>=0;--I){
        auto& B=Splash[I];B.Time+=Dt;
        B.P+=Dt*(B.V-FVector(0,0,.5*QPour::Gravity*Dt));B.V.Z-=QPour::Gravity*Dt;
        if(B.Time>=B.Life)Splash.RemoveAtSwap(I,1,EAllowShrinking::No);
    }
}

void FQilanDrinks::Climate()
{
    const auto* H=Owner.Facilities.Get();
    const double Room=H?H->RoomTemperature():23.;
    const double RH=H?H->RoomRH():47.;
    const double Vent=.08+(H&&H->On(5)?.244:0.)+(H&&H->On(7)?.18:0.);
    constexpr double Temp[]={12.,22.,11.,-3.};
    constexpr double Moisture[]={62.,55.,69.,79.};
    const int32 S=FMath::Clamp(Owner.Season,0,3);
    const double Sun=QPour::Sat(Owner.Daylight);
    Film.Ambient.Room=QFilm::DryFactor(Room,RH,Vent);
    Film.Ambient.Garden=QFilm::DryFactor(Temp[S]+6.6*Sun,Moisture[S]-8.*Sun,Owner.WindGain*1.71);
    Film.Ambient.Sun=.39*Sun;
    for(;Metered<Film.P.size();++Metered)
    {
        auto& C=Film.P[Metered];
        const FVector M(C.X*QFilm::Pitch*.01,C.Y*QFilm::Pitch*.01,(C.Z+5.)*.01);
        // A dark exposure meter here means the point lies deeper in the room.
        C.Window=M.Z<-.2?0.:QPour::Sat(1.-Owner.DaylightAllowance(M)*.58);
    }
}
void FQilanDrinks::Spread(double Dt)
{
    if(Film.P.empty() && Edges.IsEmpty())return;
    const auto Sample=[this](double X,double Y,double Z)->QFilm::Hit
    {
        FHitResult Hit;
        if(!Trace({X,Y,Z+.76},{X,Y,Z-.84},Hit,-1,true)){
            // A riser can hide the top of the adjacent tile. Distinguish
            // that obstruction from the free edge of a table.
            if(Trace({X,Y,Z+.76},{X,Y,Z+5.8},Hit,-1,true))return {Z+8.,0};
            return {};
        }
        return {Hit.ImpactPoint.Z,Kind(Hit)};
    };
    const auto Edge=[this](double X,double Y,double Z,int Dx,int Dy,QPour::Mix V,int Type)
    {
        const FIntVector Key(QFilm::Grid::Index(X),QFilm::Grid::Index(Y),FMath::RoundToInt(Z*1.82));
        auto& Pool=Edges.FindOrAdd(Key);
        if(Pool.Amount.Ml<=.00000001){
            Pool.P=FVector(X+Dx*.48,Y+Dy*.48,Z+.018);
            Pool.V=FVector(Dx*11.,Dy*11.,-6.3);
            Pool.Time=Now;Pool.Type=Type;
        }
        Pool.Amount.Add(V);
    };
    constexpr double Step=1./48.;
    StepTime+=Dt;
    while(StepTime+1.e-8>=Step){
        Film.Step(Step,Sample,Edge);StepTime-=Step;
    }
    for(auto It=Edges.CreateIterator();It;++It){
        auto& E=It.Value();
        if(E.Amount.Ml<.124 && Now-E.Time<.22)continue;
        const double R=FMath::Clamp(FMath::Pow(E.Amount.Ml*.2387,1./3.),.041,.289);
        Shoot(-1,E.Type,E.P,E.V,E.Amount,R,0,1);
        It.RemoveCurrent();
    }
    if(Film.Live==0 && Film.Marked==0 && StepTime<Dt && !Film.P.empty()){
        const auto Left=Film.Total();
        Film.Vapour.Add(Left.Ml,0.);Film.TraceDye+=Left.Dye;
        Film.Clear();Metered=0;
    }
}
void FQilanDrinks::Grip(double Dt,bool Restore)
{
    if(!Restore && Film.Live==0 && Grips.IsEmpty() && Spots.IsEmpty() && Stored()<.03)return;
    // Each wet actor has its own material override. Never mutate the dry
    // material shared by the other cups, or flag the entire floor as wet.
    for(int32 K=0;K<Hands.Items.Num();K++){
        auto& Item=Hands.Items[K];
        auto* B=Item.Shape.Get();
        if(!B || (!Item.Active && !Grips.Contains(K)))continue;
        const auto T=B->GetComponentTransform();
        const auto Q=T.GetRotation();
        const double Extent=FMath::Abs(Q.GetAxisX().Z)*Item.Half.X+FMath::Abs(Q.GetAxisY().Z)*Item.Half.Y+FMath::Abs(Q.GetAxisZ().Z)*Item.Half.Z;
        const auto* Envelope=Cast<UQilanEnvelope>(B);
        const FVector P=Envelope?Envelope->Sole():T.GetLocation()-FVector(0.,0.,Extent);
        double Wet=Restore?0.:Moisture(K);int KindId=0;
        if(!Restore && Item.Active && Film.Live){
            for(int32 J=0;J<5;++J){
                const FVector Offset=J>0?Q.RotateVector(FVector(QFilm::DX[J-1]*Item.Half.X*.56,QFilm::DY[J-1]*Item.Half.Y*.56,0.)):FVector::ZeroVector;
                if(FMath::Abs(Offset.Z)>.37)continue;
                const FVector Point=P+Offset;
                const int Id=Film.Find(QFilm::Grid::Index(Point.X),QFilm::Grid::Index(Point.Y),P.Z,1.18);
                if(Id>=0 && Film.P[Id].Soak()>Wet){Wet=Film.P[Id].Soak();KindId=Film.P[Id].Kind;}
            }
        }
        if(!Restore && Wet>.25 && Now<Recently && Item.Active)Dampen(K,P,FMath::Min(.11,Wet*Dt*2.));
        if(!Restore)if(const auto* Spot=Spots.Find(K))Wet=FMath::Max(Wet,Spot->Wet*.6);
        if(Wet<.026 && !Grips.Contains(K))continue;
        auto& G=Grips.FindOrAdd(K);
        if(Restore || !Item.Active || (Wet<.026 && G.Amount<.04)){
            B->SetPhysMaterialOverride(Hands.Finish(Item.FinishId));Grips.Remove(K);continue;
        }
        const double Next=FMath::Max(Wet,G.Amount-Dt*.41);
        if(G.Kind!=KindId || !G.Current.IsValid() || FMath::Abs(G.Applied-Next)>.049){
            auto* Original=Hands.Finish(Item.FinishId);
            // Chaos caches a physical material after first use. Bind a
            // different immutable material at each friction level so grip
            // follows a wetting front and recovers as it recedes.
            const int32 Bin=FMath::Clamp(FMath::RoundToInt(24.*FMath::Lerp(1.,QFilm::Material(KindId).Slip,Next)),1,24);
            auto& Slot=DampMaterials.FindOrAdd(Item.FinishId*32+Bin);
            auto* Fresh=Slot.Get();
            if(!Fresh)
            {
                Fresh=NewObject<UPhysicalMaterial>(Owner.Site);
                const float Ratio=float(Bin)/24.f;
                Fresh->Friction=Original->Friction*Ratio;
                Fresh->StaticFriction=Original->StaticFriction*Ratio;
                Fresh->Restitution=Original->Restitution*(.84f+.16f*Ratio);
                Slot=Fresh;
            }
            G.Current=Fresh;G.Kind=KindId;G.Applied=Next;
            B->SetPhysMaterialOverride(Fresh);
        }
        G.Amount=Next;
    }
}
void FQilanDrinks::Measure()
{
    InCups=InAir=0.;
    for(const auto& C:Cups)InCups+=C.Drink.Ml;
    for(const auto& D:Queue)InAir+=D.Drink.Ml;
    for(const auto& D:Air)InAir+=D.Drink.Ml;
    for(const auto& E:Edges)InAir+=E.Value.Amount.Ml;
    OnFloor=Film.Total().Ml;
    Error=Initial+Added+Reservoir.Net.Ml-Stored()-InCups-InAir-OnFloor-Film.Vapour.Ml-Film.Runoff.Ml-Drain.Ml;
    Error-=VesselVapourMl+Sipped.Ml;
    if(Owner.Pots)Error-=Owner.Pots->Charge();
    if(Now>LogTime && (Now<Recently || FMath::Abs(Error)>.002)){
        UE_LOG(LogTemp,Display,TEXT("QILAN_POUR add=%.3f cups=%.3f poured=%.3f flight=%.3f floor=%.3f cells=%d drain=%.3f dry=%.3f delta=%.8f"),
            Added,InCups,Dumped,InAir,OnFloor,Film.Live,Drain.Ml,Film.Vapour.Ml,Error);
        LogTime=Now+.71;
    }
}
void FQilanDrinks::Tick(double Dt)
{
    if(!Ready || !FMath::IsFinite(Dt) || Dt<=1.e-7 || Dt>.5)return;
    Now+=Dt;
    if(Owner.Ice)Owner.Ice->Tick(Dt);
    for(auto& C:Cups)if(!Hands.Items[C.Body].Broken)StepCovers(C,Dt);
    // Consume the last landed parcels alongside the new, matching liquid plane.
    // Keep settling even when the film and droplet solvers have no work.
    if(TeaPass)TickTea(Dt);
    LastStep=Dt;
    StepPumps(Dt);
    const bool Blotting=TickPad(Dt);
    TickTable(Dt);
    const bool Saucer=Owner.Pots && Owner.Pots->Advance(Dt,
        [this](FVector P,FVector V,const QPour::Mix& M){
            Shoot(INDEX_NONE,M.Dominant(),P,V,M,.158,0,1);
            Recently=Now+.63;
        });
    if(!Blotting && !Saucer && Now>Recently && Spots.IsEmpty() && !HasWater && Air.IsEmpty() && Queue.IsEmpty() && Film.P.empty() && Splash.IsEmpty() && Edges.IsEmpty() && Grips.IsEmpty())return;
    Fall(Dt);Climate();Spread(Dt);Grip(Dt);Dry(Dt);
    DrawTime-=Dt;
    const bool Active=Air.Num()+Queue.Num()+Splash.Num()>0;
    if(Active || HasWater)DrawDrops();
    if(Saucer || DrawTime<=0. || (!Film.Live&&!Film.Marked&&HasWater)){
        DrawFilm();Measure();
        DrawTime=Active?.030:(Now<Recently+3.8?.072:.24);
    }
    HasWater=Active||Film.Live>0||Film.Marked>0;
}
FString FQilanDrinks::Status(int32 Body)const
{
    if(!Ready)return FString();
    const FCup* V=Cups.FindByPredicate([Body](const FCup& C){return C.Body==Body;});
    const auto* G=Grips.Find(Body);
    FString Mark;
    if(V)Mark=FString::Printf(TEXT(",\"cup\":[%.2f,%.2f,%.2f,%d,%d,%.4f,%.3f,%d]"),
        V->Drink.Ml,V->Shape.Capacity,V->Angle,int32(V->Pouring),int32(V->Incoming>Now),V->LastKg,V->Drink.Ratio(),V->Type);
    if(V)Mark+=FString::Printf(TEXT(",\"chill\":[%d,%.4f,%.4f,%.2f,%.4f,%.2f]"),
        V->Bath.Count,V->Bath.Grams,V->Bath.Displaced,V->Bath.Heat.Celsius,V->Head,V->Bath.Heat.Wall);
    // Optical tracer only. Keep the dilution, thermal and mass ledgers
    // unchanged, even when steeped tea is poured into a second cup.
    if(V && (V->TeaSlot>=0 || V->Drink.TeaDose()>1.e-6))
    {
        const bool Wet56=V->Surface.IsValid() && V->Surface->IsVisible() && V->Surface->GetNumSections()>0;
        const bool Coated56=Wet56 && V->TeaSkin.IsValid() && V->Surface->GetMaterial(0)==V->TeaSkin.Get();
        Mark+=FString::Printf(TEXT(",\"leafDrink\":[%d,%.5f,%.5f,%d,%d,%.5f]"),
            V->TeaSlot,V->Drink.TeaDose(),V->TeaLast,int32(Wet56),int32(Coated56),V->Boil.Ml);
    }
    if(V && V->Drink.Dye>1.e-6){
        const auto& P=V->Drink.Portion;
        Mark+=FString::Printf(TEXT(",\"blend\":[%.3f,%.3f,%.3f,%.3f,%.3f,%.3f]"),P[0],P[1],P[2],P[3],P[4],P[5]);
    }
    if(VesselVapourMl>0.)Mark+=FString::Printf(TEXT(",\"evap\":%.4f"),VesselVapourMl);
    if(Sipped.Ml>0.)Mark+=FString::Printf(TEXT(",\"sipped\":%.4f"),Sipped.Ml);
    Mark+=TableStatus(Body);
    Mark+=PadStatus(Body);
    Mark+=PumpStatus(Body);
    if(Added>0.||Dumped>0.||V||G||VesselVapourMl>0.||IsPad(Body))Mark+=FString::Printf(TEXT(",\"spill\":[%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.5f,%d,%.3f,%.3f,%.3f]"),
        Added,Dumped,OnFloor,InAir,Drain.Ml,Film.Vapour.Ml,Error,Film.Live,G?G->Amount:0.,Received,Film.Runoff.Ml);
    if(Added>0.||Dumped>0.||V||G){
        const auto* Current=G?G->Current.Get():nullptr;
        Mark+=FString::Printf(TEXT(",\"wet\":[%d,%.3f,%.3f,%.3f,%d]"),Film.Marked,Film.Ambient.Room,
            Film.Ambient.Garden,Current?Current->Friction:0.f,Spots.Num());
    }
    if(V && V->SolidMl>0. && (V->Waterline.Wet>0. || Reservoir.In.Ml>0. || Reservoir.Out.Ml>0.))
        Mark+=FString::Printf(TEXT(",\"immersion\":[%.4f,%.4f,%.4f,%.3f,%.3f,%.3f]"),
            V->Waterline.Wet,V->Waterline.Displaced,V->Pocket.AtSurface,Reservoir.In.Ml,Reservoir.Out.Ml,Reservoir.Dye.Ml);
    if(V && V->Lid)Mark+=V->Lid->Status();
    if(Owner.Pots)Mark+=Owner.Pots->Reading();
    return Mark;
}
FString FQilanDrinks::Hint(int32 Body)const
{
    if(IsPad(Body))return TEXT("Hold V on a surface to wipe | V above the sink to squeeze");
    if(auto* V=Cups.FindByPredicate([Body](const FCup& C){return C.Body==Body;}))
    {
        const TCHAR* Guide=TEXT("Hold V to pour");
        if(V->Lid)
        {
            if(V->Lid->Bottle())
                Guide=V->Lid->Limit(1.)>0.?TEXT("L close cap    Hold V to pour"):TEXT("L open cap before pouring");
            else Guide=V->Lid->Shut()?TEXT("L open lid    Hold V to pour"):TEXT("L close lid    Hold V to close and pour");
        }
        return FString::Printf(TEXT("%.0f / %.0f mL    %s    Scroll reach    Release to drop"),V->Drink.Ml,V->Shape.Capacity,Guide);
    }
    return FString();
}

void FQilanDrinks::DeflectTap(const FVector& P,int32 BodyIndex,double Ml)
{
    if(!Ready || Ml<=0. || !Hands.Items.IsValidIndex(BodyIndex))return;
    auto& Actor=Hands.Items[BodyIndex];
    if(!Actor.Shape.IsValid())return;
    Hands.Breakfast->Rinse(BodyIndex,P,Ml);
    Added+=Ml;Recently=Now+1.62;
    if(IsPad(BodyIndex)){
        Ml=Sponge(BodyIndex,P,{Ml,0.},0,LastStep).Ml;
        if(Ml<1.e-9)return;
    }else{Dampen(BodyIndex,P,Ml);RinseOuter(BodyIndex,P,Ml);}
    const auto T=Actor.Shape->GetComponentTransform();
    const FVector A=T.InverseTransformPosition(P);
    // Find the nearest downhill edge of the wetted body in local coordinates.
    FVector B=A;
    const FVector G=T.InverseTransformVectorNoScale(-FVector::UpVector);
    double Best=1.e6;
    for(int I=0;I<3;I++){
        if(FMath::Abs(G[I])>.92)continue;
        for(int S:{-1,1}){
            const double Path=FMath::Max(0.,Actor.Half[I]-S*A[I]);
            const double Cost=Path*FMath::Max(.061,1.-G[I]*S*1.14);
            if(Cost<Best){B=A;B[I]=S*(Actor.Half[I]+.13);Best=Cost;}
        }
    }
    const FVector Edge=T.TransformPosition(B);
    const FVector V=(Edge-P).GetSafeNormal()*26.-FVector(0,0,4.);
    Shoot(BodyIndex,0,Edge,V,{Ml,0.},.16,0);
}
void FQilanDrinks::Dampen(int32 Index,const FVector& Point,double Ml)
{
    if(Ml<=0. || !Hands.Items.IsValidIndex(Index) || IsPad(Index))return;
    auto& Item=Hands.Items[Index];
    if(!Item.Shape.IsValid())return;
    const FVector Loc=Item.Shape->GetComponentTransform().InverseTransformPosition(Point);
    auto& Patch=Spots.FindOrAdd(Index);
    const double Gain=1.-FMath::Exp(-Ml*.92);
    if(Patch.Wet<.013)Patch.Local=Loc;
    else Patch.Local=FMath::Lerp(Patch.Local,Loc,Gain*.23);
    Patch.Radius=FMath::Min(Item.Half.Size()*1.57,FMath::Sqrt(FMath::Square(Patch.Radius)+Ml*4.3));
    Patch.Wet=FMath::Min(1.,Patch.Wet+Gain*.87);
}
void FQilanDrinks::Dry(double Dt,bool Restore)
{
    for(auto It=Spots.CreateIterator();It;++It){
        auto& Item=Hands.Items[It.Key()];
        auto& Spot=It.Value();
        if(!Item.Shape.IsValid()){It.RemoveCurrent();continue;}
        const double Rate=Item.FinishId==7?.008:Item.FinishId==1?.013:.027;
        const FVector World=Item.Shape->GetComponentTransform().TransformPosition(Spot.Local);
        Spot.Wet=Restore?0.:FMath::Max(0.,Spot.Wet-Rate*Dt*Film.Ambient.At(World.X,World.Y,World.Z));
        if(!Restore && Spot.Wet>0. && FMath::Abs(Spot.LastWet-Spot.Wet)<.015 &&
           FMath::Abs(Spot.LastRadius-Spot.Radius)<.067 && FVector::DistSquared(Spot.LastP,World)<.0016)continue;
        Spot.LastWet=Spot.Wet;Spot.LastP=World;Spot.LastRadius=Spot.Radius;
        const TArray<float> Data={float(World.X),float(World.Y),float(World.Z),float(Spot.Radius),float(Spot.Wet)};
        for(auto& Coating:Item.Coatings)if(Coating.IsValid())Coating->SetCustomPrimitiveDataFloatArray(0,Data);
        if(Spot.Wet<=0.)It.RemoveCurrent();
    }
}
