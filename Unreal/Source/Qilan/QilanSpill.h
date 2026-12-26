#pragma once
#include "QilanFilm.h"

// Optical film only. The liquid volume, transfer and mass stay in QFilm.
// RGB is unpremultiplied linear light. UV0.x is coverage, UV0.y controls
// both the roughness and the independent mirror gate in MI_WaterFilm.
namespace QSpill
{
    constexpr int Channels=QPour::Mix::Count;
    static_assert(Channels==6,"Review colour, extinction and deposit calibration");
    struct RGB
    {
        double R=0.,G=0.,B=0.;
        void Plus(const RGB& A,double M){R+=M*A.R;G+=M*A.G;B+=M*A.B;}
        RGB Scale(double S)const{return {R*S,G*S,B*S};}
    };
    struct Palette { RGB Tone[Channels+1]{}; };
    struct Optics
    {
        RGB Dye;
        double Opacity=0.,Finish=.9,Bead=0.,Moist=0.;
    };
    inline double Smooth(double Lo,double Hi,double X)
    {
        const double T=QPour::Sat((X-Lo)/(Hi-Lo));
        return T*T*(3.-2.*T);
    }
    // Two broad, non-animated components. These vary pulp and deposited
    // pigment over centimetres, never mass, and track the receiving wood
    // as the camera moves. No screen-space shimmer and no cell-sized noise.
    inline double Mottle(double X,double Y)
    {
        const int U=int(std::floor(X)),V=int(std::floor(Y));
        const double A=Smooth(0.,1.,X-U),B=Smooth(0.,1.,Y-V);
        const auto Sample=[](int I,int J){
            auto N=std::uint32_t(I)*2246822519u+std::uint32_t(J)*3266489917u;
            N=(N^(N>>16))*0x7feb352du;
            N=(N^(N>>15))*0x846ca68bu;
            return double(N^(N>>16))*(2./4294967295.)-1.;
        };
        return (1.-B)*((1.-A)*Sample(U,V)+A*Sample(U+1,V))
                 +B*((1.-A)*Sample(U,V+1)+A*Sample(U+1,V+1));
    }
    inline Optics Read(const QFilm::Cell& C,const Palette& P)
    {
        using QPour::Sat;
        Optics Out;
        if(!C.Visible())return Out;
        // Per cm, artist-calibrated for the thin aqueous layer. Dissolved
        // dye, rather than a fixed-opacity drink decal, sets optical depth.
        // Coffee and pulp scatter much more than tea. A dry ring has its
        // own spectrum, even if another drink is now running across it.
        constexpr double Ext[Channels]={15.,30.,22.8,39.,19.,31.};
        constexpr double Cover[Channels]={.554,.804,.79,.858,.624,.774};
        constexpr double Matte[Channels]={.606,.603,.554,.441,.563,.608};
        constexpr double Bind[Channels]={.68,1.,.78,.59,.56,.84};
        constexpr RGB Oxide[Channels]={
            {.80,.64,.46},{.63,.49,.31},{.62,.43,.28},
            {.84,.80,.74},{.79,.58,.49},{.70,.53,.56}};
        const double Volume=C.Free.Ml+C.Held.Ml;
        const double Tea=C.Free.TeaDose()+.49*C.Held.TeaDose();
        const double Dose=C.Free.Dye+.49*C.Held.Dye+Tea;
        double Unset=Dose-Tea,Scale=0.;
        if(C.Residue>.00015 || Dose>0.)
            for(int J=0;J<Channels;++J){
                Unset-=C.Free.Portion[J]+.49*C.Held.Portion[J];
                Scale+=C.DryShare[J];
            }
        const int Fallback=(C.Color>0 && C.Color<=Channels?C.Color:1)-1;
        double Tau=0.,Opacity=0.,Rough=0.,Fixed=0.;
        RGB Tint,Stain;
        for(int J=0;J<Channels;++J)
        {
            const double Amount=C.Free.Portion[J]+.49*C.Held.Portion[J]+(J==0?Tea:0.)
                +(J==Fallback && Unset>0.?Unset:0.);
            const RGB Col=P.Tone[J+1];
            if(Amount>0.)
            {
                const double A=Amount*Ext[J];
                Tau+=A;
                Opacity+=A*Cover[J];Rough+=A*Matte[J];
                Tint.Plus(Col,A);
            }
            if(C.Residue>.00015)
            {
                const double M=Bind[J]*(C.DryShare[J]+(J==Fallback?Sat(1.-Scale):0.));
                Fixed+=M;
                Stain.Plus({Col.R*Oxide[J].R,Col.G*Oxide[J].G,Col.B*Oxide[J].B},M);
            }
        }
        // Prevent grazing-angle silver washout. The baked UE shader adds
        // the reflected sky *outside* the pigment term. Do not fake this
        // with a black base colour or by raising emissive energy.
        const double Grain=.685*Mottle(C.X*.219+C.Y*.153,C.Y*.213-C.X*.167)
                          +.315*Mottle(C.X*.37-C.Y*.319,C.Y*.561+C.X*.29);
        const double Moist=C.Wet()?Smooth(.0001,.021,Volume):0.;
        const double Free=Smooth(.0003,.038,C.Free.Ml);
        const double Lens=Free*Moist;
        // Bound wine, juice and tea remain in the wood fibres rather
        // than scattering like a full free surface. Modulate extinction
        // before the exponential, keeping opacity monotone with depth.
        const double Absorbed=Sat(C.Held.Ml/(Volume+.0002));
        const double Path=(1.+.112*Grain)*Tau/QFilm::Area;
        const double Colored=Tau>0.?Opacity/Tau*(1.-std::exp(-Path))*(1.-.32*Absorbed):0.;
        const double Clear=Moist*(.084+.069*C.Soak()+(C.Kind==7?.065:0.))*(1.-Colored);
        const double Wet=Clear+Colored;
        const double Dry=C.Mark()*Fixed*(C.Kind==7?.72:.94)*(1.+.081*Grain)*(1.-Wet);
        const double Alpha=Sat(Wet+Dry);
        if(Alpha<=1.e-8)return Out;
        RGB Total;
        if(Tau>0.){
            const double Citrus=Sat((C.Free.Portion[2]+.49*C.Held.Portion[2])/(Dose+.00001));
            const double Deep=Smooth(.014,.204,C.Free.Ml)-.49;
            const double Silt=.047*Grain+.033*Deep;
            const double Cloud=Citrus*(.047+.044*Grain+.058*Deep);
            const double Cream=Sat((C.Free.Portion[3]+.49*C.Held.Portion[3])/(Dose+.00001));
            const double Emulsion=Cream*(.83+.17*Deep+.08*Grain);
            Tint.R*=1.+Silt+.62*Cloud+.186*Emulsion;
            Tint.G*=1.+.88*Silt+Cloud+.244*Emulsion;
            Tint.B*=1.+.73*Silt+1.15*Cloud+.308*Emulsion;
            Total.Plus(Tint,Colored/Tau);
        }
        Total.Plus({.004,.008,.009},Clear);
        if(Fixed>0.)Total.Plus(Stain,Dry/Fixed);
        Out.Dye=Total.Scale(1./Alpha);
        Out.Dye={Sat(Out.Dye.R),Sat(Out.Dye.G),Sat(Out.Dye.B)};
        Out.Opacity=Alpha;
        const double Loading=Tau>0.?Smooth(.008,.46,Dose/(Volume+.0002)):0.;
        const double Water=.355+.017*Grain;
        const double Skin=Tau>0.?Water+(Rough/Tau-Water)*Loading:Water;
        const double Surface=Skin+.022*Grain*Loading;
        const double Felt=.675+.089*Sat(QFilm::Material(C.Kind).Intake/.103);
        const double Damp=Felt+(Surface-Felt)*Free;
        const double Paper=.898+.019*Grain;
        Out.Finish=Paper+(Damp-Paper)*Moist;
        Out.Bead=Lens;
        Out.Moist=Moist;
        return Out;
    }
}
