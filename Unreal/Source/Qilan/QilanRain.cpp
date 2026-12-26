
#include "QilanRain.h"
#include "QilanDew.h"
#include "QilanRainSkin.h"
#include "QilanJetSkin.h"
#include "QilanClearance.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "QilanDrinks.h"
#include "Dom/JsonObject.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "QilanShowerAirRender.inl"

namespace QRainBridge
{
    inline FVector Metric(QShower::V3 P){return {P.X,P.Y,P.Z};}
    inline QShower::V3 Local(const FVector& V){return {V.X,V.Y,V.Z};}
    inline QJet::Point Point(const FVector& V){return {V.X,V.Y,V.Z};}
    inline QClear::V Axis(const FVector& V){return {V.X,V.Y,V.Z};}
    inline QClear::OBB Bounds(const FTransform& T,const FVector& H)
    {
        return {Axis(T.GetLocation()),Axis(H),{Axis(T.GetUnitAxis(EAxis::X)),Axis(T.GetUnitAxis(EAxis::Y)),Axis(T.GetUnitAxis(EAxis::Z))}};
    }
    inline FVector Position(const TArray<TSharedPtr<FJsonValue>>& A)
    {
        if(A.Num()!=3)return FVector::ZeroVector;
        return FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber())*100.;
    }
    // A narrow view looking onto the opaque valve wall has little of the
    // bright bathroom opening in it. The irradiance probe at the viewer
    // is hemispheric. Give the shaded wall a small, bounded spot weight.
    // All points are metres from the surveyed floor of the installed bay.
    inline double WetFace(const QShower::Rack& Bay,QShower::V3 Eye,QShower::V3 Gaze)
    {
        if(Bay.Deep() || Gaze.X>=-.44 || Eye.X<=Bay.Left() || Eye.X>=Bay.Width ||
           Eye.Y<=.19 || Eye.Y>=Bay.Depth || Eye.Z<=.36 || Eye.Z>=Bay.Plate.Z)return 0.;
        const double Span=std::fmin(Bay.Right(),1.93);
        const auto Spot=Eye+Gaze*((Bay.Left()-Eye.X)/Gaze.X);
        auto Blend=[](double X,double Start,double Reach){return QShower::Ease((X-Start)/Reach);};
        const double Room=Blend(Eye.X,Bay.Left(),.27)*Blend(Span-Eye.X,0.,.48)
            *Blend(Eye.Y,.19,.35)*Blend(Bay.Depth-Eye.Y,0.,.34)
            *Blend(Eye.Z,.36,.54)*Blend(Bay.Plate.Z-Eye.Z,0.,.39);
        const double Wall=Blend(-Gaze.X,.44,.47)
            *Blend(Spot.Y,.04,.39)*Blend(Bay.Depth-Spot.Y,-.075,.304)
            *Blend(Spot.Z,.04,.64)*Blend(Bay.Plate.Z-Spot.Z,-.024,.38);
        return Room*Wall;
    }
    constexpr double Tilt=-16.*QShower::Rad;
    inline FVector Shaft(double Z)
    {
        return Metric(QShower::Ferrule+QShower::RX({0.,0.,Z},Tilt))*100.;
    }
    struct FSample
    {
        int32 Item=INDEX_NONE;
        UBoxComponent* Shape=nullptr;
        FVector Mid=FVector::ZeroVector,Half=FVector::ZeroVector;
        FTransform Pose;
        double Radius=0.;
        bool Cup=false,Pad=false;
        double Caught=0.,Running=0.;
        FVector Origin=FVector::ZeroVector,Stop=FVector::ZeroVector,Contact=FVector::ZeroVector;
    };
}

struct FQilanRain::FUnit
{
    FString Name;
    TWeakObjectPtr<UPrimitiveComponent> Parts[5];
    TWeakObjectPtr<UBoxComponent> Guard[2];
    FTransform Home[5];
    TWeakObjectPtr<UProceduralMeshComponent> Liquid,Hose;
    QShower::Rack Spec;
    QShowerDraw::FBathVolume Air;
    TSharedPtr<QShower::Stream> Model;
    FVector Origin=FVector::ZeroVector;
    bool Drawn=false,Flexing=false;
    double LastFrame=-2.,LastHose=-2.;
    FTransform Place(const QShower::Pose& Pose)const
    {
        const FQuat Turn=FQuat(FVector::UpVector,Pose.Pan)*FQuat(FVector::ForwardVector,Pose.Tilt);
        const FVector Shift=QRainBridge::Metric(Pose.Transform({}))*100.;
        return FTransform(Home[3].GetRotation()*Turn,Home[3].TransformPosition(Shift));
    }
    FVector Extent(int32 I)const{return I?FVector(1.91,1.91,5.98):FVector(1.44,1.44,9.23);}
    FTransform Proxy(int32 I,const QShower::Pose& Pose)const
    {
        const FTransform T=Place(Pose);
        const FVector P=T.TransformPosition(QRainBridge::Shaft(I?.247:.094));
        return FTransform(T.GetRotation()*FQuat(FVector::ForwardVector,QRainBridge::Tilt),P);
    }
    void Align()
    {
        for(int32 I=0;I<3;I++)if(auto* M=Parts[I].Get())
        {
            const FQuat R=Home[I].GetRotation()*FQuat(FVector::RightVector,Model->Mixer.Dial(I));
            if(!R.Equals(M->GetComponentQuat(),1.e-7))M->SetWorldRotation(R,false,nullptr,ETeleportType::TeleportPhysics);
        }
        if(auto* M=Parts[3].Get())
        {
            const FTransform T=Place(Model->Handle);
            if(!M->GetComponentTransform().Equals(T,1.e-6))
            {
                M->SetWorldTransform(T,false,nullptr,ETeleportType::TeleportPhysics);
                for(int32 J=0;J<2;J++)if(auto* G=Guard[J].Get())
                    G->SetWorldTransform(Proxy(J,Model->Handle),false,nullptr,ETeleportType::TeleportPhysics);
            }
        }
    }
    void Hide()
    {
        if(auto* C=Liquid.Get())C->SetVisibility(false);
        if(auto* C=Hose.Get())C->SetVisibility(false);
        if(auto* M=Parts[4].Get())M->SetVisibility(true);
        LastFrame=LastHose=-2.;Drawn=Flexing=false;
    }
};

struct FQilanRain::FPainter
{
    QShower::Skin Skin;
    TArray<FVector> Positions,Normals;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> Tangents;
    TArray<FLinearColor> Colors;
    TArray<int32> Faces;
    bool Submit(UProceduralMeshComponent* C,int32 Section,const QShower::Mesh& Data,bool Metal=false)
    {
        auto* Old=Section<C->GetNumSections()?C->GetProcMeshSection(Section):nullptr;
        if(!Data.Size() || Data.Indices.empty())
        {
            if(Old && Old->bSectionVisible)C->SetMeshSectionVisible(Section,false);
            return false;
        }
        const int32 Count=Data.Size();
        Positions.Reset(Count);Normals.Reset(Count);UV.Reset(Count);Tangents.Reset(Count);
        Colors.Reset(Count);
        for(const auto& Q:Data.Points)
        {
            const FVector N=QRainBridge::Metric(Q.N);
            const FVector Ref=FMath::Abs(N.X)<.92?FVector::ForwardVector:FVector::RightVector;
            Positions.Add(QRainBridge::Metric(Q.P)*100.);
            Normals.Add(N);
            Tangents.Emplace(FVector::VectorPlaneProject(Ref,N).GetSafeNormal(),false);
            UV.Emplace(Q.U,Q.V);
            Colors.Add(Metal?FLinearColor::White:FLinearColor(.052f,.087f,.096f,1.f));
        }
        const int32 NIndices=int32(Data.Indices.size());
        // Wet cells are sparse and their topology may change even if the
        // number of vertices and faces coincides with the previous frame.
        if(Old && Old->ProcVertexBuffer.Num()==Count && Old->ProcIndexBuffer.Num()==NIndices &&
           FMemory::Memcmp(Old->ProcIndexBuffer.GetData(),Data.Indices.data(),sizeof(int32)*NIndices)==0)
        {
            if(!Old->bSectionVisible)C->SetMeshSectionVisible(Section,true);
            C->UpdateMeshSection_LinearColor(Section,Positions,Normals,UV,Colors,Tangents,false);
        }
        else
        {
            Faces.Reset(NIndices);Faces.Append(Data.Indices.data(),NIndices);
            C->CreateMeshSection_LinearColor(Section,Positions,Faces,Normals,UV,Colors,Tangents,false,false);
        }
        return true;
    }
};

FQilanRain::FQilanRain(AQilanPawn& InOwner):Owner(InOwner),Painter(MakeShared<FPainter>()){}

bool FQilanRain::Add(UPrimitiveComponent* Part,const TSharedPtr<FJsonObject>& Data)
{
    if(!Part || !Data)return false;
    const int32 I=Data->GetIntegerField(TEXT("index")),K=Data->GetIntegerField(TEXT("part"));
    if(I<0 || I>=5 || K<0 || K>=5)return false;
    if(Units.Num()<=I)Units.SetNum(I+1);
    if(!Units[I])Units[I]=MakeShared<FUnit>();
    auto& U=*Units[I];
    if(U.Parts[K].IsValid() || !Part->GetComponentTransform().GetScale3D().Equals(FVector::OneVector,.0001))return false;
    U.Parts[K]=Part;U.Home[K]=Part->GetComponentTransform();
    if(K==0)
    {
        U.Name=Data->GetStringField(TEXT("key"));
        U.Origin=QRainBridge::Position(Data->GetArrayField(TEXT("corner")));
        const auto Top=QRainBridge::Position(Data->GetArrayField(TEXT("roof")));
        const auto& B=Data->GetArrayField(TEXT("bed"));
        if(U.Name.IsEmpty()||B.Num()!=4||U.Origin.IsNearlyZero())return false;
        U.Spec.Id=I;U.Spec.Width=B[0]->AsNumber();U.Spec.Depth=B[1]->AsNumber();
        U.Spec.Inlet=B[2]->AsNumber();U.Spec.Glass=B[3]->AsNumber();
        U.Spec.Plate=QRainBridge::Local((Top-U.Origin)*.01);
        if(U.Spec.Width<1.4 || U.Spec.Depth<1.16 || U.Spec.Plate.Z<2. || U.Spec.Plate.Z>2.55)return false;
    }
    return true;
}

bool FQilanRain::Setup()
{
    if(Units.IsEmpty())return true;
    if(Units.Num()!=5 || !Owner.Hands)return false;
    auto* Thread=Owner.FlowSurface(false);
    auto* Sheen=Owner.FlowSurface(true);
    if(!Thread||!Sheen)return false;
    auto* Volume=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Masters/M_ShowerAir.M_ShowerAir"));
    int32 Installed=0;
    for(auto& Item:Units)
    {
        if(!Item)return false;
        auto& U=*Item;
        for(const auto& P:U.Parts)if(!P.IsValid())return false;
        U.Spec.Clip=QRainBridge::Local((U.Home[3].GetLocation()-U.Origin)*.01);
        if(!U.Home[3].Equals(U.Home[4],.0001)||U.Spec.Clip.Z<1.29||U.Spec.Clip.Z>1.64)return false;
        U.Model=MakeShared<QShower::Stream>(U.Spec);
        for(int32 I=0;I<2;I++)U.Guard[I]=Owner.Hands->Box(U.Extent(I),U.Proxy(I,U.Model->Handle),true);
        for(int32 I=0;I<3;I++)
        {
            const auto& Base=U.Home[I];
            const FTransform Face(Base.GetRotation(),Base.TransformPosition(FVector(0.,1.49,0.)));
            Owner.Hands->Box(FVector(2.68,1.49,2.68),Face,false);
        }
        auto* Chrome=U.Parts[4]->GetMaterial(0);
        if(!Chrome)return false;
        const auto Make=[&](bool Rigid)
        {
            auto* C=NewObject<UProceduralMeshComponent>(Owner.Site);
            Owner.Site->AddInstanceComponent(C);
            C->SetMobility(EComponentMobility::Movable);
            C->SetupAttachment(Owner.Site->GetRootComponent());
            C->SetRelativeLocation(U.Origin);
            C->SetGenerateOverlapEvents(false);
            C->SetCanEverAffectNavigation(false);
            C->SetCastShadow(Rigid);
            C->SetVisibleInRayTracing(false);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetAffectDynamicIndirectLighting(false);
            C->SetAffectDistanceFieldLighting(false);
            C->SetMaterial(0,Rigid?Chrome:Thread);
            if(!Rigid){C->SetMaterial(1,Sheen);C->SetTranslucentSortPriority(1);}
            C->SetVisibility(false);
            C->RegisterComponent();
            return C;
        };
        U.Liquid=Make(false);U.Hose=Make(true);
        if(U.Air.Mount(Owner.Site.Get(),Volume,U.Origin,U.Spec))++Installed;
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_SHOWER_AIR volumes=%d rooms=%d"),Installed,Units.Num());
    if(Installed!=Units.Num())
        UE_LOG(LogTemp,Warning,TEXT("QILAN_SHOWER_AIR missing optics. Water remains operational."));
    UE_LOG(LogTemp,Display,TEXT("QILAN_SHOWER rooms=%d portsPerRoom=%d"),Units.Num(),QShower::Ports);
    return true;
}

float FQilanRain::WetFaceWeight(const FVector& EyeCm,const FVector& Axis)const
{
    if(Axis.X>=-.44)return 0.f;
    for(const auto& Frame:Units)if(Frame && Frame->Model)
    {
        const auto Eye=QRainBridge::Local((EyeCm-Frame->Origin)*.01);
        const double Value=QRainBridge::WetFace(Frame->Spec,Eye,QRainBridge::Local(Axis));
        if(Value>0.)return float(Value);
    }
    return 0.f;
}

void FQilanRain::Reset()
{
    Held=INDEX_NONE;
    for(auto& Item:Units)if(Item&&Item->Model)
    {
        Item->Model->Restore();Item->Align();Item->Hide();Item->Air.Reset();
    }
}
void FQilanRain::Release()
{
    if(Units.IsValidIndex(Held))Units[Held]->Model->Held=false;
    Held=INDEX_NONE;
}
int32 FQilanRain::Select(const FVector& Eye,const FVector& Dir,double& InOut)const
{
    double Best=FMath::Min(InOut,280.);
    int32 Chosen=INDEX_NONE;
    const auto E=QRainBridge::Point(Eye),D=QRainBridge::Point(Dir);
    for(const auto& U:Units)
    {
        if(!U||!U->Model)continue;
        if(U->Home[1].InverseTransformPosition(Eye).Y<=.15)continue;
        if((U->Home[1].GetLocation()-Eye).Size()>Best+173.)continue;
        for(int32 I=0;I<3;I++)
        {
            const auto& T=U->Home[I];
            const FVector Face=T.TransformPosition(FVector(0.,2.72,0.));
            const double Hit=QJet::Capsule(E,D,QRainBridge::Point(T.GetLocation()),QRainBridge::Point(Face),3.29,Best);
            if(Hit<Best){Best=Hit;Chosen=140+4*U->Spec.Id+I;}
        }
        const auto T=U->Place(U->Model->Handle);
        const FVector A=T.TransformPosition(QRainBridge::Shaft(.014));
        const FVector B=T.TransformPosition(QRainBridge::Shaft(.294));
        const double Hit=QJet::Capsule(E,D,QRainBridge::Point(A),QRainBridge::Point(B),2.16,Best);
        if(Hit<Best){Best=Hit;Chosen=143+4*U->Spec.Id;}
    }
    if(Chosen>=0)InOut=Best;
    return Chosen;
}

void FQilanRain::Press(int32 Id,const FVector2D& Pointer)
{
    if(!IsButton(Id) || Held>=0)return;
    const int32 Slot=(Id-140)/4,K=(Id-140)%4;
    if(!Units.IsValidIndex(Slot))return;
    auto& S=*Units[Slot]->Model;
    if(K==3)
    {
        Start=Pointer;Held=Slot;
        S.Held=true;S.WantPan=S.Pan;S.WantRise=S.Rise;
    }
    else S.Mixer.Press(K);
    Owner.NextSignal=0.f;
}
void FQilanRain::Aim(const FVector2D& Pointer)
{
    if(!Units.IsValidIndex(Held))return;
    auto& S=*Units[Held]->Model;
    S.WantPan=QShower::Bound((Start.X-Pointer.X)*4.8,-1.,1.);
    S.WantRise=QShower::Bound((Start.Y-Pointer.Y)*7.3,-1.,1.);
}
bool FQilanRain::Input(const FString& Op)
{
    if(Op==TEXT("rainOff"))
    {
        for(auto& U:Units)if(U&&U->Model)U->Model->Mixer.Open[0]=U->Model->Mixer.Open[1]=false;
        Release();return true;
    }
    // rain IJ. I is a bay, J is one of five temperature detents or one of
    // the two outlet toggles. 7/8 trim the same valve by one degree.
    // Wand capture is a local physical hit only.
    if(Op.Len()!=6 || !Op.StartsWith(TEXT("rain"),ESearchCase::CaseSensitive))return false;
    const int32 I=Op[4]-'0',J=Op[5]-'0';
    if(!Units.IsValidIndex(I)||J<0||J>8)return false;
    auto& M=Units[I]->Model->Mixer;
    if(J<5)M.Detent(J);
    else if(J<7)M.Press(J-4);
    else M.Nudge(J==7?-1:1);
    return true;
}
FString FQilanRain::Hint(int32 Id)const
{
    if(!IsButton(Id))return FString();
    switch((Id-140)%4)
    {
    case 0:return TEXT("Click for preset | Wheel for 1 C steps");
    case 1:return TEXT("Click to toggle rain plate");
    case 2:return TEXT("Click to toggle hand spray");
    default:return TEXT("Drag to rinse, release to dock");
    }
}


void FQilanRain::Run(FUnit& Zone,double Dt,double Feed)
{
    using namespace QRainBridge;
    using QShower::Surface;
    auto& S=*Zone.Model;
    auto& Hands=*Owner.Hands;
    auto* Drinks=Hands.Drinks.Get();
    const FVector Eye=Owner.GetActorLocation();
    const FVector LocalEye=Eye-Zone.Origin;
    const FVector Mid=FVector(S.Bay.Width*50.,S.Bay.Depth*50.,119.);
    const FVector Half=Mid+FVector(6.);
    const bool InRoom=!Owner.bFly && !Owner.bSeated && Owner.bMoved &&
        LocalEye.Z>103. && LocalEye.Z<216. &&
        LocalEye.X>11. && LocalEye.X<S.Bay.Width*100.-9. &&
        LocalEye.Y>11. && LocalEye.Y<S.Bay.Depth*100.-9.;
    TArray<FSample,TInlineAllocator<8>> Nearby;
    for(int32 I=0;I<Hands.Items.Num();I++)
    {
        auto& Item=Hands.Items[I];
        auto* Body=Item.Shape.Get();
        if(!Body)continue;
        const FVector P=Body->GetComponentLocation()-Zone.Origin;
        const double R=Item.Half.Size()+.24;
        const FVector Delta=(P-Mid).GetAbs()-Half;
        if(Delta.GetMax()>R)continue;
        auto& Link=Nearby.AddDefaulted_GetRef();
        Link.Item=I;Link.Shape=Body;
        Link.Mid=P;Link.Radius=R;Link.Half=Item.Half;
        Link.Pose=Body->GetComponentTransform();
        Link.Cup=Drinks&&Drinks->Contains(I);
        Link.Pad=Drinks&&Drinks->IsPad(I);
    }

    const auto Allowed=[&](const QShower::Pose& A,const QShower::Pose& B)
    {
        if(Nearby.IsEmpty())return true;
        for(int32 J=0;J<2;J++)
        {
            const FTransform P=Zone.Proxy(J,A),Q=Zone.Proxy(J,B);
            const auto E=Zone.Extent(J);
            const int32 Steps=FMath::Clamp(FMath::CeilToInt((Q.GetLocation()-P.GetLocation()).Size()/.41),1,24);
            for(const auto& Link:Nearby)
            {
                if((Q.GetLocation()-Link.Pose.GetLocation()).Size()>Link.Radius+24.)continue;
                const auto Target=Bounds(Link.Pose,Link.Half);
                double Gap=QClear::clearance(Bounds(P,E),Target);
                for(int32 L=1;L<=Steps;L++)
                {
                    FTransform Trial;
                    Trial.Blend(P,Q,double(L)/Steps);
                    const double Candidate=QClear::clearance(Bounds(Trial,E),Target);
                    if(Candidate<.041 && Candidate<Gap-1.e-7)return false;
                    Gap=Candidate;
                }
            }
        }
        return true;
    };

    // Intersect each short travelled segment with the physical compound shape,
    // not with a filled drinking glass. Aggregate only drops of this frame for
    // each port, so the mixer does not issue hundreds of overflow calls.
    const auto Contact=[&](QShower::V3 A,QShower::V3 B,double Ml,QShower::Touch& Hit)
    {
        if(!InRoom&&Nearby.IsEmpty())return;
        const FVector LocalA=Metric(A)*100.,LocalB=Metric(B)*100.;
        const FVector Delta=LocalB-LocalA;
        const double Travel=Delta.Size();
        if(Travel<.00001)return;
        const FVector Direction=Delta/Travel;
        if(InRoom)
        {
            const double Stop=Hit.T*Travel;
            const double Body=QJet::Capsule(Point(LocalA),Point(Direction),
                Point(LocalEye-FVector(0.,0.,24.5)),Point(FVector(LocalEye.X,LocalEye.Y,23.)),14.6,Stop);
            if(Body<Stop)Hit.Hit(Body/Travel,Surface::Person,A,B-A);
        }
        if(Nearby.IsEmpty())return;
        const FVector From=LocalA+Zone.Origin,To=LocalB+Zone.Origin;
        int32 Which=-1;
        bool Mouth=false;
        for(int32 K=0;K<Nearby.Num();K++)
        {
            auto& Link=Nearby[K];
            const double Extra=Link.Cup?7.5:.02;
            if((LocalA-Link.Mid).SizeSquared()>FMath::Square(Link.Radius+Travel+Extra))continue;
            const auto U=Link.Pose.InverseTransformPosition(From);
            const auto V=Link.Pose.InverseTransformVectorNoScale(Direction);
            if(QJet::Slab(Point(U),Point(V),Point(Link.Half+FVector(Extra)),Travel)>=Travel)continue;
            double Stop=Hit.T*Travel;
            bool IsMouth=false;
            FHitResult Impact;
            if(Link.Shape->LineTraceComponent(Impact,From,To,FCollisionQueryParams::DefaultQueryParam) &&
               Impact.Distance<Stop)Stop=Impact.Distance;
            if(Link.Cup)
            {
                Stop=FMath::Min(Stop,Drinks->CoverHit(Link.Item,From,To,Stop));
                const auto Ring=Drinks->Intercept(From,To,INDEX_NONE);
                if(Ring.Index>=0 && Drinks->Cups[Ring.Index].Body==Link.Item && Ring.Param*Travel<Stop)
                {
                    Stop=Ring.Param*Travel;IsMouth=true;
                }
            }
            if(Stop<Hit.T*Travel)
            {
                Which=K;Mouth=IsMouth;
                Hit.Hit(Stop/Travel,IsMouth||Link.Pad?Surface::Cup:Surface::Prop,A,B-A);
            }
        }
        if(Which<0)return;
        auto& Link=Nearby[Which];
        if(Mouth)
        {
            Link.Origin=From;Link.Stop=To;Link.Caught+=Ml;
        }
        else
        {
            Link.Contact=Metric(Hit.P)*100.+Zone.Origin;
            Link.Running+=Ml;
        }
    };

    const double Drawn=S.Reading.Drawn,Drained=S.Reading.Drained,Heat=S.Mixer.HeatMl;
    S.Advance(Dt,Feed,Contact,Allowed);
    Owner.MEP.Frame.Use(S.Reading.Drawn-Drawn,S.Mixer.HeatMl-Heat);
    Owner.MEP.Frame.Drain(S.Reading.Drained-Drained);
    if(Drinks)
    {
        for(auto& Link:Nearby)
        {
            if(Link.Caught>0.)
            {
                FVector Hit=Link.Stop;
                if(!Owner.CatchWater(Link.Origin,Link.Stop,Link.Caught/Dt,Dt,Hit))
                {
                    // The cup changed state between the test and the transfer.
                    // Recredit the runoff in this shower, once.
                    S.Reading.Taken-=Link.Caught;
                    S.WetBed(Local((Link.Stop-Zone.Origin)*.01),Link.Caught);
                }
            }
            if(Link.Running<=0.)continue;
            if(Link.Pad)Drinks->DeflectTap(Link.Contact,Link.Item,Link.Running);
            else Drinks->Dampen(Link.Item,Link.Contact,Link.Running);
        }
    }
    Zone.Align();
}

void FQilanRain::Paint(FUnit& Zone,bool Distant)
{
    auto& S=*Zone.Model;
    auto* C=Zone.Liquid.Get();
    auto* Hose=Zone.Hose.Get();
    auto* Static=Zone.Parts[4].Get();
    if(!C||!Hose||!Static)return;
    if(S.Travel>.0)
    {
        if(S.Now-Zone.LastHose>.012 || !Zone.Flexing)
        {
            Painter->Skin.Hose(S.Bay,S.Handle);
            Painter->Submit(Hose,0,Painter->Skin.Flex,true);
            Static->SetVisibility(false);Hose->SetVisibility(true);
            Zone.LastHose=S.Now;Zone.Flexing=true;
        }
    }
    else if(Zone.Flexing)
    {
        Static->SetVisibility(true);Hose->SetVisibility(false);Zone.Flexing=false;
    }
    const bool Descent=!S.Live.empty();
    const bool Moist=S.Floor.Total+S.Front.Total+S.Side.Total>.0001;
    if(!Descent&&!Moist)
    {
        if(Zone.Drawn){C->SetVisibility(false);Zone.Drawn=false;}
        return;
    }
    if(S.Now-Zone.LastFrame<(Distant?.055:Descent?.023:.058)&&Zone.Drawn)return;
    Zone.LastFrame=S.Now;
    Painter->Skin.Draw(S,Distant);
    const bool Thread=Painter->Submit(C,0,Painter->Skin.Water);
    const bool Film=Painter->Submit(C,1,Painter->Skin.Film);
    Zone.Drawn=Thread||Film;
    C->SetVisibility(Zone.Drawn);
}

void FQilanRain::Tick(double Dt)
{
    if(!(Dt>0.)||!Owner.Hands)return;
    if(Held>=0 && (!Owner.Hands->Mode || FVector::DistSquared(
       Owner.GetActorLocation(),Units[Held]->Home[3].GetLocation())>FMath::Square(315.)))Release();
    for(int32 Slot=0;Slot<Units.Num();++Slot)
    {
        auto& Unit=Units[Slot];
        if(!Unit||!Unit->Model)continue;
        auto& U=*Unit;
        const double D2=FVector::DistSquared(Owner.GetActorLocation(),U.Home[1].GetLocation());
        U.Model->Mixer.HotC=Owner.MEP.Warm();
        if(U.Model->Busy())
        {
            const double Before=U.Model->Reading.Mist;
            Run(U,Dt,Owner.MEP.Rain(Slot));
            if(Owner.Dew)Owner.Dew->Charge(Slot,U.Model->Reading.Mist-Before);
        }
        else
        {
            U.Model->Mixer.Advance(FMath::Min(.12,Dt),Owner.MEP.Rain(Slot));
            U.Model->Now+=FMath::Min(.12,Dt);
            if(U.Drawn||U.Flexing)U.Hide();
        }
        const auto* Services=Owner.Facilities.Get();
        U.Air.Update(*U.Model,U.Origin,D2,Owner.UtilityOn(5),
                     Services?Services->RoomTemperature():24.,Services?Services->RoomRH():47.,
                     Owner.Daylight,Owner.Lamps);
        if(!U.Model->Busy() && !U.Drawn && !U.Flexing)continue;
        if(D2<FMath::Square(1060.))Paint(U,D2>FMath::Square(390.));
        else if(U.Drawn||U.Flexing)U.Hide();
    }
}

FString FQilanRain::Status()const
{
    FString Out=TEXT(",\"showers\":[");
    for(int32 I=0;I<Units.Num();I++)
    {
        if(I)Out+=TEXT(",");
        const auto& U=*Units[I];
        const auto& S=*U.Model;
        const auto& M=S.Mixer;
        Out+=FString::Printf(TEXT("[\"%s\",%d,%d,%.1f,%.2f,%.2f,%.2f,%.3f,%.3f,%.2f,%d,%d,%d,%d,%.2f,%.2f,%.3f]"),
            *U.Name,int32(M.Open[0]),int32(M.Open[1]),M.Setpoint(),M.Outlet,M.Rate[0],M.Rate[1],
            S.Floor.Total,S.Front.Total+S.Side.Total,S.Reading.Drained,int32(S.Held),int32(S.Blocked),
            int32(S.Now-S.NearHand<.48),int32(S.SkinUntil>S.Now),S.Reading.Drawn,S.Reading.Taken,S.Travel);
    }
    Out+=TEXT("],\"rainAir\":[");
    for(int32 I=0;I<Units.Num();++I)
    {
        if(I)Out+=TEXT(",");
        const auto& Air=Units[I]->Air;
        const auto& Q=Air.Plume;
        Out+=FString::Printf(TEXT("[%.3f,%.3f,%.3f,%d,%d,%d]"),
            Q.Cap,Q.Core[0],Q.Core[1],int32(Owner.UtilityOn(5)),int32(Air.Medium.IsValid()),int32(Air.Visible));
    }
    return Out+TEXT("]");
}
