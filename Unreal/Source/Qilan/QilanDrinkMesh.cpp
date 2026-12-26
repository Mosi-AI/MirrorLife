#include "QilanDrinks.h"
#include "QilanSprig.h"
#include "QilanEspresso.h"
#include "QilanHandling.h"
#include "QilanLids.h"
#include "QilanBottleMesh.h"
#include "QilanSimmer.h"
#include "QilanPawn.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/MeshComponent.h"
#include "ProceduralMeshComponent.h"

namespace QDrinkMesh
{
    struct FTone{FLinearColor Color;double Alpha;};
    FTone Liquid(int32 Type,double Ratio)
    {
        const FLinearColor Clear(.052f,.087f,.096f);
        constexpr float A[]={.153f,.581f,.946f,.867f,.952f,.745f,.843f};
        static const FLinearColor C[]={Clear,{.154f,.047f,.006f},{.107f,.046f,.018f},{.91f,.405f,.035f},{.827f,.735f,.586f},{.485f,.325f,.094f},{.216f,.027f,.042f}};
        int32 I=FMath::Clamp(Type,0,QPour::Mix::Count);
        float U=float(FMath::Sqrt(QPour::Sat(Ratio)));
        return {Clear+(C[I]-Clear)*U,FMath::Lerp(A[0],A[I],U)};
    }
    FTone Liquid(int32 Type,const QPour::Mix& Drink)
    {
        if(Drink.Infusion>0.)return Liquid(Type,Drink.Optical());
        if(Drink.Dye<=1.e-8)return Liquid(0,0.);
        const double R=Drink.Ratio();
        // Interpolate the premultiplied optical contribution. Mixing dark
        // juice into milk cannot recolor the whole glass in a single frame.
        FTone Sum{FLinearColor(0.f,0.f,0.f,0.f),0.};
        double Left=Drink.Dye;
        auto Include=[&](int32 Flavor,double Portion)
        {
            if(Portion<1.e-12)return;
            const FTone T=Liquid(Flavor,R);
            const double Weight=T.Alpha*Portion/Drink.Dye;
            Sum.Color+=T.Color*float(Weight);Sum.Alpha+=Weight;
        };
        for(int32 I=0;I<QPour::Mix::Count;++I){
            Include(I+1,Drink.Portion[I]);Left-=Drink.Portion[I];
        }
        Include(Type,Left);
        if(Sum.Alpha<=.00001)return Liquid(Type,R);
        Sum.Color*=float(1./Sum.Alpha);Sum.Color.A=1.f;
        return Sum;
    }
    struct FMesh
    {
        TArray<FVector> V,N;
        TArray<int32> F;
        TArray<FVector2D> UV;
        TArray<FLinearColor> Colors;
        TArray<FProcMeshTangent> Tangents;
        int32 Add(const FVector& P,const FVector& Normal,const FTone& Tone,double Foam=0.)
        {
            const FVector Axis=FMath::Abs(Normal.X)>.91?FVector::RightVector:FVector::ForwardVector;
            Tangents.Add(FProcMeshTangent(FVector::VectorPlaneProject(Axis,Normal).GetSafeNormal(),false));
            N.Add(Normal);Colors.Add(Tone.Color);
            UV.Emplace(Tone.Alpha,Foam);
            return V.Add(P);
        }
        void Face(int32 A,int32 B,int32 C){F.Add(A);F.Add(C);F.Add(B);}
        void Wall(int32 A,int32 B,int32 C,int32 D){Face(A,B,C);Face(A,C,D);}
        void Bridge(int32 A,int32 B,int32 Count)
        {
            for(int32 I=0;I<Count;I++){
                const int32 J=(I+1)%Count;
                Wall(A+I,A+J,B+J,B+I);
            }
        }
        void Submit(UProceduralMeshComponent* To,int32 Section=0)
        {
            if(!To)return;
            if(F.IsEmpty()){
                if(To->GetNumSections()>Section)
                    if(auto* Prior=To->GetProcMeshSection(Section);Prior && !Prior->ProcIndexBuffer.IsEmpty())
                        To->ClearMeshSection(Section);
                return;
            }
            auto* Old=To->GetNumSections()>Section?To->GetProcMeshSection(Section):nullptr;
            if(Old && Old->ProcVertexBuffer.Num()==V.Num() && Old->ProcIndexBuffer.Num()==F.Num() &&
                !FMemory::Memcmp(Old->ProcIndexBuffer.GetData(),F.GetData(),F.Num()*sizeof(int32))){
                To->UpdateMeshSection_LinearColor(Section,V,N,UV,Colors,Tangents,false);
            }else To->CreateMeshSection_LinearColor(Section,V,F,N,UV,Colors,Tangents,false,false);
        }
        void Drop(const FVector& P,const FVector& Speed,double R,FTone Tone)
        {
            FVector Z=Speed.GetSafeNormal();
            if(Z.IsNearlyZero())Z=FVector::UpVector;
            FVector X,Y;Z.FindBestAxisVectors(X,Y);
            const double Stretch=1.+FMath::Min(.93,Speed.Size()*.003);
            Tone.Alpha=FMath::Min(.977,Tone.Alpha+.114*(1.-Tone.Alpha));
            const int32 Bottom=Add(P-Z*R*Stretch,-Z,Tone),Top=Add(P+Z*R*Stretch,Z,Tone);
            constexpr int32 Count=7;
            const int32 Start=V.Num();
            for(int32 I=0;I<Count;I++){
                double A=I*(2.*QPour::Circle)/Count;
                auto Dir=X*FMath::Cos(A)+Y*FMath::Sin(A);
                Add(P+Dir*R,Dir,Tone);
            }
            for(int32 I=0;I<Count;I++){
                const int32 A=Start+I,B=Start+(I+1)%Count;
                Face(Top,B,A);Face(Bottom,A,B);
            }
        }
    };
}

UProceduralMeshComponent* FQilanDrinks::Drawable(bool Wet,UPrimitiveComponent* Parent)
{
    auto* Material=Owner.FlowSurface(Wet);
    if(!Material)return nullptr;
    auto* Mesh=NewObject<UProceduralMeshComponent>(Owner.Site);
    Owner.Site->AddInstanceComponent(Mesh);
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetupAttachment(Parent?static_cast<USceneComponent*>(Parent):Owner.Site->GetRootComponent());
    Mesh->SetGenerateOverlapEvents(false);Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);Mesh->SetVisibleInRayTracing(false);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetAffectDynamicIndirectLighting(false);Mesh->SetAffectDistanceFieldLighting(false);
    Mesh->SetMaterial(0,Material);
    Mesh->SetTranslucentSortPriority(Wet?0:1);
    Mesh->RegisterComponent();
    return Mesh;
}

#include "QilanEspressoMesh.inl"
#include "QilanInfusion.inl"
#include "QilanTeaView.inl"
#include "QilanHotFace.inl"

double FQilanDrinks::IceShade(const FCup& C)const
{
    // Reuse the actual drink palette and the mixed optical contribution.
    // Clear pear juice, opaque milk and a coffee dilution cover ice differently.
    const double Clear=QDrinkMesh::Liquid(0,0.).Alpha;
    const double Opaque=QDrinkMesh::Liquid(4,1.).Alpha;
    const double Current=QDrinkMesh::Liquid(C.Type,C.Drink).Alpha;
    return FMath::Pow(QPour::Sat((Current-Clear)/(Opaque-Clear)),2.35);
}
void FQilanDrinks::DrawFill(FCup& C,const FVector& Normal,double H)
{
    using namespace QDrinkMesh;
    auto* Body=Hands.Items[C.Body].Shape.Get();
    if(!Body)return;
    if(C.Drink.Ml<.002){
        C.HeatView.Active=false;
        if(C.Surface.IsValid())C.Surface->ClearAllMeshSections();return;
    }
    if(!C.Surface.IsValid()){
        C.Surface=Drawable(false,Body);
        if(!C.Surface.IsValid())return;
        C.Surface->SetRelativeLocation(C.Pivot);
    }
    const bool Clear=Hands.Items[C.Body].ID.Contains(TEXT("Glass")) || (Hands.Items[C.Body].ID==TEXT("GalleyTumbler") || Hands.Items[C.Body].ID==TEXT("RimeTumbler"));
    auto Tone=Liquid(C.Type,C.Drink);
    if(!FillWork)FillWork=MakeShared<FSurfaceBuffer>();
    auto& Work=*FillWork;
    Work.Begin();
    auto& M=Work.Main;
    if(C.Lid && C.Lid->Bottle()){
        const auto Emit=[&](QJet::Point P,QJet::Point N,QBottleMesh::Shade Shade){
            auto Layer=Tone;
            const float Gain=float(Shade.Gain);
            Layer.Color.R*=Gain;Layer.Color.G*=Gain;Layer.Color.B*=Gain;
            Layer.Alpha*=Shade.Coverage*(.57+.43*Tone.Alpha);
            return M.Add(FVector(P.X,P.Y,P.Z),FVector(N.X,N.Y,N.Z),Layer,Shade.Optics);
        };
        QBottleMesh::Build(C.Shape,{Normal.X,Normal.Y,Normal.Z},H,C.Drink.Ml,Now,C.Incoming,
            Emit,[&](int A,int B,int D){M.Face(A,B,D);});
        M.Submit(C.Surface.Get());
        return;
    }
    const FServing Blend=Serve(C,Cups,Hands.Items[C.Body].ID,Tone);
    auto& Skirt=Work.Skirt;auto& Beads=Work.Beads;
    FMesh& Wall=Blend.Core?Skirt:M;
    auto* Layer=C.Surface.Get();
    if(C.LastLevel<0. && C.Prepared)
    {
        UE_LOG(LogTemp,Display,TEXT("QILAN_INFUSION %s head=%d core=%d printed=%d froth=%d"),
               *Hands.Items[C.Body].ID,int32(Blend.Head!=nullptr),int32(Blend.Core!=nullptr),
               int32(Blend.Rosette),int32(Blend.Bead!=nullptr));
    }
    auto& Boundary=Work.Boundary;
    constexpr int32 Count=88;
    FVector Dir[Count];
    for(int32 I=0;I<Count;I++){
        const double T=I*((2.*QPour::Circle)/Count);
        Dir[I]={FMath::Cos(T),FMath::Sin(T),0.};
    }
    const auto Intersect=[&](const FVector& A,const FVector& B)
    {
        const double D0=FVector::DotProduct(A,Normal)-H,D1=FVector::DotProduct(B,Normal)-H;
        if((D0>0.)==(D1>0.))return;
        const FVector I=A+(B-A)*FMath::Clamp(D0/(D0-D1),0.,1.);
        Boundary.Add(I);
    };
    const auto Clip=[&](const FVector* Poly,int32 Size,const FVector& N)
    {
        if(!Clear)return;
        FTone Skin=Tone;
        Skin.Alpha*=.73;
        int32 First=Wall.V.Num();
        for(int32 J=0;J<Size;J++){
            const FVector A=Poly[J],B=Poly[(J+1)%Size];
            const double D0=FVector::DotProduct(A,Normal)-H,D1=FVector::DotProduct(B,Normal)-H;
            auto Emit=[&](const FVector& V)
            {
                auto S=V.GetSafeNormal2D();
                Wall.Add(V,FMath::Abs(N.Z)>.96?N:(S+FVector(0,0,N.Z)).GetSafeNormal(),Skin);
            };
            if(D0<=0.)Emit(A);
            if((D0>0.)!=(D1>0.))Emit(A+(B-A)*(D0/(D0-D1)));
        }
        for(int32 J=First+2;J<Wall.V.Num();J++)Wall.Face(First,J-1,J);
    };
    for(int32 K=0;K<C.Shape.N;K++){
        const auto& A=C.Shape.P[K];
        for(int32 I=0;I<Count;I++){
            const int32 J=(I+1)%Count;
            const FVector A0=Dir[I]*A.R+FVector(0,0,A.H),A1=Dir[J]*A.R+FVector(0,0,A.H);
            Intersect(A0,A1);
            if(K==0 && Clear){
                const FVector Tri[]={FVector(0,0,A.H),A1,A0};
                Clip(Tri,3,-FVector::UpVector);
            }
            if(K+1>=C.Shape.N)continue;
            const auto& B=C.Shape.P[K+1];
            const FVector B0=Dir[I]*B.R+FVector(0,0,B.H),B1=Dir[J]*B.R+FVector(0,0,B.H);
            Intersect(A0,B0);
            const FVector Quad[]={A0,A1,B1,B0};
            Clip(Quad,4,FVector(0,0,(A.R-B.R)/(B.H-A.H)).GetClampedToMaxSize(.87));
        }
    }
    if(Boundary.Num()<3 && C.Bath.Filled(C.Drink.Ml)>=C.Shape.Capacity-.022){
        const auto& Rim=C.Shape.Rim();
        Boundary.Reset();
        for(const auto& E:Dir)Boundary.Add(E*Rim.R+FVector(0,0,Rim.H));
    }
    if(Boundary.Num()>2){
        FVector A,B;Normal.FindBestAxisVectors(A,B);
        B=FVector::CrossProduct(Normal,A);
        FVector Center=FVector::ZeroVector;
        for(auto& Point:Boundary)Center+=Point;
        Center/=double(Boundary.Num());
        const auto Angle=[&](const FVector& Point){
            return FMath::Atan2(FVector::DotProduct(B,Point-Center),FVector::DotProduct(A,Point-Center));};
        Boundary.Sort([&](const FVector& P,const FVector& Q){return Angle(P)<Angle(Q);});
        // Damped capillary rings on the free surface die away after filling.
        const double Feed=QPour::Sat(1.+(C.Incoming-Now)*3.2);
        const double Amount=FMath::Min(1.,C.Drink.Ml*.4);
        const double Rim=FMath::Min(Blend.Rosette?.145:.083,.036*C.Shape.Radius)*Amount*QPour::Sat(Normal.Z);
        const double Coffee=QCima::Clamp(C.Crema*C.Drink.Portion[1]/FMath::Max(.68,C.Drink.Ml))*Amount;
        const int32 CenterId=M.Add(Center+Normal*(.013*Feed),Normal,Marbled(Tone,Center,Coffee,0.),.221*Feed);
        const int32 Width=Boundary.Num();
        int32 Last=0;
        for(double W:QSimmer::Ring){
            const int32 Start=M.V.Num();
            const double U=FMath::SmoothStep(.914,1.,W);
            for(const FVector& Point:Boundary){
                const FVector Radial=Point-Center;
                const double Wave=(W*Radial.Size()*8.24-Now*35.);
                const FVector P=Center+Radial*W+Normal*(Rim*U+.019*Feed*(1.-W)*FMath::Sin(Wave));
                const FVector N=(Normal-Radial.GetSafeNormal()*(.57*U+.117*Feed*(1.-W)*FMath::Cos(Wave))).GetSafeNormal();
                M.Add(P,N,Marbled(Tone,P,Coffee,W),Feed*(1.-W)*.093+U*.037+Coffee*.033);
            }
            // Traverse the outer loop first so the cap matches its centre fan.
            if(Last)M.Bridge(Start,Last,Width);
            else for(int32 I=0;I<Width;I++)M.Face(CenterId,Start+I,Start+(I+1)%Width);
            Last=Start;
        }
        if(C.HeatView.Active || C.Bath.Heat.Celsius>61.)
            Work.Animate(C,Blend,Center,Normal,CenterId,Width,Tone,Now,
                         FVector::Distance(Owner.GetActorLocation(),Layer->GetComponentLocation()));
        Blend.Texture(M,Center,Normal);
        Pearls(Beads,Blend,Center,Normal,Boundary,Rim,uint32(C.Type));
    }
    else C.HeatView.Active=false;
    if(Blend.Core)
    {
        for(auto& Shade:Skirt.Colors)Shade=FLinearColor::White;
        Assign(Layer,1,Blend.Core);
    }
    if(Blend.Bead)Assign(Layer,2,Blend.Bead);
    Assign(Layer,0,Blend.Head?Blend.Head:Owner.FlowSurface(false));
    M.Submit(Layer);
    Skirt.Submit(Layer,1);Beads.Submit(Layer,2);
    if(!Work.Crowns.F.IsEmpty())Assign(Layer,3,Owner.FlowSurface(false));
    if(!Work.Crowns.F.IsEmpty() || Layer->GetNumSections()>3)Work.Crowns.Submit(Layer,3);
    // Only count pockets that survived clipping on a submitted section.
    C.HeatView.Domes=Work.Domes;
    if(C.HeatView.Active)++C.HeatView.Draws;
}

void FQilanDrinks::DrawDrops()
{
    using namespace QDrinkMesh;
    FMesh M;
    // A thread can shed individual parcels. Hide only those actually used
    // as ends of rendered segments. A rejected distant tip is still a drop.
    TArray<uint8> Covered;
    Covered.Init(0,Air.Num());
    for(const auto& C:Cups){
        const uint32 Key=C.Stream;
        if(Key==0)continue;
        FVector Prev=C.Lip,X=FVector::ZeroVector,Tangent=FVector::ZeroVector;
        FTone Color=Liquid(C.Type,C.Drink);
        const bool Ended=C.Drink.Ml<.002;
        double R0=C.Strong,Age=0.;
        int Last=-1,Pending=-1;
        constexpr int Sides=14;
        const auto* ContactPoint=Spouts.FindByPredicate([&](const FContactSample& S){return S.Key==Key;});
        double Length=0.;
        FVector Previous=C.Lip;
        FTone EndColor=Color;
        bool Split=false;
        const auto Feed=[&](FVector P,FVector Dir,double R,FTone Tone)
        {
            FVector Y;
            if(Last<0)X=FVector::CrossProduct(FVector::UpVector,Dir).GetSafeNormal();
            else Length+=FVector::Dist(Previous,P);
            Previous=P;EndColor=Tone;
            if(X.IsNearlyZero() || FMath::Abs(FVector::DotProduct(X,Dir))>.93)Dir.FindBestAxisVectors(X,Y);
            X=FVector::VectorPlaneProject(X,Dir).GetSafeNormal();
            Y=FVector::CrossProduct(Dir,X);
            const int Start=M.V.Num();
            const double Sheet=C.Pouring && C.Shape.Orifice<=0.?
                .35*FMath::Exp(-Length/FMath::Max(.36,1.63*R0)):0.;
            const double Flatten=1.+Sheet;
            for(int J=0;J<Sides;J++){
                const double A=J*(2.*QPour::Circle)/Sides;
                const auto Q=X*FMath::Cos(A),W=Y*FMath::Sin(A);
                const FVector N=(Q/Flatten+W*Flatten).GetSafeNormal();
                // A thin ribbon rolls into an approximately circular jet.
                // Reciprocal axes preserve cross-section as surface tension
                // pulls the sides in. Small waves travel downstream.
                const double Wick=.965+.042*FMath::Sin(.861*P.Z+A*2.-Now*23.)
                    +.031*FMath::Cos(1.71*Length+A*3.-Now*27.);
                M.Add(P+(Q*Flatten+W/Flatten)*R*Wick,N,Tone,.016+.021*Wick);
            }
            if(Last>=0)M.Bridge(Last,Start,Sides);
            Last=Start;Tangent=Dir;
        };
        const auto RoundEnd=[&](int Ring,const FVector& Center,const FVector& Axis,
                                   double Radius,FTone Tint,bool Reverse)
        {
            // Close a released jet with a rounded meniscus, including the
            // moment before first contact and the tail after the lip dries.
            int32 Earlier=Ring;
            for(int32 K=1;K<=3;K++)
            {
                const double A=K*.3926990817;
                const int32 Next=M.V.Num();
                for(int32 J=0;J<Sides;++J)
                {
                    const auto Radial=M.V[Ring+J]-Center;
                    const auto N=(Radial.GetSafeNormal()*FMath::Cos(A)+Axis*FMath::Sin(A)).GetSafeNormal();
                    M.Add(Center+Radial*FMath::Cos(A)+Axis*(Radius*FMath::Sin(A)),N,Tint,.033);
                }
                if(Reverse)M.Bridge(Next,Earlier,Sides);else M.Bridge(Earlier,Next,Sides);
                Earlier=Next;
            }
            const int32 End=M.Add(Center+Axis*Radius,Axis,Tint,.029);
            for(int32 J=0;J<Sides;++J)
            {
                const int32 A=Earlier+J,B=Earlier+(J+1)%Sides;
                if(Reverse)M.Face(End,B,A);else M.Face(End,A,B);
            }
        };
        for(int I=Air.Num()-1;I>=0;I--){
            const auto& D=Air[I];
            if(D.Thread!=Key)continue;
            if(D.Age>.389 || (D.Age>.103 && D.Radius<.085)){Split=true;break;}
            const auto Tint=Liquid(D.Type,D.Drink);
            const double R=D.Radius*FMath::Clamp(FMath::Sqrt(FMath::Max(1.,C.Flow.Size())/FMath::Max(1.,D.V.Size())),.29,1.27);
            if(!C.Pouring && Pending<0){
                // Detached thread: defer the first ring until we have a pair.
                Pending=I;Prev=D.P;R0=R;Color=Tint;Age=D.Age;
                continue;
            }
            const double T=D.Age-Age;
            if(T<1.e-6 || T>.102){Split=true;break;}
            const double Dist=FVector::Dist(Prev,D.P);
            // Backtrace the older sample instead of clipping at a fixed
            // distance. At 10 Hz even a quiet pour spans >30 cm per frame.
            const FVector Arc(0.,0.,.5*QPour::Gravity*T*T);
            if(Dist<.0001 || FVector::Dist(D.P-D.V*T-Arc,Prev)>.84+.28*Dist){Split=true;break;}
            const FVector Chord=D.P-Prev;
            const FVector Head=(Chord+Arc).GetSafeNormal(),Tail=(Chord-Arc).GetSafeNormal();
            if(FVector::DotProduct(Head,Tail)<.15 || (Last>=0 && FVector::DotProduct(Head,Tangent)<.49)){Split=true;break;}
            if(Last<0){
                Feed(Prev,Head,R0,Ended?Tint:Color);
                if(Pending>=0){
                    Covered[Pending]=1;
                    RoundEnd(Last,Prev,-Head,R0,Color,true);
                }
            }
            const int Steps=FMath::Clamp(FMath::CeilToInt(Dist/1.57),1,28);
            for(int K=1;K<Steps;K++){
                const double U=double(K)/Steps;
                const FVector Point=FMath::Lerp(Prev,D.P,U)+Arc*(U*(1.-U));
                const FVector Dir=(Chord+Arc*(1.-2.*U)).GetSafeNormal();
                Feed(Point,Dir,FMath::Lerp(R0,R,U),Tint);
            }
            Feed(D.P,Tail,R,Tint);Covered[I]=1;
            Prev=D.P;R0=R;Age=D.Age;
        }
        // Join only droplets from the same discharge and the same physics
        // step. A stream in flight may terminate freely. Never extend one
        // past an occlusion, across a discontinuity or to an earlier spill.
        bool Landed=false;
        if(!Split && ContactPoint && (Last>=0 || C.Pouring || Pending>=0))
        {
            const auto& S=*ContactPoint;
            const FVector To=S.Point-Prev;
            const double Gap=To.Size(),Time=FMath::Max(.0,S.Time-Age);
            const FVector Incoming=S.Velocity.GetSafeNormal();
            const double Limit=FMath::Min(31.,1.03+1.28*S.Velocity.Size()*FMath::Min(LastStep,.108));
            const double Alignment=FVector::DotProduct(To.GetSafeNormal(),Incoming);
            const bool Continue=Last<0 || FVector::DotProduct(Tangent,Incoming)>.48;
            if(Gap<=Limit && Time<=LastStep+.014 && Continue && (Gap<.86 || Alignment>.38))
            {
                const bool Flat=!S.Vessel && S.Normal.Z>.64;
                const double LastR=S.Radius*FMath::Clamp(FMath::Sqrt(
                    FMath::Max(1.,C.Flow.Size())/FMath::Max(1.,S.Velocity.Size())),.29,1.27);
                const FVector Arc(0.,0.,.5*QPour::Gravity*Time*Time);
                FVector Begin=(To+Arc).GetSafeNormal();
                if(Begin.IsNearlyZero()||FVector::DotProduct(Begin,Incoming)<.3)Begin=Incoming;
                if(Last<0)
                {
                    Feed(Prev,Begin,R0,Color);
                    if(Pending>=0){Covered[Pending]=1;RoundEnd(Last,Prev,-Begin,R0,Color,true);}
                }
                const int32 Steps=FMath::Clamp(FMath::CeilToInt(Gap/.69),1,46);
                for(int32 K=1;K<Steps;++K)
                {
                    const double W=double(K)/Steps;
                    const FVector Path=Prev+To*W+Arc*(W*(1.-W));
                    Feed(Path,FMath::Lerp(Begin,Incoming,W).GetSafeNormal(),FMath::Lerp(R0,LastR,W),EndColor);
                }
                const double Neck=FMath::Min(.52*Gap/Steps,LastR*.57);
                if(Flat && Gap>LastR*2.17)
                    Feed(S.Point-Incoming*Neck,Incoming,LastR*.98,EndColor);
                const FVector Axis=Flat?(-S.Normal):Incoming;
                const FVector At=S.Point+Axis*(S.Vessel?.31:.023);
                Feed(At,Axis,LastR*(Flat?1.185:1.),EndColor);
                if(S.Vessel)RoundEnd(Last,At,Axis,LastR,EndColor,false);
                Landed=true;
            }
        }
        if(Last>=0 && !Landed)RoundEnd(Last,Prev,Tangent,R0,EndColor,false);
    }
    for(int I=0;I<Air.Num();I++){
        if(Covered[I])continue;
        const auto& D=Air[I];
        M.Drop(D.P,D.V,FMath::Clamp(D.Radius,.056,.43),Liquid(D.Type,D.Drink));
    }
    for(const auto& B:Splash)M.Drop(B.P,B.V,B.R,Liquid(B.Type,B.Tint));
    M.Submit(Rain.Get());
}

#include "QilanSpill.h"
#include "QilanShore.h"

void FQilanDrinks::DrawFilm()
{
    using namespace QDrinkMesh;
    FMesh Mesh;
    // Turned profiles determine the annular waterline. The meniscus
    // shares the spill draw call and does not incur a second collision.
    if(Owner.Pots)for(int32 I=0;I<QSprig::Count;++I)
    {
        FVector Centre=FVector::ZeroVector;
        double Inner=0.,Outer=0.;
        if(!Owner.Pots->Ring(I,Centre,Inner,Outer))continue;
        constexpr int32 Samples=56;
        const int32 First=Mesh.V.Num();
        const double Lip=FMath::Min(.089,(Outer-Inner)*.28);
        const FTone Clear{FLinearColor(.047f,.061f,.042f),.162};
        for(int Row=0;Row<4;++Row)
        {
            const double R=Row==0?Outer:Row==1?Outer-Lip:Row==2?Inner+Lip:Inner;
            for(int32 J=0;J<Samples;++J)
            {
                const double A=2.*QPour::Circle*J/Samples;
                const FVector D(FMath::Cos(A),FMath::Sin(A),0.);
                const double S=Row==0?-.18:Row==3?.18:0.;
                Mesh.Add(Centre+D*R+FVector(0.,0.,S!=0.?.021:0.),
                    (FVector::UpVector+S*D).GetSafeNormal(),Clear);
            }
            if(Row)Mesh.Bridge(First+(Row-1)*Samples,First+Row*Samples,Samples);
        }
    }
    if(Film.P.empty()){Mesh.Submit(Sheen.Get());return;}
    const FVector Eye=Owner.GetActorLocation();
    QSpill::Palette Palette;
    for(int32 J=1;J<=QPour::Mix::Count;++J){
        const auto Value=Liquid(J,1.).Color;
        Palette.Tone[J]={Value.R,Value.G,Value.B};
    }
    QShore::Build(Film,Palette,Eye.X,Eye.Y,Eye.Z,Now,
        [&](const QShore::Point& P){
            const FVector N=FVector(P.Nx,P.Ny,1.).GetSafeNormal();
            const FLinearColor Dye(float(P.Tint.R),float(P.Tint.G),float(P.Tint.B),1.f);
            return Mesh.Add(FVector(P.X,P.Y,P.Z),N,FTone{Dye,P.Cover},P.Finish);
        },
        [&](int32 A,int32 B,int32 C){Mesh.Face(A,B,C);});
    Mesh.Submit(Sheen.Get());
}

#include "QilanSoap.inl"
