#include "QilanGrill.h"
#include "QilanBrowning.h"
#include "QilanHandling.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Base64.h"
#include "RHI.h"
#include "UObject/StrongObjectPtr.h"

namespace QGrill
{
    static QBrowning::Point Point(const FVector& V){return {V.X,V.Y,V.Z};}
    constexpr int32 Count=5;
    static constexpr int32 Bytes=QBrowning::Width*QBrowning::Height*4;
    struct FSeat
    {
        int32 Body=INDEX_NONE;
        FTransform Previous=FTransform::Identity;
        QBrowning::Portion Portion;
        bool Projected=false;
    };
}
#include "QilanGrillMist.inl"
struct FQilanGrill::FTable
{
    QGrillMist::FSheet Wisps;
    QGrill::FSeat Seats[QGrill::Count];
    TStrongObjectPtr<UTexture2D> Image;
    double Period=0.;
    bool Changed=true;
};
FQilanGrill::FQilanGrill(FQilanHands& Source):Hands(Source),Table(MakeShared<FTable>()){}
int32 FQilanGrill::Find(int32 Body)const
{
    if(Body!=INDEX_NONE)
        for(int32 Slot=0;Slot<QGrill::Count;++Slot)
            if(Table->Seats[Slot].Body==Body)return Slot;
    return INDEX_NONE;
}
void FQilanGrill::Setup(const TSharedPtr<FJsonObject>& World)
{
    int32 Installed=0;
    for(const auto& Row:World->GetArrayField(TEXT("meshes")))
    {
        const auto& Mesh=Row->AsObject();
        if(!Mesh.IsValid() || !Mesh->HasField(TEXT("sear")))continue;
        const auto& Spec=Mesh->GetArrayField(TEXT("sear"));
        if(Spec.Num()!=4)continue;
        const int32 Slot=int32(Spec[0]->AsNumber());
        const FString Key=Mesh->GetStringField(TEXT("name"));
        const int32 Body=Hands.Items.IndexOfByPredicate([&](const auto& Item){return Item.ID==Key;});
        if(Slot<0 || Slot>=QGrill::Count || !Hands.Items.IsValidIndex(Body))continue;
        auto& Seat=Table->Seats[Slot];
        if(Seat.Body>=0 || Find(Body)>=0)continue;
        auto& V=Hands.Items[Body];
        TArray<uint8> Profile;
        if(!FBase64::Decode(Spec[3]->AsString(),Profile) ||
           !Seat.Portion.Setup(Slot,int32(Spec[1]->AsNumber()),int32(Spec[2]->AsNumber()),
                QGrill::Point(V.Half),Profile.GetData(),Profile.Num()))
        {
            UE_LOG(LogTemp,Error,TEXT("QILAN_GRILL bad portion %s"),*Key);
            continue;
        }
        Seat.Body=Body;
        ++Installed;
    }
    if(!Installed)return;
    if(!IsRunningDedicatedServer() && FApp::CanEverRender())
    {
        UTexture2D* Tex=UTexture2D::CreateTransient(QBrowning::Width,QBrowning::Height,PF_B8G8R8A8);
        if(Tex)
        {
            Table->Image.Reset(Tex);
            Tex->SRGB=false;Tex->NeverStream=true;Tex->Filter=TF_Bilinear;
            Tex->AddressX=TA_Clamp;Tex->AddressY=TA_Clamp;
            Tex->UpdateResource();
            int32 Bound=0;
            for(auto& Seat:Table->Seats)
            {
                if(Seat.Body<0)continue;
                const auto& P=Seat.Portion;
                const TArray<float> Tile={float(P.Slot+1),float(P.Half.X),float(P.Half.Y),float(P.Half.Z),
                       float(P.Left),float(P.Top),float(P.Nx),float(P.Ny)};
                auto& V=Hands.Items[Seat.Body];
                for(const auto& Ref:V.Coatings)if(auto* C=Ref.Get())
                {
                    const int32 At=C->GetMaterialIndex(TEXT("SearHarvest"));
                    if(At<0)continue;
                    // Keep the transfer MID shared. The atlas addresses are
                    // per primitive, and slots 0..8 remain available for water.
                    auto* Skin=Cast<UMaterialInstanceDynamic>(C->GetMaterial(At));
                    if(!Skin)Skin=C->CreateDynamicMaterialInstance(At);
                    if(!Skin)continue;
                    Skin->SetTextureParameterValue(TEXT("GrillCrossSection"),Tex);
                    C->SetCustomPrimitiveDataFloatArray(9,Tile);
                    ++Bound;
                }
            }
            if(Bound!=Installed)UE_LOG(LogTemp,Warning,TEXT("QILAN_GRILL field bindings %d/%d"),Bound,Installed);
        }
    }
    Sample();
    Paint();
    UE_LOG(LogTemp,Display,TEXT("QILAN_GRILL %d portions, dual faces %dx%d"),Installed,QBrowning::Width,QBrowning::Height);
}
void FQilanGrill::Reset()
{
    Release();
    for(auto& Seat:Table->Seats)if(Seat.Body>=0)
    {
        Seat.Portion.Reset();Seat.Projected=false;
    }
    Table->Wisps.Clear();
    Table->Period=0.;
    Table->Changed=true;
    Sample();
    Paint();
}
void FQilanGrill::Sample()
{
    // Positions come from the physics shapes, never from grip destinations.
    // A blocked turn cannot begin heating the other face early.
    for(auto& Seat:Table->Seats)if(Seat.Body>=0)
    {
        auto* C=Hands.Items[Seat.Body].Shape.Get();
        if(!C)continue;
        const FTransform T=C->GetComponentTransform();
        if(Seat.Projected &&
           FVector::DistSquared(T.GetLocation(),Seat.Previous.GetLocation())<.000036 &&
           T.GetRotation().AngularDistance(Seat.Previous.GetRotation())<.00025)continue;
        Seat.Projected=true;
        Seat.Previous=T;
        const auto R=T.GetRotation();
        Seat.Portion.Project({QGrill::Point(T.GetLocation()),QGrill::Point(R.GetAxisX()),
            QGrill::Point(R.GetAxisY()),QGrill::Point(R.GetAxisZ())});
    }
}
void FQilanGrill::Cook(double Step,double& PlateC,double& GrateC,double Cover)
{
    QBrowning::Balance Delta;
    const double Source[]={PlateC,GrateC};
    Table->Wisps.Cover=Cover;
    for(auto& Seat:Table->Seats)if(Seat.Body>=0)
    {
        const double Before=Delta.Vapour;
        Seat.Portion.Step(Step,Source,Cover,Delta);
        Table->Wisps.Haze[Seat.Portion.Slot].Accumulate(Step,Delta.Vapour-Before);
    }
    // The same 3410 J/K thermal masses as QKitchen::HeatStep. Residual
    // heat can still transfer when circuit 7 is interrupted. No new power.
    PlateC-=Delta.From[0]/3410.;
    GrateC-=Delta.From[1]/3410.;
    if(FMath::Abs(Delta.From[0])+FMath::Abs(Delta.From[1])+FMath::Abs(Delta.Air)+Delta.Vapour>.0001)
        Table->Changed=true;
}
void FQilanGrill::Paint()
{
    UTexture2D* Tex=Table->Image.Get();
    if(!Tex){Table->Changed=false;return;}
    if(!Tex->GetResource()){Table->Changed=true;return;}
    // Rendering owns the memory after UpdateTextureRegions returns.
    auto* Bytes=new uint8[QGrill::Bytes]();
    for(auto& S:Table->Seats)if(S.Body>=0)S.Portion.Render(Bytes);
    auto* Region=new FUpdateTextureRegion2D(0,0,0,0,QBrowning::Width,QBrowning::Height);
    Tex->UpdateTextureRegions(0,1,Region,QBrowning::Width*4,4,Bytes,
        [](uint8* Data,const FUpdateTextureRegion2D* Area){delete[] Data;delete Area;});
    Table->Changed=false;
}
void FQilanGrill::Present(double Dt,AActor* Site,const AActor& Eye,double Breeze)
{
    Table->Wisps.Tick(Dt,Site,Eye,Breeze,Table->Seats);
    Table->Period-=Dt;
    if(Table->Period>0. || !Table->Changed)return;
    Table->Period=.168;
    for(auto& Seat:Table->Seats)if(Seat.Body>=0)Seat.Portion.Measure();
    Paint();
}
void FQilanGrill::Grab(int32 Index,const FVector& RawTarget,double Reach)
{
    Release();
    if(Find(Index)<0)return;
    const auto& V=Hands.Items[Index];
    auto* C=V.Shape.Get();
    if(!C)return;
    Carried=Index;
    const FVector P=C->GetComponentLocation();
    const bool AtCooker=P.X>1465.5 && P.X<1538.6 && P.Y>468.4 && P.Y<520.2 &&
                        P.Z>=837. && P.Z<846. && FMath::Abs(C->GetUpVector().Z)>.82;
    WristMotion.Grab(P.X,P.Y,P.Z,V.Half.X,V.Half.Z,Reach,RawTarget.X,RawTarget.Y,RawTarget.Z,AtCooker);
}
void FQilanGrill::Release()
{
    Carried=INDEX_NONE;
    WristMotion={};
}
bool FQilanGrill::Flip()
{
    if(Carried<0 || Carried!=Hands.Holding)return false;
    WristMotion.Start();
    return true;
}
bool FQilanGrill::Turning()const
{
    return Carried>=0 && Carried==Hands.Holding && WristMotion.Busy();
}
void FQilanGrill::Guide(FVector& Grip,FRotator& Wrist,double Dt)
{
    if(Carried<0 || Carried!=Hands.Holding)return;
    auto* C=Hands.Items[Carried].Shape.Get();
    if(!C)return;
    const FQuat Base=Wrist.Quaternion();
    const auto At=[&](double A){return (Base*FQuat(FVector::RightVector,A)).GetNormalized();};
    const double Lag=At(WristMotion.Angle).AngularDistance(C->GetComponentQuat());
    WristMotion.Aim(Dt,C->GetComponentLocation().Z,Lag,Grip.X,Grip.Y,Grip.Z);
    Wrist=At(WristMotion.Angle).Rotator();
}
FString FQilanGrill::One(int32 Slot)const
{
    const auto& Seat=Table->Seats[Slot];
    const auto& P=Seat.Portion;
    const auto& R=P.Value;
    const bool Held=Carried==Seat.Body && Hands.Holding==Seat.Body;
    return FString::Printf(TEXT("[%d,%d,%.2f,%.2f,%.2f,%.4f,%.4f,%.4f,%d,%d,%d,%d]"),
        int32(P.Vegetable),P.Zone,R.Core,R.Face[0],R.Face[1],R.Cook,R.Colour[0],R.Colour[1],P.Down,
        int32(Held && !WristMotion.Busy()),int32(Held && WristMotion.Busy()),int32(Held && WristMotion.Blocked()));
}
FString FQilanGrill::Status()const
{
    FString Data;
    for(int32 i=0;i<QGrill::Count;++i)
    {
        const int32 Body=Table->Seats[i].Body;
        if(Body<0)continue;
        if(Data.IsEmpty())Data=TEXT(",\"grill\":{");else Data.AppendChar(',');
        Data+=FString::Printf(TEXT("\"%s\":"),*Hands.Items[Body].ID)+One(i);
    }
    if(!Data.IsEmpty())Data.AppendChar('}');
    return Data;
}
FString FQilanGrill::HandStatus(int32 Index)const
{
    const int32 Slot=Find(Index);
    return Slot<0?FString():FString(TEXT(",\"grill\":"))+One(Slot);
}
FString FQilanGrill::Hint(int32 Index)const
{
    if(Find(Index)<0)return {};
    if(Carried!=Index)return TEXT("Hold to lift from grill");
    if(WristMotion.Blocked())return TEXT("Turn obstructed   /   Move clear of the cover or other food");
    if(WristMotion.Busy())return TEXT("Turning   /   Keep holding until lowered");
    return TEXT("L   Turn over     Scroll   Reach     Release   Set down");
}
