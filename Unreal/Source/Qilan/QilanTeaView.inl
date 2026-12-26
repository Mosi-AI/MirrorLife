// Included in QilanDrinkMesh.cpp after QilanInfusion.inl. No new disk material.
#include "QilanTeaLeaves.h"
#include "Components/LocalLightComponent.h"
#include "QilanHome.h"
#include "QilanSteam.inl"
#include "QilanTeaHeat56.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
namespace QTeaView
{
    using QTeaLeaves::Vec;
    using QTeaLeaves::Leaf;
    inline Vec Local(const FVector& V){return {V.X,V.Y,V.Z};}
    inline FVector World(Vec V){return {V.X,V.Y,V.Z};}
    struct FBatch
    {
        TWeakObjectPtr<UProceduralMeshComponent> Skin;
        QDrinkMesh::FMesh M;
        void Begin()
        {
            M.V.Reset();M.N.Reset();M.F.Reset();M.UV.Reset();M.Colors.Reset();M.Tangents.Reset();
        }
        void Build(const Leaf& F)
        {
            const int32 Start=M.V.Num();
            const QDrinkMesh::FTone White{FLinearColor::White,1.};
            const Vec Front=F.A.Cross(F.B);
            for(int Side=0;Side<2;++Side)
            {
                for(int I=0;I<=8;++I)for(int J=-1;J<=1;++J)
                {
                    const double T=.25*I-1.,S=double(J);
                    const Vec N=(Front-F.B*(.59*S+.36*F.Chirality*T)
                                      -F.A*(T*2.*F.Curl()/F.Length())).Unit();
                    const int32 P=M.Add(World(F.Vertex(T,S)),World(N)*(Side?-1.:1.),White);
                    M.UV[P]=FVector2D(.5*(1.+T),.5*(1.+S));
                }
                for(int I=0;I<8;++I)for(int J=0;J<2;++J)
                {
                    const int32 P=Start+27*Side+3*I+J;
                    if(Side)M.Wall(P,P+1,P+4,P+3);
                    else M.Wall(P,P+3,P+4,P+1);
                }
            }
        }
        void Clear()
        {
            if(Skin.IsValid() && Skin->GetNumSections()>0)Skin->ClearAllMeshSections();
            Begin();
        }
    };
    struct FPool
    {
        int32 Index=INDEX_NONE;
        QTeaLeaves::Cup Solver;
        FBatch Draw;
        QMistDraw::FHaze Veil;
        double Owed=0.;
        bool Missing=false;
        bool NeedsDraw=true;
        int32 LastState=INDEX_NONE;
    };
    struct FLoose
    {
        Leaf Blade;
        int32 From=INDEX_NONE,SourceIndex=INDEX_NONE;
        bool Rest=false;
        double Age=0.;
        TWeakObjectPtr<UPrimitiveComponent> Support;
        FVector Anchor=FVector::ZeroVector,Along=FVector::ForwardVector,Across=FVector::RightVector;
    };
}
struct FQilanDrinks::FTeaPass
{
    QTeaView::FPool Pools[3];
    double Served=0.;
    TArray<QTeaView::FLoose,TInlineAllocator<16>> Loose;
    QTeaView::FBatch Airborne;
    TWeakObjectPtr<UMaterialInstanceDynamic> Blade;
    bool Dirty=false;
    bool Audit=false;
#if !UE_BUILD_SHIPPING
    int32 TestDegrees=0,LoggedShot=-1;
    double OfferedMl=0.;
#endif
    void Release(QTeaLeaves::Leaf L,const FTransform& T,int32 Body,FVector Speed,FVector Spin,int32 SourceIndex=INDEX_NONE)
    {
        using namespace QTeaView;
        if(Loose.Num()>=16)return;
        const FVector Offset=T.TransformVectorNoScale(World(L.P));
        L.P=Local(T.GetLocation()+Offset);
        L.A=Local(T.TransformVectorNoScale(World(L.A)));
        L.B=Local(T.TransformVectorNoScale(World(L.B)));
        L.Spin=Local(T.TransformVectorNoScale(World(L.Spin))+Spin);
        L.V=Local(T.TransformVectorNoScale(World(L.V))+Speed+FVector::CrossProduct(Spin,Offset)).Limit(420.);
        auto& NewLeaf=Loose.AddDefaulted_GetRef();
        NewLeaf.Blade=L;NewLeaf.From=Body;NewLeaf.SourceIndex=SourceIndex;
        Dirty=true;
    }
};

void FQilanDrinks::ResetTea()
{
    if(!TeaPass && Ready && !FParse::Param(FCommandLine::Get(),TEXT("QNoTeaLeaves")))
        TeaPass=MakeShared<FTeaPass>();
    if(!TeaPass)return;
    FTeaPass& S=*TeaPass;
    S.Loose.Reset();S.Airborne.Clear();S.Dirty=false;S.Served=0.;
    S.Audit=FParse::Param(FCommandLine::Get(),TEXT("QTeaTrace"));
#if !UE_BUILD_SHIPPING
    S.TestDegrees=0;S.OfferedMl=0.;S.LoggedShot=-1;
    const TCHAR* LabFlags=FCommandLine::Get();
    if(S.Audit && FParse::Param(LabFlags,TEXT("RenderOffscreen")) && FParse::Param(LabFlags,TEXT("unattended")) &&
        FCString::Strifind(LabFlags,TEXT("QShots=Hasami~")) && !FCString::Strifind(LabFlags,TEXT("URL=")) &&
        !FCString::Strifind(LabFlags,TEXT("PixelStreaming")))
    {
        int32 Setting=0;
        if(FParse::Value(LabFlags,TEXT("QTeaLab56="),Setting) && (Setting==18 || Setting==86))
            S.TestDegrees=Setting;
    }
#endif
    for(auto& P:S.Pools)
    {
        P.Veil.Clear();P.Owed=0.;P.Missing=false;
        P.Index=INDEX_NONE;P.Solver={};P.NeedsDraw=true;P.Draw.Clear();P.LastState=INDEX_NONE;
    }
    for(int32 I=0;I<Cups.Num();++I)
    {
        FCup& C=Cups[I];
        C.TeaSlot=INDEX_NONE;C.TeaExit=0.;C.TeaLast=-1.;
        const FString& Key=Hands.Items[C.Body].ID;
        const int32 Slot=Key==TEXT("SalonTeaCup")?0:Key==TEXT("SalonSpareCup")?1:
            Key==TEXT("KitchenTeaCup")?2:INDEX_NONE;
        if(Slot==INDEX_NONE || C.Lid || C.Shape.Orifice>0. || C.Shape.N<2)continue;
        auto& P=S.Pools[Slot];
        P.Solver.Seed(C.Shape,Slot==0,C.Shape.PlaneFor(1.,C.Start),C.Start);
        if(!P.Solver.Count)continue;
        C.TeaSlot=Slot;P.Index=I;
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_TEA attached left=%d spare=%d kitchen=%d"),
        S.Pools[0].Solver.Count,S.Pools[1].Solver.Count,S.Pools[2].Solver.Count);
}

void FQilanDrinks::TeaImpact(const FCup& C,FVector At,FVector Speed,double Admitted,double Degrees)
{
    if(!TeaPass || C.TeaSlot<0 || Admitted<=1.e-8)return;
    const FTransform T=Frame(C);
    TeaPass->Pools[C.TeaSlot].Solver.Input.Feed(QTeaView::Local(T.InverseTransformPosition(At)),
        QTeaView::Local(T.InverseTransformVectorNoScale(Speed-C.LastSpeed)),Admitted,Degrees);
}

void FQilanDrinks::BreakTea(FCup& C,const FTransform& Placement,FVector Velocity)
{
    if(!TeaPass || C.TeaSlot<0)return;
    auto& P=TeaPass->Pools[C.TeaSlot];
    for(int I=0;I<P.Solver.Count;++I)
    {
        auto& L=P.Solver.L[I];if(!L.InCup)continue;
        TeaPass->Release(L,Placement,C.Body,Velocity,FVector::ZeroVector);L.InCup=false;
    }
    P.Veil.Clear();P.Owed=0.;
    P.Solver.Input={};P.Solver.Extracted=0.;P.Draw.Clear();
    C.TeaExit=0.;C.TeaLast=-1.;
}

void FQilanDrinks::TickTea(double Dt)
{
    using namespace QTeaView;
    if(!TeaPass)return;
    auto& S=*TeaPass;
#if !UE_BUILD_SHIPPING
    // Optional lab feed. This fixture launches real parcels through Shoot and Fall,
    // never modifies a cup's volume or pose. Excluded from all interactive sessions.
    if(S.Audit && S.TestDegrees>0 && !Owner.StreamFPS && Owner.ShotNames.Num()>2 &&
       Owner.ShotIndex>=1 && Cups.IsValidIndex(S.Pools[1].Index))
    {
        auto& LabCup=Cups[S.Pools[1].Index];
        if(S.OfferedMl<102.461046 && !Hands.Items[LabCup.Body].Broken)
        {
            const double DoseMl=FMath::Min(102.461046-S.OfferedMl,74.5*Dt);
            const double Radius=LabCup.Shape.Rim().R;
            const FTransform Pose=Frame(LabCup);
            const FVector Origin=Pose.TransformPosition(FVector(.21*Radius,.14*Radius,LabCup.Shape.Rim().H+5.80));
            const FVector Speed=Pose.TransformVectorNoScale(FVector(-12.,-7.,-68.));
            Shoot(INDEX_NONE,0,Origin,Speed,{DoseMl,0.},.31,0,0,S.TestDegrees);
            Added+=DoseMl;
            S.OfferedMl+=DoseMl;
            Recently=Now+.63;
        }
        if(Owner.ShotIndex>=2 && S.OfferedMl>=102.46 && Owner.ShotFrame>4 && S.LoggedShot!=Owner.ShotIndex)
        {
            UE_LOG(LogTemp,Display,TEXT("QILAN_TEA_LAB station=%d feed=%.5f collected=%.5f optical=%.5f requested=%.1f actual=%.2f massError=%.7f retained=%.6f evaporated=%.6f plume=%d prepared=%d"),
                Owner.ShotIndex,S.OfferedMl,LabCup.Drink.Ml+LabCup.Boil.Ml,LabCup.Drink.TeaDose(),double(S.TestDegrees),
                double(LabCup.Bath.Heat.Celsius),double(Error),LabCup.Drink.Ml,LabCup.Boil.Ml,
                int32(S.Pools[1].Veil.Visible),int32(S.Pools[0].Veil.Visible));
            S.LoggedShot=Owner.ShotIndex;
        }
    }
#endif
    auto Show=[&](FBatch& Draw,UPrimitiveComponent* Body,FVector Pivot)
    {
        if(Draw.M.F.IsEmpty()){Draw.Clear();return;}
        if(!Draw.Skin.IsValid())
        {
            Draw.Skin=Drawable(false,Body);
            if(!Draw.Skin.IsValid())return;
            if(Body)Draw.Skin->SetRelativeLocation(Pivot);
            else Draw.Skin->SetWorldTransform(FTransform::Identity);
        }
        if(!S.Blade.IsValid())
        {
            auto* Base=QDrinkMesh::Original(Cups,TEXT("BlackTea"));
            if(!Base)Base=QDrinkMesh::Original(Cups,TEXT("Coffee"));
            if(!Base)return;
            auto* M=UMaterialInstanceDynamic::Create(Base,Draw.Skin.Get());
            if(!M)return;
            M->SetVectorParameterValue(TEXT("Pigment"),FLinearColor(.064f,.051f,.012f,1.f));
            M->SetScalarParameterValue(TEXT("Finish"),.34f);
            S.Blade=M;
        }
        QDrinkMesh::Assign(Draw.Skin.Get(),0,S.Blade.Get());
        Draw.M.Submit(Draw.Skin.Get());
    };
    for(auto& P:S.Pools)
    {
        if(!Cups.IsValidIndex(P.Index))continue;
        FCup& C=Cups[P.Index];
        const auto& V=Hands.Items[C.Body];auto* Box=V.Shape.Get();
        if(!Box || V.Broken){P.Veil.Clear();continue;}
        // The same thermostat as transfer and the ice solver. Cool the liquid
        // by latent heat only for water actually removed from the drink.
        auto& TeaHeat=C.Bath.Heat;
        const double Degrees=TeaHeat.Celsius;
        FSteamPort Port;
        QBoil::FPhase Phase;
        if(Degrees>54. && C.Drink.Ml>.05 && !C.Bath.Stove && !C.Bath.Any() &&
           !C.Waterline.Open() && ExchangeHeat(C.Body,0.,Port) && Port.Show)
        {
            const auto* Climate=Owner.Facilities.Get();
            Phase.Humidity=Climate?FMath::Clamp(Climate->RoomRH()*.01,.18,.91):.47;
            Phase.Ventilation=.08+(Climate && Climate->On(5)?.244:0.)+(Climate && Climate->On(7)?.18:0.);
            const double Lost=QTeaHeat56::Evaporate(Dt,C.Shape.Rim().R,P.Owed,Phase,TeaHeat,C.Drink,
                [&](double Ml){return ExchangeHeat(C.Body,Ml,Port)?Port.Debit:0.;});
            if(Lost>0.)Recently=Now+.05;
            Phase.Strength=QTeaHeat56::Plume(C.Drink.Ml,TeaHeat.Celsius,Phase.Humidity);
            const double ViewRange=FVector::DistSquared(Port.P,Owner.GetActorLocation());
            if(Phase.Strength>.001 && ViewRange<590.*590.)
            {
                if(!P.Veil.Mesh.IsValid() && !P.Missing)
                {
                    auto* Donor=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_HobMist.MI_HobMist"));
                    auto* Sheet=Donor?Drawable(false,nullptr):nullptr;
                    auto* Material=Sheet?UMaterialInstanceDynamic::Create(Donor,Sheet):nullptr;
                    if(Material)
                    {
                        Sheet->SetVisibility(false);
                        Sheet->SetWorldTransform(FTransform::Identity);
                        Sheet->SetTranslucentSortPriority(2);
                        Sheet->SetMaterial(0,Material);P.Veil.Surface=Material;P.Veil.Mesh=Sheet;
                    }
                    else
                    {
                        P.Missing=true;
                        UE_LOG(LogTemp,Warning,TEXT("QILAN_TEA no MI_HobMist for vessel %d"),C.Body);
                    }
                }
                const double Flow=Now*1.19+C.TeaSlot*2.683;
                Port.P+=FVector(.29*FMath::Cos(Flow),.24*FMath::Sin(Flow*1.09),-.09);
                Port.Width*=.47;
                P.Veil.Illuminate(Port.P,Owner.GetActorLocation(),Owner.Daylight,Owner.Elevation,Owner.Lamps,Dt,true);
                const double Breeze=.32+1.43*Phase.Ventilation+.09*FMath::Clamp(double(Owner.WindGain),0.,2.);
                P.Veil.Tick(101+C.TeaSlot,Port,Phase,Dt,Now,Owner,Breeze,0.);
            }
            else P.Veil.Clear();
        }
        else {P.Owed=0.;P.Veil.Clear();}
        auto& Q=P.Solver;
        const FTransform T=Frame(C);
        // Replace spent leaves only once a visitor has finished this cup.
        // A partial sip, a tipped bowl or a disconnected session must not
        // reset the infusion, the kettle or either of the two salon bowls.
        if(C.TeaSlot==2 && C.Drink.Ml<1.e-6 && Sipped.Ml>S.Served &&
           Hands.Holding!=C.Body && !C.Pouring && Box->GetUpVector().Z>.995 &&
           FVector::DistSquared(Box->GetComponentLocation(),V.Home.GetLocation())<1.)
        {
            S.Served=Sipped.Ml;
            Q.Seed(C.Shape,false,C.Shape.PlaneFor(1.,0.),0.);
            P.NeedsDraw=true;C.TeaLast=-1.;
        }
        const FVector Spin=V.Active?Box->GetPhysicsAngularVelocityInRadians():FVector::ZeroVector;
        QTeaLeaves::Sample D;
        D.Ml=C.Drink.Ml;
        D.Up=Local(T.InverseTransformVectorNoScale(FVector::UpVector));
        D.N=C.Live && C.LastLevel>=0.?Local(C.LastN):D.Up;
        D.Acceleration=Local(T.InverseTransformVectorNoScale(C.Acceleration));
        D.Angular=Local(T.InverseTransformVectorNoScale(Spin));
        D.Celsius=C.Bath.Heat.Celsius;D.Discharged=C.TeaExit;
        if(C.TeaExit>0.)D.Out=Local(T.InverseTransformVectorNoScale(C.Flow-C.LastSpeed));
        C.TeaExit=0.;
        const bool WasIdle=Q.Sleeping;
        const double Filled=C.Bath.Filled(D.Ml);
        D.H=C.Live && FMath::Abs(Filled-C.LastLevel)<.0001?C.Head:C.Shape.PlaneFor(D.N.Z,Filled);
        const double IncomingMl=Q.Input.Ml;
        const unsigned Gone=Q.Step(C.Shape,D,Dt,C.Drink.Ml-C.Drink.Dye-C.Drink.Infusion);
        C.Drink.Infusion+=Q.Extracted;
        if(C.TeaSkin.IsValid())QDrinkMesh::TeaStrength(C);
        if(S.Audit)
        {
            const bool Held=Hands.Holding==C.Body;
            const int32 State=int32(Held)+2*int32(C.Pouring)+4*int32(Q.Sleeping)
                +8*int32(IncomingMl>1.e-8)+16*int32(C.TeaSkin.IsValid());
            if(P.LastState!=State || Gone)
            {
                int32 Remaining=0;
                for(int I=0;I<Q.Count;++I)Remaining+=int32(Q.L[I].InCup);
                UE_LOG(LogTemp,Display,TEXT("QILAN_TEA cup=%s held=%d pour=%d ml=%.4f dye=%.4f accepted=%.4f level=%.4f skin=%d visible=%d concentration=%.4f blades=%d sleep=%d"),
                    *V.ID,int32(Held),int32(C.Pouring),D.Ml,C.Drink.Dye,IncomingMl,D.H,
                    int32(C.TeaSkin.IsValid()),int32(C.Surface.IsValid() && C.Surface->IsVisible()),C.TeaLast,
                    Remaining,int32(Q.Sleeping));
                P.LastState=State;
            }
        }
        if(WasIdle && Q.Sleeping && !P.NeedsDraw && !Gone)continue;
        P.NeedsDraw=false;
        P.Draw.Begin();
        for(int I=0;I<Q.Count;++I)
        {
            const auto& L=Q.L[I];
            if(L.InCup)P.Draw.Build(L);
            else if(Gone&(1u<<I))S.Release(L,T,C.Body,C.LastSpeed,Spin,P.Index);
        }
        Show(P.Draw,Box,C.Pivot);
    }
    // A released leaf owns no water. Collision queries are limited to the
    // finite number of blades in flight. Resting leaves follow their support.
    bool Redraw=S.Dirty;S.Dirty=false;
    for(int32 I=S.Loose.Num()-1;I>=0;--I)
    {
        auto& A=S.Loose[I];auto& L=A.Blade;
        if(A.Rest)
        {
            if(auto* Support=A.Support.Get())
            {
                const FTransform Base=Support->GetComponentTransform();
                const Vec Next=Local(Base.TransformPosition(A.Anchor));
                const Vec NewAxis=Local(Base.TransformVectorNoScale(A.Along));
                const Vec NewSide=Local(Base.TransformVectorNoScale(A.Across));
                if((L.P-Next).Len2()>.000001 || (L.A-NewAxis).Len2()>.000001 ||
                    (L.B-NewSide).Len2()>.000001)
                {
                    L.P=Next;L.A=NewAxis;L.B=NewSide;Redraw=true;
                }
            }
            continue;
        }
        Redraw=true;
        const int32 N=FMath::Clamp(FMath::CeilToInt(Dt*90.),1,12);
        const double H=Dt/double(N);
        bool Remove=false;
        for(int32 K=0;K<N && !Remove && !A.Rest;++K)
        {
            const FVector Start=World(L.P);
            L.V.Z-=QPour::Gravity*H;
            L.V=L.V*FMath::Exp(-1.13*H);
            L.Turn(H);A.Age+=H;
            FVector End=Start+World(L.V)*H;
            if(Cups.IsValidIndex(A.SourceIndex))
            {
                const auto& SourceCup=Cups[A.SourceIndex];
                const auto& Held=Hands.Items[SourceCup.Body];
                if(!Held.Broken && Held.Shape.IsValid())
                {
                    const auto Base=Frame(SourceCup);
                    Leaf LocalBlade=L;
                    LocalBlade.A=Local(Base.InverseTransformVectorNoScale(World(L.A)));
                    LocalBlade.B=Local(Base.InverseTransformVectorNoScale(World(L.B)));
                    LocalBlade.P=Local(Base.InverseTransformPosition(End));
                    LocalBlade.V=Local(Base.InverseTransformVectorNoScale(World(L.V)-SourceCup.LastSpeed));
                    if(QTeaLeaves::AboveLip(LocalBlade,SourceCup.Shape))
                    {
                        End=Base.TransformPosition(World(LocalBlade.P));
                        L.V=Local(Base.TransformVectorNoScale(World(LocalBlade.V))+SourceCup.LastSpeed);
                    }
                    else A.SourceIndex=INDEX_NONE;
                }
                else A.SourceIndex=INDEX_NONE;
            }
            FHitResult Hit;
            const bool Touch=Trace(Start,End,Hit,A.From);
            const FRing Ring=Intercept(Start,End,A.From);
            if(Ring.Index>=0)
            {
                auto& Target=Cups[Ring.Index];
                if(Target.TeaSlot>=0 && (!Touch || Hit.Time>=Ring.Param-.003 ||
                    Hit.GetComponent()==Hands.Items[Target.Body].Shape.Get()))
                {
                    const auto T=Frame(Target);
                    Leaf In=L;
                    In.P=Local(T.InverseTransformPosition(Ring.Position));
                    In.A=Local(T.InverseTransformVectorNoScale(World(L.A)));
                    In.B=Local(T.InverseTransformVectorNoScale(World(L.B)));
                    In.V=Local(T.InverseTransformVectorNoScale(World(L.V)-Target.LastSpeed));
                    In.Spin=Local(T.InverseTransformVectorNoScale(World(L.Spin)));
                    auto& Pool=S.Pools[Target.TeaSlot];
                    if(Pool.Solver.Catch(In,Target.Shape))
                    {
                        Pool.NeedsDraw=true;Remove=true;break;
                    }
                }
            }
            if(Touch)
            {
                const FVector Normal=Hit.ImpactNormal.GetSafeNormal(1.e-9,FVector::UpVector);
                if(Normal.Z>.43)
                {
                    FVector U=FVector::VectorPlaneProject(World(L.A),Normal).GetSafeNormal();
                    if(U.IsNearlyZero())U=FVector::CrossProduct(Normal,FVector::ForwardVector).GetSafeNormal();
                    L.A=Local(U);L.B=Local(FVector::CrossProduct(Normal,U));
                    L.P=Local(Hit.ImpactPoint+Normal*(L.Curl()*.43+.016));
                    L.V={};L.Spin={};A.Rest=true;
                    if(auto* Support=Hit.GetComponent())
                    {
                        const auto Base=Support->GetComponentTransform();
                        A.Support=Support;A.Anchor=Base.InverseTransformPosition(World(L.P));
                        A.Along=Base.InverseTransformVectorNoScale(World(L.A));
                        A.Across=Base.InverseTransformVectorNoScale(World(L.B));
                    }
                }
                else
                {
                    L.P=Local(Hit.ImpactPoint+Normal*.075);
                    L.V=Local(FVector::VectorPlaneProject(World(L.V),Normal)*.68);
                }
            }
            else L.P=Local(End);
            if(!A.Rest && (A.Age>3.5 || L.P.Z<-1070.))Remove=true;
        }
        if(Remove)S.Loose.RemoveAtSwap(I,1,EAllowShrinking::No);
    }
#if !UE_BUILD_SHIPPING
    // Snapshot of the drink stage immediately preceding a still. Liquid step
    // and optical state share the same cup. The independent end-of-step mass
    // validator also accounts for in-flight drops in the pour ledger.
    if(S.Audit && S.TestDegrees>0 && !Owner.StreamFPS && Owner.ShotIndex>=0 &&
       Owner.ShotFrame>=0 && Owner.ShotFrame+1==Owner.ShotDelay)
    {
        double Waiting=0.,Flying=0.;
        for(const auto& Drop56:Queue)Waiting+=Drop56.Drink.Ml;
        for(const auto& Drop56:Air)Flying+=Drop56.Drink.Ml;
        for(auto& Set56:S.Pools)
        {
            if(!Cups.IsValidIndex(Set56.Index))continue;
            auto& Sample56=Cups[Set56.Index];
            float Blue56=0.f;
            if(Set56.Veil.Visible)
                for(const FLinearColor& Item56:Set56.Veil.Color)Blue56=FMath::Max(Blue56,Item56.B);
            const bool Face56=Sample56.Surface.IsValid() && Sample56.Surface->IsVisible() &&
                Sample56.Surface->GetNumSections()>0;
            const bool Colour56=Sample56.TeaSkin.IsValid() && Face56 &&
                Sample56.Surface->GetMaterial(0)==Sample56.TeaSkin.Get();
            const double Concentration56=Sample56.Drink.Ml>.002?
                (Sample56.Drink.Portion[0]+Sample56.Drink.TeaDose())/Sample56.Drink.Ml:0.;
            UE_LOG(LogTemp,Display,TEXT("QILAN_TEA_CAPTURE station=%d frame=%d slot=%d feed=%.6f held=%d wet=%.6f evap=%.6f pending=%.6f flying=%.6f actual=%.3f dose=%.5f fraction=%.5f surface=%d teaMID=%d mist=%d drops=%d peak=%.5f"),
                Owner.ShotIndex,Owner.ShotFrame+1,Sample56.TeaSlot,S.OfferedMl,
                int32(Hands.Holding==Sample56.Body),Sample56.Drink.Ml,Sample56.Boil.Ml,Waiting,Flying,
                double(Sample56.Bath.Heat.Celsius),Sample56.Drink.TeaDose(),Concentration56,int32(Face56),
                int32(Colour56),int32(Set56.Veil.Visible),Set56.Veil.Air.Count,double(Blue56));
        }
    }
#endif
    if(Redraw)
    {
        S.Airborne.Begin();
        for(const auto& A:S.Loose)S.Airborne.Build(A.Blade);
        Show(S.Airborne,nullptr,FVector::ZeroVector);
    }
}
