#pragma once
// Passive tea leaves for the two Hasami cups, in vessel cm, mL, seconds.
// Reads QPour::Form, volume and discharge. Never modifies the authoritative mix.
#include "QilanMeniscus.h"

namespace QTeaLeaves
{
    using QPour::Bound;
    using QPour::Sat;
    struct Vec
    {
        double X=0.,Y=0.,Z=0.;
        Vec operator+(Vec A)const{return {X+A.X,Y+A.Y,Z+A.Z};}
        Vec operator-(Vec A)const{return {X-A.X,Y-A.Y,Z-A.Z};}
        Vec operator*(double S)const{return {X*S,Y*S,Z*S};}
        double Dot(Vec A)const{return X*A.X+Y*A.Y+Z*A.Z;}
        Vec Cross(Vec A)const{return {Y*A.Z-Z*A.Y,Z*A.X-X*A.Z,X*A.Y-Y*A.X};}
        double Len2()const{return Dot(*this);}
        Vec Unit()const{return *this*(1./std::sqrt((std::max)(1.e-18,Len2())));}
        Vec Limit(double N)const{return Len2()>N*N?Unit()*N:*this;}
        Vec Planar()const{return {X,Y,0.};}
    };
    inline Vec Along(Vec V,Vec N){return V-N*V.Dot(N);}
    constexpr Vec Vertical{0.,0.,1.};
    struct Leaf
    {
        Vec P{},V{},A{1.,0.,0.},B{0.,1.,0.},Spin{};
        double Span=.44,Width=.112,Chirality=1.,Density=1.,Wet=0.,Open=0.,Air=1.,Reserve=7.;
        bool InCup=true;
        // Shell contains the same centre rib, folded edges and camber used for display.
        double Length()const{return Span*(.46+.54*Open);}
        double Breadth()const{return Width*(.37+.63*Open);}
        double Curl()const{return .023+.070*(1.-Open);}
        Vec Vertex(double T,double S)const
        {
            const double Tip=1.-T*T;
            const double W=Breadth()*(.072+.928*Tip)*(1.+.12*T);
            return P+A*(Length()*T)+B*(W*S+Chirality*.034*Tip)
                +A.Cross(B)*(Curl()*(T*T-.41)+W*(.32*S*S+.37*Chirality*S*T));
        }
        void Turn(double Dt)
        {
            A=(A+Spin.Cross(A)*Dt).Unit();
            B=Along(B+Spin.Cross(B)*Dt,A).Unit();
        }
        // A support box bounds every point of the continuous folded blade.
        Vec Extent()const
        {
            const double L=Length(),W=1.12*Breadth()+.034,H=.60*Curl()+.70*1.12*Breadth();
            const Vec C=A.Cross(B);
            return {L*std::abs(A.X)+W*std::abs(B.X)+H*std::abs(C.X),
                    L*std::abs(A.Y)+W*std::abs(B.Y)+H*std::abs(C.Y),
                    L*std::abs(A.Z)+W*std::abs(B.Z)+H*std::abs(C.Z)};
        }
    };
    inline double Bore(const QPour::Form& Cup,double Z)
    {
        for(int I=1;I<Cup.N;++I)if(Z<=Cup.P[I].H)
        {
            const auto& L=Cup.P[I-1];const auto& H=Cup.P[I];
            return L.R+(H.R-L.R)*Sat((Z-L.H)/(H.H-L.H));
        }
        return Cup.Rim().R;
    }
    // While leaving a Hasami, the trailing edge still has to clear its
    // rolled 40 mm rim. Continue to support the whole blade until it has
    // moved outside. P, V and orientation are relative to the moving cup.
    inline bool AboveLip(Leaf& F,const QPour::Form& Cup)
    {
        const Vec E=F.Extent();
        const double HalfWidth=std::sqrt(E.X*E.X+E.Y*E.Y);
        const double Outer=Cup.Rim().R+.24+HalfWidth;
        if(F.P.Planar().Len2()>Outer*Outer)return false;
        const double Clearance=Cup.Rim().H+.112+E.Z;
        if(F.P.Z<Clearance)
        {
            F.P.Z=Clearance;F.V.Z=(std::max)(0.,F.V.Z);
        }
        return true;
    }
    struct Sample
    {
        Vec N=Vertical,Up=Vertical,Acceleration{},Angular{},Out{};
        double Ml=0.,H=0.,Celsius=20.,Discharged=0.;
    };
    struct Batch
    {
        // Aggregate all parcels caught in this simulation step. Not a timer or animation.
        double Ml=0.,Heat=0.;
        Vec Point{},Velocity{};
        void Feed(Vec At,Vec V,double Volume,double Degrees)
        {
            if(!(Volume>1.e-8))return;
            Point=Point+At*Volume;Velocity=Velocity+V.Limit(510.)*Volume;
            Heat+=Bound(Degrees,0.,100.)*Volume;Ml+=Volume;
        }
    };
    struct Cup
    {
        static constexpr int Limit=16;
        Leaf L[Limit]{};
        int Count=0;
        Batch Input{};
        Vec Axis{},Jet{},SwirlAxis{},LastUp=Vertical,LastNormal=Vertical;
        double Rush=0.,Heat=20.,Extracted=0.,LastMl=0.,Still=0.;
        bool Sleeping=false;
        // Monotone Hasami bore. An enclosed blade cannot slip through a tapered wall.
        static bool Constrain(Leaf& F,const QPour::Form& Shape,bool Exit)
        {
            const Vec E=F.Extent();
            const double Floor=Shape.P[0].H+E.Z+.012,Top=Shape.Rim().H;
            bool Touch=false;
            if(F.P.Z<Floor)
            {
                F.P.Z=Floor;F.V.Z=(std::max)(0.,F.V.Z);Touch=true;
            }
            if(!Exit && F.P.Z>Top-E.Z-.012)
            {
                F.P.Z=Top-E.Z-.012;F.V.Z=(std::min)(0.,F.V.Z);
            }
            const double R=Bore(Shape,F.P.Z-E.Z)-std::sqrt(E.X*E.X+E.Y*E.Y)-.025;
            const Vec Flat=F.P.Planar();
            if(Flat.Len2()>R*R)
            {
                const Vec Wall=Flat.Unit();
                F.P=F.P-Wall*(std::sqrt(Flat.Len2())-R);
                F.V=F.V-Wall*(std::max)(0.,F.V.Dot(Wall));
                Touch=true;
            }
            return Touch;
        }
        void Seed(const QPour::Form& Shape,bool Brewed,double H,double Ml)
        {
            *this=Cup{};
            if(Shape.N<2 || Shape.Rim().R<2. || Shape.P[0].R<1. || Shape.Rim().H-Shape.P[0].H<2.)return;
            for(int I=1;I<Shape.N;++I)if(Shape.P[I].R<Shape.P[I-1].R)return;
            Count=Brewed?7:9;LastMl=Ml;
            for(int I=0;I<Count;++I)
            {
                Leaf& F=L[I];
                const double A=2.39996322973*I+(Brewed?.27:1.63),Q=A+1.665+.19*(I%3);
                F.A={std::cos(Q),std::sin(Q),0.};F.B=Vertical.Cross(F.A);
                F.Span=.36+.044*((I*3)%7);F.Width=.084+.011*(I%5);
                F.Chirality=I%2?1.:-1.;
                F.Density=(I%3==0?.990:1.024+.012*(I%4));
                const bool Floating=Brewed && I%3==0;
                const double R=Floating?1.38+.14*I:.31+.118*I;
                F.Wet=F.Open=Brewed?1.:0.;F.Air=Brewed?0.:1.;
                F.Reserve=Brewed?1.8:11.8+.45*(I%4);
                F.P={R*std::cos(A),R*std::sin(A),Floating?H-.03:Shape.P[0].H};
                Constrain(F,Shape,false);
            }
            Sleeping=true;
        }
        bool Catch(Leaf F,const QPour::Form& Shape)
        {
            int Index=0;
            while(Index<Count && L[Index].InCup)++Index;
            if(Index>=Limit)return false;
            if(Index==Count)++Count;
            F.InCup=true;F.V=F.V.Limit(65.);
            Constrain(F,Shape,false);
            L[Index]=F;Sleeping=false;Still=0.;
            return true;
        }
        // Step returns an exit mask exactly once, after the entire blade clears the lip.
        unsigned Step(const QPour::Form& Shape,const Sample& S,double Dt,double Room)
        {
            // Emit an increment exactly once, including the early sleep path.
            Extracted=0.;
            if(Count==0 || !(Dt>0.) || !std::isfinite(Dt))return 0;
            Dt=(std::min)(Dt,.50);
            const double Old=LastMl;LastMl=S.Ml;
            const bool Wake=Input.Ml>0. || S.Discharged>0. || std::abs(Old-S.Ml)>.0001 ||
                            S.Acceleration.Len2()>1. || S.Angular.Len2()>.0025 ||
                            (LastUp-S.Up).Len2()>1.e-7 || (LastNormal-S.N).Len2()>1.e-7;
            if(Wake){LastUp=S.Up;LastNormal=S.N;}
            if(!Wake && Sleeping)return 0;
            Sleeping=false;
            if(Wake)Still=0.;else Still+=Dt;
            Room=Bound(Room,0.,S.Ml);
            const bool Fed=Input.Ml>1.e-8;
            if(Fed)
            {
                const Vec Landing=Input.Point*(1./Input.Ml);
                const Vec Flow=Input.Velocity*(1./Input.Ml);
                const double Speed=Bound(-Flow.Dot(S.N),0.,480.);
                const double Depth=Bound((Landing.Dot(S.N)-S.H)/(std::max)(.1,S.Up.Dot(S.N)),0.,6.);
                Axis=Landing-S.Up*Depth;
                Jet=Along(Flow,S.N).Limit(125.);
                SwirlAxis=Along(Axis,S.N).Cross(Jet);
                const double Momentum=(Input.Ml/Dt)*std::sqrt(Speed*Speed+2.*QPour::Gravity*Depth);
                Rush+=(Bound(.22*std::sqrt(Momentum),0.,54.)-Rush)*(1.-std::exp(-Dt*25.));
                Heat=Input.Heat/Input.Ml;
            }
            Input={};
            const int Steps=(std::max)(1,int(std::ceil(Dt*120.)));
            const double H=Dt/Steps;
            const Vec Low=(S.N*-1.).Planar().Unit();
            const double Drain=Bound(S.Discharged/Dt,0.,260.);
            unsigned Released=0;
            double MaxV=0.,Change=0.;
            for(int J=0;J<Steps;++J)
            {
                if(!Fed)Rush*=std::exp(-5.7*H);
                Heat+=(S.Celsius-Heat)*(1.-std::exp(-2.5*H));
                const double Temp=Sat((Heat-18.)/70.);
                for(int I=0;I<Count;++I)
                {
                    Leaf& F=L[I];if(!F.InCup)continue;
                    const double Depth=S.H-F.P.Dot(S.N);
                    const double Immersed=S.Ml>.002?Sat(.5+Depth/.12):0.;
                    const double Delta=Immersed*H;
                    F.Wet+=(1.-F.Wet)*(1.-std::exp(-Delta*(2.3+6.*Temp)));
                    const double Unroll=(1.-F.Open)*(1.-std::exp(-Delta*(.49+1.87*Temp)));
                    F.Open+=Unroll;
                    F.Air*=std::exp(-Delta*(.22+.33*Temp));
                    const double Potential=F.Reserve*(1.-std::exp(-Delta*(.065+.41*Temp)*F.Wet*(.62+.38*F.Open)));
                    const double Brew=(std::min)(Room,Potential);
                    F.Reserve-=Brew; Room-=Brew; Extracted+=Brew;
                    Change+=Brew+Unroll;
                    const Vec Radial=Along(F.P-Axis,S.N);
                    const double R2=Radial.Len2();
                    const double Core=std::exp(-R2/(.28+.33*Sat(Depth/3.)));
                    const double Return=std::exp(-R2/7.1)*(1.-Core);
                    const double Bottom=Sat((F.P.Z-Shape.P[0].H)/1.2);
                    const double Helix=Bound(SwirlAxis.Dot(S.N)*.008,-.56,.56);
                    const Vec Field=(S.N*(.74*Return-Core)+Radial.Unit()*((.83-Bottom)*Return)
                         +S.N.Cross(Radial).Unit()*(Return*Helix)+Jet*(.0035*Core))*Rush;
                    const bool Inverted=S.Up.Z<-.15;
                    const double Edge=F.P.Dot(Low);
                    const bool Exit=Inverted || (Drain>.001 && Edge>Shape.Rim().R*.50 &&
                                   F.P.Z>Shape.Rim().H-1.38 && (Depth>-.26 || F.Wet>.5));
                    const Vec ToLip=Low*Shape.Rim().R+Vertical*Shape.Rim().H-F.P;
                    const Vec Current=Field+ToLip.Unit()*(std::sqrt(Drain)*2.54*Sat(.25+Immersed))
                        -S.Angular.Cross(F.P)*.39+Along(Vertical,S.N)*(-4.4);
                    const double Rho=F.Density-.174*F.Air;
                    const Vec BodyG=(S.Up*(-QPour::Gravity)-S.Acceleration.Limit(980.))*(1.-Immersed/Rho);
                    const double Drag=1.43+Immersed*(12.+7.*F.Open);
                    const Vec Force=BodyG+Current*(Drag*Immersed);
                    const double K=std::exp(-Drag*H);
                    F.V=F.V*K+Force*((1.-K)/Drag);
                    // The same outflow that releases water can entrain a blade at the low lip.
                    if(Exit && !Inverted)
                        F.V=F.V+(S.Out.Limit(108.)+Vertical*13.-F.V)*(1.-std::exp(-H*18.));
                    F.V=F.V.Limit(170.);
                    F.P=F.P+F.V*H;
                    const Vec Face=F.A.Cross(F.B);
                    const Vec Tilt=Face.Cross(S.N)*(Face.Dot(S.N)<0.?-1.:1.);
                    const Vec Rotation=Radial.Unit().Cross(S.N)*(Rush*Core*.41)
                         +S.N*(Rush*.063*Return*F.Chirality)+Tilt*(4.3*Immersed)-S.Angular*.37;
                    F.Spin=(F.Spin+(Rotation-F.Spin)*(1.-std::exp(-H*9.))).Limit(13.);
                    F.Turn(H);
                    if(Constrain(F,Shape,Exit))
                    {
                        F.V=F.V*std::exp(-H*14.);F.Spin=F.Spin*std::exp(-H*15.);
                    }
                    if(Exit && F.P.Z-F.Extent().Z>Shape.Rim().H+.112)
                    {
                        F.InCup=false;Released|=1u<<I;
                    }
                    MaxV=(std::max)(MaxV,F.V.Len2()+F.Spin.Len2());
                }
            }
            if(!Wake && Still>1. && Rush<.06 && ((MaxV<.001 && Change<.008*Dt) || Still>13.))
            {
                Sleeping=true;
                for(int I=0;I<Count;++I){L[I].V={};L[I].Spin={};}
            }
            return Released;
        }
    };
}
