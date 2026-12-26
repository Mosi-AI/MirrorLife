#include "QilanWater.h"
#include "QilanImmersion.h"
#include "Engine/World.h"
#include "QilanJet.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Math/Float16Color.h"
#include "Dom/JsonObject.h"
#include "RHI.h"

bool FQilanWater::Setup(const TSharedPtr<FJsonObject>& W)
{
    const TArray<TSharedPtr<FJsonValue>>* Specs=nullptr;
    TArray<uint8> Bytes;
    if(!W->TryGetArrayField(TEXT("basins"),Specs) || Specs->Num()!=4 ||
        !FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("QilanData/basins.bin"))))return false;
    Map.Reset(4);
    for(const auto& Row:*Specs)
    {
        const auto& D=Row->AsArray();
        if(D.Num()!=8)return false;
        auto& Domain=Map.AddDefaulted_GetRef();
        Domain.Label=D[0]->AsString();
        const int32 Width=int32(D[5]->AsNumber()),Height=int32(D[6]->AsNumber()),At=int32(D[7]->AsNumber());
        if(Width<5 || Width>1024 || Height<5 || Height>1024 || At<0 ||
            At%4!=0 || At>Bytes.Num()-8*Width*Height)return false;
        if(!Domain.Lake.Setup(Width,Height,float(D[1]->AsNumber()),float(D[2]->AsNumber()),
            float(D[3]->AsNumber()),float(D[4]->AsNumber()),reinterpret_cast<const float*>(Bytes.GetData()+At)))return false;
        UTexture2D* Image=UTexture2D::CreateTransient(Width,Height,PF_FloatRGBA);
        if(!Image)return false;
        Domain.Snapshot.Reset(Image);
        Image->SRGB=false;Image->NeverStream=true;Image->Filter=TF_Bilinear;
        Image->AddressX=TA_Clamp;Image->AddressY=TA_Clamp;
        Image->UpdateResource();
        Domain.Present();
        UE_LOG(LogTemp,Display,TEXT("QILAN_BASIN %s grid=%dx%d wet=%d spacing=%.3fm"),*Domain.Label,
            Width,Height,Domain.Lake.Active,Domain.Lake.Dx);
    }
    return Map[0].Label==TEXT("Pond") && Map[1].Label==TEXT("Pool") && Map[2].Label==TEXT("QuietWater") && Map[3].Label==TEXT("LaneWater");
}

void FQilanWater::FDomain::Present()
{
    auto* Tex=Snapshot.Get();
    if(!Tex || !Tex->GetResource())return;
    const int32 W=Lake.W,H=Lake.H;
    // Render thread owns both allocations until the upload has been issued.
    auto* Region=new FUpdateTextureRegion2D(0,0,0,0,W,H);
    auto* Data=new FFloat16Color[W*H];
    FMemory::Memzero(Data,W*H*sizeof(FFloat16Color));
    const auto& S=Lake.Surface;
    const auto& D=Lake.Depth;
    for(int I:Lake.Wet)
    {
        const float C=S[I];
        const float R=D[I+1]?S[I+1]:C,L=D[I-1]?S[I-1]:C;
        const float B=D[I+W]?S[I+W]:C,T=D[I-W]?S[I-W]:C;
        const float Slope=Lake.InvDx*.5f;
        const float Focus=(L+R+T+B-4*C)*Lake.InvDx*Lake.InvDx*D[I];
        Data[I]=FFloat16Color(FLinearColor(100.f*C,(R-L)*Slope,(B-T)*Slope,FMath::Clamp(Focus,-4.f,4.f)));
    }
    Tex->UpdateTextureRegions(0,1,Region,W*sizeof(FFloat16Color),sizeof(FFloat16Color),reinterpret_cast<uint8*>(Data),
        [](uint8* Bytes,const FUpdateTextureRegion2D* Area){delete[] reinterpret_cast<FFloat16Color*>(Bytes);delete Area;});
}

void FQilanWater::Bind(UMaterialInstanceDynamic* Item,const FString& Name)
{
    const int32 K=Name.StartsWith(TEXT("Lane"))?3:Name==TEXT("QuietWater")?2:Name.StartsWith(TEXT("Pool"))?1:0;
    if(!Map.IsValidIndex(K) || !Item)return;
    const auto& D=Map[K];
    const auto& F=D.Lake;
    Item->SetTextureParameterValue(TEXT("WaveField"),D.Snapshot.Get());
    Item->SetVectorParameterValue(TEXT("WaveRect"),FLinearColor(F.X0-.5f*F.Dx,F.Y0-.5f*F.Dx,F.InvDx/F.W,F.InvDx/F.H));
    Item->SetScalarParameterValue(TEXT("WavesOn"),1.f);
    if(Name==TEXT("Pool"))
    {
        PoolSurface=Item;
        Item->SetScalarParameterValue(TEXT("PoolIce"),IceCover());
    }
}

bool FQilanWater::AdvanceIce(double Seconds,int32 Season)
{
    if(Map.Num()!=4)return false;
    LastSeason=Season;
    const float Prior=IceCover();
    const bool Changed=PoolCycle.Advance(Seconds,Season==3);
    if(IceCover()!=Prior && PoolSurface.IsValid())
        PoolSurface->SetScalarParameterValue(TEXT("PoolIce"),IceCover());
    if(Changed && Frozen())
    {
        // Clear both time slices and publish the flat field before suspending
        // the grid, so the submerged caustic receivers cannot retain ripples.
        auto& Pool=Map[1];
        Pool.Lake.Clear();
        Pool.Recent=0.f;
        Pool.Present();
    }
    return Changed;
}

void FQilanWater::Swim(const FVector& P,const FVector& Course,double Beat,float Coupling)
{
    if(Coupling<.003f)return;
    const FVector A=Course.GetSafeNormal2D();
    School.Add(FStroke{float(P.X*.01),float(P.Y*.01),float(A.X),float(A.Y),float(Beat),Coupling});
}

void FQilanWater::Force(float Wind)
{
    // Apply one zero-volume nudge per fixed substep, even at low video
    // rates. Otherwise a 100 ms display frame pushes twelve times at once.
    if(MixerPower>0.)
    {
        const double Pulse=QJet::BathPressure(Clock,MixerPower,QLiquid::Dt,QLiquid::Dt);
        Map[2].Lake.Push(float(MixerBase.X*.01),float(MixerBase.Y*.01),.044f,float(Pulse));
    }
    auto& Pond=Map[0].Lake;
    auto& Pool=Map[1].Lake;
    const float T=float(Clock);
    if(LastSeason!=3)
    {
        for(const FStroke& S:School)
        {
            const float Stroke=std::sin(S.Beat);
            const float X=S.X-.195f*S.U-.046f*Stroke*S.V;
            const float Y=S.Y-.195f*S.V+.046f*Stroke*S.U;
            const float Kick=.077f*std::cos(S.Beat)*S.Power;
            Pond.Push(X-.066f*S.V,Y+.066f*S.U,.091f,Kick);
            Pond.Push(X+.066f*S.V,Y-.066f*S.U,.091f,-Kick);
            Pond.Push(S.X+.146f*S.U,S.Y+.146f*S.V,.107f,.018f*S.Power);
        }
        // A broken sheet of water leaves three submerged impact patches,
        // aligned with the stone lip. Use the same seasonal valve as the fall.
        for(int I=-1;I<=1;++I)
        {
            const float Shift=.149f*I+.029f*std::sin(T*4.38f+I*1.243f);
            float Surge=.72f+.38f*std::sin(T*(10.93f+I*2.675f)+I)+.23f*std::sin(T*22.91f+I*2.4f);
            Pond.Push(35.572f+Shift*.827f,27.385f+Shift*.562f,.129f,-.105f*Surge*Circulation);
        }
    }
    // Surface pressure from two wandering gusts. These seed small wave
    // trains. Edge reflection, propagation speed and decay come from the bed.
    const float Gust=Wind*(.71f+.194f*std::sin(1.27f*T)+.116f*std::cos(2.17f*T));
    Pond.Push(31.99f+1.73f*std::sin(T*.418f),29.16f+1.69f*std::cos(T*.521f),.244f,.014f*Gust*std::sin(8.12f*T));
    // Covered lane. Flush jets are paired with a low-pressure return. Do not
    // couple the basement surface to the wind or the outdoor swim ring.
    auto& Lane=Map[3].Lake;
    const float Head=.0187f*std::sin(T*7.514f)+.0112f*std::sin(T*4.222f+.714f);
    Lane.Push(32.546f,12.89f,.162f,Head*Circulation);
    Lane.Push(32.551f,14.92f,.178f,-Head*.837f*Circulation);
    Lane.Push(20.898f,14.71f,.114f,.0137f*Circulation*std::sin(T*9.226f));
    if(Frozen())return;
    const float Open=1.f-IceCover();
    Pool.Push(10.2f+1.34f*std::sin(T*.551f),26.98f+2.17f*std::cos(T*.427f),.214f,.018f*Open*Gust*std::cos(T*9.102f));
    Pool.Push(8.491f,22.56f,.137f,Open*Circulation*(.028f*std::sin(T*8.77f)-.004f));
    Pool.Push(11.95f,31.64f,.141f,Open*Circulation*(-.023f*std::sin(T*9.8f+.734f)-.006f));
    if(LastSeason==0 || LastSeason==1)
    {
        // Slow return flow of the circulation loop. Boundary contact and
        // external impulses can displace the float from these streamlines.
        Tube.Step(Pool,Circulation*(.044f*(10.32f-Tube.X)-.039f*(Tube.Y-30.77f))+Gust*.074f*std::sin(.41f*T),
            Circulation*(.023f*(30.54f-Tube.Y)+.067f*(Tube.X-10.31f))+Gust*.045f*std::cos(.46f*T));
    }
}

void FQilanWater::Step(double Delta,float Wind,int32 Season)
{
    if(Map.Num()!=4)return;
    LastSeason=Season;
    Remaining+=FMath::Clamp(Delta,0.,.25);
    while(Remaining>=QLiquid::Dt)
    {
        Clock+=QLiquid::Dt;Remaining-=QLiquid::Dt;
        Force(Wind);
        for(auto& Basin:Map)
        {
            if(&Basin==&Map[1] && Frozen())continue;
            Basin.Lake.Step();
            Basin.Recent=FMath::Max(Basin.Lake.LastPeak,Basin.Recent*.9925f);
        }
        LastHeave=FMath::Max(FMath::Abs(Tube.Z-.10834f),LastHeave*.994f);
    }
    MixerPower=0.;
    School.Reset();
    for(auto& Basin:Map)if(&Basin!=&Map[1] || !Frozen())Basin.Present();
}

void FQilanWater::Pose(FVector& P,FRotator& R) const
{
    if(Map.Num()!=4)return;
    P=FVector(Tube.X,Tube.Y,Map[1].Lake.Level+Tube.Z)*100.;
    const FVector Up=FVector(-Tube.SlopeX,-Tube.SlopeY,1.).GetSafeNormal();
    R=FRotationMatrix::MakeFromZX(Up,FVector(std::cos(Tube.Yaw),std::sin(Tube.Yaw),0.)).Rotator();
}

FWaterPick FQilanWater::Select(const FVector& Eye,const FVector& Ray) const
{
    FWaterPick Result;
    if(Ray.Z>-.027)return Result;
    for(int32 I=0;I<Map.Num();++I)
    {
        if(I==1 && Frozen())continue;
        const auto& F=Map[I].Lake;
        const double Depth=(F.Level*100.-Eye.Z)/Ray.Z;
        if(Depth<.5 || Depth>1200. || (Result.Index>=0 && Depth>=Result.Distance))continue;
        const FVector Point=Eye+Depth*Ray;
        if(F.Node(float(Point.X*.01),float(Point.Y*.01))<0)continue;
        Result={I,false,Point,Map[I].Label,Depth};
        if(I==1 && (LastSeason==0 || LastSeason==1))
        {
            // Intersect the actual torus with a short SDF march. The central
            // opening remains a valid target for a ripple inside the tube.
            const FVector Centre=100.*FVector(Tube.X,Tube.Y,F.Level+Tube.Z);
            const FVector Normal=FVector(-Tube.SlopeX,-Tube.SlopeY,1.).GetSafeNormal();
            double T=FMath::Max(0.,FVector::DotProduct(Centre-Eye,Ray)-48.);
            for(int N=0;N<42 && T<Depth;++N)
            {
                const FVector Local=Eye+Ray*T-Centre;
                const double D=FVector::DotProduct(Local,Normal);
                const double Arc=(Local-Normal*D).Length()-34.6;
                const double Gap=FMath::Sqrt(Arc*Arc+D*D)-11.8;
                if(Gap<.33)
                {
                    Result={I,true,Eye+Ray*T,TEXT("SwimTube"),T};break;
                }
                T+=Gap;
            }
        }
    }
    return Result;
}

void FQilanWater::Tap(const FWaterPick& Pick,const FVector& Ray)
{
    if(!Map.IsValidIndex(Pick.Index) || (Pick.Index==1 && Frozen()) ||
       (Pick.Ring && LastSeason!=0 && LastSeason!=1))return;
    auto& Basin=Map[Pick.Index];
    const FVector P=Pick.Impact*.01;
    if(Pick.Ring)
    {
        const FVector Flat=Ray.GetSafeNormal2D();
        Tube.Tap(float(P.X)-Tube.X,float(P.Y)-Tube.Y,float(Flat.X),float(Flat.Y));
    }
    else
    {
        const bool Bath=Pick.Index==2;
        if(!Basin.Lake.Push(float(P.X),float(P.Y),Bath?.065f:.149f,Bath?-.71f:-1.755f))return;
    }
    if(Pick.Index==0)Garden.Touch(P.X,P.Y,.91);
    ++Basin.Touches;
    UE_LOG(LogTemp,Display,TEXT("QILAN_SPLASH %s x=%.3f y=%.3f count=%u"),*Pick.Label,P.X,P.Y,Basin.Touches);
}

void FQilanWater::FloatBody(UBoxComponent* Body,const FVector& Half,double Kg,double Fraction,double& Wet,double Dt,
                   TFunctionRef<double(double,double)> Displace)
{
    const FVector P=Body->GetComponentLocation()*.01;
    const FVector V=Body->GetPhysicsLinearVelocity()*.01;
    if(!FMath::IsFinite(Dt) || Dt<.0001 || Dt>.5 || Kg<.0001)return;
    for(auto& D:Map)
    {
        auto& F=D.Lake;
        if(P.Z>F.Level+1.25 || P.Z<F.Level-1.7)continue;
        const float X=float(P.X),Y=float(P.Y);
        if(F.Node(X,Y)<0)continue;
        // Exclude bodies on the new support. Objects entirely under the ice
        // keep their ordinary drag and buoyancy without disturbing the sheet.
        const bool Sealed=&D==&Map[1] && Frozen();
        if(Sealed && P.Z*100.>=QLane::IceZ-.5*QLane::IceThickness)break;
        const auto Field=F.Query(X,Y);
        const FQuat Q=Body->GetComponentQuat();
        const double Radius=FMath::Max(.007,FVector::DotProduct(Half,Q.UnrotateVector(FVector::UpVector).GetAbs())*.01);
        const double Immersed=FMath::Clamp(.5+.5*(F.Level+Field.Height-P.Z)/Radius,0.,1.);
        if(Immersed<=0.)break;
        const double CustomMl=Displace(100.*(double(F.Level)+Field.Height),Immersed);
        const bool bVessel=CustomMl>=0.;
        const double Displaced=Fraction*8.e-6*Half.X*Half.Y*Half.Z;
        const double Footprint=Displaced/(2.*Radius);
        FVector Relative=V-FVector(0.,0.,Field.Velocity);
        if(!Sealed && Wet==0. && Relative.Z<-.19)
        {
            const float Speed=float(FMath::Clamp(-Relative.Z*FMath::Sqrt(Footprint)*4.32,.154,1.84));
            F.Push(X,Y,float(FMath::Clamp(.052+FMath::Sqrt(Footprint)*.45,.057,.224)),-Speed);
            if(&D==&Map[0])Garden.Touch(P.X,P.Y,.37+.48*Speed);
            ++Impacts;
            UE_LOG(LogTemp,Display,TEXT("QILAN_IMPACT %s speed=%.3f kg=%.3f"),*D.Label,-Relative.Z,Kg);
        }
        else if(!Sealed && FMath::Abs(Immersed-Wet)>.001)
        {
            F.Push(X,Y,.091f,float(FMath::Clamp((Wet-Immersed)*.28,-.16,.16)));
        }
        Wet=Immersed;
        // Archimedes plus velocity squared drag with a semi-implicit velocity
        // update. Deeply submerged ceramic and stone can sink. A light object
        // recovers its freeboard instead of gaining energy on a long frame.
        const double Load=(bVessel?CustomMl*QImmerse::FreshKgPerMl:1000.*Immersed*Displaced)/Kg;
        const double Gravity=bVessel && Body->GetWorld()?-.01*double(Body->GetWorld()->GetGravityZ()):9.81;
        const double Step=FMath::Clamp(Dt,.001,.10);
        const FVector N=FVector(-Field.DX,-Field.DY,1.).GetSafeNormal();
        const double Acceleration=Gravity*FMath::Min(Load,5.1);
        const FVector Boost=N*Acceleration*Step;
        const double Drag=(547.*Footprint*Relative.Size()/Kg+5.43)*FMath::Sqrt(Immersed);
        FVector Impulse=(Boost-Relative*(Step*Drag))/(1.+Step*Drag);
        if(bVessel)Impulse.Z+=QImmerse::GravityCorrection(Gravity,Step,Drag);
        Body->AddImpulse(Impulse*(100.*Kg));
        Body->SetAngularDamping(float(1.5+Immersed*8.7));
        return;
    }
    if(Wet>0.)Body->SetAngularDamping(1.5f);
    Wet=0.;
}

void FQilanWater::Reset()
{
    Tube=QLiquid::FloatRing();LastHeave=0;
    Garden.ClearRipples();
    for(auto& D:Map){D.Lake.Clear();D.Recent=0.f;}
}
FString FQilanWater::Status() const
{
    if(Map.Num()!=4)return FString();
    return FString::Printf(TEXT(",\"water\":{\"clock\":%.3f,\"tap\":[%u,%u,%u,%u],\"peak\":[%.3f,%.3f,%.3f,%.3f],\"ring\":[%.3f,%.3f,%.4f,%.4f,%.4f,%.4f],\"impact\":%d,\"koi\":[%d,%d,%.4f],\"poolIce\":%.6f,\"frozen\":%d}"),
        Clock,Map[0].Touches,Map[1].Touches,Map[2].Touches,Map[3].Touches,Map[0].Recent*1000.f,Map[1].Recent*1000.f,Map[2].Recent*1000.f,Map[3].Recent*1000.f,
        Tube.X,Tube.Y,Tube.Z,Tube.SlopeX,Tube.SlopeY,LastHeave,Impacts,Garden.Events,Garden.Responders,Garden.Peak(),IceCover(),int32(Frozen()));
}

double FQilanWater::SurfaceCm(int32 K,const FVector& P) const
{
    if(K==1 && Frozen())return QLane::IceZ;
    if(!Map.IsValidIndex(K))return K==3?-715.7:-17.2;
    const auto& F=Map[K].Lake;
    return 100.*(F.Level+F.Query(float(P.X*.01),float(P.Y*.01)).Height);
}
void FQilanWater::Stroke(int32 K,const FVector& P,const FVector& Delta,double Seconds,bool Enter)
{
    if(!Map.IsValidIndex(K) || Seconds<.00001 || (K==1 && Frozen()))return;
    FDomain& Pool=Map[K];
    const float X=P.X*.01f,Y=P.Y*.01f;
    if(Enter)
    {
        if(Pool.Lake.Push(X,Y,.274f,-1.49f))++Pool.Touches;
        return;
    }
    const float Travel=FMath::Min(2.65f,float(Delta.Size2D()*.01/Seconds));
    if(Travel<.048f)return;
    const FVector F=Delta.GetSafeNormal2D();
    const float Phase=std::sin(Clock*6.78);
    const float Strength=FMath::Min(.39f,float(Seconds*Travel*4.7));
    Pool.Lake.Push(X+.157f*F.X,Y+.157f*F.Y,.187f,.86f*Strength);
    for(float S:{-1.f,1.f})
    {
        const float A=.201f+.041f*Phase*S;
        Pool.Lake.Push(X-.084f*F.X-S*F.Y*A,Y-.084f*F.Y+S*F.X*A,.14f,-Strength*(.68f+.43f*S*Phase));
    }
}

