// The actual computer and the two Android devices stay outside the scene.
// Only the presentation, mechanical travel and contacts live here.
#include "SalonDrive.h"
namespace QSalonSurface {
using QPortSurface::FSection;
using QPortSurface::FReader;

struct FDock {
    QSalonDrive::Rack Rack;
    TArray<FSection> Morph;
    TWeakObjectPtr<UProceduralMeshComponent> Shell[6];
    TWeakObjectPtr<UMaterialInstanceDynamic> Leds[2][2];
    TWeakObjectPtr<UMaterialInstanceDynamic> Diffuser;
    float PreviousHood=-1.f;
    float Hood() const{
        return FMath::SmoothStep(.11f,.46f,float(Rack.Door()));
    }
    uint32 Installed=0,PreviousOutputs=0;
    FVector Origin=FVector::ZeroVector;
    float Travel[6]={};
    int32 PreviousLights=-1;
    bool Ready=false;

    static bool Cabinet(const FString& View){
        return View==TEXT("SalonDock") || View==TEXT("SalonTV") || View==TEXT("SalonBox");
    }
    static bool VisiblePort(const FString& View,uint32 Bit){
        return View==TEXT("SalonDock") || View==(Bit<16u?TEXT("SalonTV"):TEXT("SalonBox"));
    }
    bool Load(AActor* Site,uint32 Devices){
        FReader In;
        if(!Site || !In.Open(TEXT("salon.bin")) || In.Word()!=0x314f4951u)return false;
        const uint32 Count=In.Word(),Groups=In.Word();
        Origin=In.Vec(3000.f);
        if(!In.Good || Count!=29 || Groups!=154 || !Origin.Equals(FVector(1774.2,878.8,46.),.002))return false;
        TArray<UMaterialInterface*> Styles;
        TMap<int32,int32> Emitters;
        TSet<FString> Names;
        for(uint32 I=0;I<Count;++I){
            FString Name;
            if(!QPortSurface::FPlugs::ReadString(In,Name) || Names.Contains(Name))return false;
            Names.Add(Name);
            const uint32 Family=In.Word();
            const FVector Tint=In.Vec(1.f);
            const float Rough=In.Real(1.f),Metal=In.Real(1.f),Normal=In.Real(5.f),Glow=In.Real(12.f);
            if(!In.Good)return false;
            auto* Skin=QDeskSurface::Paint(Site,Family,Tint,Rough,Metal,Normal,Glow);
            if(!Skin)return false;
            if(Name==TEXT("hoodDiffuser")){
                if(Family!=4 || Diffuser.IsValid())return false;
                Diffuser=Skin;
            }else if(Name==TEXT("statusGreen") || Name==TEXT("statusAmber")){
                const int32 Color=Name==TEXT("statusAmber")?1:0;
                Emitters.Add(int32(I),Color);
                Leds[0][Color]=Skin;
                Leds[1][Color]=QDeskSurface::Paint(Site,Family,Tint,Rough,Metal,Normal,Glow);
                if(!Leds[1][Color].IsValid())return false;
            }
            Styles.Add(Skin);
        }
        if(Emitters.Num()!=2 || !Diffuser.IsValid())return false;
        bool FixedHood=false;
        TMap<uint32,UProceduralMeshComponent*> Objects;
        int32 Vertices=0,Triangles=0,TotalSamples=0,LampBits=0;
        constexpr int32 FrameCounts[]={1,1,5,9,11,0,0,1,21};
        for(uint32 I=0;I<Groups;++I){
            const uint32 Port=In.Word(),Kind=In.Word(),Style=In.Word();
            const int32 N=int32(In.Word()),K=int32(In.Word()),F=int32(In.Word());
            if(!In.Good || Kind>=UE_ARRAY_COUNT(FrameCounts) || F<1 || F!=FrameCounts[Kind] ||
               (Kind>=7?Port!=255:Port>5) || Style>=Count || N<3 || N>4000 || K<3 || K>30000 || K%3 ||
               Vertices+N>67694 || Triangles+K/3>132484 || TotalSamples+F*N>168382)return false;
            const bool Network=Port==3||Port==5;
            if((Kind==2||Kind==4)&&!Network)return false;
            FSection S;
            S.Connector=int32(Port);S.Kind=int32(Kind);
            TArray<int32> Index;
            if(!S.Read(In,N,K,F,Index))return false;
            Vertices+=N;Triangles+=K/3;TotalSamples+=F*N;
            const bool Rigid=Kind==1||Kind==2;
            const uint32 Group=Rigid?(1+Port):Kind==8?31:(F>1?16+Port:0);
            auto*& Item=Objects.FindOrAdd(Group);
            if(!Item){
                Item=NewObject<UProceduralMeshComponent>(Site,*FString::Printf(TEXT("Q_Salon_IO_%u"),Group));
                if(!Item)return false;
                Site->AddInstanceComponent(Item);
                Item->SetupAttachment(Site->GetRootComponent());
                Item->SetMobility(Group?EComponentMobility::Movable:EComponentMobility::Static);
                Item->SetRelativeLocation(Origin);
                Item->SetGenerateOverlapEvents(false);
                Item->SetCanEverAffectNavigation(false);
                Item->SetCastShadow(true);
                Item->bUseComplexAsSimpleCollision=true;
                Item->SetCollisionEnabled(F>1&&!Rigid?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);
                if(Rigid)Shell[Port]=Item;
            }
            S.Body=Item;S.Slot=Item->GetNumSections();
            const auto& A=S.Pose[0];
            S.T.Reserve(N);
            for(const FVector& Normal:A.N)S.T.Add(QPortSurface::Basis(Normal));
            Item->CreateMeshSection(S.Slot,A.V,Index,A.N,S.UV,TArray<FColor>(),S.T,Kind==1||Kind==7);
            UMaterialInterface* Skin=Styles[int32(Style)];
            if(Skin==Diffuser.Get()){
                if(Port!=255 || Kind!=7 || F!=1 || FixedHood)return false;
                FixedHood=true;
            }else if(const int32* Color=Emitters.Find(int32(Style))){
                if(!Network||Kind!=0)return false;
                const int32 Unit=Port==5?1:0;
                Skin=Leds[Unit][*Color].Get();
                LampBits|=1<<(Unit*2+*Color);
            }
            Item->SetMaterial(S.Slot,Skin);
            if(F>1)Morph.Add(MoveTemp(S));
        }
        if(!FixedHood || !In.Good || In.At!=In.Bytes.Num() || Vertices!=67694 || Triangles!=132484 ||
           TotalSamples!=168382 || Morph.Num()!=26 || LampBits!=15)return false;
        for(const auto& Item:Shell)if(!Item.IsValid())return false;
        for(const auto& Item:Objects)Item.Value->RegisterComponent();
        Installed=Devices&QSalonDrive::Affected;
        Rack.Reset(QSalonDrive::Full);
        PreviousOutputs=Rack.Outputs();
        Ready=true;
        Animate(0.f,0,0,false);
        UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK cabinet loaded sections=%u animated=%d vertices=%d triangles=%d devices=%u"),
               Groups,Morph.Num(),Vertices,Triangles,Installed);
        return true;
    }

    void Animate(float Dt,uint32 Carrier,uint32 Reachable,bool Powered){
        Rack.Tick(double(Dt));
        for(int32 I=0;I<6;++I){
            const float T=float(Rack.j[I].Travel());
            if(Travel[I]==T)continue;
            if(auto* Item=Shell[I].Get())Item->SetRelativeLocation(Origin+FVector(0.,3.2*double(T),0.));
            Travel[I]=T;
        }
        for(auto& S:Morph){
            if(S.Kind==8)S.Seek(float(Rack.Door()));
            else S.Seek(S.Kind==2?float(Rack.j[S.Connector].Latch()):Travel[S.Connector]);
        }
        // Independent reed switch under the hood. A closed lid turns the
        // lamp off even if a network indicator is lit.
        const float Level=Powered?Hood():0.f;
        if(FMath::Abs(PreviousHood-Level)>.0001f){
            if(auto* Lamp=Diffuser.Get())Lamp->SetScalarParameterValue(TEXT("Dimmer"),Level*5.8f);
            PreviousHood=Level;
        }
        // Separate the two NICs. Green denotes carrier and amber a verified route.
        const uint32 Link=Powered?(Carrier&Rack.Outputs()&3u):0u;
        const int32 Lights=int32(Link|((Reachable&Link)<<2));
        if(Lights==PreviousLights)return;
        for(int32 Unit=0;Unit<2;++Unit)
            for(int32 Color=0;Color<2;++Color)
                if(auto* Lamp=Leds[Unit][Color].Get())
                    Lamp->SetScalarParameterValue(TEXT("Dimmer"),(Lights&(1<<(Unit+Color*2)))?1.f:0.f);
        PreviousLights=Lights;
    }

    FString Status(const UCameraComponent* Lens,const FString& View)const{
        if(!Ready||!Installed)return FString();
        FString Out=FString::Printf(TEXT(",\"salonPorts\":%u,\"salonGoal\":%u,\"salonBusy\":%d,\"salonDoor\":%.5f,\"salonOpen\":%d,\"salonTravel\":[%.4f,%.4f,%.4f,%.4f,%.4f,%.4f],\"salonHits\":["),
            Rack.Contacts(),Rack.goal,int32(Rack.Busy()),Rack.Door(),int32(Rack.open),
            Travel[0],Travel[1],Travel[2],Travel[3],Travel[4],Travel[5]);
        if(!Lens || !Cabinet(View) || !Rack.Accessible())return Out+TEXT("]");
        const double Tan=FMath::Tan(FMath::DegreesToRadians(.5*Lens->FieldOfView));
        constexpr double Xs[]={-2.9,-7.4,-11.9,-16.4,7.5,15.4};
        bool First=true;
        for(int32 I=0;I<6;++I){
            const uint32 Bit=1u<<I;
            if(!(Installed&Bit) || !VisiblePort(View,Bit))continue;
            const bool Network=I==3||I==5;
            const FVector Point=Origin+FVector(Xs[I],(Network?1.24:.94)+3.2*double(Travel[I]),11.);
            const FVector P=Lens->GetComponentQuat().UnrotateVector(Point-Lens->GetComponentLocation());
            if(P.X<1. || Tan<.005)continue;
            const double W=2.*P.X*Tan,H=W*QDeskSurface::FrameHeight(Lens);
            const double X=.5+P.Y/W,Y=.5-P.Z/H;
            if(X<0. || X>1. || Y<0. || Y>1.)continue;
            if(!First)Out+=TEXT(",");
            First=false;
            Out+=FString::Printf(TEXT("[%u,%.6f,%.6f,%.6f,%.6f]"),Bit,X,Y,
                                 (Network?.76:.97)/W,(Network?.65:.62)/H);
        }
        return Out+TEXT("]");
    }
};
}
