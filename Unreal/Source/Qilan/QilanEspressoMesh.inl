// Uses the existing wet-translucent material and the same section update path
// as the drink surface. No emissive, opaque ribbons or fixed world billboards.
namespace QDrinkMesh
{
    static FTone Marbled(FTone Tone,FVector Point,double Blend,double Radius)
    {
        if(Blend<.002)return Tone;
        // Variation travels with the liquid. The denser toasted rim is a
        // coloured coating of the existing free surface, never a second disc.
        double P=Point.X*3.71+Point.Y*1.22;
        P+=.89*FMath::Sin(2.81*Point.Y-.351*P);
        const double M=.5+.31*FMath::Cos(P)+.19*FMath::Sin(Point.Y*5.67+P*.435);
        const float Warm=float(QCima::Clamp(.28+M*.735-.54*QCima::Ease((Radius-.73)*3.71)));
        const FLinearColor Roast=FMath::Lerp(FLinearColor(.198f,.053f,.0114f),FLinearColor(.612f,.304f,.085f),Warm);
        Tone.Color=FMath::Lerp(Tone.Color,Roast,float(Blend));
        Tone.Alpha=FMath::Lerp(Tone.Alpha,.977,Blend);
        return Tone;
    }
}
void FQilanEspresso::Draw(bool Enabled)
{
    using namespace QDrinkMesh;
    if(!Threads.IsValid())return;
    if(!Enabled)
    {
        if(Visible){Threads->ClearAllMeshSections();Visible=false;}
        return;
    }
    const auto& S=Model;
    FMesh M;
    const bool Ended=S.Phase==QCima::Coast;
    const bool Coffee=!S.Jet && S.Basket!=QCima::Vacant;
    const double Blond=QCima::Ease((S.Delivered-6.)/29.);
    const FLinearColor Colour=FMath::Lerp(FLinearColor(.093f,.0228f,.0039f),FLinearColor(.379f,.144f,.024f),float(Blond));
    const FTone Nectar=Coffee?FTone{Colour,.938}:FTone{FLinearColor(.096f,.131f,.147f),.203};
    if(Ended && (S.Jet?S.RinseMl:S.Delivered)>.035)
    {
        const double Times[]={.093,.267,.511};
        for(int32 K=0;K<3;++K)
        {
            const int32 I=S.Jet?2:(K+1)%2;
            const double Age=S.Pause-Times[K],Depth=Sensors.End[I].Depth;
            if(Age<-.073 || Age>.15)continue;
            const double D=Age<=0.?.013:QCima::Landing(3.72,Age);
            if(D>Depth)continue;
            const double R=.211*QCima::Clamp((Age+.073)/.073,.38,1.);
            const auto Q=Outlet(I)-FVector::UpVector*D;
            M.Drop(Q,FVector::DownVector*(22.+QCima::SpeedAt(3.72,D)),R,Nectar);
        }
    }
    // After closing, the upper endpoint follows the last falling parcel.
    // Credit enters the drink on crossing the rim. Render only to the
    // solver's free surface (or the first physical obstruction).
    for(int32 I=S.Jet?2:0;I<=(S.Jet?2:1);++I)
    {
        const auto& B=Sensors.End[I];
        const double Rate=Ended?(Coffee?1.39:S.Jet?7.7:6.48):S.Rate;
        const double Age=S.ShotTime-(Coffee?2.716:0.);
        if(Age<=0. || Rate<.0015)continue;
        if(Ended && (S.Jet?S.RinseMl:S.Delivered)<.035)continue;
        const double Speed=Coffee?6.4+Rate*12.3:S.Jet?24.:43.;
        const double Top=Ended?QCima::Landing(Speed,S.Pause):0.;
        const double Far=FMath::Min(B.Depth,QCima::Landing(Speed,Age+(Ended?S.Pause:0.)));
        if(Far<Top+.008)continue;
        const FVector Start=Outlet(I);
        constexpr int32 N=11,Rows=16;
        const double Flow=Rate*(S.Jet?1.:.5);
        int32 Last=0;
        for(int32 J=0;J<=Rows;++J)
        {
            const double T=double(J)/Rows;
            const double H=FMath::Lerp(Top,Far,T);
            const double V=QCima::SpeedAt(Speed,H);
            const double Phase=(S.Clock-QCima::TimeTo(Speed,H))*32.+I*1.283;
            const double Pulse=FMath::Sin(Phase)+.61*FMath::Cos(Phase*1.47);
            const double R=FMath::Clamp(FMath::Sqrt(Flow/(PI*V))*(1.+Pulse*.075),.038,.381);
            const FVector P=Start+FVector(.022*T*Pulse,.011*T*FMath::Cos(Phase*.624),-H);
            const int32 Row=M.V.Num();
            for(int32 K=0;K<N;++K)
            {
                const double A=K*((2.*QPour::Circle)/N);
                const FVector Normal(FMath::Cos(A),FMath::Sin(A),0.);
                const float Shade=float(Coffee?(.947+.102*Pulse+.115*FMath::Sin(A*3.+Phase*.36)):1.);
                auto Tint=Nectar;Tint.Color*=Shade;Tint.Color.A=1.f;
                M.Add(P+Normal*R,Normal,Tint,Coffee?.008:.023);
            }
            if(J)M.Bridge(Row,Last,N);
            Last=Row;
        }
        if(B.Body>=0 && Far>B.Depth-.05 && !Ended)
        {
            // Tiny splash ridges remain below the lip. A larger free-surface
            // response is already integrated by FQilanDrinks::Fill.
            const double V=QCima::Clamp(Flow*1.4);
            for(int32 J=0;J<4;++J)
            {
                const double T=S.Clock*7.72+J*.25;
                const double U=T-FMath::FloorToDouble(T);
                const double A=I*1.7+J*2.399+FMath::FloorToDouble(T)*3.12;
                const double R=.064+.14*U;
                M.Drop(Start+FVector(R*FMath::Cos(A),R*FMath::Sin(A),-Far+.305*U*(1.-U)),
                    FVector::UpVector*(13.-26.*U),(.022+.021*V)*(1.-U*.52),Nectar);
            }
        }
    }
    M.Submit(Threads.Get());Visible=!M.F.IsEmpty();
}
