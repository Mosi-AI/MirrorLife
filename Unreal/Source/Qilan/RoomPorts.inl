// QIO1 is local fixed-format geometry. The protocols and contacts have no
// dependency on a camera, the front end or the frame rate.
#include "PortDrive.h"
namespace QPortSurface {
using QDeskSurface::FReader;

static FProcMeshTangent Basis(const FVector& N){
    const FVector Abs=N.GetAbs();
    const bool X=Abs.X>=Abs.Y&&Abs.X>=Abs.Z;
    const FVector B=X?FVector::RightVector:FVector::ForwardVector;
    const FVector T=(B-N*FVector::DotProduct(B,N)).GetSafeNormal();
    const FVector V=(!X&&Abs.Z>=Abs.Y)?FVector::RightVector:FVector::UpVector;
    return FProcMeshTangent(T,FVector::DotProduct(FVector::CrossProduct(N,T),V)<0.);
}

struct FSample {
    float T=0;
    TArray<FVector> V,N;
};

struct FSection {
    TWeakObjectPtr<UProceduralMeshComponent> Body;
    int32 Slot=0,Connector=0,Kind=0;
    TArray<FSample> Pose;
    TArray<FVector> V,N;
    TArray<FProcMeshTangent> T;
    TArray<FVector2D> UV;
    float Last=0;
    bool Read(FReader& In,int32 Num,int32 K,int32 F,TArray<int32>& Index){
        UV.Reserve(Num);
        for(int32 L=0;L<Num;++L){
            const float UValue=In.Real(512),VValue=In.Real(512);
            UV.Emplace(UValue,VValue);
        }
        Index.Reserve(K);
        for(int32 L=0;L<K;++L){
            const uint32 A=In.Word();
            if(!In.Good || A>=uint32(Num))return false;
            Index.Add(int32(A));
        }
        for(int32 Sample=0;Sample<F;++Sample){
            const float At=In.Real(1);
            if(!In.Good || (Sample==0?At!=0.f:(At<=Pose.Last().T || (Sample==F-1&&At!=1.f))))return false;
            auto& Data=Pose.AddDefaulted_GetRef();
            Data.T=At;
            Data.V.Reserve(Num);Data.N.Reserve(Num);
            for(int32 L=0;L<Num;++L){
                const FVector P=In.Vec(140.f),A=In.Vec(1.01f);
                if(!In.Good || FMath::Abs(A.SizeSquared()-1.)>.006)return false;
                Data.V.Add(P);Data.N.Add(A);
            }
        }
        return In.Good;
    }
    void Seek(const QPortDrive::Rack& Rack){
        const auto& Plug=Rack.j[Connector];
        Seek(float(Kind==2?Plug.Latch():Plug.Travel()));
    }
    void Seek(float At){
        auto* Part=Body.Get();
        if(!Part || At==Last)return;
        Last=At;
        int32 K=1;
        while(K<Pose.Num()-1 && Pose[K].T<At)++K;
        const auto& A=Pose[K-1];
        const auto& B=Pose[K];
        const double F=FMath::Clamp(double((At-A.T)/(B.T-A.T)),0.,1.);
        V.SetNumUninitialized(A.V.Num());
        N.SetNumUninitialized(A.V.Num());
        T.Reset(A.V.Num());
        for(int32 I=0;I<A.V.Num();++I){
            V[I]=FMath::Lerp(A.V[I],B.V[I],F);
            N[I]=FMath::Lerp(A.N[I],B.N[I],F).GetSafeNormal();
            T.Add(Basis(N[I]));
        }
        Part->UpdateMeshSection(Slot,V,N,UV,TArray<FColor>(),T);
    }
};

struct FPlugs {
    QPortDrive::Rack Rack;
    TArray<FSection> Morph;
    TWeakObjectPtr<UProceduralMeshComponent> Shell[3];
    TWeakObjectPtr<UMaterialInstanceDynamic> Green,Amber;
    FVector Origin=FVector::ZeroVector;
    float Travel[3]={};
    uint32 DesiredJack=0,RecentBytes=0;
    float Traffic=0.f;
    int32 PreviousLights=-1;
    bool Ready=false;

    static bool ReadString(FReader& In,FString& Out){
        if(!In.Good || In.At>In.Bytes.Num()-32)return false;
        bool End=false;
        for(int32 I=0;I<32;++I){
            const uint8 C=In.Bytes[In.At++];
            if(!C){End=true;continue;}
            if(End || !(FChar::IsAlnum(TCHAR(C)) || C=='_') || C>127)return false;
            Out.AppendChar(TCHAR(C));
        }
        return End&&!Out.IsEmpty();
    }

    bool Load(AActor* Site,const TMap<FString,UMaterialInterface*>& Original,uint32 StartBits){
        FReader In;
        if(!Site || !In.Open(TEXT("ports.bin")) || In.Word()!=0x314f4951u)return false;
        const uint32 Count=In.Word(),Groups=In.Word();
        Origin=In.Vec(3000.f);
        if(!In.Good || Count!=36 || Groups!=93 || !Origin.Equals(FVector(2434.1,349.7,441.6),.002))return false;
        TArray<UMaterialInterface*> Styles;
        TSet<FString> Names;
        int32 Keep=-1;
        for(uint32 I=0;I<Count;++I){
            FString Name;
            if(!ReadString(In,Name) || Names.Contains(Name))return false;
            Names.Add(Name);
            const uint32 Family=In.Word();
            const FVector Tint=In.Vec(8.f);
            const float Rough=In.Real(1.f),Metal=In.Real(1.f),Normal=In.Real(5.f),Glow=In.Real(12.f);
            if(!In.Good)return false;
            if(Family==0xffffffffu){
                UMaterialInterface* Skin=Original.FindRef(Name);
                if(!Skin){
                    UE_LOG(LogQilanRoom,Error,TEXT("ROOMLINK original material absent %s"),*Name);
                    return false;
                }
                if(Name==TEXT("WorkPane"))Keep=int32(I);
                Styles.Add(Skin);
            }else{
                auto* Skin=QDeskSurface::Paint(Site,Family,Tint,Rough,Metal,Normal,Glow);
                if(!Skin)return false;
                if(Name==TEXT("statusGreen"))Green=Skin;
                if(Name==TEXT("statusAmber"))Amber=Skin;
                Styles.Add(Skin);
            }
        }
        if(!Green.IsValid()||!Amber.IsValid()||Keep<0)return false;
        TMap<uint32,UProceduralMeshComponent*> Objects;
        int32 Vertices=0,Triangles=0,Sections=0,TotalSamples=0,Glass=0;
        for(uint32 I=0;I<Groups;++I){
            const uint32 Port=In.Word(),Kind=In.Word(),Style=In.Word();
            const int32 N=int32(In.Word()),K=int32(In.Word()),F=int32(In.Word());
            if(!In.Good || Kind>7 || Style>=Count || N<3 || N>60000 || K<3 || K>400000 || K%3 ||
               Vertices+N>150000 || Triangles+K/3>200000 || F<1 || F>16 || TotalSamples+F*N>450000 ||
               (Kind<=4?(Port<8 || Port>10):Port!=0) || (F>1)!=(Kind==2 || Kind==3 || Kind==4))return false;
            FSection S;
            S.Connector=int32(Port)-8;S.Kind=int32(Kind);
            TArray<int32> Index;
            if(!S.Read(In,N,K,F,Index))return false;
            Vertices+=N;Triangles+=K/3;TotalSamples+=F*N;
            if(int32(Style)==Keep){
                // The UE import split WorkPane into TowerCase_glass; retain the
                // original translucent sorted section, never stack a duplicate.
                if(Kind!=5 || K!=12)return false;
                ++Glass;
                continue;
            }
            const bool Rigid=Kind==1 || Kind==2;
            const uint32 Group=Rigid?Port:(F>1?Port+16:0);
            auto*& Item=Objects.FindOrAdd(Group);
            if(!Item){
                Item=NewObject<UProceduralMeshComponent>(Site,*FString::Printf(TEXT("Q_PC_IO_%u"),Group));
                if(!Item)return false;
                Site->AddInstanceComponent(Item);
                Item->SetupAttachment(Site->GetRootComponent());
                Item->SetMobility(Group?EComponentMobility::Movable:EComponentMobility::Static);
                Item->SetRelativeLocation(Origin);
                Item->SetGenerateOverlapEvents(false);
                Item->SetCanEverAffectNavigation(false);
                Item->SetCastShadow(true);
                Item->bUseComplexAsSimpleCollision=true;
                Item->SetCollisionEnabled(Rigid?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
                if(Rigid)Shell[S.Connector]=Item;
            }
            S.Body=Item;S.Slot=Item->GetNumSections();
            const auto& A=S.Pose[0];
            S.T.Reserve(N);
            for(const FVector& Normal:A.N)S.T.Add(Basis(Normal));
            Item->CreateMeshSection(S.Slot,A.V,Index,A.N,S.UV,TArray<FColor>(),S.T,Rigid&&Kind==1);
            Item->SetMaterial(S.Slot,Styles[int32(Style)]);
            if(F>1)Morph.Add(MoveTemp(S));
            ++Sections;
        }
        if(!In.Good || In.At!=In.Bytes.Num() || Glass!=1 || Sections!=92 || !Morph.Num() ||
            !Shell[0].IsValid() || !Shell[1].IsValid() || !Shell[2].IsValid())return false;
        for(const auto& Item:Objects)Item.Value->RegisterComponent();
        Rack.Reset(StartBits);
        Ready=true;
        Animate(0.f,false,0);
        UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK ports loaded sections=%d animated=%d vertices=%d triangles=%d"),
               Sections,Morph.Num(),Vertices,Triangles-4);
        return true;
    }

    void Animate(float Dt,bool Network,uint32 Bytes){
        Rack.Tick(double(Dt));
        for(int32 I=0;I<3;++I){
            float T=float(Rack.j[I].Travel());
            if(Travel[I]==T)continue;
            if(auto* Item=Shell[I].Get())Item->SetRelativeLocation(Origin-FVector(3.2*double(T),0.,0.));
            Travel[I]=T;
        }
        for(auto& S:Morph)S.Seek(Rack);
        const bool Link=Network&&Rack.j[2].fit.contact;
        Traffic=Link?(Bytes!=RecentBytes?.125f:FMath::Max(0.f,Traffic-Dt)):0.f;
        RecentBytes=Bytes;
        const int32 Lights=(Link?1:0)|(Traffic>0.f?2:0);
        if(Lights!=PreviousLights){
            if(auto* Lamp=Green.Get())Lamp->SetScalarParameterValue(TEXT("Dimmer"),Link?1.f:0.f);
            if(auto* Lamp=Amber.Get())Lamp->SetScalarParameterValue(TEXT("Dimmer"),Traffic>0.f?1.f:0.f);
            PreviousLights=Lights;
        }
    }

    FString Status(const UCameraComponent* Lens,const FString& View)const{
        if(!Ready)return FString();
        FString Out=FString::Printf(TEXT(",\"ports\":%u,\"portGoal\":%u,\"portBusy\":%d,\"travel\":[%.4f,%.4f,%.4f],\"portHits\":["),
            Rack.Contacts(),Rack.goal,int32(Rack.Busy()),Travel[0],Travel[1],Travel[2]);
        bool First=true;
        if(Lens && (View==TEXT("StudioVideo") || View==TEXT("StudioLAN"))){
            // Normalised image coordinates exclude the viewer's letterbox.
            const double Tan=FMath::Tan(FMath::DegreesToRadians(.5*Lens->FieldOfView));
            const FVector Local[]={FVector(-1.56,19.60,16.80),FVector(-1.56,22.70,16.80),FVector(-1.49,10.20,35.20)};
            for(int32 I=0;I<3;++I){
                if((I==2)!=(View==TEXT("StudioLAN")))continue;
                const FVector Point=Origin+Local[I]-FVector(double(Travel[I])*3.2,0.,0.);
                const FVector P=Lens->GetComponentQuat().UnrotateVector(Point-Lens->GetComponentLocation());
                if(P.X<1. || Tan<.005)continue;
                const double W=P.X*Tan*2.,H=W*QDeskSurface::FrameHeight(Lens);
                const double X=.5+P.Y/W,Y=.5-P.Z/H;
                if(X<0. || X>1. || Y<0. || Y>1.)continue;
                if(!First)Out+=TEXT(",");
                First=false;
                Out+=FString::Printf(TEXT("[%u,%.6f,%.6f,%.6f,%.6f]"),1u<<I,X,Y,
                                     (I==2?.77:.96)/W,(I==2?.63:.66)/H);
            }
        }
        return Out+TEXT("]");
    }
};
}
