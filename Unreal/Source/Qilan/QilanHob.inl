// Included from QilanGalley.cpp after the shared segment display builder.
// All locations here use the same centimetre scene frame as FQilanHands.
#include "QilanHome.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "QilanSteam.inl"
#include "QilanPilot.h"

namespace QBurner
{
constexpr int32 First=400;
constexpr int32 Width=5;
static const TCHAR* const Keys[]={
    TEXT("power"),TEXT("minus"),TEXT("plus"),TEXT("ignite"),TEXT("temp"),
    TEXT("stop"),TEXT("gas"),TEXT("gason"),TEXT("gasoff"),TEXT("watch"),
    TEXT("manual"),TEXT("boil"),TEXT("heat1"),TEXT("heat2"),TEXT("heat3"),TEXT("heat4")};
static_assert(UE_ARRAY_COUNT(Keys)==int32(QHob::EKey::Heat4)+1);
static const TCHAR* const Program[]={TEXT("manual"),TEXT("hold"),TEXT("boil"),TEXT("sear")};
static const TCHAR* const Notice[]={
    TEXT("idle"),TEXT("heating"),TEXT("circuit"),TEXT("gas"),TEXT("empty"),TEXT("dry"),
    TEXT("overheat"),TEXT("done"),TEXT("limit"),TEXT("stopped"),TEXT("water"),TEXT("occupied")};
static_assert(UE_ARRAY_COUNT(Notice)==int32(QHob::EMessage::Occupied)+1);
static const TCHAR* const Load[]={TEXT("kettle"),TEXT("pan")};
static const TCHAR* const Names[]={TEXT("Rear left"),TEXT("Front left"),TEXT("Rear right"),TEXT("Front right")};
static const TCHAR* const Digits[]={TEXT("CookSet0"),TEXT("CookSet1"),TEXT("CookSet2"),TEXT("CookSet3")};
static const FVector Normal(0.,.20791169081775934,.97814760073380569);
static const FVector Along(1.,0.,0.);
static FVector Knob(int I){return {2965.1+(I-1.5)*16.5,917.1,93.97};}
static FVector Burner(int I){return {QHob::X(I),QHob::Y(I),94.8};}
static FVector Read(int I){return Knob(I)+Along*4.9+Normal*.1225;}
static int32 Digit(TCHAR C){return C>='0' && C<='3'?int32(C-'0'):INDEX_NONE;}
static bool Panel(const FString& M){return M.Len()==8 && (M.StartsWith(TEXT("CookHob")) || M.StartsWith(TEXT("CookSet"))) && Digit(M[7])>=0;}

// One soft tangent source for each quadrant of the live port ring.
// No extra lights above the previous one central + three reflected sources.
// In particular a bare cap must not have a blue hotspot at its centre.
struct FPlume
{
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    TWeakObjectPtr<UPointLightComponent> Reflected[4];
    TWeakObjectPtr<UMaterialInstanceDynamic> GasMaterial;
    QPilot::Lip Metal;
    QPilot::Front Wave;
    QPilot::Space Room,PreviousRoom;
    float LastFlux=-1.f;
    float Intensity[4]{};
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<FLinearColor> C;
    TArray<FProcMeshTangent> T;
    TArray<int32> Index;
    double Last=-1.;
    int32 Power=-1;
    bool Live=false;
    void Rim(AActor* Site,int I,int32 J,float Flux)
    {
        if(!Reflected[J].IsValid() && Flux>0.f && Site && FApp::CanEverRender())
        {
            const auto Arc=QPilot::LightAt(I,J);
            auto* Light=NewObject<UPointLightComponent>(Site);
            Site->AddInstanceComponent(Light);
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetupAttachment(Site->GetRootComponent());
            Light->SetRelativeLocation(Burner(I)+FVector(Arc.X,Arc.Y,Arc.Height));
            // FPointLightSceneProxy takes column 2 of WorldToLight for
            // the source tangent. A yaw-only rotation leaves it vertical.
            Light->SetRelativeRotation(FRotationMatrix::MakeFromZ(FVector(-Arc.Y,Arc.X,0.)).Rotator());
            Light->SetIntensityUnits(ELightUnits::Lumens);
            Light->SetIntensity(Flux);
            Light->SetLightColor(FLinearColor(.031f,.332f,1.f));
            Light->SetAttenuationRadius(float(Arc.Radius));
            Light->SetSourceLength(float(Arc.Extent));
            Light->SetSourceRadius(float(Arc.Width));Light->SetSoftSourceRadius(.829f);
            Light->SetSpecularScale(.428f);
            Light->SetCastShadows(false);
            Light->SetVolumetricScatteringIntensity(0.f);
            Light->SetIndirectLightingIntensity(0.f);
            Light->RegisterComponent();
            Reflected[J]=Light;Intensity[J]=Flux;
        }
        if(auto* Light=Reflected[J].Get())
        {
            const float Prior=Intensity[J];
            if((Prior>0.f)!=(Flux>0.f))Light->SetVisibility(Flux>0.f);
            if(Flux<=0.f)Intensity[J]=0.f;
            else if(FMath::Abs(Prior-Flux)>.011f*Prior)
            {
                Light->SetIntensity(Flux);Intensity[J]=Flux;
            }
        }
    }
    void Draw(int I,const QHob::FZone& Z,double Time,double Interval,float Day,AActor* Site,double RangeSq)
    {
        auto* E=Mesh.Get();
        if(!E)return;
        const bool Flash=Z.Spark>.001;
        const bool Firing=Z.Firing && !Flash;
        const double Gas=Firing?Z.Watts/QHob::Rating(I):0.;
        const double Age=Wave.Age(Time,Firing);
        const double Warmth=Metal.Tick(Time,Z.Plate,Firing);
        const bool Visible=Firing || Flash || Warmth>.039;
        const bool Pot=Z.Load>=0 && Firing;
        const float Near=float(1.-QPilot::Ease((FMath::Sqrt(RangeSq)-235.)/105.));
        const int32 Value=Flash?1:Firing?2+FMath::RoundToInt(23.*Gas)+(Pot?32:0):0;
        const bool Changed=Value!=Power || Visible!=Live;
        if(Changed)
        {
            Power=Value;
            if(!Firing && !Flash)
                for(int32 J=0;J<4;++J)Rim(Site,I,J,0.f);
        }
        if(Visible!=Live){Live=Visible;E->SetVisibility(Visible);}
        if(!Visible)return;
        if(Changed || FMath::Abs(LastFlux-Day)>.005f)
        {
            LastFlux=Day;
            if(GasMaterial.IsValid())
            {
                const auto Tone=QPilot::Pigment(Day);
                GasMaterial->SetVectorParameterValue(TEXT("Pigment"),FLinearColor(float(Tone.R),float(Tone.G),float(Tone.B),1.f));
            }
        }
        const bool Starting=Firing && Age<.245 && Near>0.f;
        if(!Changed && !Flash && !Starting && Time-Last<Interval && !Room.Moved(PreviousRoom))return;
        PreviousRoom=Room;
        Last=Time;
        // Clock here is real elapsed seconds, independent of the kitchen's
        // thermal time multiplier. The fixtures and the mesh use one frame.
        const QPilot::Crown Jets(I,Gas,Time,Near>0.f?Age:1.,Room);
        if(Firing || Flash)
            for(int32 J=0;J<4;++J)
                Rim(Site,I,J,Near*float(Jets.Lumens(J,Day,Pot,Flash)));
        const bool Init=Index.IsEmpty();
        V.Reset();C.Reset();N.Reset();T.Reset();
        auto Vertex=[&](double X,double Y,double Z0,double Red,double Green,double Blue,double Alpha,
                        double U,double Layer,double NX,double NY,double NZ)
        {
            const int32 K=V.Num();
            V.Emplace(X,Y,Z0);
            C.Emplace(float(Red),float(Green),float(Blue),float(Alpha));
            const FVector Surface(NX,NY,NZ);
            N.Add(Surface);
            const FVector Basis=FMath::Abs(NZ)<.88?FVector::UpVector:FVector::ForwardVector;
            T.Emplace(FVector::CrossProduct(Basis,Surface).GetSafeNormal(),false);
            if(Init)UV.Emplace(U,Layer);
            return K;
        };
        auto Face=[&](int32 A,int32 B,int32 D)
        {
            if(Init){Index.Add(A);Index.Add(B);Index.Add(D);}
        };
        QPilot::Layers(I,Jets,Time,Flash,Warmth,Vertex,Face);
        if(Init)E->CreateMeshSection_LinearColor(0,V,Index,N,UV,C,T,false,false);
        else E->UpdateMeshSection_LinearColor(0,V,N,UV,C,T,false);
    }
};
} // namespace QBurner

struct FQilanGalley::FRange
{
    QHob::FModel Sim;
    TWeakObjectPtr<UStaticMeshComponent> Rail;
    FControl Drive[QHob::Count];
    FSegment Glass[QHob::Count];
    QBurner::FPlume Jets[QHob::Count];
    FQilanDrinks::FSteamPort Port[QHob::Vessels];
    QMistDraw::FHaze Haze[QHob::Vessels];
    int32 Article[2]={INDEX_NONE,INDEX_NONE};
    int32 Drawer[2]={INDEX_NONE,INDEX_NONE};
    int32 LitMask=-1;
    double Time=0.,Screen=0.;
    bool Installed=false;
};

void FQilanGalley::BindRange(const FString& Part,UStaticMeshComponent* Piece)
{
    if(!Piece)return;
    if(!Range)Range=MakeShared<FRange>();
    if(Part==TEXT("HobConsole"))Range->Rail=Piece;
    else if(Part.Len()==8 && Part.StartsWith(TEXT("HobDisc")))
    {
        const int32 I=QBurner::Digit(Part[7]);
        if(I<0)return;
        Range->Drive[I].Model=Piece;
        Piece->SetAffectDistanceFieldLighting(false);
    }
}
void FQilanGalley::SetupRange()
{
    if(!Range || !Range->Rail.IsValid() || !Owner.Hands || !Owner.Site)return;
    auto& R=*Range;
    auto* Rail=R.Rail.Get();
    auto* Fire=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_HobFire.MI_HobFire"));
    if(!Fire)UE_LOG(LogTemp,Warning,TEXT("QILAN_HOB missing MI_HobFire"));
    auto Plane=[&](UMaterialInterface* M,const FVector& P)
    {
        auto* E=NewObject<UProceduralMeshComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(E);
        E->SetMobility(EComponentMobility::Movable);
        E->SetupAttachment(Owner.Site->GetRootComponent());
        E->SetRelativeLocation(P);
        E->SetGenerateOverlapEvents(false);
        E->SetCanEverAffectNavigation(false);
        E->SetCastShadow(false);E->SetVisibleInRayTracing(false);
        E->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        E->SetAffectDynamicIndirectLighting(false);E->SetAffectDistanceFieldLighting(false);
        E->SetMaterial(0,M);E->SetVisibility(false);E->RegisterComponent();
        return E;
    };
    int32 Displays=0,Rotors=0;
    for(int32 I=0;I<QHob::Count;++I)
    {
        if(R.Drive[I].Model.IsValid())++Rotors;
        const int32 Slot=Rail->GetMaterialIndex(FName(QBurner::Digits[I]));
        if(Slot!=INDEX_NONE)
            if(auto* M=Rail->GetMaterial(Slot))
            {
                R.Glass[I].Display=Plane(M,QBurner::Read(I)+QBurner::Normal*.006);
                ++Displays;
            }
        if(!Fire)continue;
        const FVector Cap=QBurner::Burner(I);
        auto* Source=UMaterialInstanceDynamic::Create(Fire,Owner.Site);
        R.Jets[I].GasMaterial=Source;
        R.Jets[I].Mesh=Plane(Source,Cap);
    }
    for(int32 K=0;K<Owner.Hands->Items.Num();++K)
    {
        const FString& Name=Owner.Hands->Items[K].ID;
        if(Name==TEXT("KitchenKettle"))R.Article[0]=K;
        else if(Name==TEXT("CaddyPan"))R.Article[1]=K;
    }
    for(int32 K=0;K<Owner.Hands->Joints.Num();++K)
    {
        const FString& Name=Owner.Hands->Joints[K].ID;
        if(Name==TEXT("Cab30133_8904_0_2_2"))R.Drawer[0]=K;
        else if(Name==TEXT("Cab29699_11074_0_2_1"))R.Drawer[1]=K;
    }
    if(auto* Mist=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_HobMist.MI_HobMist")))
    {
        for(auto& Haze:R.Haze)
        {
            auto* Surface=UMaterialInstanceDynamic::Create(Mist,Owner.Site);
            Haze.Surface=Surface;
            Haze.Mesh=Plane(Surface,FVector::ZeroVector);
        }
    }
    else UE_LOG(LogTemp,Warning,TEXT("QILAN_HOB missing MI_HobMist"));
    R.Installed=true;
    TickRange(0.);
    UE_LOG(LogTemp,Display,TEXT("QILAN_HOB dials=%d displays=%d flame=%d kettle=%d pan=%d tools=%d china=%d"),
        Rotors,Displays,int32(Fire!=nullptr),R.Article[0],R.Article[1],R.Drawer[0],R.Drawer[1]);
}


void FQilanGalley::RangeSensors()
{
    if(!Range || !Range->Installed || !Owner.Hands)return;
    auto& M=Range->Sim;
    M.Gas=Owner.MEP.Open(QSupply::VCook);
    M.Header=Owner.MEP.Open(QSupply::VGas)&&!Owner.MEP.FlameCut;
    M.Line(Owner.MEP.Live(QSupply::PHob));
    for(auto& Jet:Range->Jets)Jet.Room.Reset();
    for(int K=0;K<QHob::Vessels;++K)
    {
        const int32 Article=Range->Article[K];
        FTransform Pose;
        double Kg=0.,Ml=0.,Capacity=0.;
        if(Article>=0 && Owner.Hands->Drinks && Owner.Hands->Drinks->Sample(Article,Pose,Kg,Ml,Capacity))
        {
            const FVector P=Pose.GetLocation();
            const FVector Up=Pose.GetRotation().GetUpVector();
            for(int I=0;I<QHob::Count;++I)
            {
                const FVector LocalBase=P-QBurner::Burner(I);
                Range->Jets[I].Room.Observe(I,K,LocalBase.X,LocalBase.Y,LocalBase.Z,Up.X,Up.Y,Up.Z);
            }
            auto& Port=Range->Port[K];
            auto& Phase=M.P[K].Phase;
            const bool Live=Owner.Hands->Drinks->ExchangeHeat(Article,0.,Port);
            Phase.Vent=Port.Vent;
            Phase.Submerged=!Live || Port.Submerged;
            const auto* Contents=Owner.Hands->Drinks->Cup(Article);
            const double Trace=Contents?Contents->Boil.ResidueKg*1000.:0.;
            M.Sense(K,QHob::Contact(P.X,P.Y,P.Z,Up.Z,Article==Owner.Hands->Holding),
                    Kg,Ml,Capacity,Live?Port.Gross:Owner.Hands->Items[Article].Kg,Trace,
                    Phase.Submerged?21.:QHob::Ambient);
        }
        else {M.P[K].Zone=-1;M.P[K].Phase.Submerged=true;Range->Port[K]={};}
    }
    M.Attach();
}
void FQilanGalley::TickRange(double Dt)
{
    if(!Range || !Range->Installed)return;
    RangeSensors();
    auto& R=*Range;
    auto& M=R.Sim;
    const auto* Climate=Owner.Facilities.Get();
    const double RH=Climate?FMath::Clamp(Climate->RoomRH()*.01,.18,.91):.47;
    const double Air=.08+(Climate && Climate->On(5)?.244:0.)+(Climate && Climate->On(7)?.18:0.);
    const auto& Fan=Sim.U[QKitchen::Hood];
    const double Extract=Fan.On()?Fan.Speed*.25:0.;
    for(auto& Pot:M.P)
    {
        Pot.Phase.Humidity=RH;
        Pot.Phase.Ventilation=Air+(Pot.Zone>=0?Extract*.86:0.);
    }
    double GasWh=0.;
    for(const auto& Burner:M.U)GasWh-=Burner.Wh;
    M.Advance(Dt,Sim.Rate);
    for(const auto& Burner:M.U)GasWh+=Burner.Wh;
    Owner.MEP.Frame.GasWh=FMath::Max(0.,GasWh);
    if(Dt>0.)
    {
        for(const auto& Burner:M.U)if(Burner.Firing)Owner.MEP.Frame.GasW+=Burner.Watts;
        Owner.MEP.Frame.Load(QSupply::PHob,Owner.MEP.Frame.GasW>0.?11.4:1.7);
    }
    R.Time+=Dt;R.Screen-=Dt;
    const double Breeze=.306+1.741*Air+.119*FMath::Clamp(double(Owner.WindGain),0.,2.);
    for(int K=0;K<QHob::Vessels;++K)
    {
        auto& P=M.P[K];auto& Port=R.Port[K];
        if(P.Phase.StepMl>0. && Owner.Hands && Owner.Hands->Drinks)
        {
            // One measured debit for all thermal substeps. Hand and water
            // simulation have already finished in this game-thread tick.
            if(Owner.Hands->Drinks->ExchangeHeat(R.Article[K],P.Phase.StepMl,Port))
            {
                P.Phase.Removed=Port.Total;
                P.Phase.LostG=Port.Total*QBoil::WaterG;
                P.Phase.Rate=Port.Debit/FMath::Max(1.e-8,Dt*Sim.Rate);
                const auto* Contents=Owner.Hands->Drinks->Cup(R.Article[K]);
                M.Sense(K,P.Zone,Port.Dry,Port.Ml,Port.Cap,Port.Gross,
                        Contents?Contents->Boil.ResidueKg*1000.:0.);
            }
        }
        if((Port.Show && P.Phase.Strength>.001) || R.Haze[K].Visible)
            R.Haze[K].Illuminate(Port.P,Owner.GetActorLocation(),Owner.Daylight,Owner.Elevation,Owner.Lamps,Dt);
        // Hands ran earlier this frame. Publish the same temperature to
        // the pour solver and to the handheld readout before either is seen.
        if(P.Known && Owner.Hands && Owner.Hands->Drinks)
            if(auto* Contents=Owner.Hands->Drinks->Cup(R.Article[K]))
            {
                auto& Bath=Contents->Bath;
                Bath.Stove=true;
                Bath.Heat.Celsius=FMath::Clamp(P.C,0.,100.);
                Bath.Heat.Wall=P.C;
                Bath.Heat.WallJ=(P.Dry-.001*P.TraceG)*(K==0?395.:427.)+QBoil::Cp*P.TraceG;
                Bath.Heat.SoluteJ=QIce::Thermal::SolidHeat(Contents->Drink,Contents->Type);
                // Fresh bulk vapour only. Do not make an unheated hot kettle
                // boil just because a small flux still leaves its surface.
                const double FilmRate=P.Phase.SurfaceW(P.C,P.Ml)/(QBoil::WaterG*QBoil::Latent);
                auto& View=Contents->HeatView;
                View.Excess=P.Phase.Submerged?0.:FMath::Max(0.,P.Phase.Rate-FilmRate);
                View.Firing=!P.Phase.Submerged && P.Zone>=0 && M.U[P.Zone].Load==K && M.U[P.Zone].Firing;
            }
        R.Haze[K].Tick(K,Port,P.Phase,Dt,R.Time,Owner,Breeze,Extract);
    }
    const bool Refresh=R.Screen<=0.;
    if(Refresh)R.Screen=.102;
    int32 Mask=0;
    const double D2=FVector::DistSquared(Owner.GetActorLocation(),QBurner::Knob(1));
    const double Interval=D2<310.*310.?1./31.:D2<798.*798.?1./14.:D2<1570.*1570.?1./4.:2.;
    for(int I=0;I<QHob::Count;++I)
    {
        auto& U=M.U[I];
        auto& A=R.Drive[I];
        A.PressTime=FMath::Max(0.,A.PressTime-Dt);
        const double Wave=FMath::Sin(UE_DOUBLE_PI*A.PressTime/.184);
        const double Preview=(!U.On && U.Preview>0. && !U.Warning())?double(U.Level)*48.:0.;
        const double Target=U.On?double(U.Level)*48.:Preview;
        const double Angle=Target+A.Goal*Wave;
        A.Angle=FMath::FInterpConstantTo(A.Angle,Angle,Dt,674.);
        if(A.Model.IsValid() && (FMath::Abs(A.Angle-A.Previous)>.017 || A.PressTime>0.))
        {
            const FVector Center=QBurner::Knob(I);
            const FQuat Twist(QBurner::Normal,FMath::DegreesToRadians(A.Angle));
            A.Model->SetWorldTransform(FTransform(Twist,Center-Twist.RotateVector(Center)-QBurner::Normal*(.058*Wave)));
            A.Previous=A.PressTime>0.?-1.e8:A.Angle;
        }
        R.Jets[I].Draw(I,U,R.Time,Interval,Owner.Daylight*(.238f+.762f*FMath::SmoothStep(.021f,.69f,Owner.Elevation)),Owner.Site,D2);
        const bool Show=M.Show(I);
        Mask|=((Show?1:0)|(U.On?2:0)|(U.Firing?4:0)|(M.Hot(I)?8:0))<<(I*4);
        auto& D=R.Glass[I];
        auto* Screen=D.Display.Get();
        if(!Screen || (!Refresh && Show==!D.Text.IsEmpty()))continue;
        FString Text;
        if(Show)
        {
            if(U.Warning() && U.Preview>0.)Text=FString::Printf(TEXT("E%d"),int32(U.Message));
            else if(U.Message==QHob::EMessage::Done && U.Preview>0.)Text=TEXT("End");
            else if(U.Preview>0. && !U.Set)Text=FString::Printf(TEXT("L%d"),U.Level);
            else
            {
                const int32 C=U.Preview>0. && U.Set>0?U.Set:FMath::RoundToInt(M.Temperature(I));
                Text=FString::Printf(TEXT("%d\u00b0C"),C);
            }
        }
        if(Text==D.Text)continue;
        D.Text=Text;
        Screen->SetVisibility(!Text.IsEmpty());
        if(!Text.IsEmpty())
        {
            const QGalley::FReadout Dial={0,QBurner::Read(I),QBurner::Along,QBurner::Normal,1.115,3.56,QBurner::Digits[I]};
            QGalley::FGlyphs Mesh(Dial);
            Mesh.Type(Text,99,0);Mesh.Submit(Screen);
        }
    }
    if(Mask!=R.LitMask)
    {
        R.LitMask=Mask;
        Owner.NextLamps=0.f;
        Owner.NextSignal=0.f;
    }
}
void FQilanGalley::ResetRange()
{
    if(!Range || !Range->Installed)return;
    Range->Sim=QHob::FModel{};
    for(auto& Haze:Range->Haze)Haze.Clear();
    Range->Screen=0.;
    for(auto& D:Range->Drive){D.PressTime=D.Goal=D.Angle=0.;D.Previous=-1.e8;}
    TickRange(0.);
}
bool FQilanGalley::ViewRange(const FString& Name)
{
    if(!Range || !Range->Installed)return false;
    const bool Tools=Name==TEXT("CaddySet"),China=Name==TEXT("ChinaSet");
    if(!Tools && !China && Name!=TEXT("HobSet"))return false;
    // Joints still travel through Advance/TryMoveTray and the normal crush tests.
    if(Tools || China)CommandDoor(Range->Drawer[Tools?0:1],true);
    Owner.NextSignal=0.;
    return true;
}
bool FQilanGalley::RangeCommand(const FString& Area,const FString& Op)
{
    if(!Range || !Range->Installed || Area.Len()!=4 || !Area.StartsWith(TEXT("hob")))return false;
    const int I=QBurner::Digit(Area[3]);
    if(I<0)return false;
    if(Op==TEXT("view"))
    {
        Range->Sim.Focus=I;
        for(int K=0;K<Owner.Stations.Num();++K)
            if(Owner.Stations[K].Name==TEXT("HobSet")){Owner.GoTo(K);return true;}
        return false;
    }
    for(int J=0;J<int(UE_ARRAY_COUNT(QBurner::Keys));++J)
    {
        if(Op!=QBurner::Keys[J])continue;
        RangeSensors();
        auto& R=*Range;
        const auto Key=QHob::EKey(J);
        const bool IsValve=Key==QHob::EKey::Gas||Key==QHob::EKey::GasOn||Key==QHob::EKey::GasOff;
        const int32 Here=Owner.Utilities?Owner.Utilities->FuelRoom():0;
        if(IsValve?Here==0:Here!=2)
        {
            Owner.NextSignal=0.f;
            return false;
        }
        const bool Accepted=R.Sim.Key(I,Key);
        if(Accepted && (IsValve || I==1))ManualRange();
        if(IsValve)
            Owner.MEP.Valve(QSupply::VCook,R.Sim.Gas);
        if(Accepted && J<5)
        {
            auto& A=R.Drive[I];
            const double Sign=Key==QHob::EKey::Minus?-1.:Key==QHob::EKey::Plus?1.:0.;
            A.Goal=Sign*(R.Sim.U[I].Set>0?13.:3.2);
            A.PressTime=.184;
        }
        R.Screen=0.;
        TickRange(0.);
        Owner.NextSignal=0.f;
        Owner.NextLamps=0.f;
        // Rejected actions still need a fresh panel response to explain why.
        return true;
    }
    return false;
}
int32 FQilanGalley::SelectRange(const FVector& Eye,const FVector& Dir,double& Distance)const
{
    if(!Range || !Range->Installed || Eye.Z<95. || Eye.Z>392. ||
       FMath::Abs(Eye.X-2965.1)>331. || FMath::Abs(Eye.Y-905.)>331.)return INDEX_NONE;
    int32 Code=INDEX_NONE;
    for(int I=0;I<QHob::Count;++I)
    {
        auto Plane=[&](FVector P,FVector N,double A,double B,int32 Slot)
        {
            const double Dot=-FVector::DotProduct(N,Dir);
            if(Dot<.077)return;
            const double T=FVector::DotProduct(Eye-P,N)/Dot;
            if(T<1. || T>=Distance || T>=280.)return;
            const FVector V=Eye+Dir*T-P;
            const FVector Up=FVector::CrossProduct(QBurner::Along,N);
            const double X=FVector::DotProduct(V,QBurner::Along),Y=FVector::DotProduct(V,Up);
            const double Pad=FMath::Clamp(.0038*T,.094,.523);
            const double Dx=FMath::Abs(X)/(A+Pad),Dy=FMath::Abs(Y)/(B+Pad);
            if(Dx>1. || Dy>1. || (Slot!=4 && Dx*Dx+Dy*Dy>1.))return;
            if(Slot==0 && FMath::Abs(X)>.401)Slot=X<0.?1:2;
            Code=QBurner::First+I*QBurner::Width+Slot;
            Distance=T;
        };
        // The centre pointer is raised 2.8 mm above the diamond-cut
        // shoulder. From a grazing angle a single high tangent plane
        // would shift the -/+ zones off the physical knob by up to 9 mm.
        // Preserve the high-view projection and lower it for the side view.
        const double Obliquity=-FVector::DotProduct(QBurner::Normal,Dir);
        const double Top=1.517+.273*FMath::SmoothStep(.395,.730,Obliquity);
        Plane(QBurner::Knob(I)+QBurner::Normal*Top,QBurner::Normal,1.218,1.218,0);
        Plane(QBurner::Read(I),QBurner::Normal,2.082,1.014,4);
        // Cap metal is clickable only through open air. A physical pot or
        // utensil already intersected by FQilanHands wins the shallower hit.
        const double R=I==1?4.95:I==3?3.39:4.17;
        Plane(QBurner::Burner(I)+FVector(0.,0.,1.061),FVector::UpVector,R,R,3);
    }
    return Code;
}
FString FQilanGalley::RangeAction(int32 Code)const
{
    const int32 Offset=Code-QBurner::First;
    return FString::Printf(TEXT("kitchen:hob%d:%s"),Offset/5,QBurner::Keys[Offset%5]);
}
FString FQilanGalley::RangeHint(int32 Code)const
{
    if(!Range || !Range->Installed)return FString();
    const int32 Index=Code-QBurner::First;
    const int32 I=Index/5,Key=Index%5;
    const auto& M=Range->Sim;
    const auto& Z=M.U[I];
    if(!M.Electric)return TEXT("Kitchen circuit off");
    if(!M.Header)return TEXT("Gas meter valve closed");
    if(!M.Gas)return TEXT("Gas valve closed");
    const TCHAR* Name=QBurner::Names[I];
    const TCHAR* Utensil=Z.Load<0?TEXT("grate"):QBurner::Load[Z.Load];
    if(Key==3)return FString::Printf(TEXT("%s / spark ignition"),Name);
    if(Key==4)return FString::Printf(TEXT("%s / temperature mode / %s"),Name,QBurner::Program[int32(Z.Mode)]);
    if(Key>0 && Z.Set)return FString::Printf(TEXT("%s / %s / %d C"),Name,Key==1?TEXT("cooler"):TEXT("hotter"),Z.Set);
    if(Key>0)return FString::Printf(TEXT("%s / %s / level %d"),Name,Key==1?TEXT("less flame"):TEXT("more flame"),Z.Level);
    return FString::Printf(TEXT("%s / %s / %s %.0f C"),Name,Z.On?TEXT("stop"):TEXT("start"),Utensil,M.Temperature(I));
}
bool FQilanGalley::RangeLit(const FString& Name)const
{
    if(!Range || !Range->Installed || !QBurner::Panel(Name))return false;
    const int I=QBurner::Digit(Name[7]);
    const auto& M=Range->Sim;
    if(Name.StartsWith(TEXT("CookSet")))return M.Show(I);
    return M.Electric && (M.U[I].On || M.Hot(I));
}
FString FQilanGalley::RangeStatus()const
{
    if(!Range || !Range->Installed)return TEXT(",\"gas\":0,\"hobFocus\":-1,\"hob\":[],\"evap\":0,\"vessels\":[]");
    const auto& M=Range->Sim;
    FString Out=FString::Printf(TEXT(",\"gas\":%d,\"hobFocus\":%d,\"hob\":["),int32(M.Gas),M.Focus);
    for(int I=0;I<QHob::Count;++I)
    {
        const auto& Z=M.U[I];
        const auto* Cup=Z.Load<0?nullptr:&M.P[Z.Load];
        if(I)Out.AppendChar(',');
        Out+=FString::Printf(TEXT("{\"on\":%d,\"supply\":%d,\"level\":%d,\"set\":%d,\"c\":%.1f,\"mode\":\"%s\",\"fire\":%d,\"w\":%.0f,\"load\":\"%s\",\"ml\":%.3f,\"hot\":%d,\"note\":\"%s\",\"plate\":%.1f,\"cap\":%.1f,\"kg\":%.3f,\"wh\":%.2f,\"spark\":%d,\"evap\":%.4f,\"rate\":%.5f,\"steam\":%.3f,\"watch\":%d,\"remain\":%.3f}"),
            int32(Z.On),int32(M.Electric),Z.Level,Z.Set,M.Temperature(I),QBurner::Program[int(Z.Mode)],
            int32(Z.Firing),Z.Watts,Cup?QBurner::Load[Z.Load]:TEXT("none"),Cup?Cup->Ml:0.,int32(M.Hot(I)),
            QBurner::Notice[int(Z.Message)],Z.Plate,Cup?Cup->Capacity:0.,Cup?Cup->Kg():0.,Z.Wh,int32(Z.Spark>0.),
            Cup?Cup->Phase.Removed:0.,Cup?Cup->Phase.Rate:0.,
            Cup && Range->Port[Z.Load].Show?Cup->Phase.Strength:0.,int32(Z.Watch),Z.Remain(Sim.Rate));
    }
    Out+=FString::Printf(TEXT("],\"evap\":%.4f,\"vessels\":["),M.P[0].Phase.Removed+M.P[1].Phase.Removed);
    for(int K=0;K<QHob::Vessels;++K)
    {
        const auto& P=M.P[K];const auto& Port=Range->Port[K];
        if(K)Out.AppendChar(',');
        Out+=FString::Printf(TEXT("{\"load\":\"%s\",\"zone\":%d,\"c\":%.2f,\"ml\":%.3f,\"cap\":%.2f,\"kg\":%.5f,\"evap\":%.4f,\"rate\":%.5f,\"steam\":%.3f,\"vent\":\"%s\",\"waterC\":%.2f,\"traceG\":%.5f}"),
            QBurner::Load[K],P.Zone,P.C,P.Ml,P.Capacity,P.Kg(),P.Phase.Removed,P.Phase.Rate,
            Port.Show?P.Phase.Strength:0.,QMistDraw::Vent(P.Phase.Vent),
            P.Ml>QBoil::EmptyMl?FMath::Clamp(P.C,0.,100.):-1.,P.TraceG);
    }
    Out.AppendChar(']');
    return Out;
}
