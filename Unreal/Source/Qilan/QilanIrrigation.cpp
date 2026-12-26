#include "QilanIrrigation.h"
#include "QilanWater.h"
#include "QilanBasin.h"
#include "QilanPawn.h"
#include "QilanSquall.h"
#include "QilanHandling.h"
#include "Camera/CameraComponent.h"
#include "Engine/Texture2D.h"
#include "Components/PrimitiveComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/Float16Color.h"
#include "ProceduralMeshComponent.h"
#include "Dom/JsonObject.h"
#include "RHI.h"

namespace QIris
{
    static FVector Read(const TSharedPtr<FJsonValue>& V)
    {
        const auto& A=V->AsArray();
        if(A.Num()!=3)return FVector::ZeroVector;
        return FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber());
    }
    static UTexture2D* Sheet(int32 Width,int32 Height,EPixelFormat Format)
    {
        UTexture2D* Image=UTexture2D::CreateTransient(Width,Height,Format);
        if(!Image)return nullptr;
        Image->SRGB=false;
        Image->NeverStream=true;
        Image->Filter=TF_Bilinear;
        Image->AddressX=TA_Clamp;Image->AddressY=TA_Clamp;
        Image->UpdateResource();
        return Image;
    }
    template<class Pixel> static void Upload(UTexture2D* Image,Pixel* Data,int32 X,int32 Y,int32 W,int32 H)
    {
        auto* Area=new FUpdateTextureRegion2D(X,Y,0,0,W,H);
        Image->UpdateTextureRegions(0,1,Area,W*sizeof(Pixel),sizeof(Pixel),reinterpret_cast<uint8*>(Data),
            [](uint8* Bytes,const FUpdateTextureRegion2D* Region)
            {delete[] reinterpret_cast<Pixel*>(Bytes);delete Region;});
    }
    static uint8 Pack(double V){return uint8(255.*QOrchard::Clamp(V)+.5);}
}

void FQilanIrrigation::FMount::Set(UPrimitiveComponent* Item)
{
    Part=Item;Base=Item->GetComponentTransform();
}
void FQilanIrrigation::FMount::Shift(FVector Delta,double Radians)
{
    if(auto* Mesh=Part.Get())
    {
        FTransform T=Base;
        T.AddToTranslation(Delta);
        if(Radians!=0.)T.SetRotation(Base.GetRotation()*FQuat(FVector::UpVector,Radians));
        if(Slot>=0)
        {
            auto* Group=CastChecked<UInstancedStaticMeshComponent>(Mesh);
            FTransform Prior;
            if(Group->GetInstanceTransform(Slot,Prior,true) && !Prior.Equals(T,.000006))
                Group->UpdateInstanceTransform(Slot,T,true,true,true);
        }
        else if(!Mesh->GetComponentTransform().Equals(T,.000006))
            Mesh->SetWorldTransform(T,false,nullptr,ETeleportType::TeleportPhysics);
    }
}

bool FQilanIrrigation::Setup(const TSharedPtr<FJsonObject>& Site)
{
    using namespace QOrchard;
    const TSharedPtr<FJsonObject>* Description=nullptr;
    if(!Site->TryGetObjectField(TEXT("irrigation"),Description))return false;
    const auto& Specs=(*Description)->GetArrayField(TEXT("heads"));
    const auto& Panel=(*Description)->GetArrayField(TEXT("buttons"));
    if(Specs.Num()!=Heads || Panel.Num()!=5)return false;
    std::array<Plan,Heads> Sites{};
    for(int32 I=0;I<Heads;++I)
    {
        const auto& R=Specs[I]->AsArray();if(R.Num()!=5)return false;
        Sites[I]={R[0]->AsNumber(),R[1]->AsNumber(),R[2]->AsNumber(),R[3]->AsNumber(),R[4]->AsNumber()};
    }
    if(!Pump.Setup(Sites))return false;
    Normal=QIris::Read((*Description)->TryGetField(TEXT("normal"))).GetSafeNormal();
    if(Normal.Z<.62)return false;
    int32 Seen=0;
    for(const auto& Item:Panel)
    {
        const auto& R=Item->AsObject();
        const int32 I=R->GetIntegerField(TEXT("id"));
        if(I<0 || I>4 || (Seen&(1<<I)))return false;
        Seen|=1<<I;
        Keys[I].At=QIris::Read(R->TryGetField(TEXT("at")))*100.;
        Keys[I].Pilot=QIris::Read(R->TryGetField(TEXT("pilot")))*100.;
        if(FVector::DistSquared(Keys[I].Pilot,Keys[I].At)>12.)return false;
    }
    WetTile.Reset(QIris::Sheet(W,H,PF_FloatRGBA));
    TreadTile.Reset(QIris::Sheet(QTread::W,QTread::H,PF_B8G8R8A8));
    if(!WetTile.Get() || !TreadTile.Get())return false;
    // B/A retain a world-space offset to the nearest sprinkler, evaluated
    // at every texel centre. Bilinear interpolation recovers the true sleeve
    // centre with sub-mm precision near the head, even on this 10 cm grid.
    Sleeves.SetNumUninitialized(W*H);
    for(int32 Y=0;Y<H;++Y)for(int32 X=0;X<W;++X)
    {
        double Best=1.e7;
        FVector2f Delta=FVector2f::ZeroVector;
        for(const auto& S:Sites)
        {
            const double DX=X0+(X+.5)*Cell-S.X,DY=Y0+(Y+.5)*Cell-S.Y;
            const double D=DX*DX+DY*DY;
            if(D<Best){Best=D;Delta=FVector2f(float(DX),float(DY));}
        }
        // Sentinel outside the fitted disk prevents bilinear interpolation
        // at a bisector between adjacent heads from inventing another hole.
        Sleeves[Y*W+X]=Best<.55*.55?Delta:FVector2f(2.f,2.f);
    }
    Configured=true;
    WaterMap(true);GrassMap(true);
    DetectSupply();return true;
}

void FQilanIrrigation::WaterMap(bool Initial)
{
    using namespace QOrchard;
    auto* Image=WetTile.Get();
    if(!Image || !Image->GetResource())return;
    auto& Field=Pump.Water;
    if(!Initial && !Field.Changed && DrawWet)return;
    auto* Texels=new FFloat16Color[W*H];
    for(int32 I=0;I<W*H;++I)
    {
        const float Holding=1.f-FMath::Exp(-2.1f*Field.Ml[I]);
        Texels[I]=FFloat16Color(FLinearColor(Holding,Field.Ripple[I],Sleeves[I].X,Sleeves[I].Y));
    }
    QIris::Upload(Image,Texels,0,0,W,H);
    LastMap=Pump.Clock;Field.Changed=false;DrawWet=true;
}

void FQilanIrrigation::GrassMap(bool Initial)
{
    auto* Image=TreadTile.Get();
    if(!Image || !Image->GetResource())return;
    const auto Area=(Initial || !DrawSteps)?QTread::Region{0,0,QTread::W,QTread::H}:Lawn.Change;
    if(Area.Empty())return;
    const int32 Width=Area.EndX-Area.X,Height=Area.EndY-Area.Y;
    auto* Texels=new FColor[Width*Height];
    for(int32 J=Area.Y;J<Area.EndY;++J)for(int32 I=Area.X;I<Area.EndX;++I)
    {
        const auto P=Lawn.Read(I,J);
        Texels[(J-Area.Y)*Width+I-Area.X]=FColor(P.R,P.G,P.B,P.A);
    }
    QIris::Upload(Image,Texels,Area.X,Area.Y,Width,Height);
    Lawn.Change={};LastPress=Lawn.Time;DrawSteps=true;
}

FString FQilanIrrigation::Pressure()const
{
    double Wet=0.,Sum=0.;
    for(int I:Lawn.Active)
    {
        const auto& Blade=Lawn.Soil[I];
        Wet=FMath::Max(Wet,double(Blade.Water));
        Sum+=Blade.Fast+Blade.Slow;
    }
    return FString::Printf(TEXT("[%d,%d,%.5f,%d,%.4f,%.3f,%d,%d,%.3f,%.3f,%d]"),Lawn.Steps,
        int32(Lawn.Active.size()),double(Lawn.MaxDepth),int32(DrawSteps),Wet,Sum,Foot.Serial,TextureBelow,Loudness,Damp,int32(LastImpact));
}

void FQilanIrrigation::WinterMap(double Accumulated)
{
    const bool Winter=Owner.Season==3;
    // Keep the 50.8 MiB transient page cache unallocated until first winter.
    if(Winter && !SnowTile.Get())
    {
        SnowTile.Reset(QIris::Sheet(QSnow::W,QSnow::H,PF_B8G8R8A8));
        if(!SnowTile.Get())return;
        Tracks.Dirty=true;Tracks.MapDirty=true;
    }
    auto* Image=SnowTile.Get();
    if(Winter && (!Image || !Image->GetResource()))return;
    if(Winter && Tracks.Dirty)
    {
        Tracks.Flush([Image](int32 X,int32 Y,int32 Width,int32 Height,const auto& Read)
        {
            auto* Texels=new FColor[Width*Height];
            for(int32 J=0;J<Height;++J)for(int32 I=0;I<Width;++I)
            {
                const auto V=Read(I,J);
                Texels[J*Width+I]=FColor(V.R,V.G,V.B,V.A);
            }
            QIris::Upload(Image,Texels,X,Y,Width,Height);
        });
    }
    if(IcePool.IsValid() && (FMath::Abs(LastIceDraw-IcePowder)>.002f ||
        ((IcePowder==0.f || IcePowder==1.f) && LastIceDraw!=IcePowder) || (Winter && PreviousDepth<=0.f)))
    {
        if(Winter && Image)IcePool->SetTextureParameterValue(TEXT("FootField"),Image);
        IcePool->SetScalarParameterValue(TEXT("IceSnow"),IcePowder);
        LastIceDraw=IcePowder;
    }
    // A cleared path keeps some aggregate visible. New powder gradually
    // covers the old stone, at the same rate as it fills individual prints.
    const float Depth=Winter?.65f+.35f*float(QSnow::Ramp((Accumulated-FirstFall)/18.)):0.f;
    if(FMath::Abs(PreviousDepth-Depth)<.004f && (Depth!=1.f || PreviousDepth==1.f))return;
    for(auto& Surface:SnowSurfaces)if(Surface.IsValid())
    {
        if(Winter && PreviousDepth<=0.f)Surface->SetTextureParameterValue(TEXT("FootField"),Image);
        Surface->SetScalarParameterValue(TEXT("QilanWinter"),Depth);
    }
    // The sculpted roof caps and conifer puffs retain their original shape.
    // On new snowfall, lift the aged blue-grey base a little towards fresh snow.
    const float Fresh=FMath::Clamp((Depth-.65f)/.35f,0.f,1.f);
    const FLinearColor Chalk=Winter?FLinearColor(.934f+.086f*Fresh,.953f+.071f*Fresh,
                                                .977f+.036f*Fresh):FLinearColor::White;
    // Reuse the same 31.25 mm shelter that was uploaded before this tick.
    // No separate wind-dependent atlas, GPU readback or per-leaf weather tick.
    UTexture2D* CrownMap=nullptr;
    if(Winter)
    {
        for(const auto& Bed:SnowSurfaces)if(Bed.IsValid())
        {
            auto* Candidate=Cast<UTexture2D>(Bed->K2_GetTextureParameterValue(TEXT("RainRoof")));
            if(!Candidate || Candidate->GetPixelFormat()!=PF_R32_FLOAT ||
               Candidate->GetSizeX()!=2048 || Candidate->GetSizeY()!=2048)continue;
            CrownMap=Candidate;break;
        }
    }
    // Only run when the winter surface field itself changes, never with
    // each wind tick. Summer and a revisit to the same season need no work.
    for(const auto& Skin:Owner.Skins)
    {
        if(Skin.Luminous || !Skin.Item.IsValid())continue;
        if(Skin.Name==TEXT("Snow"))
        {
            Skin.Item->SetVectorParameterValue(TEXT("SeasonTint"),Chalk);
            continue;
        }
        const bool Pine=Skin.Family==TEXT("evergreen");
        if(!Pine && Skin.Family!=TEXT("shrub"))continue;
        // No fallback to the transfer texture when a packaged roof is missing.
        const float Load=CrownMap?(Pine?.37f+.103f*Fresh:.23f+.169f*Fresh):0.f;
        if(CrownMap && (PreviousDepth<=0.f || Skin.Item->K2_GetScalarParameterValue(TEXT("SnowVeil"))<=0.f))
            Skin.Item->SetTextureParameterValue(TEXT("CrownShelter"),CrownMap);
        Skin.Item->SetScalarParameterValue(TEXT("SnowVeil"),Load);
    }
    PreviousDepth=Depth;
}
void FQilanIrrigation::BindIce(UMaterialInstanceDynamic* Material)
{
    IcePool=Material;
    LastIceDraw=-1.f;
}
void FQilanIrrigation::BindWinter(UMaterialInstanceDynamic* Material)
{
    if(!Material || !Configured)return;
    SnowSurfaces.AddUnique(Material);
}
void FQilanIrrigation::Bind(UMaterialInstanceDynamic* Material,bool Snow)
{
    if(!Material || !Configured)return;
    if(Snow){BindWinter(Material);return;}
    Material->SetTextureParameterValue(TEXT("RainField"),WetTile.Get());
    Material->SetTextureParameterValue(TEXT("TreadField"),TreadTile.Get());
    Material->SetScalarParameterValue(TEXT("HasLawnField"),1.f);
}

bool FQilanIrrigation::Attach(const FString& Tag,UPrimitiveComponent* Mesh)
{
    if(!Configured || !Mesh)return false;
    if(Tag==TEXT("stem") || Tag==TEXT("wheel"))
    {
        auto* Group=Cast<UInstancedStaticMeshComponent>(Mesh);
        if(!Group || Group->GetInstanceCount()!=QOrchard::Heads)return false;
        for(int32 Slot=0;Slot<Group->GetInstanceCount();++Slot)
        {
            FTransform T;
            if(!Group->GetInstanceTransform(Slot,T,true))return false;
            int32 Found=INDEX_NONE;
            for(int32 I=0;I<QOrchard::Heads;++I)
            {
                const auto& S=Pump.Beds[I].Spec;
                if(FVector::DistSquared(T.GetLocation(),FVector(S.X,S.Y,QOrchard::Grade)*100.)<.16){Found=I;break;}
            }
            if(Found==INDEX_NONE)return false;
            auto& Part=Tag==TEXT("stem")?Stations[Found].Stem:Stations[Found].Wheel;
            if(Part.Part.IsValid())return false;
            Part.Part=Mesh;Part.Slot=Slot;Part.Base=T;
        }
        return true;
    }
    for(int32 I=0;I<5;++I)
    {
        if(Tag==FString::Printf(TEXT("key%d"),I)){Keys[I].Cap.Set(Mesh);return true;}
        if(Tag==FString::Printf(TEXT("pilot%d"),I))
        {
            Keys[I].Lamp=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
            if(!Keys[I].Lamp.IsValid())Keys[I].Lamp=Mesh->CreateDynamicMaterialInstance(0);
            return Keys[I].Lamp.IsValid();
        }
    }
    return false;
}
void FQilanIrrigation::Installed()
{
    if(!Configured)return;
    int32 Stems=0,Crowns=0,Caps=0,Glass=0;
    for(auto& S:Stations){Stems+=int32(S.Stem.Part.IsValid());Crowns+=int32(S.Wheel.Part.IsValid());}
    for(auto& K:Keys){Caps+=int32(K.Cap.Part.IsValid());Glass+=int32(K.Lamp.IsValid());}
    if(Stems!=QOrchard::Heads || Crowns!=Stems || Caps!=5 || Glass!=5)Configured=false;
    UE_LOG(LogTemp,Display,TEXT("QILAN_IRIS ready=%d risers=%d crowns=%d controls=%d lenses=%d"),
        int32(Configured),Stems,Crowns,Caps,Glass);
}
void FQilanIrrigation::DetectSupply()
{
    Pump.Sense(Owner.MEP.ZoneOn(7),Owner.MEP.Feed(QSupply::FGarden)>.16,Owner.Season,Owner.Weather && Owner.Weather->Interlock());
}
// The pitched switch plane and its flat collision guard overlap in the
// lower row. Only consider the five front-face keys on this exact housing.
bool FQilanIrrigation::OwnGuard(int32 Code,const FVector& Center,const FVector& Half)const
{
    if(!Configured || !IsKey(Code) || !Half.Equals(FVector(5.8,9.6,2.05),.015))return false;
    const FVector Along(Normal.Z,0.,-Normal.X);
    const FVector Plate=Keys[2].At-Along*2.1-Normal*.68;
    return (Plate-Center).Equals(FVector(0.,0.,.9),.025);
}

int32 FQilanIrrigation::Select(const FVector& Eye,const FVector& Aim,double& Distance) const
{
    if(!Configured)return INDEX_NONE;
    const double Fall=FVector::DotProduct(Normal,Aim);
    if(Fall>-.124)return INDEX_NONE;
    for(int32 I=0;I<5;++I)
    {
        const double T=FVector::DotProduct(Normal,Keys[I].At-Eye)/Fall;
        if(T<1. || T>Distance || T>187.)continue;
        if(FVector::DistSquared(Eye+Aim*T,Keys[I].At)>2.09*2.09)continue;
        Distance=T;return I+830;
    }
    return INDEX_NONE;
}
bool FQilanIrrigation::Press(int32 Key)
{
    if(!Configured || !IsKey(Key))return false;
    DetectSupply();
    const int32 I=Key-830;
    Keys[I].Depress=.25;
    Pump.Select(I);
    UE_LOG(LogTemp,Display,TEXT("QILAN_IRIS press=%d zone=%d cycle=%d status=%d"),
        I,Pump.Zone,int32(Pump.Cycle),int32(Pump.Fault));
    return true;
}
bool FQilanIrrigation::Command(const FString& Op)
{
    if(!Configured || Op.Len()!=6 || !Op.StartsWith(TEXT("lawn_")) ||
       Op[5]<'0' || Op[5]>'4')return false;
    return Press(830+int32(Op[5]-'0'));
}
FString FQilanIrrigation::Label(int32 Key) const
{
    static const TCHAR* const Tags[]={TEXT("RainStop"),TEXT("RainVilla"),TEXT("RainMid"),TEXT("RainPond"),TEXT("RainRound")};
    return IsKey(Key)?FString(Tags[Key-830]):FString();
}
FString FQilanIrrigation::Status() const
{
    if(!Configured)return TEXT("null");
    // [section, cycle, fault, seconds, L/min, L, particles, footprints,
    //  landed L, remaining L, highest riser mm, control mask].
    double Top=0.;int32 Mask=0;
    for(const auto& Head:Pump.Beds)Top=FMath::Max(Top,Head.Lift);
    for(int32 I=0;I<5;++I)if(Keys[I].Depress>0.)Mask|=1<<I;
    FString Result=FString::Printf(TEXT("[%d,%d,%d,%.1f,%.2f,%.4f,%d,%d,%.4f,%.4f,%.2f,%d"),
        Pump.Zone,int32(Pump.Cycle),int32(Pump.Fault),Pump.Left,Pump.Throughput,Pump.Water.Issued*.001,
        Pump.Live,Tracks.Steps,Pump.Water.Landed*.001,Pump.Water.Stored()*.001,Top*102.,Mask);
    // Existing 0..11 unchanged. In winter append active texels/pages,
    // last contact XY (m), peak compaction (mm), support and current bed.
    // 19..21: loose contacts, released chips, live chips. Winter only.
    if(Owner.Season==3)Result+=FString::Printf(TEXT(",%d,%d,%.4f,%.4f,%.3f,%d,%d,%d,%d,%d"),
        Tracks.Live,Tracks.Occupied,Tracks.PrintX,Tracks.PrintY,Tracks.PrintZ,int32(Tracks.Last),int32(SnowBelow),
        Loose.Kicks,Loose.Released,Loose.Live);
    // Pawn appends this descriptor after "lawn": . Keep that array
    // unchanged and report non-pedestrian contacts as a separate member.
    Result+=TEXT("]");
    if(Owner.Season==3 && Owner.Hands)Result+=Owner.Hands->FreightStatus();
    if(Owner.Season==3 && Owner.Weather)
    {
        const double Layer=LastSeason==3?FMath::Max(0.,Owner.Weather->SnowMM()-FirstFall):0.;
        Result+=FString::Printf(TEXT(",\"poolSnowMM\":%.3f,\"freshMM\":%.3f,\"fastSnow\":%d"),
            18.f*IcePowder,Layer,int32(Owner.Weather->FastSnow()));
    }
    return Result;
}


// A parcel spans 1/60 second of actual emitted water. Adjacent parcels
// connect near the outlet, break into moving beads farther down the arc
// and never form a chord across the ends of a partial-circle nozzle.
struct FQilanIrrigation::FDrawer
{
    static constexpr int32 Segments=QOrchard::Streams*(QOrchard::Span-1);
    TArray<FVector> P,N;
    TArray<FVector2D> Q;
    TArray<FProcMeshTangent> Tangent;
    TArray<FLinearColor> Tint;
    TArray<int32> Indices;
    FDrawer()
    {
        P.SetNumZeroed(Segments*6);N.Init(FVector::UpVector,Segments*6);
        Q.SetNumZeroed(Segments*6);
        Tangent.Init(FProcMeshTangent(1.,0.,0.),Segments*6);
        Tint.Init(FLinearColor(.049f,.084f,.088f,1.f),Segments*6);
        Indices.Reserve(Segments*12);
        for(int32 I=0;I<Segments*6;I+=6)
            for(int32 K=0;K<2;++K)
            {
                const int32 A=I+K;
                Indices.Append({A,A+1,A+3,A+1,A+4,A+3});
            }
    }
    void Paint(UProceduralMeshComponent* Mesh,const QOrchard::Rotary& Head,int32 Row,
               const FVector& Eye,double Clock)
    {
        using namespace QOrchard;
        int32 J=0;
        const int32 Epoch=int32(std::fmod(Clock*60.+.5,1048576.));
        const auto Local=[&Head](const Packet& A)
        {
            return FVector(A.X-Head.Spec.X,A.Y-Head.Spec.Y,A.Z)*100.;
        };
        for(const auto& Track:Head.Flight)
        {
            for(int32 Age=0;Age<Span-1;++Age)
            {
                const auto& One=Track[(Row+Span-Age)%Span];
                const auto& Two=Track[(Row+Span-1-Age)%Span];
                if(One.Ml<=0. || Two.Ml<=0.)continue;
                const FVector A=Local(One),B=Local(Two),Step=B-A;
                const double D=Step.Size();
                if(D<.011 || D>32.)continue;
                const FVector Mid=(A+B)*.5;
                const FVector Line=Step/D,Back=Eye-Mid;
                FVector Across=FVector::CrossProduct(Line,Back).GetSafeNormal();
                if(Across.IsNearlyZero())continue;
                const FVector Up=FVector::CrossProduct(Across,Line);
                const double Grain=Wrap(double(Epoch-Age)*.6180339887+One.Slot*.4833);
                const double Mist=Clamp((Age-3.-One.Slot*.46)*.064);
                const double Break=Mist*Mist*(3.-2.*Mist);
                // Project a small unresolved bundle at distance. Preserve the fine
                // jet at the outlet and use a thinner coverage on broken beads.
                const double Range=Back.Size();
                const double Far=Clamp((Range-235.)/914.);
                const double Width=Clamp(.066+.047*One.Opacity+.056*Grain*Break+
                    (.000081+.000547*Far)*Range,.07,.953);
                const double Length=1.-Break*(.42+.47*Grain-.126*Far);
                const FVector Last=A+Step*Length;
                const double Fog=Break*(.08+.22*Grain)+Far*(.052+.174*Grain);
                const double Film=One.Opacity*(.41+Grain*.17-.135*Break+.121*Far);
                const FProcMeshTangent Direction(Line,false);
                for(int32 I=0;I<6;++I)
                {
                    const int32 K=I%3-1;
                    const double Rim=Width*(I<3?1.:1.-.43*Break);
                    P[J]=(I<3?A:Last)+Across*(Rim*K)+Up*(K==0?.5*Rim:0.);
                    N[J]=(Up+Across*(1.93*K)).GetSafeNormal();
                    Tangent[J]=Direction;
                    // Reserve U >= 2 for atomised irrigation. A tapered
                    // shoulder avoids opaque ribbons as the bundle widens.
                    // Adjacent segments inherit a moving, packet-stable lobe.
                    const double Shoulder=K==0?1.:.29-.13*Break;
                    const double Seed=Wrap(double(Epoch-Age)*.146606+One.Slot*.32713);
                    const double Bead=FMath::Square(FMath::Max(0.,(Seed-.71)/.29));
                    const double Coverage=Film*Shoulder*(.91+.19*Far+.29*Bead);
                    Q[J]=FVector2D(2.+Clamp(Coverage),Fog+.216*Bead);
                    ++J;
                }
            }
        }
        // Keep a fixed topology. Dormant triangles collapse into the outlet,
        // costing no fragments and requiring no per-frame resource rebuild.
        if(J<P.Num())FMemory::Memzero(P.GetData()+J,(P.Num()-J)*sizeof(FVector));
        if(!Mesh->GetProcMeshSection(0))
            Mesh->CreateMeshSection_LinearColor(0,P,Indices,N,Q,Tint,Tangent,false,false);
        else Mesh->UpdateMeshSection_LinearColor(0,P,N,Q,Tint,Tangent,false);
    }
};

FQilanIrrigation::FQilanIrrigation(AQilanPawn& InOwner):Owner(InOwner){}


void FQilanIrrigation::ShowJets()
{
    const FVector View=Owner.Lens->GetComponentLocation();
    for(int32 I=0;I<QOrchard::Heads;++I)
    {
        auto& Fixture=Stations[I];
        const auto& H=Pump.Beds[I];
        const double Angle=H.Angle*2.*UE_DOUBLE_PI;
        Fixture.Stem.Shift(FVector(0.,0.,H.Lift*10.2));
        Fixture.Wheel.Shift(FVector(0.,0.,H.Lift*10.2),Angle);
        auto* C=Fixture.Jet.Get();
        const FVector Base=FVector(H.Spec.X,H.Spec.Y,QOrchard::Grade)*100.;
        const FVector Eye=View-Base;
        const double D=Eye.Size();
        if(!H.Live || D>5400.)
        {
            if(C && Fixture.Shown)C->SetVisibility(false);
            Fixture.Shown=false;continue;
        }
        const double Rate=D<1040.?60.:D<2100.?30.:20.;
        if(Fixture.Shown && Pump.Clock-Fixture.LastImage<1./Rate-1.e-6)continue;
        if(!C)
        {
            auto* Water=Owner.FlowSurface(false);
            if(!Water)continue;
            C=NewObject<UProceduralMeshComponent>(Owner.Site);
            Owner.Site->AddInstanceComponent(C);
            C->SetMobility(EComponentMobility::Movable);
            C->SetupAttachment(Owner.Site->GetRootComponent());
            C->SetRelativeLocation(Base);
            C->SetGenerateOverlapEvents(false);
            C->SetCanEverAffectNavigation(false);
            C->SetCastShadow(false);
            C->SetVisibleInRayTracing(false);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetAffectDynamicIndirectLighting(false);
            C->SetAffectDistanceFieldLighting(false);
            C->SetMaterial(0,Water);
            C->SetTranslucentSortPriority(1);
            C->RegisterComponent();Fixture.Jet=C;
        }
        if(!Drawer)Drawer=MakeShared<FDrawer>();
        Drawer->Paint(C,H,Pump.Row,Eye,Pump.Clock);
        if(!Fixture.Shown)C->SetVisibility(true);
        Fixture.Shown=true;Fixture.LastImage=Pump.Clock;
    }
}

// Each contact has at most a few real-space ice flecks. One tiny fixed
// section uses the existing soft, depth-tested snow kernel (G = 85).
struct FQilanIrrigation::FChipMesh
{
    TWeakObjectPtr<UProceduralMeshComponent> Device;
    TWeakObjectPtr<UMaterialInstanceDynamic> Snow;
    TArray<FVector> P,N;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> T;
    TArray<int32> Tri;
    TArray<FColor> C;
    float LastLight=-1.f;
    bool Visible=false;
    FChipMesh()
    {
        constexpr int32 Count=QSnow::Spindrift::Limit*4;
        P.Init(FVector::ZeroVector,Count);
        N.Init(FVector::UpVector,Count);
        T.Init(FProcMeshTangent(FVector::ForwardVector,false),Count);
        C.Init(FColor::Transparent,Count);
        Tri.Reserve(Count/4*6);UV.Reserve(Count);
        for(int32 I=0;I<Count;I+=4)
        {
            UV.Emplace(0.,0.);UV.Emplace(1.,0.);UV.Emplace(1.,1.);UV.Emplace(0.,1.);
            Tri.Append({I,I+1,I+2,I,I+2,I+3});
        }
    }
    void Hide()
    {
        if(Visible && Device.IsValid())Device->SetVisibility(false);
        Visible=false;
    }
};

void FQilanIrrigation::ResetWalk()
{
    Tracks.Release();Lawn.Release();Foot.Release();Loose.Reset();
    if(Chips)Chips->Hide();
}

void FQilanIrrigation::ShowChips()
{
    if(!Loose.Live)
    {
        if(Chips)Chips->Hide();
        return;
    }
    if(!Chips)Chips=MakeShared<FChipMesh>();
    auto& D=*Chips;
    auto* C=D.Device.Get();
    const FVector Origin(2000.,2500.,0.);
    if(!C)
    {
        // Already loaded by QilanSquall. A separate MID keeps clear-day kicks
        // independent from the visibility and gain of the storm particle mesh.
        auto* Surface=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Qilan/Materials/MI_RainVeil.MI_RainVeil"));
        if(!Surface)return;
        C=NewObject<UProceduralMeshComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Movable);
        C->SetupAttachment(Owner.Site->GetRootComponent());
        C->SetRelativeLocation(Origin);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetAffectDynamicIndirectLighting(false);
        C->SetAffectDistanceFieldLighting(false);
        C->SetTranslucentSortPriority(-2);
        D.Snow=UMaterialInstanceDynamic::Create(Surface,C);
        C->SetMaterial(0,D.Snow.Get());
        C->SetVisibility(false);
        C->RegisterComponent();D.Device=C;D.LastLight=-1.f;D.Visible=false;
    }
    if(!D.Snow.IsValid())return;
    const float L=.34f+759.f*Owner.Daylight+.062f*FMath::Max(0.f,Owner.SunLux);
    if(FMath::Abs(D.LastLight-L)>.006f*L)
    {
        D.Snow->SetVectorParameterValue(TEXT("Glints"),FLinearColor(.814f*L,.903f*L,L,1.f));
        D.LastLight=L;
    }
    for(int32 I=0;I<QSnow::Spindrift::Limit;++I)
    {
        const auto& G=Loose.Bits[I];const int32 J=4*I;
        if(!G.Aloft())
        {
            for(int32 K=0;K<4;++K){D.P[J+K]=FVector::ZeroVector;D.C[J+K]=FColor::Transparent;}
            continue;
        }
        const auto Shape=G.Shape();
        const FVector At=FVector(G.X,G.Y,G.Z)*100.-Origin;
        const FVector U=FVector(Shape.A,Shape.B,Shape.C)*100.;
        const FVector V=FVector(Shape.D,Shape.E,Shape.F)*100.;
        // Off-axis, tapered corners belong to the flake. No lens-facing basis.
        D.P[J]=At-U-V;D.P[J+1]=At+U-V*.81;
        D.P[J+2]=At+U*.89+V;D.P[J+3]=At-U*.83+V*.91;
        const FColor Tone(QIris::Pack(Shape.Alpha),85,QIris::Pack(G.Seed),255);
        for(int32 K=0;K<4;++K)D.C[J+K]=Tone;
    }
    if(!C->GetNumSections())C->CreateMeshSection(0,D.P,D.Tri,D.N,D.UV,D.C,D.T,false);
    else C->UpdateMeshSection(0,D.P,D.N,D.UV,D.C,D.T);
    if(!D.Visible){C->SetVisibility(true);D.Visible=true;}
}

void FQilanIrrigation::Tick(double Dt)
{
    if(!Configured)return;
    DetectSupply();
    const double PriorMl=Pump.Water.Issued;
    Pump.Advance(Dt,Owner.MEP.Feed(QSupply::FGarden),Owner.WindGain,Owner.Daylight);
    Owner.MEP.Frame.GardenMl+=FMath::Max(0.,Pump.Water.Issued-PriorMl);
    const double Accumulated=Owner.Weather?Owner.Weather->SnowMM():0.;
    if(LastSeason!=Owner.Season)
    {
        if(LastSeason==3){Tracks.Clear();Loose.Clear();}
        if(Owner.Season==3){Lawn.Reset();FirstFall=Accumulated;}
        ResetWalk();LastSeason=Owner.Season;
    }
    const FVector P=Owner.GetActorLocation();
    // Use a separate zero for this surface. Snow that landed in the
    // unsealed pool melted. Pausing, walking indoors and changing camera
    // positions do not alter the balance. A reset of the weather does.
    const bool Sealed=Owner.Season==3 && Owner.Water && Owner.Water->Frozen();
    if(!Sealed)SealedAt=-1.;
    else if(SealedAt<0. || Accumulated<SealedAt)SealedAt=Accumulated;
    IcePowder=Sealed?FMath::Clamp(float((Accumulated-SealedAt)/18.),0.f,1.f):0.f;
    const bool NearGrade=FMath::Abs(Owner.FootZ-100.*QOrchard::Grade)<8.;
    const bool Grounded=Owner.Leap<=.01 && FMath::Abs(Owner.LeapSpeed)<.01;
    const bool Outside=P.X>1300. && P.X<2730. && P.Y>1710. && P.Y<3490.;
    const bool OnFoot=!Owner.bFly && !Owner.bSeated && !Owner.WetLane && !Owner.bInCar && !Owner.bDiving;
    const auto Support=[this,Z=.01*Owner.FootZ](double X,double Y)
    {
        if(!Owner.Weather)return QSnow::Bed::None;
        // Refuse bare ice. Otherwise a dry step could appear later, when
        // snow falls, or be projected onto a second level over the pool.
        if(QLane::Outdoor(X*100.,Y*100.))
        {
            if(IcePowder>.041f && FMath::Abs(Z-.01*QLane::IceZ)<.022)
                return QSnow::Bed::Flagstone;
            return QSnow::Bed::None;
        }
        float SurfaceZ=0.f;
        const int32 Type=Owner.Weather->SurfaceAt(X,Y,SurfaceZ);
        return QSnow::Receiver(X,Y,Z,SurfaceZ,Type);
    };
    SnowBelow=Owner.Season==3 && OnFoot?Support(.01*P.X,.01*P.Y):QSnow::Bed::None;
    const bool Walking=OnFoot && (Owner.Season==3?SnowBelow!=QSnow::Bed::None:Outside && NearGrade);
    const double Facing=Owner.GetActorRotation().Yaw*QOrchard::Deg;
    const int32 Prev=(Owner.Season==3?Tracks.Steps:Lawn.Steps);
    if(Owner.Season==3)
    {
        Tracks.Bury(Accumulated,Dt);
        const bool OnIce=Sealed && SnowBelow==QSnow::Bed::Flagstone && QLane::Outdoor(P.X,P.Y);
        Tracks.Follow(.01*P.X,.01*P.Y,Grounded,Walking,Facing,Support,OnIce?.018*IcePowder:1.);
        const bool Powder=SnowBelow==QSnow::Bed::Powder && Owner.QueuedStation<0 && Owner.Weather;
        const auto Wind=Powder && (Loose.Live || Tracks.Struck)?Owner.Weather->DriftVector():FVector2D::ZeroVector;
        Loose.Tick(Tracks,Dt,.01*P.X,.01*P.Y,Powder,Grounded,Wind.X,Wind.Y,Support);
        ShowChips();
        if(Owner.Hands)Owner.Hands->MarkSnowLoads(Tracks,Dt);
    }
    else
    {
        // Separate sprinkler memory from rainfall. A sheltered strip below the
        // eaves still catches a jet but must not acquire a rain film.
        const float Rain=Owner.Weather?Owner.Weather->Soaked():0.f;
        Lawn.Follow(Dt,.01*P.X,.01*P.Y,Grounded,Walking,Facing,[this,Rain](double X,double Y){
            const int32 I=FMath::Clamp(int32((X-QOrchard::X0)/QOrchard::Cell),0,QOrchard::W-1);
            const int32 J=FMath::Clamp(int32((Y-QOrchard::Y0)/QOrchard::Cell),0,QOrchard::H-1);
            const double Film=(Rain>0.f && Owner.Weather && Owner.Weather->ExposedLawn(X,Y))?Rain:0.;
            return 1.-(1.-Film)*std::exp(-2.1*Pump.Water.Ml[J*QOrchard::W+I]);
        });
    }
    if(!DrawSteps || (!Lawn.Change.Empty() && (Owner.Season==3 || Lawn.Time-LastPress>=1./30.)))GrassMap(false);
    const int32 Marks=(Owner.Season==3?Tracks.Steps:Lawn.Steps)-Prev;
    const bool Allowed=!Owner.bFly && !Owner.bSeated && !Owner.bDiving;
    if(Foot.Advance(Dt,P.X,P.Y,Allowed,Grounded,Owner.WetLane!=0,Walking,Marks))
    {
        const double Side=(Foot.Serial%2==0?1.:-1.)*(Foot.Impact?0.:8.76);
        const FVector Sole(P.X-Foot.DY*Side,P.Y+Foot.DX*Side,Owner.FootZ);
        const FVector Along(Foot.DX,Foot.DY,0.);
        Damp=0.;
        TextureBelow=Owner.Hands?Owner.Hands->Footing(Sole,Along,Damp):-1;
        LastImpact=Foot.Impact;
        Loudness=LastImpact?1.24:FMath::Clamp(.59+Foot.Velocity*.00133,.61,1.121);
        if(Owner.WetLane!=0){TextureBelow=8;Damp=1.;}
        else
        {
            if(Owner.Weather)Damp=FMath::Max(Damp,double(Owner.Weather->WetAt(Sole)));
            if(Walking && Marks>0 && (Owner.Season==3 || TextureBelow==5 || TextureBelow<0))
            {
                TextureBelow=Owner.Season==3?9:10;
                const int32 I=FMath::Clamp(int32((Sole.X*.01-QOrchard::X0)/QOrchard::Cell),0,QOrchard::W-1);
                const int32 J=FMath::Clamp(int32((Sole.Y*.01-QOrchard::Y0)/QOrchard::Cell),0,QOrchard::H-1);
                if(Owner.Season!=3)Damp=FMath::Max(Damp,1.-std::exp(-2.1*Pump.Water.Ml[J*QOrchard::W+I]));
            }
            if(Owner.bInCar)TextureBelow=0;
        }
        Owner.NextSignal=0.f;
    }
    WinterMap(Accumulated);
    if(!DrawWet || Pump.Clock-LastMap>=.06665)WaterMap(false);
    ShowJets();
    for(int32 I=0;I<5;++I)
    {
        auto& K=Keys[I];
        K.Depress=FMath::Max(0.,K.Depress-Dt);
        K.Cap.Shift(-Normal*(.128*QOrchard::Clamp(K.Depress/.128)));
        const bool On=I==0?Pump.Zone==0:I==4?Pump.Cycle:Pump.Zone==I;
        int32 Level=On?1:0;
        if(Pump.Fault!=QOrchard::Lockout::Ready)
            Level=I==0 && Pump.Fault!=QOrchard::Lockout::Breaker?2:0;
        if(Level!=K.Was)
        {
            if(auto* M=K.Lamp.Get())M->SetVectorParameterValue(TEXT("IrisSignal"),
                Level==2?FLinearColor(3.72f,.84f,.09f):Level==1?FLinearColor(.12f,2.81f,.93f):FLinearColor::Black);
            K.Was=Level;
        }
    }
}

