// Shared optical response of the UE cloud, projected ridges and atmosphere.
// No timeline belongs here. The climate controller owns drift and update cadence.
namespace QAerial
{
    struct FFront
    {
        float Load=0.f, Cover=0.f, Sheet=0.f, Wet=0.f, Mist=0.f, Shelf=0.f;
    };

    inline float Rise(float Value,float Low,float High)
    {
        const float T=FMath::Clamp((Value-Low)/(High-Low),0.f,1.f);
        return T*T*(3.f-2.f*T);
    }

    inline FFront Profile(const QClimate::FState& C,float Legacy)
    {
        FFront P;
        if(!C.Active){P.Load=Legacy;return P;}
        // Scattered cumulus retains a strong sun between moving shadows.
        // A continuous deck weakens the direct beam more than the sky dome.
        P.Wet=FMath::Max(C.Rain,C.Snow);
        P.Cover=FMath::Max(C.Cloud,FMath::Max(.88f*C.Overcast,.86f*P.Wet));
        P.Sheet=Rise(FMath::Max(P.Cover,FMath::Max(C.Overcast,.947f*P.Wet)),.63f,.973f);
        const float Deck=FMath::Max(C.Overcast,.75f*P.Sheet);
        P.Load=FMath::Clamp(.737f*Deck+.155f*P.Wet+.108f*Rise(P.Cover,.36f,1.f)+.122f*C.Fog,0.f,1.f);
        // Let wind disperse the cold floor of mist before the free atmosphere.
        P.Mist=C.Fog*(.85f+.15f*C.Fog);
        P.Shelf=(.048f*P.Mist+.008f*C.Rain+.006f*C.Frost)*(1.f-.48f*C.Gust);
        return P;
    }

    struct FCloud
    {
        float Coverage, Density, Ice, U, V;
    };

    // SummerCloud.ush also samples (.540,.177) and (-.677,1.968) in the
    // cirrus folds. A one-tile wrap would jump. 1000 tiles close both maps.
    inline float Turns(double Value)
    {
        const double Tail=FMath::Fmod(Value,1000.);
        return float(Tail>500.?Tail-1000.:Tail);
    }

    inline FCloud Layer(const QClimate::FState& C,const FFront& P,float Layout,
                        float Coverage,float Thickness,float Ice,float X,float Y)
    {
        const float Soft=P.Load*(.68f+.32f*P.Load);
        // Keep accumulated chart drift on return to fair weather. Only the
        // native entrainment velocity (5.47,2.83 m/s) continues at idle.
        const double Drift=double(C.CloudDriftM)*.001/double(Layout);
        const float U=X-Turns(.88818*Drift), V=Y-Turns(.45949*Drift);
        if(!C.Active)
            return {FMath::Lerp(Coverage,.149f,P.Load),Thickness+Soft*.0184f,Ice+.246f*P.Load,U,V};
        // Anchor .36 to each season's authored fair-weather sky.
        const float Clear=FMath::Clamp((.36f-P.Cover)/.36f,0.f,1.f);
        const float Cloudy=FMath::Clamp((P.Cover-.36f)/.64f,0.f,1.f);
        return {Coverage+(.422f-Coverage)*Cloudy-(1.f+Coverage)*Clear,
                Thickness*(1.f-.52f*Clear)+.015f*Soft+.004f*P.Wet,
                Ice+(.037f-Ice)*Clear+.175f*Cloudy+.117f*C.Frost+.105f*P.Sheet,
                U,V};
    }

    // The graph integrates luminance per metre. Reference the same daylight
    // key as the outdoor meter but never feed the pulse back into exposure.
    inline FLinearColor Lightning(const QClimate::FState& C,float Scale,float Key)
    {
        if(!C.Active || C.Flash<=0.f || Scale<=0.f)return FLinearColor::Black;
        const float Km=FMath::Clamp(C.BoltDistanceM*.001f,1.4f,4.2f);
        const float Return=C.Flash*C.Energy*Scale*(.043f*Key+.23f)*(1.f-.283f*Rise(Km,1.4f,4.2f));
        return FLinearColor(Km*FMath::Cos(C.BoltAzimuth),Km*FMath::Sin(C.BoltAzimuth),Return,1.f);
    }
}
