#pragma once
#include "QilanFilm.h"

// Cut cellulose core in the kitchen scourer. All positions in cm, volumes in mL.
// Every patch has its own concentration. The bath, cup and cloth all carry the
// same amount of water when a parcel leaves one and enters another.
namespace QCellulose
{
    using QPour::Bound;
    using QPour::Mix;
    using QPour::Sat;

    struct Local
    {
        Mix Wet;
        double Stain=0.,DryTea=0.;
        int Hue=0;
        void Accept(Mix Q,int Color)
        {
            if(Q.Dye>Wet.Dye || !Hue)Hue=Color;
            if(Q.Infusion>0. && !Hue)Hue=1;
            Wet.Add(Q);
        }
    };

    struct Pad
    {
        static constexpr int W=5,H=9,N=W*H;
        Local P[N]{};
        // Lower layer is cellulose. Round ends and shallow helical grooves remove
        // a small amount of core. Top abrasive mesh has negligible capacity.
        double Wide=4.65,Long=8.85,Cap=91.,Press=0.;
        double Drawn=0.,Shed=0.,Dry=0.,Pigment=0.,Laundered=0.;
        double WashedTea=0.;
        int Tone=0;
        double Part(int I)const
        {
            const bool Corner=(I%W==0||I%W==W-1)&&(I/W==0||I/W==H-1);
            return Cap*(Corner?.6:1.)/(N-1.6);
        }
        double X(int I)const{return ((I%W+.5)/W-.5)*Wide;}
        double Y(int I)const{return ((I/W+.5)/H-.5)*Long;}
        Mix Stored()const
        {
            Mix Q{};
            for(const auto& V:P)Q.Add(V.Wet);
            return Q;
        }
        double Limit()const{return 1.-.885*Press;}
        // A splash enters nearest the contact point, seeps laterally, then
        // drops from the low edge if the core can no longer take it.
        Mix Supply(Mix In,int Color,double Px,double Py,double Dt)
        {
            if(In.Ml<=0.)return In;
            double Best=0.;
            for(int Pass=1;Pass<=4 && In.Ml>1.e-10;Pass++){
                double K[N]{},Sum=0.;
                for(int I=0;I<N;++I){
                    const double R=Part(I),Spare=(std::max)(0.,R*Limit()-P[I].Wet.Ml);
                    const double Dx=Px-X(I),Dy=Py-Y(I);
                    const double Reach=(.94+Pass*.56);
                    const double Weight=1./(1.+(Dx*Dx+Dy*Dy)/(Reach*Reach));
                    const double CanTake=Spare*(.04+.94*Weight);
                    K[I]=CanTake*Weight*Weight;
                    Sum+=K[I];
                }
                if(Sum<1.e-8)break;
                const double Request=(std::min)(In.Ml,Dt*37.*(1.-.78*Press));
                for(int I=0;I<N;++I){
                    const double V=Bound(Request*K[I]/Sum,0.,Part(I)*Limit()-P[I].Wet.Ml);
                    if(V<=0.)continue;
                    const auto Q=In.Take(V);
                    if(Q.Dye>Best){Tone=Color;Best=Q.Dye;}
                    if(Q.Infusion>0. && !Tone)Tone=1;
                    P[I].Accept(Q,Color);
                    Drawn+=Q.Ml;
                }
            }
            return In;
        }
        // Move a mixture down its saturation gradient. The exact two-cell
        // equilibration factor prevents overshoot, even on a very slow frame.
        void Exchange(int I,int J,double Dt)
        {
            const double A=Part(I),B=Part(J);
            const double Diff=P[I].Wet.Ml/A-P[J].Wet.Ml/B;
            if(std::abs(Diff)<1.e-9)return;
            const int Hi=Diff>0.?I:J,Lo=Diff>0.?J:I;
            const double Q=std::abs(Diff)*A*B/(A+B)*(1.-std::exp(-6.1*Dt));
            auto Shot=P[Hi].Wet.Take(Q);
            P[Lo].Accept(Shot,P[Hi].Hue);
        }
        // Contact is given by a local patch and the film at that position.
        // Fibre-bound moisture in fabric or soil is much harder to recover.
        double Blot(int I,QFilm::Cell& C,double Dt,double Weight,double Speed)
        {
            if(I<0 || I>=N || Dt<=0. || Weight<=0.)return 0.;
            auto& A=P[I];
            const double S=Sat(A.Wet.Ml/Part(I));
            const double Available=Part(I)*Limit()-A.Wet.Ml;
            const double Touch=Sat(Weight),Rub=Sat(Speed/23.);
            const double T=Dt*Touch;
            const double Soft=C.Kind==7?.26:(C.Kind==5 || C.Kind==8)?.089:1.;
            const double Activity=1.-std::exp(-T*(1.4+14.6*Rub));
            if(C.Residue>.00003 && S>.006){
                const double Lift=Activity*Soft*Sat(7.*S)*(1.-.62*A.Wet.Ratio());
                const double Dye=C.Residue*Lift;
                if(Dye>A.Stain)A.Hue=C.Color;
                const double Taken=C.DryTea*Lift;
                C.DryTea-=Taken; A.DryTea+=Taken;
                if(Taken>0. && !Tone)Tone=1;
                C.Residue-=Dye;A.Stain+=Dye;
                Laundered+=Dye;
            }
            if(Available<1.e-8 || (C.Free.Ml<=0. && C.Held.Ml<=0.))return 0.;
            const double Draw=1.-std::exp(-T*(12.+14.*Rub)*std::sqrt(1.-S));
            const double Rate=T*(2.83+1.36*Rub)*std::sqrt(1.-S);
            Mix Q=C.Free.Take((std::min)(Available,(std::min)(C.Free.Ml*Draw,Rate)));
            // Keep some pore water in soil, felt and the open grain of wood.
            const double Trapped=QFilm::Area*QFilm::Material(C.Kind).Porosity*(.092+.062*(1.-Rub));
            const double Accessible=(std::max)(0.,C.Held.Ml-Trapped);
            const auto BoundQ=C.Held.Take((std::min)(Available-Q.Ml,Accessible*Draw*Soft*.65));
            Q.Add(BoundQ);
            if(Q.Dye>0. && (Q.Dye>A.Wet.Dye || Tone<=0))Tone=C.Color;
            if(Q.Infusion>0. && !Tone)Tone=1;
            A.Accept(Q,C.Color);
            C.Wake=Sat(C.Wake+Q.Ml*.77);
            Drawn+=Q.Ml;
            return Q.Ml;
        }
        // Saturated pores drip under their own weight. Squeezing reduces pore
        // volume and forces liquid out. A small fraction remains after wringing.
        template<class F> void Step(double Dt,double Compression,double GravityX,double GravityY,double Climate,F Output)
        {
            if(Dt<=0.)return;
            Press=Sat(Press+(Sat(Compression)-Press)*(1.-std::exp(-Dt*(Compression>Press?12.:7.14))));
            for(int Edge=0;Edge<2;Edge++){
                for(int I=0;I<N;++I)if((I%W)%2==Edge && (I%W)<W-1)Exchange(I,I+1,Dt);
                for(int I=0;I<N;++I)if((I/W)%2==Edge && I/W<H-1)Exchange(I,I+W,Dt);
            }
            for(int I=0;I<N;++I){
                auto& A=P[I];
                if(A.Wet.Ml<1.e-10)continue;
                const double R=Part(I);
                const double Low=Sat(.5+GravityX*X(I)/Wide+GravityY*Y(I)/Long);
                const double MaxVol=R*Limit()*(.939-.118*Low);
                if(A.Wet.Ml>MaxVol){
                    const double Freq=.83+14.7*Press+Low*.98;
                    const auto Q=A.Wet.Take((A.Wet.Ml-MaxVol)*(1.-std::exp(-Dt*Freq)));
                    if(Q.Ml>0.){
                        Shed+=Q.Ml;Output(I,Q,A.Hue);
                        const double Keep=std::exp(-.32*Q.Ml);
                        WashedTea+=A.DryTea*(1.-Keep); A.DryTea*=Keep;
                        A.Stain*=Keep;
                    }
                }
                const double Damp=Sat(A.Wet.Ml/R);
                const auto Q=A.Wet.Take(Climate*Dt*.00068*(1.-.46*Press)*std::sqrt(Damp));
                A.DryTea+=Q.Infusion;
                A.Stain+=Q.Dye+Q.TeaDose();Dry+=Q.Ml;Pigment+=Q.Dye;
            }
        }
        double Shade()const
        {
            double T=0.;
            for(const auto& V:P)T+=V.Stain+(V.Wet.Dye+V.Wet.TeaDose())*.32;
            return Sat(T/(T+1.2));
        }
    };
}
