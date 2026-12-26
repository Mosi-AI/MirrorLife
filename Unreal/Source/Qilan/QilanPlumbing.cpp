#include "QilanPlumbing.h"
#include "QilanJetSkin.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "QilanDrinks.h"
#include "QilanWater.h"
#include "QilanClearance.h"
#include "Dom/JsonObject.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace QMixer
{
    // Thread vertices are offsets in metres from the nozzle. Test them
    // against the actual tapered bore in centimetres, in the cup's frame.
    struct FThroat
    {
        const QPour::Form& Bowl;
        QJet::Point Origin,East,North,Up;
        bool Inside(QJet::Point Offset,double StopZ)const
        {
            const auto V=Origin+East*(Offset.X*100.)+North*(Offset.Y*100.)+Up*(Offset.Z*100.);
            // Every horizontal slice passes through the projected mouth
            // and any intervening necks. Start constriction one ring early.
            for(int J=Bowl.N-1;J>0;--J){
                const auto& Ring=Bowl.P[J];
                const double Above=Origin.Z+Up.Z*Offset.Z*100.-Ring.H;
                if(Ring.H<StopZ-1.e-7 || Above>1.6)break;
                const double Travel=(V.Z-Ring.H)/Up.Z;
                const double U=V.X-Up.X*Travel,W=V.Y-Up.Y*Travel;
                const double Limit=Ring.R+QJet::Max(0.,Above-.84)*(1.+1./Up.Z);
                if(U*U+W*W>Limit*Limit+1.e-8)return false;
            }
            if(V.Z>Bowl.Rim().H+1.e-8)return true;
            if(V.Z<Bowl.P[0].H-1.e-8)return false;
            for(int J=Bowl.N-1;J>0;--J){
                const auto& A=Bowl.P[J-1];const auto& B=Bowl.P[J];
                if(V.Z<A.H && J>1)continue;
                const double F=QPour::Sat((V.Z-A.H)/(B.H-A.H));
                const double R=A.R+(B.R-A.R)*F;
                return V.X*V.X+V.Y*V.Y<=R*R+1.e-8;
            }
            return false;
        }
        void Apply(QJet::Mesh& Column)const
        {
            constexpr int Sides=QJet::Skin::Sides,Levels=QJet::Skin::Levels;
            constexpr int FirstCap=(Levels+1)*Sides,FirstBubble=FirstCap+2;
            if(Column.Size()<FirstBubble || Bowl.N<2)return;
            const double StopZ=Origin.Z+Up.Z*Column.Vert[FirstCap+1].P.Z*100.;
            bool Changed=false;
            for(int J=Levels;J>=0;--J){
                const int Row=J*Sides;
                const QJet::Point Axis{0.,0.,Column.Vert[Row].P.Z};
                if(Origin.Z+100.*Up.Z*Axis.Z>Bowl.Rim().H+1.6)break;
                // Keep every affected section in its horizontal plane.
                // Project its outside arc towards an interior anchor so it
                // flattens against the wall without folding onto the axis.
                QJet::Point Mid=Axis;
                int Valid=1;
                bool Fits[Sides];
                for(int K=0;K<Sides;K++){
                    const auto P=Column.Vert[Row+K].P;
                    Fits[K]=Inside(P,StopZ);
                    if(Fits[K]){Mid=Mid+P;Valid++;}
                }
                if(Valid==Sides+1)continue;
                Changed=true;
                Mid=Mid*(1./Valid);
                if(!Inside(Mid,StopZ))Mid=Axis;
                for(int K=0;K<Sides;K++){
                    auto& V=Column.Vert[Row+K];
                    if(!Fits[K]){
                        auto A=Mid,B=V.P;
                        for(int I=0;I<13;I++){
                            const auto C=(A+B)*.5;
                            if(Inside(C,StopZ))A=C;else B=C;
                        }
                        V.P=A;
                        V.Detail=QJet::Min(.18,V.Detail+.061);
                    }
                }
                if(J==Levels)Column.Vert[FirstCap+1].P=Mid;
            }
            if(Changed)Column.SmoothGrid(0,Levels+1,Sides);
            // Drop only entrained bubbles which would straddle the wall.
            const int Stride=(Column.Size()-FirstBubble)/QJet::Skin::AirCount;
            if(Stride<1)return;
            for(int I=FirstBubble;I+Stride<=Column.Size();I+=Stride){
                bool Fits=true;
                for(int K=0;K<Stride;K++)if(!Inside(Column.Vert[I+K].P,StopZ)){Fits=false;break;}
                if(Fits)continue;
                for(int K=0;K<Stride;K++){
                    auto& V=Column.Vert[I+K];
                    V.P={};V.Alpha=V.Detail=0.;
                }
            }
        }
    };
    static QJet::Point Point(const FVector& P){return {P.X,P.Y,P.Z};}
    static FVector Vec(const QJet::Point& P){return FVector(P.X,P.Y,P.Z);}
    static QClear::V Axis(const FVector& P){return {P.X,P.Y,P.Z};}
    static QClear::OBB Bounds(const FTransform& Pose,const FVector& Half)
    {
        return {Axis(Pose.GetLocation()),Axis(Half),{Axis(Pose.GetUnitAxis(EAxis::X)),
            Axis(Pose.GetUnitAxis(EAxis::Y)),Axis(Pose.GetUnitAxis(EAxis::Z))}};
    }
    static bool Read(const TSharedPtr<FJsonObject>& Data,const TCHAR* Field,double Scale,FVector& P)
    {
        const auto& A=Data->GetArrayField(Field);
        if(A.Num()!=3)return false;
        P=FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber())*Scale;
        return !P.ContainsNaN();
    }
}

struct FQilanPlumbing::FValve
{
    int32 Index=-1;
    FString Key;
    TWeakObjectPtr<UPrimitiveComponent> Handle;
    TWeakObjectPtr<UBoxComponent> Stop;
    TWeakObjectPtr<UProceduralMeshComponent> Cascade;
    FTransform Home;
    FVector Source,Target,Tip,Rim,Half;
    QJet::Aperture Opening;
    QJet::Receiver Surface;
    QJet::Line Inlet;
    double Turn=0.,Bottom=0.,LastPaint=-10.;
    bool Caught=false,Visible=false;
    int32 BoreIndex=INDEX_NONE;

    FQuat Orientation(double U)const
    {
        return Home.GetRotation()*FQuat(FVector::ForwardVector,Turn*QJet::S(U));
    }
    FTransform Proxy(double U)const
    {
        const FQuat R=Orientation(U)*FQuat::FindBetweenNormals(FVector::UpVector,Tip.GetSafeNormal());
        const FVector P=Home.GetLocation()+R.RotateVector(FVector::UpVector)*(Bottom+Half.Z);
        return FTransform(R,P);
    }
    void Apply(double U)
    {
        if(auto* C=Handle.Get())C->SetWorldRotation(Orientation(U),false,nullptr,ETeleportType::TeleportPhysics);
        if(auto* C=Stop.Get())C->SetWorldTransform(Proxy(U),false,nullptr,ETeleportType::TeleportPhysics);
    }
    void Hide()
    {
        if(Visible)if(auto* Component=Cascade.Get())Component->SetVisibility(false);
        Visible=false;
    }
};

struct FQilanPlumbing::FGeometry
{
    QJet::Skin Skin;
    TArray<FVector> P,N;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> Tangents;
    TArray<FLinearColor> Color;
    TArray<int32> Faces;

    bool Submit(UProceduralMeshComponent* To,int32 Section,const QJet::Mesh& Data)
    {
        auto* Old=Section<To->GetNumSections()?To->GetProcMeshSection(Section):nullptr;
        if(!Data.Size())
        {
            if(Old && Old->bSectionVisible)To->SetMeshSectionVisible(Section,false);
            return false;
        }
        const int32 Count=Data.Size();
        P.Reset(Count);N.Reset(Count);UV.Reset(Count);Tangents.Reset(Count);Color.Reset(Count);
        for(const auto& V:Data.Vert)
        {
            const FVector Normal=QMixer::Vec(V.N);
            const FVector Axis=FMath::Abs(Normal.X)>.923?FVector::RightVector:FVector::ForwardVector;
            P.Add(QMixer::Vec(V.P)*100.);
            N.Add(Normal);
            Tangents.Emplace(FVector::VectorPlaneProject(Axis,Normal).GetSafeNormal(),false);
            UV.Emplace(V.Alpha,V.Detail);
            Color.Emplace(float(V.Color.X),float(V.Color.Y),float(V.Color.Z),1.f);
        }
        // The three sections have fixed ring counts and index order. Only a
        // newly wetted section needs topology. The idle ones retain their slots.
        if(Old && Old->ProcVertexBuffer.Num()==Count && Old->ProcIndexBuffer.Num()==int32(Data.Order.size()))
        {
            if(!Old->bSectionVisible)To->SetMeshSectionVisible(Section,true);
            To->UpdateMeshSection_LinearColor(Section,P,N,UV,Color,Tangents,false);
        }
        else
        {
            Faces.Reset(int32(Data.Order.size()));
            Faces.Append(Data.Order.data(),int32(Data.Order.size()));
            To->CreateMeshSection_LinearColor(Section,P,Faces,N,UV,Color,Tangents,false,false);
        }
        return true;
    }
};

FQilanPlumbing::FQilanPlumbing(AQilanPawn& InOwner):Owner(InOwner),Scratch(MakeShared<FGeometry>()){}

bool FQilanPlumbing::Add(UPrimitiveComponent* Handle,const TSharedPtr<FJsonObject>& Data)
{
    if(!Handle || !Data)return false;
    const int32 I=Data->GetIntegerField(TEXT("index"));
    if(I<0 || I>=64)return false;
    if(I>=Taps.Num())Taps.SetNum(I+1);
    if(Taps[I])return false;
    TSharedPtr<FValve> Item=MakeShared<FValve>();
    FValve& T=*Item;
    T.Index=I;
    T.Key=Data->GetStringField(TEXT("key"));
    T.Handle=Handle;
    T.Home=Handle->GetComponentTransform();
    T.Turn=FMath::DegreesToRadians(Data->GetNumberField(TEXT("open")));
    T.Inlet.Rating=Data->GetNumberField(TEXT("rate"));
    T.Inlet.Exit=Data->GetNumberField(TEXT("speed"));
    T.Inlet.Reset(Owner.MEP.Tap(T.Index));
    FVector Cut;
    if(!QMixer::Read(Data,TEXT("source"),100.,T.Source) ||
       !QMixer::Read(Data,TEXT("lip"),100.,T.Rim) ||
       !QMixer::Read(Data,TEXT("tip"),100.,T.Tip) ||
       !QMixer::Read(Data,TEXT("aperture"),1.,Cut))return false;
    T.Target=T.Source;T.Target.Z=Data->GetNumberField(TEXT("z"))*100.;
    T.Surface.Reach=Data->GetNumberField(TEXT("reach"));
    T.Surface.Bath=Cut.Z<0.;
    T.Opening={Cut.X,Cut.Y,Cut.Z,T.Surface.Bath?.53:(T.Rim.Z-T.Target.Z)*.01+.012};
    T.Bottom=T.Surface.Bath?1.91:T.Key==TEXT("Terrace")?1.23:1.47;
    const double Radius=T.Surface.Bath?.604:T.Inlet.Rating>=90.?.51:.462;
    T.Half=FVector(Radius,Radius,.5*(T.Tip.Size()+.092-T.Bottom));
    const auto& Heights=Data->GetArrayField(TEXT("grid"));
    if(Heights.Num()!=QJet::Knots || T.Key.IsEmpty() || T.Source.Z<=T.Target.Z || T.Half.Z<1. ||
       T.Inlet.Rating<=0. || T.Inlet.Exit<.2 || T.Surface.Reach<=.001 ||
       !T.Home.GetScale3D().Equals(FVector::OneVector,.0001))return false;
    for(int32 K=0;K<Heights.Num();++K)T.Surface.Z[K]=Heights[K]->AsNumber()*1.e-5;
    Taps[I]=Item;
    return true;
}

bool FQilanPlumbing::Setup(const TSharedPtr<FJsonObject>& W)
{
    const int32 Expected=W->HasField(TEXT("valves"))?W->GetIntegerField(TEXT("valves")):0;
    if(Taps.Num()!=Expected)return false;
    if(!Expected)return true;
    auto* Thread=Owner.FlowSurface(false);
    auto* Film=Owner.FlowSurface(true);
    if(!Thread || !Film || !Owner.Hands)return false;
    for(const auto& Entry:Taps)
    {
        if(!Entry)return false;
        FValve& T=*Entry;
        T.Stop=Owner.Hands->Box(T.Half,T.Proxy(0.),true);
        auto* C=NewObject<UProceduralMeshComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Movable);
        C->SetupAttachment(Owner.Site->GetRootComponent());
        C->SetRelativeLocation(T.Source);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetAffectDynamicIndirectLighting(false);
        C->SetAffectDistanceFieldLighting(false);
        C->SetMaterial(0,Thread);
        C->SetMaterial(1,Thread);
        C->SetMaterial(2,Film);
        C->SetTranslucentSortPriority(1);
        C->SetVisibility(false);
        C->RegisterComponent();
        T.Cascade=C;
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_MIXERS installed=%d"),Expected);
    return true;
}

int32 FQilanPlumbing::Select(const FVector& Eye,const FVector& UnitRay,double& InOutCm)const
{
    const auto E=QMixer::Point(Eye),D=QMixer::Point(UnitRay);
    double Best=FMath::Min(InOutCm,280.);
    int32 Index=INDEX_NONE;
    for(const auto& Entry:Taps)
    {
        const auto& T=*Entry;
        const FVector Root=T.Home.GetLocation();
        if((Root-Eye).SizeSquared()>FMath::Square(Best+39.))continue;
        const FVector Stem=T.Orientation(T.Inlet.Travel).RotateVector(T.Tip);
        const double Lever=QJet::Capsule(E,D,QMixer::Point(Root+Stem*.145),QMixer::Point(Root+Stem),1.73,Best);
        const double Nose=QJet::Capsule(E,D,QMixer::Point(T.Source+FVector(0.,0.,.31)),
                                      QMixer::Point(T.Source+FVector(0.,0.,3.13)),2.11,Lever);
        if(Nose<Best){Best=Nose;Index=T.Index;}
    }
    if(Index!=INDEX_NONE)InOutCm=Best;
    return Index;
}

int32 FQilanPlumbing::Nearby(const FVector& HeldCm,FVector& Spindle)const
{
    // Resolve the intended basin at the held object, including pairs at the
    // same vanity. The eye must still be within normal hand range.
    const FVector Eye=Owner.GetActorLocation();
    double Best=FMath::Square(121.);
    int32 Chosen=INDEX_NONE;
    for(const auto& T:Taps){
        if(!T || !T->Handle.IsValid())continue;
        const double D=FVector::DistSquared(HeldCm,T->Source);
        if(D>=Best || FMath::Abs(HeldCm.Z-T->Source.Z)>83.)continue;
        const auto Lever=T->Home.GetLocation()+T->Orientation(T->Inlet.Travel).RotateVector(T->Tip)*.81;
        if(FVector::DistSquared(Eye,Lever)>FMath::Square(280.))continue;
        Best=D;Chosen=T->Index;Spindle=Lever;
    }
    return Chosen;
}

void FQilanPlumbing::Toggle(int32 Index)
{
    if(!Taps.IsValidIndex(Index))return;
    auto& T=*Taps[Index];
    T.Inlet.Open=!T.Inlet.Open;
    UE_LOG(LogTemp,Display,TEXT("QILAN_VALVE key=%s requested=%d pressure=%.3f"),
           *T.Key,int32(T.Inlet.Open),Owner.MEP.Tap(T.Index));
}
bool FQilanPlumbing::IsOpen(int32 Index)const
{
    return Taps.IsValidIndex(Index) && Taps[Index]->Inlet.Open;
}
void FQilanPlumbing::Reset()
{
    for(const auto& Entry:Taps)
    {
        auto& T=*Entry;
        T.Inlet.Reset(Owner.MEP.Tap(T.Index));
        T.Caught=false;T.LastPaint=-10.;
        T.Apply(0.);
        T.Hide();
    }
}
bool FQilanPlumbing::Captures(const FVector& ImpactCm)const
{
    for(const auto& Entry:Taps)
    {
        const auto& T=*Entry;
        const FVector Offset=(ImpactCm-T.Rim)*.01;
        if(T.Opening.Captures(Offset.X,Offset.Y,Offset.Z))return true;
    }
    return false;
}

bool FQilanPlumbing::OverBowl(const FVector& CenterCm)const
{
    // A pad may be above the turned-off tap. Project vertically onto the
    // actual opening, including the rounded corners of each basin.
    for(const auto& Entry:Taps)
    {
        const auto& T=*Entry;
        const FVector Offset=(CenterCm-T.Rim)*.01;
        if(Offset.Z>=-T.Opening.Below && Offset.Z<.56 &&
           T.Opening.Captures(Offset.X,Offset.Y,0.))return true;
    }
    return false;
}

FString FQilanPlumbing::Status()const
{
    FString List=TEXT(",\"taps\":[");
    for(const auto& Entry:Taps)
    {
        const auto& T=*Entry;
        if(T.Index>0)List+=TEXT(",");
        List+=FString::Printf(TEXT("[\"%s\",%d,%.3f,%.3f,%d]"),*T.Key,int32(T.Inlet.Open),
                       QJet::S(T.Inlet.Travel),T.Inlet.Q(),int32(T.Caught));
    }
    return List+TEXT("]");
}


// The stop and the visible lever share a pivot. Check the swept arc against
// nearby rigid props before committing either, and always allow backing out.
double FQilanPlumbing::Clearance(const FValve& T,double Target)const
{
    const double Start=T.Inlet.Travel;
    if(FMath::Abs(Target-Start)<1.e-8)return Target;
    const FVector Root=T.Home.GetLocation();
    TArray<QClear::OBB,TInlineAllocator<6>> Nearby;
    for(const auto& V:Owner.Hands->Items)
    {
        auto* C=V.Shape.Get();
        if(V.Broken || !C || (C->GetComponentLocation()-Root).SizeSquared()>FMath::Square(12.+V.Half.Size()))continue;
        Nearby.Add(QMixer::Bounds(C->GetComponentTransform(),V.Half));
    }
    if(Nearby.IsEmpty())return Target;
    const int32 Slices=FMath::Max(1,FMath::CeilToInt(FMath::Abs(Target-Start)*164.));
    double Allowed=Start;
    auto Prev=QMixer::Bounds(T.Proxy(Start),T.Half);
    for(int32 I=1;I<=Slices;++I)
    {
        const double At=QJet::Mix(Start,Target,double(I)/Slices);
        const auto Next=QMixer::Bounds(T.Proxy(At),T.Half);
        for(const auto& Body:Nearby)
        {
            const double Gap=QClear::clearance(Next,Body);
            if(Gap<.052 && Gap<QClear::clearance(Prev,Body)-1.e-8)return Allowed;
        }
        Prev=Next;Allowed=At;
    }
    return Target;
}

void FQilanPlumbing::Draw(FValve& T,double End,double Drop,double Dt,bool Intercepted)
{
    auto* C=T.Cascade.Get();
    if(!C)return;
    const double DistanceSq=(Owner.GetActorLocation()-T.Source).SizeSquared();
    if(DistanceSq>FMath::Square(1375.) ||
       (T.Inlet.Now()-T.Inlet.LastSource>.31 && T.Inlet.Now()-T.Inlet.LastHit>.412))
    {
        T.Hide();
        return;
    }
    if(DistanceSq>FMath::Square(540.) && T.Visible && !Intercepted && T.Inlet.Now()-T.LastPaint<.044)return;
    T.LastPaint=T.Inlet.Now();
    auto& G=*Scratch;
    G.Skin.Build(T.Inlet,T.Surface,End,Drop,Dt,.071+.368*T.Index,Intercepted);
    if(T.Caught && Owner.Hands->Drinks && Owner.Hands->Drinks->Cups.IsValidIndex(T.BoreIndex)){
        auto& Drinks=*Owner.Hands->Drinks;
        const auto& Cup=Drinks.Cups[T.BoreIndex];
        const auto Frame=Drinks.Frame(Cup);
        const auto Local=[&](FVector V){return QMixer::Point(Frame.InverseTransformVectorNoScale(V));};
        const QMixer::FThroat Wall{Cup.Shape,QMixer::Point(Frame.InverseTransformPosition(T.Source)),
            Local(FVector::ForwardVector),Local(FVector::RightVector),Local(FVector::UpVector)};
        Wall.Apply(G.Skin.Thread);
    }
    const bool Thread=G.Submit(C,0,G.Skin.Thread);
    const bool Spray=G.Submit(C,1,G.Skin.Spray);
    const bool Film=G.Submit(C,2,G.Skin.Film);
    const bool Visible=Thread || Spray || Film;
    if(T.Visible!=Visible)C->SetVisibility(Visible);
    T.Visible=Visible;
}

void FQilanPlumbing::Step(FValve& T,double Dt)
{
    auto& L=T.Inlet;
    const double U=L.Travel;
    const double Next=Clearance(T,L.Position(Dt));
    const double BeforeMl=L.Feed.Latest.Ml;
    double Supply=Owner.MEP.Tap(T.Index);
    if(T.Index==0&&Owner.MEP.Open(QSupply::VDrink))
    {
        const double Upper=Owner.MEP.TapLimit(L.Rating);
        Supply=FMath::Min(Supply,Upper);
        L.Pressure=FMath::Min(L.Pressure,Upper);
    }
    L.Advance(Dt,Supply,Next);
    const double DrawMl=L.Feed.Latest.Ml-BeforeMl;
    if(T.Index==0 && Owner.MEP.Open(QSupply::VDrink))Owner.MEP.Frame.Drink(DrawMl);
    else
    {
        const double Target=T.Surface.Bath?37.:T.Index==0||T.Index==7||T.Index==10?16.:28.;
        const double Delta=Owner.MEP.Warm()-QSupply::Model::Cold;
        const double HotFraction=Delta>.01?QSupply::Unit((Target-QSupply::Model::Cold)/Delta):0.;
        Owner.MEP.Frame.Use(DrawMl,DrawMl*HotFraction);
    }
    if(Next!=U)T.Apply(Next);
    T.Caught=false;
    if(L.Q()<=0. && L.Now()-L.LastSource>.31 && L.Now()-L.LastHit>.412)
    {
        T.Hide();
        return;
    }

    // All cast distances and all hand contacts stay in cm up to this point.
    FVector Base=T.Target;
    const bool Bath=T.Surface.Bath && Owner.Water && Owner.Water->Map.IsValidIndex(2);
    if(Bath)Base.Z=Owner.Water->SurfaceCm(2,Base);
    const double HeightCm=T.Source.Z-Base.Z;
    if(HeightCm<.01){T.Hide();return;}

    // A cup is caught at its circular mouth, never at the enclosing box.
    // The visual endpoint continues to its moving free surface. Other bodies
    // cut the column at the first solid contact and shed the received volume.
    auto* Drinks=Owner.Hands->Drinks.Get();
    int32 Cup=INDEX_NONE,CupBody=INDEX_NONE,Blocker=INDEX_NONE;
    double StopCm=HeightCm;
    if(Drinks)
    {
        const auto Rim=Drinks->Intercept(T.Source,Base,INDEX_NONE);
        if(Rim.Index>=0)
        {
            Cup=Rim.Index;
            CupBody=Drinks->Cups[Cup].Body;
            StopCm=FMath::Clamp(T.Source.Z-Rim.Position.Z,0.,HeightCm);
        }
    }
    const FVector Down(0.,0.,-1.);
    for(int32 I=0;I<Owner.Hands->Items.Num();++I)
    {
        if(I==CupBody)continue;
        const auto& V=Owner.Hands->Items[I];
            if(V.Broken)continue;
        auto* Body=V.Shape.Get();
        if(!Body)continue;
        const FVector D=Body->GetComponentLocation()-T.Source;
        const double R=V.Half.Size();
        if(D.SizeSquared2D()>R*R || D.Z>R || D.Z< -StopCm-R)continue;
        const FTransform Pose=Body->GetComponentTransform();
        const auto A=QMixer::Point(Pose.InverseTransformPosition(T.Source));
        const auto B=QMixer::Point(Pose.InverseTransformVectorNoScale(Down));
        double Hit=QJet::Slab(A,B,QMixer::Point(V.Half),StopCm);
        if(Hit<StopCm && Drinks)Hit=Drinks->CoverHit(I,T.Source,Base,Hit);
        if(Hit<StopCm){StopCm=Hit;Blocker=I;}
    }
    const int32 Interceptor=Blocker<0?Cup:10000+Blocker;
    const double Drop=HeightCm*.01;
    const auto Arrival=L.Land(Dt,Drop,Interceptor,StopCm*.01);
    double End=Arrival.Drop;
    if(Arrival.Clipped && Drinks && Arrival.CatchMl>1.e-9)
    {
        if(Blocker>=0)
        {
            Drinks->DeflectTap(T.Source+Down*StopCm,Blocker,Arrival.CatchMl);
        }
        else if(Cup>=0)
        {
            FVector Point;
            T.Caught=Owner.CatchWater(T.Source,Base,Arrival.CatchMl/Dt,Dt,Point);
            if(T.Caught)End=FMath::Clamp((T.Source.Z-Point.Z)*.01,0.,Drop);
        }
    }
    if(!Bath)Owner.MEP.Frame.Drain(Arrival.BowlMl);
    if(Bath && Arrival.BowlMl>1.e-9)
    {
        Owner.Water->MixerBase=Base;
        Owner.Water->MixerPower=QJet::Unit(Arrival.ImpactQ/L.Rating);
    }
    T.BoreIndex=T.Caught?Cup:INDEX_NONE;
    Draw(T,End,Drop,Dt,Arrival.Clipped);
}

void FQilanPlumbing::Tick(double Dt)
{
    if(!(Dt>0.))return;
    for(const auto& Entry:Taps)
    {
        auto& T=*Entry;
        if(!T.Inlet.Running()){T.Inlet.Pressure=Owner.MEP.Tap(T.Index);continue;}
        // Keep the history longer than the longest permitted catch-up step.
        double Remaining=Dt;
        while(Remaining>1.e-8)
        {
            const double Span=FMath::Min(Remaining,.25);
            Step(T,Span);
            Remaining-=Span;
        }
    }
}
