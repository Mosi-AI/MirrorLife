#include "QilanDew.h"
#include "QilanMirrorDew.h"
#include "QilanPawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"

struct FQilanDew::FState
{
    QDew::Set Model;
    TWeakObjectPtr<UTexture2D> Field;
    int32 Held=-1,Hover=-1;
    double X=0.,Y=0.,FromX=0.,FromY=0.;
    double Refresh=0.;
    bool Dirty=true,Active=false;
    bool LastLine[QDew::PanCount]{},LastOn[QDew::PanCount]{};
};

FQilanDew::FQilanDew(AQilanPawn& InOwner):State(MakeShared<FState>()),Owner(InOwner)
{
    State->Model.Reset();
}
bool FQilanDew::Line(int32 Room)const
{
    constexpr int32 Supply[]={3,4,2,0,9};
    return Room>=0 && Room<QDew::Rooms && Owner.MEP.ZoneOn(Supply[Room]);
}
bool FQilanDew::Bind(UMaterialInstanceDynamic* Material)
{
    if(!Material)return false;
    auto* Surface=UTexture2D::CreateTransient(QDew::Width*3,QDew::Height*2,PF_B8G8R8A8);
    if(!Surface)return false;
    Surface->NeverStream=true;Surface->SRGB=false;
    Surface->AddressX=TA_Clamp;Surface->AddressY=TA_Clamp;
    Surface->Filter=TF_Bilinear;
    Surface->UpdateResource();
    State->Field=Surface;
    Material->SetTextureParameterValue(TEXT("Condensate"),Surface);
    Paint(true);
    Material->SetScalarParameterValue(TEXT("CondensateLive"),1.f);
    UE_LOG(LogTemp,Display,TEXT("QILAN_DEW 6 faces, 5 shower supplies"));
    return true;
}
void FQilanDew::Reset()
{
    State->Model.Reset();State->Dirty=true;State->Hover=-1;
    Release();
    Paint(true);
}
int32 FQilanDew::Select(const FVector& Eye,const FVector& Ray,double& Reach)
{
    auto& A=*State;
    A.Hover=-1;
    if(!A.Field.IsValid())return -1;
    for(int32 I=0;I<QDew::PanCount;++I)
    {
        const auto& P=A.Model.Panels[I];
        const auto& S=P.Data();
        const double Denom=(S.Axis?Ray.Y:Ray.X)*S.Sign;
        if(Denom>-.133)continue;
        const double Distance=-S.Front(Eye.X*.01,Eye.Y*.01)*100./Denom;
        if(Distance<2. || Distance>=Reach || Distance>229.)continue;
        const FVector Hit=(Eye+Ray*Distance)*.01;
        const double X=S.U(Hit.X,Hit.Y),Y=Hit.Z-S.Bottom;
        if(!S.Inside(X,Y,.0022))continue;
        const bool Touch=A.Held<0 && S.Key2(X,Y)<.032*.032;
        if(!Touch && (Distance>186. || (P.Wet<.002 && A.Held!=I)))continue;
        Reach=Distance;
        A.X=X;A.Y=Y;A.Hover=1060+I+(Touch?0:QDew::PanCount);
    }
    return A.Hover;
}
void FQilanDew::Press(int32 Code)
{
    if(!Key(Code)||!State->Field.IsValid())return;
    auto& A=*State;
    const int32 I=(Code-1060)%QDew::PanCount;
    auto& P=A.Model.Panels[I];
    if(Code<1066)
    {
        Release();
        P.Toggle(Line(P.Data().Zone));A.Dirty=true;
    }
    else if(A.Hover==Code)
    {
        A.Held=I;A.FromX=A.X;A.FromY=A.Y;
        A.Dirty=true;
        P.Stroke(A.X,A.Y,A.X,A.Y,A.Model.Baths[P.Data().Zone]);
    }
    Owner.NextSignal=0.f;
}
void FQilanDew::Continue(int32 Code)
{
    auto& A=*State;
    if(A.Held<0)return;
    // Only follow an unobstructed pointer on the same reflective pane.
    // A shelf, moving tap, power button or camera cut breaks continuity.
    if(Code!=1066+A.Held || Code!=A.Hover){Release();return;}
    if(FMath::Abs(A.FromX-A.X)+FMath::Abs(A.FromY-A.Y)<.0007)return;
    auto& P=A.Model.Panels[A.Held];
    P.Stroke(A.FromX,A.FromY,A.X,A.Y,A.Model.Baths[P.Data().Zone]);
    A.FromX=A.X;A.FromY=A.Y;A.Dirty=true;
}
void FQilanDew::Release(){State->Held=-1;}
void FQilanDew::Charge(int32 Room,double Ml){State->Model.Charge(Room,Ml);}
void FQilanDew::Paint(bool Force)
{
    auto& A=*State;
    auto* T=A.Field.Get();
    if(!T || (!Force && !A.Dirty))return;
    constexpr int32 W=QDew::Width,H=QDew::Height;
    auto* Pixels=new FColor[W*H*6];
    for(int32 I=0;I<QDew::PanCount;++I)
    {
        const auto& P=A.Model.Panels[I];
        const bool Power=Line(P.Data().Zone);
        A.LastLine[I]=Power;A.LastOn[I]=P.On;
        const uint8 Led=Power?(P.On?uint8(181.+72.*QDew::Limit(P.Press*3.)):50):0;
        for(int32 Y=0;Y<H;++Y)
        {
            auto* Row=Pixels+(Y+H*(I/3))*(W*3)+W*(I%3);
            for(int32 X=0;X<W;++X)
            {
                const auto& C=P.Mesh[X+Y*W];
                Row[X]=FColor(uint8(QDew::Limit(C.Film/.8)*255.+.5),0,Led,255);
            }
        }
    }
    auto* Region=new FUpdateTextureRegion2D(0,0,0,0,W*3,H*2);
    T->UpdateTextureRegions(0,1,Region,W*3*sizeof(FColor),sizeof(FColor),reinterpret_cast<uint8*>(Pixels),
        [](uint8* Bytes,const FUpdateTextureRegion2D* R){delete[] reinterpret_cast<FColor*>(Bytes);delete R;});
    A.Dirty=false;
}
void FQilanDew::Tick(double Dt)
{
    auto& A=*State;
    A.Refresh-=Dt;
    if(!A.Model.Step(FMath::Clamp(Dt,0.,.25),[this](int I){return Line(I);},Owner.UtilityOn(5)))return;
    bool Updating=false;
    for(const auto& P:A.Model.Panels)
    {
        if(P.Wet>0.||P.Press>0.)Updating=true;
        if(A.LastLine[P.Index]!=Line(P.Data().Zone)||A.LastOn[P.Index]!=P.On)A.Dirty=true;
    }
    A.Dirty|=Updating||A.Active;
    A.Active=Updating;
    if(A.Dirty && (A.Refresh<=0.||A.Held>=0)){Paint(false);A.Refresh=.077;}
}
FString FQilanDew::Hint(int32 Code)const
{
    if(!Key(Code))return FString();
    if(Code>=1066)return TEXT("Hold and drag to wipe away condensation");
    const auto& P=State->Model.Panels[Code-1060];
    if(!Line(P.Data().Zone))return TEXT("Mirror supply is off");
    return P.On?TEXT("Switch the heated mirror off"):TEXT("Switch the heated mirror on");
}
FString FQilanDew::Status()const
{
    const auto& A=*State;
    FString Out=TEXT(",\"dew\":[");
    for(const auto& P:A.Model.Panels)
    {
        if(P.Index)Out+=TEXT(",");
        const int32 R=P.Data().Zone;
        const auto& Room=A.Model.Baths[R];
        Out+=FString::Printf(TEXT("[%d,%d,%d,%.3f,%.2f,%.5f,%.5f,%.5f,%.3f,%.2f,%d,%.6f,%.4f]"),
            R,int32(Line(R)),int32(P.On),P.Cloudiness,P.Glass,P.Wet,Room.Wiped,Room.Received,
            Room.Wh,Room.Density()*100.,int32(A.Held==P.Index),A.Model.Balance(R),P.Total);
    }
    return Out+TEXT("]");
}
