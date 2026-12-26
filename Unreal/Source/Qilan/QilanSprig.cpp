#include "QilanSprig.h"
#include "QilanPawn.h"
#include "QilanSquall.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHI.h"

bool FQilanSprig::Setup(const TSharedPtr<FJsonObject>& World)
{
    using namespace QSprig;
    if(!World || !World->HasField(TEXT("planters")))return true;
    if(!World->HasField(TEXT("saucers")))return false;
    const auto& A=World->GetArrayField(TEXT("planters"));
    const auto& B=World->GetArrayField(TEXT("saucers"));
    if(A.Num()!=Count || B.Num()!=Count)return false;
    for(int I=0;I<Count;++I)
    {
        const auto& V=A[I]->AsArray();
        if(V.Num()!=12)return false;
        const Plan P{V[0]->AsNumber(),V[1]->AsNumber(),V[2]->AsNumber(),V[3]->AsNumber(),
            V[4]->AsNumber(),V[5]->AsNumber(),V[6]->AsNumber(),V[7]->AsNumber(),
            V[8]->AsNumber(),V[9]->AsNumber(),V[10]->AsNumber(),V[11]->AsNumber()};
        if(P.R<=1. || P.R>60. || P.Capacity<=0. || P.Pan<0. || P.Base>=P.Z ||
           P.Base+P.Lip<=P.Z+P.Dome)return false;
        Beds[I].Reset(P);
        for(const auto& Row:B[I]->AsArray())
        {
            const auto& E=Row->AsArray();
            if(E.Num()!=4)return false;
            FSection K{E[0]->AsNumber(),E[1]->AsNumber(),E[2]->AsNumber(),E[3]->AsNumber()};
            if(K.Inner>K.Outer || (!Rings[I].IsEmpty() && K.Ml<=Rings[I].Last().Ml))return false;
            Rings[I].Add(K);
        }
        if(P.Pan>0. && (Rings[I].Num()<2 || FMath::Abs(Rings[I].Last().Ml-P.Pan)>.001))return false;
    }
    auto* Image=UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8);
    if(!Image)return false;
    Map.Reset(Image);
    Image->SRGB=false;Image->NeverStream=true;Image->Filter=TF_Bilinear;
    Image->AddressX=TA_Clamp;Image->AddressY=TA_Clamp;
    Image->UpdateResource();
    Ready=true;Reset();
    UE_LOG(LogTemp,Display,TEXT("QILAN_HERBS pots=%d field=%dx%d"),Count,Width,Height);
    return true;
}
void FQilanSprig::Bind(UMaterialInstanceDynamic* Material)
{
    if(Material && Ready)Material->SetTextureParameterValue(TEXT("RootField"),Map.Get());
}
void FQilanSprig::Reset()
{
    if(!Ready)return;
    for(auto& B:Beds)B.Reset(B.P);
    RainBase=Owner.Weather?Owner.Weather->RainMM():0.;
    SnowBase=Owner.Weather?Owner.Weather->SnowMM()*.1:0.;
    Delay=Refresh=0.;Recent=100.;Last=INDEX_NONE;Calibrated=PanDirty=false;
    Paint();
}
bool FQilanSprig::Trace(const FVector& A,const FVector& B,bool Existing,FHitResult& R)const
{
    if(!Ready || B.Z>=A.Z || A.Z<380. || B.Z>846.)return Existing;
    double T=Existing?double(R.Time):1.001;
    bool Found=false;
    for(const auto& D:Beds)
    {
        const double U=D.P.Plane(A.X,A.Y,A.Z,B.X,B.Y,B.Z);
        if(U<T){T=U;Found=true;}
    }
    if(!Found)return Existing;
    R=FHitResult(ForceInit);
    R.bBlockingHit=true;R.TraceStart=A;R.TraceEnd=B;R.Time=float(T);
    R.Location=R.ImpactPoint=A+(B-A)*T;
    R.Normal=R.ImpactNormal=FVector::UpVector;
    R.Distance=float(FVector::Dist(A,R.Location));R.FaceIndex=-7;
    return true;
}
bool FQilanSprig::Receive(const FVector& P,const QPour::Mix& Flow)
{
    if(!Ready || Flow.Ml<=0. || P.Z<380. || P.Z>940.)return false;
    for(int32 I=0;I<QSprig::Count;++I)
    {
        auto& B=Beds[I];
        bool Leaf=false;
        if(!B.P.Accept(P.X,P.Y,P.Z,Leaf))continue;
        B.Dose(P.X,P.Y,Flow,Leaf);
        Last=I;Recent=0.;
        return true;
    }
    return false;
}
double FQilanSprig::Charge()const
{
    double Sum=0.;
    if(Ready)for(const auto& Bed:Beds)Sum+=Bed.Charge()+Bed.Export-Bed.Fallen;
    return Sum;
}
bool FQilanSprig::Advance(double Seconds,
    TFunctionRef<void(FVector,FVector,const QPour::Mix&)> Emit)
{
    if(!Ready || !Owner.Weather)return false;
    if(!Calibrated)
    {
        // The exposure atlas is loaded after the hands and before the first tick.
        for(auto& B:Beds)
            B.Catch=Owner.Weather->OpenRim(B.P.X,B.P.Y,B.P.Base+B.P.Lip,B.P.R);
        Calibrated=true;
    }
    Recent+=Seconds;
    const double Rate=Owner.bAnimate?FMath::Clamp(270.*double(Owner.Pace),1.,2160.):1.;
    Delay+=Seconds*Rate;
    Refresh-=Seconds;
    if(Delay<(Recent<5.?1./90.:.19))return false;
    const double RainNow=Owner.Weather->RainMM(),SnowNow=Owner.Weather->SnowMM()*.1;
    const double Water=FMath::Max(0.,RainNow-RainBase),Powder=FMath::Max(0.,SnowNow-SnowBase);
    const bool Winter=Owner.Season==3;
    for(auto& B:Beds)
    {
        const auto& P=B.P;
        const double Was=B.Tray;
        QPour::Mix Exits,StormDrain;
        B.Advance(Delay,Water,Powder,QPour::Sat(Owner.Daylight),Owner.WindGain,Winter,Exits,StormDrain);
        B.StormTea+=StormDrain.Infusion;
        if(Exits.Ml>0.)
        {
            const int32 Id=int32(&B-Beds);
            const double H=Rings[Id].IsEmpty()?.456:Rings[Id].Last().Z;
            const FVector D(P.SpillX,P.SpillY,0.);
            Emit(FVector(P.X,P.Y,P.Base+H)+D,D.GetSafeNormal()*5.8+FVector(0.,0.,-9.5),Exits);
        }
        PanDirty|=FMath::Abs(B.Tray-Was)>.000001;
    }
    Delay=0.;RainBase=RainNow;SnowBase=SnowNow;
    if(Refresh<=0.)
    {
        Paint();
        Refresh=Recent<5.?.056:((Water+Powder>0. || Rate>=2.)?.144:.57);
        const bool Redraw=PanDirty;
        PanDirty=false;
        return Redraw;
    }
    return false;
}

void FQilanSprig::Paint()
{
    using namespace QSprig;
    if(!Ready || !Map.Get())return;
    auto* RGBA=new FColor[Width*Height]();
    const auto Code=[](double V){return uint8(255.*Sat(V)+.5);};
    for(int I=0;I<Count;++I)
    {
        auto& B=Beds[I];
        const int Base=(I/4)*Pitch*Width+(I%4)*Pitch;
        RGBA[Base]=FColor(Code(B.Ease),Code(B.Leaf),Code(B.Tray/Max(.01,B.P.Pan)),Code(B.Frosted()));
        RGBA[Base+1]=FColor(Code(B.U*.5+.5),Code(B.V*.5+.5),Code(B.Pulse),Code(B.Cloud*B.Catch));
        RGBA[Base+2]=FColor(Code(B.Perched/(.11*B.P.Area())),Code(B.Powder/(.139*B.P.Area())),
            Code(B.Liquid.Ratio()),Code(B.Fullness()));
        for(int J=0;J<Pixels;++J)
        {
            const int X=J%Side,Y=J/Side;
            int K=J;
            if(!B.Inset[K])
            {
                // Extend the last valid soil cell slightly past the wall.
                const double DX=Bed::Axis(X),DY=Bed::Axis(Y);
                const double T=(Side*.5-1.)/std::sqrt(DX*DX+DY*DY);
                K=int(Side*.5+DX*T)+Side*int(Side*.5+DY*T);
            }
            RGBA[Base+1+X+(Y+1)*Width]=FColor(Code(B.Colour(K)),Code(B.Surface[K]/B.SkinMax),
                Code(B.Frosted()),255);
        }
    }
    auto* Region=new FUpdateTextureRegion2D(0,0,0,0,Width,Height);
    Map->UpdateTextureRegions(0,1,Region,Width*sizeof(FColor),sizeof(FColor),reinterpret_cast<uint8*>(RGBA),
        [](uint8* Bytes,const FUpdateTextureRegion2D* Box){delete[] reinterpret_cast<FColor*>(Bytes);delete Box;});
}
bool FQilanSprig::Ring(int32 Slot,FVector& Centre,double& Inner,double& Outer)const
{
    if(!Ready || Slot<0 || Slot>=QSprig::Count)return false;
    const auto& B=Beds[Slot];
    const auto& Stations=Rings[Slot];
    if(Stations.Num()<2 || B.Tray<.03)return false;
    for(int32 I=1;I<Stations.Num();++I)
    {
        const auto& A=Stations[I-1];const auto& Z=Stations[I];
        if(B.Tray>Z.Ml+.000001)continue;
        const double T=QPour::Sat((B.Tray-A.Ml)/(Z.Ml-A.Ml));
        Centre=FVector(B.P.X,B.P.Y,B.P.Base+FMath::Lerp(A.Z,Z.Z,T));
        Inner=FMath::Max(.043,FMath::Lerp(A.Inner,Z.Inner,T)+.011);
        Outer=FMath::Lerp(A.Outer,Z.Outer,T)-.011;
        return Inner+.02<Outer;
    }
    return false;
}
FString FQilanSprig::Reading()const
{
    if(!Ready || !Owner.Lens)return FString();
    const FVector Eye=Owner.Lens->GetComponentLocation(),Aim=Owner.Lens->GetForwardVector();
    int K=-1;double Score=1.e6;
    for(int I=0;I<QSprig::Count;++I)
    {
        const auto& P=Beds[I].P;
        const FVector Delta=FVector(P.X,P.Y,P.Z)-Eye;
        const double Distance=Delta.Size(),Look=FVector::DotProduct(Delta.GetSafeNormal(),Aim);
        if(Distance>240. || Look<.791 || Delta.Z>29.)continue;
        const double Value=Distance+(1.-Look)*970.-(Last==I && Recent<5.?120.:0.);
        if(Value<Score){K=I;Score=Value;}
    }
    if(K<0)return FString();
    const auto& B=Beds[K];
    return FString::Printf(TEXT(",\"sprig\":[%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.6f,%d,%.2f,%.3f,%.3f,%.3f,%.3f]"),
        K,B.Fullness(),QPour::Sat(B.Top()/(B.SkinMax*B.Cells)),B.In,B.Tray,B.P.Pan,B.Export,
        B.Rain+B.Snow,B.Evap,B.Frost+B.Powder,B.Canopy,B.Catch,B.Error(),int32(Owner.Season==3),
        K==Last?FMath::Min(Recent,99.):99.,B.Fallen,B.Store(),B.Initial,B.Perched);
}
