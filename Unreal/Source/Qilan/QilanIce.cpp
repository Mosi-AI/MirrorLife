#include "QilanIce.h"
#include "QilanTeaHeat56.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "QilanGalley.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "CollisionShape.h"

namespace QRimeSite
{
    // Middle tempered shelf, positive Y facing the camera.
    const FVector Origin(3406.5,859.1,114.5);
    inline FVector UEPoint(QIce::Point P){return {P.X,P.Y,P.Z};}
    inline QIce::Point Model(const FVector& P){return {P.X,P.Y,P.Z};}
    constexpr double Stop=QIce::Back-QIce::Pusher;
    constexpr double FreshCold=4.;
    double Temperature(int32 Type){return Type==2?56.:Type==1?48.:Type?FreshCold:QIce::IdleAir;}
    inline bool Local(const FVector& A){return FMath::Abs(A.X)<8.7 && A.Y>29. && A.Y<47. && A.Z>-1. && A.Z<11.;}
    inline bool Inside(const FVector& A){return FMath::Abs(A.X)<40.5 && A.Y<44. && A.Y>6. && A.Z>-55. && A.Z<75.;}
    inline FQuat Yaw(double Radians){return FQuat(FVector::UpVector,Radians);}
}

void FQilanIce::FMount::Move(const FTransform& Transform,bool Show)
{
    for(auto Weak:Links)if(auto* C=Weak.Get())
    {
        if(Show && !C->GetComponentTransform().Equals(Transform,.00001))
            C->SetWorldTransform(Transform,false,nullptr,ETeleportType::TeleportPhysics);
        if(C->IsVisible()!=Show)C->SetVisibility(Show);
    }
    Shown=Show;
}
void FQilanIce::FMount::Waterline(FVector Axis,double Head,double Dye)
{
    const float Next[5]={float(Axis.X),float(Axis.Y),float(Axis.Z),float(Head),float(Dye)};
    for(int32 K=0;K<5;++K)
    {
        if(FMath::Abs(Next[K]-Surface[K])<.0021f)continue;
        Surface[K]=Next[K];
        for(auto Weak:Links)if(auto* C=Weak.Get())C->SetCustomPrimitiveDataFloat(4+K,Next[K]);
    }
}
FQilanDrinks& FQilanIce::Drinks()const{return *Owner.Hands->Drinks;}
bool FQilanIce::Attach(const FString& Name,UStaticMeshComponent* Mesh)
{
    if(!Mesh)return false;
    int32 I=Name==TEXT("Paddle")?PaddlePart:Name==TEXT("Gate")?DoorPart:
            Name==TEXT("Wheel")?ReelPart:Name==TEXT("Pilot")?EyePart:INDEX_NONE;
    if(Name.Len()==6 && Name.StartsWith(TEXT("Block")) &&
       Name[5]>=TEXT('0') && Name[5]<=TEXT('7'))I=Prism+(Name[5]-TEXT('0'));
    if(I<0 || I>=PartCount)return false;
    auto& M=Art[I];
    if(M.Links.IsEmpty())M.Rest=Mesh->GetComponentTransform();
    else if(!M.Rest.Equals(Mesh->GetComponentTransform(),.001))return false;
    M.Links.Add(Mesh);
    if(I>=Prism)Mesh->SetCustomPrimitiveDataFloat(7,-42.f);
    return true;
}
bool FQilanIce::Setup()
{
    int32 Count=0;
    for(const auto& M:Art)if(M.Links.Num()>0)++Count;
    if(Count==0)return true;
    if(Count!=PartCount || !Owner.Hands || !Owner.Hands->Drinks || !Owner.Galley)return false;
    const auto& P=Art[Prism].Rest;
    if(FVector::Dist(P.GetTranslation(),QRimeSite::Origin+
       FVector(0.,QIce::Throat,QIce::Rack-QIce::Drop))>.004)return false;
    auto* Bar=NewObject<URectLightComponent>(Owner.Site);
    Owner.Site->AddInstanceComponent(Bar);
    Bar->SetMobility(EComponentMobility::Movable);
    Bar->SetupAttachment(Owner.Site->GetRootComponent());
    Bar->SetRelativeLocation(QRimeSite::Origin+FVector(5.15,36.6,13.37));
    Bar->SetRelativeRotation(FRotationMatrix::MakeFromXY(FVector(-.53,0.,-1.),FVector::RightVector).Rotator());
    Bar->SetIntensityUnits(ELightUnits::Lumens);
    Bar->SetIntensity(3.68f);Bar->SetSourceWidth(3.24f);Bar->SetSourceHeight(1.08f);
    Bar->SetBarnDoorAngle(61.f);Bar->SetBarnDoorLength(.61f);
    Bar->SetAttenuationRadius(20.8f);Bar->SetSpecularScale(.65f);
    Bar->SetUseTemperature(true);Bar->SetTemperature(4030.f);
    Bar->SetCastShadows(true);Bar->SetVolumetricScatteringIntensity(0.f);
    Bar->SetIndirectLightingIntensity(.14f);Bar->SetVisibility(false);
    Bar->RegisterComponent();Task=Bar;
    Active=true;
    Reset();
    UE_LOG(LogTemp,Display,TEXT("QILAN_ICE parts=%d stock=%d g=%.5f"),Count,MaxBlocks,QIce::Gram);
    return true;
}
void FQilanIce::Reset()
{
    if(!Active)return;
    Feeder=QIce::Feed{};Sense=QIce::Sensor{};Last=FVector::ZeroVector;
    Joined=0;Stamp=InStep=Loss=0.;Down=INDEX_NONE;
    for(auto& Ml:Dew)Ml=0.;
    for(auto& T:Onset)T=0.;
    for(int32 I=0;I<MaxBlocks;++I){Block[I]=QIce::Piece{};Block[I].Slot=I;}
    for(auto& C:Drinks().Cups)
    {
        C.Bath=QIce::Bath{};
        auto& E=C.Bath.Heat;
        E.Celsius=QRimeSite::Temperature(C.Original);
        const bool Stored=QRimeSite::Inside(Drinks().Frame(C).GetLocation()-QRimeSite::Origin);
        E.Wall=Stored?QRimeSite::FreshCold:QIce::IdleAir;
        // The prepared salon tea is freshly served; empty china and other
        // drinks keep their original reset state. Use the existing thermal
        // integrator from this point, including re-filling and ice.
        if(C.TeaSlot==0 && !Stored && C.Start>.5)
        {
            E.Celsius=QTeaHeat56::FirstTea;E.Wall=QTeaHeat56::FirstWall;
        }
        E.WallJ=FMath::Max(1.,C.Dry*842.);
        E.SoluteJ=QIce::Thermal::SolidHeat(C.Drink,C.Type);
    }
    Probe(0.);
    Draw();
}
void FQilanIce::Probe(double Dt)
{
    using namespace QRimeSite;
    Sense=QIce::Sensor{};
    const auto& Cold=Owner.Galley->Sim.U[QKitchen::Cold];
    Sense.Power=Cold.On() && Owner.MEP.Live(QSupply::PCold);
    Sense.Water=Owner.MEP.Drinking()>.36;
    Sense.Freezer=Cold.Secondary;Sense.Cabinet=Cold.Temperature;
    Sense.Open=Cold.Door>.865;
    auto& D=Drinks();
    for(auto& C:D.Cups)
    {
        if(Owner.Hands->Items[C.Body].Broken || !Owner.Hands->Items[C.Body].Shape.IsValid())continue;
        const auto T=D.Frame(C);
        const FVector A=T.GetLocation()-Origin;
        auto& E=C.Bath.Heat;
        E.SoluteJ=QIce::Thermal::SolidHeat(C.Drink,C.Type);
        C.Bath.Stove=Owner.Galley->IceRange(C.Body,E.Celsius);
        if(C.Bath.Stove)E.Wall=E.Celsius;
        else E.Idle(Inside(A)?Sense.Cabinet:QIce::IdleAir,C.Drink.Ml,Dt);
        if(!Local(A) || T.GetUnitAxis(EAxis::Z).Z<.948 || C.Lid ||
           !QIce::Basin::Open(C.Shape))continue;
        const auto& Rim=C.Shape.Rim();
        const FVector P=T.TransformPosition({0.,0.,Rim.H})-Origin;
        if(P.Z<4.2 || P.Z>13.23)continue;
        const bool Held=C.Body==Owner.Hands->Holding;
        // In this well only a directly held open glass may trip the sensor.
        // At rest, only the passive slider follows an object against its face.
        double R=Rim.R+.28;
        // Include the 0.15 mm raised rib above the satin paddle face.
        if(Owner.Hands->Items[C.Body].ID==TEXT("RimeTumbler"))R=3.529;
        const double DX=FMath::Max(0.,FMath::Abs(P.X)-2.65);
        if(DX>=R)continue;
        const double BackY=P.Y-FMath::Sqrt(R*R-DX*DX);
        const double Stroke=QIce::Sat((QIce::Back-BackY)/QIce::Pusher);
        if(!Held && (Sense.Held || Stroke<=Sense.Stroke))continue;
        Sense.Held=Held;Sense.Body=C.Body;Sense.Stroke=Stroke;
        const double Centre=FMath::Sqrt(P.X*P.X+FMath::Square(P.Y-QIce::Throat));
        const double Drift=FMath::Max(0.,13.2-P.Z)*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(T.GetUnitAxis(EAxis::Z).Z)));
        Sense.Aligned=Centre+Drift+1.698<Rim.R;
        Sense.Safe=QIce::Basin::CanServe(C.Shape,C.Bath,C.Drink.Ml);
    }
}
// Clamp only the impossible back travel, never move the glass by script.
// This follows the ordinary physics handle, with the actual plunger backstop
// and upper/lower shelf supports independently present in its sweep.
void FQilanIce::Guide(FVector& Destination,const FRotator& Wrist)
{
    if(!Active || !Sense.Open || Owner.Hands->Holding<0 || FMath::Abs(Wrist.Pitch)>7. ||
       FMath::Abs(Wrist.Roll)>7.)return;
    auto& B=Owner.Hands->Items[Owner.Hands->Holding];
    if(B.ID!=TEXT("RimeTumbler") || !B.Shape.IsValid())return;
    const FVector P=B.Shape->GetComponentLocation()-QRimeSite::Origin;
    if(FMath::Abs(P.X)>2.4 || P.Y>44.3 || P.Y<34.7 || P.Z<4.6 || P.Z>9.1)return;
    const FVector Requested=Destination-QRimeSite::Origin;
    if(FMath::Abs(Requested.X)>2.8 || Requested.Y>40.7 || Requested.Y<23.2)return;
    Destination.Y=FMath::Max(Destination.Y,QRimeSite::Origin.Y+QRimeSite::Stop+3.53);
}
void FQilanIce::Stage(double Dt)
{
    if(const int32 I=Feeder.Tick(Block,Sense,Dt);I>=0)
    {
        auto& A=Block[I];
        A.P=A.P+QRimeSite::Model(QRimeSite::Origin);
        Last=QRimeSite::UEPoint(A.P);
        Owner.NextSignal=0.f;
    }
}
void FQilanIce::DrawPiece(int32 Index,const FTransform& T)
{
    const auto& A=Block[Index];
    const auto R=T.GetRotation()*QRimeSite::Yaw(A.Yaw);
    const FVector P=T.TransformPosition(QRimeSite::UEPoint(A.P));
    auto& Body=Art[Prism+Index];
    if(A.Mode==QIce::Space::Cup)
    {
        const auto* C=Drinks().Cup(A.Body);
        if(C && C->Drink.Ml>.002)
        {
            const FVector N=T.InverseTransformVectorNoScale(C->Waterline.Open()?FVector::UpVector:
                FVector(C->Oscillation.X,C->Oscillation.Y,1.).GetSafeNormal());
            const double D=C->Bath.Head-FVector::DotProduct(N,QRimeSite::UEPoint(A.P));
            Body.Waterline(QRimeSite::Yaw(-A.Yaw).RotateVector(N)*A.Scale,D,Drinks().IceShade(*C));
        }
        else Body.Waterline();
    }
    else Body.Waterline();
    Body.Move(FTransform(R,P,FVector(A.Scale)),A.Mass>0.);
}
void FQilanIce::Draw()
{
    using namespace QRimeSite;
    auto Slide=[&](int32 I,FVector Delta)
    {
        auto T=Art[I].Rest;T.AddToTranslation(Delta);Art[I].Move(T);
    };
    Slide(PaddlePart,{0.,-Feeder.Shelf*QIce::Pusher,0.});
    Slide(DoorPart,{3.91*Feeder.Gate,0.,0.});
    auto W=Art[ReelPart].Rest;
    W.SetRotation(Yaw(Feeder.Degrees()*QIce::Pi/180.));Art[ReelPart].Move(W);
    const bool Alarm=Feeder.Count==0 || Feeder.Stored>-.3;
    const bool WarmTask=Sense.Power && Owner.Galley->Sim.U[QKitchen::Cold].Door>.086;
    if(WarmTask!=Lit && Task.IsValid()){Task->SetVisibility(WarmTask);Lit=WarmTask;}
    Art[EyePart].Move(Art[EyePart].Rest,Lit && (!Alarm || FMath::Fmod(Stamp,1.3)<.36));
    for(int32 I=0;I<MaxBlocks;++I)
    {
        const auto& A=Block[I];
        if(A.Mode==QIce::Space::RackCell)
        {
            const double Degrees=45.*A.Slot-Feeder.Degrees(),Angle=Degrees*QIce::Pi/180.;
            const FVector Shift(QIce::Race*std::sin(Angle),QIce::Rail+QIce::Race*std::cos(Angle),QIce::Feed::Height(Degrees));
            Art[Prism+I].Waterline();
            Art[Prism+I].Move(FTransform(Yaw(-Angle),Origin+Shift));
        }
        else if(A.Loose())DrawPiece(I,FTransform::Identity);
        else if(A.Mode==QIce::Space::Empty)Art[Prism+I].Move(Art[Prism+I].Rest,false);
    }
}

bool FQilanIce::Catch(int32 Index,FVector From,FVector To)
{
    auto& B=Block[Index];
    auto& D=Drinks();
    for(auto& C:D.Cups)
    {
        if(Owner.Hands->Items[C.Body].Broken || C.Lid || !QIce::Basin::Open(C.Shape) || (B.Ignore==C.Body && B.Mute>0.) ||
           !Owner.Hands->Items[C.Body].Shape.IsValid())continue;
        const auto T=D.Frame(C);
        if(FVector::DistSquared(T.GetLocation(),To)>FMath::Square(32.))continue;
        const auto A=T.InverseTransformPosition(From),Z=T.InverseTransformPosition(To);
        const double Rim=C.Shape.Rim().H+QIce::HalfZ*B.Scale;
        if(A.Z<Rim-.01 || Z.Z>=Rim || A.Z<Z.Z+.00001)continue;
        const double Hit=FMath::Clamp((A.Z-Rim)/(A.Z-Z.Z),0.,1.);
        const FVector At=FMath::Lerp(A,Z,Hit);
        QIce::Piece JoinedBlock=B;
        JoinedBlock.P=QRimeSite::Model(At);
        JoinedBlock.Yaw-=T.GetRotation().Rotator().Yaw*QIce::Pi/180.;
        if(!QIce::Basin::Fits(C.Shape,JoinedBlock))continue;
        const FVector V=Owner.Hands->Items[C.Body].Shape->GetPhysicsLinearVelocityAtPoint(T.TransformPosition(At));
        JoinedBlock.V=QRimeSite::Model(T.InverseTransformVectorNoScale(QRimeSite::UEPoint(B.V)-V)).Limit(365.);
        JoinedBlock.P.Z-=.003;
        JoinedBlock.Body=C.Body;JoinedBlock.Mode=QIce::Space::Cup;
        JoinedBlock.Ignore=-1;JoinedBlock.Settle=0.;JoinedBlock.Spin=.62-Index*.137;
        B=JoinedBlock;Onset[Index]=InStep;
        C.Still=0.;C.Ready=true;C.Incoming=D.Now+.216;
        C.Oscillation.U+=.087*(Index%2?-1.:1.);
        C.Oscillation.V+=.047;
        ++C.Bath.Count;
        ++Joined;
        D.Recently=D.Now+1.2;
        DrawPiece(Index,T);
        return true;
    }
    return false;
}

void FQilanIce::Unseat(int32 Body,const FTransform& Vessel,const FVector& Velocity,const FVector& Normal)
{
    if(!Active)return;
    using namespace QRimeSite;
    for(int32 I=0;I<MaxBlocks;++I)
    {
        auto& A=Block[I];
        if(A.Mode!=QIce::Space::Cup||A.Body!=Body)continue;
        A.P=Model(Vessel.TransformPosition(UEPoint(A.P))+Normal*.22);
        A.V=Model(Vessel.TransformVectorNoScale(UEPoint(A.V))+
            FVector::VectorPlaneProject(Velocity,Normal)*.53+Normal*(43.+I*4.));
        A.Yaw+=Vessel.Rotator().Yaw*QIce::Pi/180.;
        A.Mode=QIce::Space::Falling;A.Ignore=Body;A.Body=INDEX_NONE;
        A.Spin=1.61-.22*I;A.Mute=.12;A.Age=.4;A.Fraction=0.;
        DrawPiece(I,FTransform::Identity);
    }
}
void FQilanIce::Melt(int32 Index,double Ml)
{
    auto& B=Block[Index];
    Feeder.Melted+=Ml*QIce::FreshG;
    // Accumulate sub-droplet quantities even on a stationary surface. Always
    // flush the final droplet before reusing, retrieving or catching a block.
    Dew[Index]+=Ml;
    if(Dew[Index]<=0. || (Dew[Index]<.024 && B.Mass>0. && Ml>0.))return;
    auto& D=Drinks();
    const double Volume=Dew[Index];Dew[Index]=0.;
    const FVector At=QRimeSite::UEPoint(B.P);
    D.Added+=Volume;
    if(Owner.DrinkDrain(At))D.Drain.Add(Volume,0.);
    else D.Shoot(-1,0,At,FVector(0.,0.,-5.1),{Volume,0.},.088,0,0,0.);
    D.Recently=D.Now+.72;
}

void FQilanIce::Advance(int32 Index,double Dt)
{
    using namespace QRimeSite;
    auto& B=Block[Index];
    if(!B.Loose())return;
    B.Age+=Dt;B.Mute-=Dt;
    const bool Rest=B.Mode==QIce::Space::Resting;
    const double Old=B.Scale;
    QIce::Thermal Air;
    B.Fraction=0.;
    const double Chamber=Inside(UEPoint(B.P)-Origin)?Sense.Cabinet:QIce::IdleAir;
    const double Melted=B.Exchange(Air,0.,Chamber,Dt,Rest);
    if(Melted>0.)Melt(Index,Melted);
    if(B.Mass<=0.){B.Mode=QIce::Space::Empty;return;}
    if(Rest)
    {
        B.P.Z+=QIce::HalfZ*(B.Scale-Old);
        B.Settle-=Dt;
        if(B.Settle>0.)return;
    }
    const FVector A=UEPoint(B.P);
    B.V.Z-=QIce::Gravity*Dt;
    const FVector Next=A+UEPoint(B.V)*Dt+FVector(0.,0.,QIce::Gravity*.5*Dt*Dt);
    if(Catch(Index,A,Next))
    {
        // A loose drop that froze against the block follows it into the cup.
        if(Dew[Index]>0.)
        {
            if(auto* C=Drinks().Cup(B.Body))
            {
                Drinks().Added+=Dew[Index];Drinks().Fill(*C,{Dew[Index],0.},0,0.);
                Dew[Index]=0.;
            }
        }
        return;
    }
    const FVector Rel=A-Origin;
    // The exporter represents the whole header by a hand-sized guard. Only
    // the block on the escapement uses its physically open centre bore.
    const bool Chute=B.Age<.15 && FMath::Abs(Rel.X)<.37 && FMath::Abs(Rel.Y-QIce::Throat)<.16 && Rel.Z>12.16;
    bool Hit=false;
    FHitResult H;
    FVector N=FVector::UpVector,Final=Next;
    if(!Chute)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanLooseIce),true);
        Params.bFindInitialOverlaps=true;
        if(B.Mute>0. && Owner.Hands->Items.IsValidIndex(B.Ignore))
            Params.AddIgnoredComponent(Owner.Hands->Items[B.Ignore].Shape.Get());
        const FVector Half=FVector(QIce::HalfX,QIce::HalfY,QIce::HalfZ)*B.Scale;
        Hit=Owner.GetWorld()->SweepSingleByChannel(H,A,Next,Yaw(B.Yaw),ECC_PhysicsBody,
                                                 FCollisionShape::MakeBox(Half),Params);
        if(Hit)
        {
            N=H.Normal.GetSafeNormal();
            if(N.IsNearlyZero())N=FVector::UpVector;
            Final=H.bStartPenetrating?A+N*(.008+FMath::Clamp(double(H.PenetrationDepth),0.,2.)):
                                    H.Location+N*.005;
        }
        // Graded soil, pond ledges and stair nosings that are not Chaos
        // bodies use the same visible floor contacts as spills and drops.
        if(!Hit && Next.Z<A.Z)
        {
            const FVector Foot(0.,0.,Half.Z);
            if(Drinks().Trace(A-Foot,Next-Foot,H,B.Mute>0.?B.Ignore:-1,true) && H.ImpactNormal.Z>.27)
            {
                Hit=true;N=H.ImpactNormal;
                Final=H.ImpactPoint+Foot+N*.005;
            }
        }
    }
    B.P=Model(Final);
    B.Mode=QIce::Space::Falling;
    const bool OnTop=Hit && N.Z>.89;
    if(Hit)
    {
        B.Contact(Model(N),B.V.Dot(Model(N))<-32.?.189:0.,.123);
        if(OnTop && std::abs(B.V.Z)<2.5)
        {
            const double Slide=std::exp(-Dt*9.5);
            B.V={B.V.X*Slide,B.V.Y*Slide,0.};
            if(B.V.Length()<1.02)
            {
                B.V={};B.Spin=0.;B.Mode=QIce::Space::Resting;
                B.Settle=(H.GetComponent() && H.GetComponent()->Mobility==EComponentMobility::Movable)?.009:.13;
            }
        }
    }
    B.Yaw+=B.Spin*Dt;
    B.Spin*=std::exp(-Dt*(OnTop?12.:1.));
    if(!std::isfinite(B.P.Z) || B.P.Z< -1380.)
    {
        // Outside the modelled building. Keep this explicit in diagnostics,
        // independent of deliberate cleanup and every liquid ledger.
        if(Dew[Index]>0.){Drinks().Added+=Dew[Index];Drinks().Drain.Add(Dew[Index],0.);Dew[Index]=0.;}
        Loss+=B.Mass;B.Mode=QIce::Space::Empty;
    }
}
void FQilanIce::Tick(double Seconds)
{
    if(!Active)return;
    Stamp+=Seconds;Probe(Seconds);
    const double StartWater=Feeder.Produced;
    const int32 Steps=FMath::Clamp(FMath::CeilToInt(Seconds*180.),1,90);
    const double Dt=Seconds/Steps;
    for(auto& Start:Onset)Start=0.;
    for(int32 J=0;J<Steps;++J)
    {
        InStep=Dt*J;Stage(Dt);
        for(int32 I=0;I<MaxBlocks;++I)if(Block[I].Loose())Advance(I,Dt);
        for(int32 I=0;I<MaxBlocks;++I)if(Block[I].Loose())
            for(int32 K=I+1;K<MaxBlocks;++K)if(Block[K].Loose())
            {
                auto& A=Block[I];auto& B=Block[K];
                if(std::abs(A.P.X-B.P.X)>3.2 || std::abs(A.P.Y-B.P.Y)>3.2 ||
                   std::abs(A.P.Z-B.P.Z)>2.1)continue;
                const bool GroundA=A.Mode==QIce::Space::Resting,GroundB=B.Mode==QIce::Space::Resting;
                const double ZA=A.P.Z,ZB=B.P.Z;
                if(QIce::Basin::Pair(A,B)>.002)
                {
                    if(GroundA && A.P.Z<ZA){B.P.Z+=ZA-A.P.Z;A.P.Z=ZA;}
                    if(GroundB && B.P.Z<ZB){A.P.Z+=ZB-B.P.Z;B.P.Z=ZB;}
                    A.Settle=B.Settle=0.;
                }
            }
    }
    Owner.MEP.Frame.Drink((Feeder.Produced-StartWater)/QIce::FreshG);
    Draw();
}

void FQilanIce::Incoming(FQilanDrinks::FCup& C,const QPour::Mix& Amount,int32 Type,double Celsius)
{
    if(!Active || Amount.Ml<=0.)return;
    auto& E=C.Bath.Heat;
    E.SoluteJ=QIce::Thermal::SolidHeat(C.Drink,C.Type);
    E.Feed(C.Drink.Ml,Amount.Ml,Celsius,QIce::Thermal::SolidHeat(Amount,Type));
    if(C.Bath.Stove)
    {
        // Book the actual incoming mass and heat before the stove's
        // next measurement. That routine adds only unmeasured liquid.
        const double G=QIce::FreshG*(Amount.Ml+Amount.Extra(Type)*Amount.Dye);
        double Ignore=0.;
        Owner.Galley->IceRange(C.Body,Ignore,G*4.18*FMath::Clamp(Celsius,0.,100.),G);
    }
}

void FQilanIce::InCup(FQilanDrinks::FCup& C,const FTransform& T,const FVector& N,double Dt)
{
    if(!Active || !C.Bath.Any())return;
    using namespace QRimeSite;
    auto& A=Owner.Hands->Items[C.Body];
    auto& D=Drinks();
    const auto G=Model(T.InverseTransformVectorNoScale(FVector::UpVector));
    const auto Accel=Model(T.InverseTransformVectorNoScale(C.Acceleration));
    const auto Normal=Model(N);
    const int32 Steps=FMath::Clamp(FMath::CeilToInt(Dt*180.),1,90);
    const double Step=Dt/Steps;
    const double Density=QIce::FreshG*(1.+C.Drink.Extra(C.Type)*C.Drink.Ratio());
    C.Bath.Heat.SoluteJ=QIce::Thermal::SolidHeat(C.Drink,C.Type);
    const double Before=C.Bath.Heat.Total(C.Drink.Ml),InitialMl=C.Drink.Ml;
    const double Room=Inside(T.GetLocation()-Origin)?Sense.Cabinet:QIce::IdleAir;
    QIce::Basin Solver;
    for(int32 I=0;I<Steps;++I)
    {
        Solver.Count=0;
        for(int32 K=0;K<MaxBlocks;++K)
            if(Block[K].Mode==QIce::Space::Cup && Block[K].Body==C.Body && Onset[K]<=I*Step+.000001)
                Solver.B[Solver.Count++]=Block+K;
        if(Solver.Count==0)continue;
        const double Water=Solver.Step(C.Bath,C.Shape,C.Drink.Ml,Normal,G,Accel,Density,Room,Step);
        if(Water>0.)
        {
            // The solid has already lost this mass. The drink ledger sees
            // it once as pure water. No new dye, foam, rinse or new cup.
            C.Drink.Add(Water,0.);
            D.Added+=Water;
            Feeder.Melted+=Water*QIce::FreshG;
        }
        for(int32 K=0;K<Solver.Count;++K)
        {
            auto& B=*Solver.B[K];const int32 Index=int32(&B-Block);
            if(B.Mass<=0.)
            {
                B.Mode=QIce::Space::Empty;B.Body=-1;Art[Prism+Index].Move(Art[Prism+Index].Rest,false);
                continue;
            }
            if(B.P.Z>C.Shape.Rim().H+QIce::HalfZ*B.Scale+.007 && B.V.Z>0.)
            {
                const FVector Q=T.TransformPosition(UEPoint(B.P));
                const FVector Carry=A.Active?A.Shape->GetPhysicsLinearVelocityAtPoint(Q).GetClampedToMaxSize(385.):FVector::ZeroVector;
                B.V=Model(T.TransformVectorNoScale(UEPoint(B.V))+Carry);
                B.P=Model(Q);B.Yaw+=T.Rotator().Yaw*QIce::Pi/180.;
                B.Mode=QIce::Space::Falling;B.Ignore=C.Body;B.Body=-1;
                B.Mute=.109;B.Spin=1.16-.193*Index;B.Age=.4;B.Fraction=0.;
                for(int32 J=I+1;J<Steps && B.Loose();++J)
                {
                    InStep=J*Step;Advance(Index,Step);
                }
                if(B.Loose())DrawPiece(Index,FTransform::Identity);
                D.Recently=D.Now+.48;
            }
        }
    }
    if(C.Bath.Stove)
    {
        const double Delta=C.Bath.Heat.Total(C.Drink.Ml)-Before;
        double Ignore=0.;
        Owner.Galley->IceRange(C.Body,Ignore,Delta,(C.Drink.Ml-InitialMl)*QIce::FreshG);
    }
    Solver.Collect(Block,C.Body);Solver.Surface(C.Bath,C.Shape,C.Drink.Ml,Normal);
    for(int32 K=0;K<Solver.Count;++K)DrawPiece(int32(Solver.B[K]-Block),T);
    C.TrimMl=-1.;
    C.Ready=true;
}
int32 FQilanIce::Select(const FVector& Eye,const FVector& Dir,double& Distance)const
{
    if(!Active || Owner.Hands->Holding>=0)return INDEX_NONE;
    int32 Code=INDEX_NONE;
    for(int32 I=0;I<MaxBlocks;++I)
    {
        const auto& B=Block[I];
        if(!B.Loose() || B.Age<.22 || B.P.Z<-1320. || B.V.Length()>28.)continue;
        const FVector V=QRimeSite::UEPoint(B.P)-Eye;
        const double D=FVector::DotProduct(V,Dir);
        if(D<=0. || D>245. || D>Distance+1.48)continue;
        const double H=FMath::Square(FMath::Max(.78,1.28*B.Scale))-(V-Dir*D).SizeSquared();
        if(H<=0.)continue;
        const double Front=D-FMath::Sqrt(H);
        if(Front>Distance)continue;
        FHitResult Barrier;
        if(Drinks().Trace(Eye,Eye+Dir*Front,Barrier,-1,true))continue;
        Distance=Front;Code=960+I;
    }
    return Code;
}
bool FQilanIce::Reclaim(int32 Code)
{
    if(!Active || !Key(Code) || Owner.Hands->Holding>=0)return false;
    const int32 I=Code-960;auto& B=Block[I];
    if(!B.Loose())return false;
    if(Dew[I]>0.)Melt(I,0.);
    Feeder.Cleared+=B.Mass;Feeder.Note=QIce::Collected;Feeder.Timer=1.29;
    B.Mode=QIce::Space::Empty;
    Art[Prism+I].Move(Art[Prism+I].Rest,false);
    Owner.NextSignal=0.f;
    return true;
}
void FQilanIce::Press(int32 Code,FVector2D Pointer)
{
    if(!Active || !Key(Code))return;
    Down=Code;Pressed=Pointer;
}
void FQilanIce::Release(bool Cancel,FVector2D Pointer)
{
    const int32 Code=Down;Down=INDEX_NONE;
    if(Cancel || !Key(Code) || (Pointer-Pressed).Size()>.052 || Owner.Hands->Button!=Code)return;
    Reclaim(Code);
}
bool FQilanIce::Control(const FString& Op)
{
    if(Op.Len()!=5 || !Op.StartsWith(TEXT("ice_")) || Op[4]<TEXT('0') || Op[4]>TEXT('7'))return false;
    const int32 Code=960+Op[4]-TEXT('0');
    if(Owner.Hands->Button!=Code)return false;
    return Reclaim(Code);
}
FString FQilanIce::Status()const
{
    if(!Active)return TEXT("[]");
    const auto& F=Feeder;
    const int32 Flags=int32(Sense.Power)+2*int32(Sense.Water)+4*int32(Sense.Open)+
        8*int32(Sense.Held)+16*int32(Sense.Aligned)+32*int32(Sense.Safe)+64*int32(F.Armed);
    FString Pieces;
    int32 InAir=0,OnFloor=0;
    double Total=F.Mould+F.Cleared+F.Melted+Loss;
    for(int32 I=0;I<MaxBlocks;++I)
    {
        const auto& B=Block[I];
        if(B.Mode!=QIce::Space::Empty)Total+=B.Mass;
        if(!B.Loose())continue;
        if(B.Mode==QIce::Space::Falling)++InAir;
        else ++OnFloor;
        if(!Pieces.IsEmpty())Pieces+=TEXT(",");
        Pieces+=FString::Printf(TEXT("[%d,%.3f,%.3f,%.3f,%.3f,%d]"),I,B.P.X,B.P.Y,B.P.Z,B.Mass,int32(B.Mode==QIce::Space::Resting));
    }
    return FString::Printf(TEXT("[%d,%d,%d,%d,%.3f,%.3f,%.4f,%.2f,%d,%d,%d,%d,%.4f,%.4f,%.4f,%.6f,%d,%.4f,[%s]]"),
        F.Stage,F.Note,Flags,F.Count,F.Shelf,F.Gate,F.Freeze,F.Stored,F.Servings,Joined,InAir,OnFloor,F.Melted,
        F.Cleared,F.Produced,MaxBlocks*QIce::Gram+F.Produced-Total,F.Replenished,Loss,*Pieces);
}
