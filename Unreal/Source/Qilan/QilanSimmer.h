#pragma once
#include "QilanMeniscus.h"

// Local, visual free-surface corrections. Source terms are sampled from the
// existing drink and burner solvers. No liquid, energy or foam is booked here.
// Coordinates in centimetres. Animation time remains in real seconds.
namespace QSimmer
{
using QPour::Bound;
using QPour::Sat;
using QPour::Circle;
constexpr int Rows=11,MaxSide=208,MaxSlots=32,Sides=9;
constexpr double Ring[Rows]={.143,.27,.445,.587,.734,.817,.884,.923,.957,.981,.9981};
inline double S(double Q){Q=Sat(Q);return Q*Q*(3.-2.*Q);}
inline double Sq(double X){return X*X;}
inline double Rnd(unsigned Key)
{
    // Independent, deterministic nucleation sites. No game RNG consumption.
    Key^=Key>>16;Key*=0x7feb352du;Key^=Key>>15;Key*=0x846ca68bu;Key^=Key>>16;
    return double(Key>>8)*(1./16777216.);
}
struct Vec
{
    double X=0.,Y=0.,Z=0.;
    Vec operator+(Vec V)const{return {X+V.X,Y+V.Y,Z+V.Z};}
    Vec operator-(Vec V)const{return {X-V.X,Y-V.Y,Z-V.Z};}
    Vec operator*(double V)const{return {X*V,Y*V,Z*V};}
    double Dot(Vec V)const{return X*V.X+Y*V.Y+Z*V.Z;}
    Vec Cross(Vec V)const{return {Y*V.Z-Z*V.Y,Z*V.X-X*V.Z,X*V.Y-Y*V.X};}
    Vec Unit()const{return (*this)*(1./std::sqrt((std::max)(1.e-18,Dot(*this))));}
};
struct Inputs
{
    double Celsius=0.,Excess=0.,Ml=0.,Distance=0.,ArrivalAge=10.,Nz=1.;
    bool Stove=false,Heating=false,Protected=false,Pouring=false,Pearled=false;
};
struct Frame
{
    double Pressure=0.,Intensity=0.,Clock=0.,Period=0.;
    bool Stove=false,Pearled=false;
    // State has value members only. A disappearing effect receives one
    // clean repaint, so there are no suspended beads on a settled drink.
    template<class State>
    bool Read(State& Cache,const Inputs& Q,double Now)
    {
        Stove=Q.Stove;Pearled=Q.Pearled;
        const double Far=Stove?336.:202.;
        const double Dt=Cache.Last<0.?0.:Bound(Now-Cache.Last,0.,.56);
        Cache.Last=Now;
        if(Q.Protected || Q.Celsius<=61. || Q.Ml<=.002 || Q.Nz<=.51 || Q.Distance>=Far)
        {
            Cache.Power=0.;return false;
        }
        // The residual rate of *surface evaporation* was subtracted on the
        // stove. A warm drink on the table must not look like a boiling pot.
        const double Flux=std::sqrt(Sat(Q.Excess/.747));
        const double Boiling=Stove?Flux*S((Q.Celsius-96.2)/3.45):0.;
        const double Escape=Stove && Q.Heating?.219*S((Q.Celsius-69.)/26.):0.;
        const double Arrival=S((Q.Celsius-61.)/18.)*
            (1.-S((Q.ArrivalAge-.03)/2.35))*(Stove?.123:.153);
        const double Target=(std::max)(Boiling,(std::max)(Arrival,Escape));
        if(!Cache.Active || Target>=Cache.Power || Dt>.48)Cache.Power=Target;
        else Cache.Power=Target+(Cache.Power-Target)*std::exp(-Dt*6.87);
        if(Cache.Power<.007){Cache.Power=0.;return false;}
        const double Fall=1.-S((Q.Distance-.48*Far)/(.52*Far));
        Pressure=Cache.Power;
        Intensity=Cache.Power*Fall*S((Q.Nz-.51)/.44)*S((Q.Ml-.002)/(Stove?6.9:1.9))*(Q.Pouring?.35:1.);
        if(Intensity<.004)return false;
        Cache.Clock+=Dt*(.407+.593*Pressure);
        Clock=Cache.Clock;
        Period=1./(Q.Distance<137.?(Stove?38.:24.):Q.Distance<220.?23.:12.);
        return true;
    }
};
struct Dot
{
    double X=0.,Y=0.,H=0.,Z=0.,Bias=0.,Weight=0.,DX=0.,DY=0.;
};
struct Event
{
    double X=0.,Y=0.,R=0.,H=0.,Out=0.,Ring=0.,Light=0.,Phase=0.;
};
struct Wave
{
    double Kx=0.,Ky=0.,Phase=0.,Amplitude=0.;
    void Set(double K,double Phi,double Value,double T,double Depth)
    {
        Kx=K*std::cos(Phi);Ky=K*std::sin(Phi);
        // Gravity-capillary dispersion tanh(k d), water at cooking temperature.
        const double Omega=std::sqrt((980.665*K+61.*K*K*K)*std::tanh(K*Depth));
        Phase=std::fmod(1.717*Phi-Omega*T,2.*Circle);Amplitude=Value;
    }
};
struct FGrid
{
    // The actor owns one of these and reuses it across all servings.
    // No growth with elapsed time, frame count or number of boils.
    Dot Nodes[1+Rows*MaxSide];
    Event Spots[MaxSlots];
    double Angle[MaxSide+1];
    Vec Center,Normal,U,V;
    int Width=0,Slots=0;
    double Radius=0.,Depth=0.,Lid=0.,Amplitude=0.,Strength=0.,Mean=0.,Area=0.;
    Wave Mode[3];
    static double RadiusAt(const QPour::Form& Form,double Z)
    {
        if(Z<Form.P[0].H || Z>Form.Rim().H)return 0.;
        for(int I=1;I<Form.N;++I)
            if(Z<=Form.P[I].H)
            {
                const auto& A=Form.P[I-1];const auto& B=Form.P[I];
                return A.R+(B.R-A.R)*Sat((Z-A.H)/(B.H-A.H));
            }
        return Form.Rim().R;
    }
    int Index(int Row,int Column)const{return 1+Row*Width+Column;}
    Vec At(double X,double Y,double H)const{return Center+U*X+V*Y+Normal*H;}
    static double Det(const Dot& A,const Dot& B){return A.X*B.Y-A.Y*B.X;}
    // Return the actual triangle height, not a second analytic approximation.
    // The existing cap uses a centre fan followed by pairs of triangles
    // across outer-left to inner-right diagonals.
    double Sample(double X,double Y)const
    {
        double Q=std::atan2(Y,X);
        if(Q<Angle[0])Q+=2.*Circle;
        int A=0,B=Width;
        while(B-A>1){const int I=(A+B)/2;if(Angle[I]<=Q)A=I;else B=I;}
        if(B==Width)B=0;
        const auto& L=Nodes[Index(Rows-1,A)];const auto& R=Nodes[Index(Rows-1,B)];
        const double D=Det(L,R);
        if(D<=1.e-11)return Nodes[0].H;
        const double P=Ring[Rows-1]*(X*R.Y-Y*R.X)/D;
        const double T=Ring[Rows-1]*(Y*L.X-X*L.Y)/D;
        const double Sum=P+T;
        if(Sum<=Ring[0])return Nodes[0].H*(1.-Sum/Ring[0])+
            (Nodes[Index(0,A)].H*P+Nodes[Index(0,B)].H*T)/Ring[0];
        int I=1;while(I<Rows-1 && Sum>Ring[I])++I;
        const double Lo=Ring[I-1],Hi=Ring[I],F=Sat((Sum-Lo)/(Hi-Lo));
        const auto* In=Nodes+Index(I-1,0);const auto* Out=Nodes+Index(I,0);
        if(T>=(1.-F)*Lo)return In[B].H*(1.-F)+Out[A].H*(P/Hi)+Out[B].H*(F-P/Hi);
        return In[A].H*((1.-F)-T/Lo)+In[B].H*(T/Lo)+Out[A].H*F;
    }
    void Sites(const Frame& Heat,unsigned Id)
    {
        Slots=Heat.Stove?MaxSlots:8;
        const double Steady=Heat.Stove?1.:.72;
        for(int I=0;I<Slots;++I)
        {
            Event& J=Spots[I];
            const unsigned Key=Id*10837u+unsigned(I)*373u+55u;
            const double Rate=1.52+1.18*Rnd(Key+7);
            const double Time=Heat.Clock*Rate+Rnd(Key+3);
            const double Age=Time-std::floor(Time);
            const double Phase=I*2.39996323+.14*Rnd(Key+4)+Id*.517;
            const double Distance=Radius*(Heat.Pearled?.771:1.)*(.125+.689*std::sqrt((I+.124)/Slots));
            // The site remains fixed through a birth and collapse. Cycle
            // variation changes the next pocket of released gas only.
            const double X=std::cos(Phase),Y=std::sin(Phase);
            const double Drift=Age*Age*Radius*.017;
            J.X=X*Distance-Y*Drift;J.Y=Y*Distance+X*Drift;J.Phase=Age;
            const double EventGain=.676+.324*Rnd(Key+unsigned(std::floor(Time))*1063u);
            const double Gate=Sat((Strength-Rnd(Key+2)*.674+.095)/.115);
            const double Grow=S(Age/.403);
            const double Break=1.-S((Age-.462)/.122);
            const double Volume=(std::min)((std::min)(.423,.078*Radius),.629*Depth);
            const double Size=Volume*EventGain*(.434+.566*Rnd(Key+6))*(.48+.52*Strength)*Gate*Steady;
            J.R=Size*Grow*std::sqrt(Break);
            J.H=J.R*(.535+.341*Rnd(Key+5))*Break;
            J.Light=(.442+.441*Rnd(Key+8))*Grow*Break;
            const double A=Sat((Age-.482)/.518);
            J.Out=Size*(.27+A*4.37);
            J.Ring=Size*.137*S(A*6.4)*Sq(1.-A);
        }
    }
    void Shape(Dot& D,double Weight)const
    {
        D.Weight=Weight;D.DX=D.DY=D.Bias=0.;
        if(Weight<=0.)return;
        for(const auto& M:Mode)
        {
            const double A=M.Kx*D.X+M.Ky*D.Y+M.Phase;
            const double C=M.Amplitude*std::cos(A);
            D.Bias+=M.Amplitude*std::sin(A);D.DX+=M.Kx*C;D.DY+=M.Ky*C;
        }
        // A handful of the largest events send an outgoing ring across
        // the parent mesh. A narrow analytic crest also tilts its normals.
        for(int I=1;I<Slots;I+=4)
        {
            const auto& J=Spots[I];
            if(J.Ring<.0001)continue;
            const double X=D.X-J.X,Y=D.Y-J.Y;
            const double R2=X*X+Y*Y;
            if(R2>Sq(J.Out+1.2))continue;
            const double R=std::sqrt(R2+.00001);
            const double T=R-J.Out;
            const double H=J.Ring*std::exp(-Sq(T)*9.36);
            const double G=-18.72*T*H/R;
            D.Bias+=H;D.DX+=X*G;D.DY+=Y*G;
        }
    }
    static bool Inside(const QPour::Form& Form,Vec P,double Margin)
    {
        const double R=RadiusAt(Form,P.Z)-Margin;
        return R>0. && P.X*P.X+P.Y*P.Y<R*R;
    }
    // Read the triangulated cap that was generated from the hydrostatic
    // section, retaining the original contact line and all incoming ripples.
    template<class ReadPoint,class MovePoint>
    bool Build(const Frame& Heat,const QPour::Form& Form,unsigned Id,Vec Origin,
               Vec N,int Count,ReadPoint Read,MovePoint Move)
    {
        if(Count<3 || Count>MaxSide || Form.N<2)return false;
        Center=Origin;Normal=N;Width=Count;
        Depth=Center.Z-Form.P[0].H;Lid=Form.Rim().H-Center.Z;
        if(Depth<=.024 || Lid<=.045)return false;
        U=(Vec{1.,0.,0.}-N*N.X).Unit();V=N.Cross(U);
        const int Size=1+Rows*Width;
        for(int I=0;I<Size;++I)
        {
            Dot& D=Nodes[I];
            const Vec P=Read(I),T=P-Center;
            D.X=T.Dot(U);D.Y=T.Dot(V);D.H=T.Dot(N);D.Z=P.Z;
        }
        Radius=Form.Radius;
        for(int I=0;I<Width;++I)
        {
            const Dot& L=Nodes[Index(Rows-1,I)];
            const Dot& R=Nodes[Index(Rows-1,(I+1)%Width)];
            const double D=Det(L,R);
            if(D< -1.e-9)return false;
            const double Len=std::sqrt(Sq(R.X-L.X)+Sq(R.Y-L.Y));
            if(Len>1.e-6)Radius=(std::min)(Radius,D/Len);
            double A=std::atan2(L.Y,L.X);
            if(I && A<Angle[0]-1.e-9)A+=2.*Circle;
            Angle[I]=A;
        }
        Angle[Width]=Angle[0]+2.*Circle;
        Strength=Heat.Intensity*S((Depth-.024)/.31)*S((Lid-.045)/.3)*S((Radius-.4)/1.4);
        if(Strength<.004)return false;
        Sites(Heat,Id);
        Amplitude=(Heat.Stove?.114:.053)*Strength;
        const double Phase=Rnd(Id+9)*2.*Circle;
        Mode[0].Set(.78,Phase,Amplitude*.47,Heat.Clock,Depth);
        Mode[1].Set(1.224,Phase+1.919,Amplitude*.31,Heat.Clock,Depth);
        Mode[2].Set(1.53,Phase+3.724,Amplitude*.22,Heat.Clock,Depth);
        for(int I=0;I<Size;++I)
        {
            const double W=I?Ring[(I-1)/Width]:0.;
            const Vec P=Read(I);
            const double Edge=RadiusAt(Form,P.Z)-std::sqrt(P.X*P.X+P.Y*P.Y);
            const double Mask=(1.-S((W-(Heat.Pearled?.43:.67))/.235))*S((P.Z-Form.P[0].H-.01)/.31)*
                     S((Form.Rim().H-P.Z-.021)/.31)*S((Edge-.05)/.54);
            Shape(Nodes[I],Mask);
        }
        // The integral of a linear triangle is its projected area times
        // the mean at the vertices. Subtract only in the moving region.
        double Bias=0.,Weight=0.;
        Area=0.;
        const auto Integrate=[&](const Dot& A,const Dot& B,const Dot& C)
        {
            const double F=.5*std::abs((B.X-A.X)*(C.Y-A.Y)-(C.X-A.X)*(B.Y-A.Y));
            Bias+=F*(A.Bias*A.Weight+B.Bias*B.Weight+C.Bias*C.Weight);
            Weight+=F*(A.Weight+B.Weight+C.Weight);
            Area+=F;
        };
        for(int I=0;I<Width;++I)
        {
            const int J=(I+1)%Width;
            Integrate(Nodes[0],Nodes[Index(0,I)],Nodes[Index(0,J)]);
            for(int R=1;R<Rows;++R)
            {
                auto* A=Nodes+Index(R-1,0);auto* B=Nodes+Index(R,0);
                Integrate(B[I],B[J],A[J]);Integrate(B[I],A[J],A[I]);
            }
        }
        if(Weight<.001)return false;
        Mean=Bias/Weight;
        // One common limiter keeps the integral zero near a sloped wall.
        double Gain=1.;
        for(int I=0;I<Size;++I)
        {
            const auto& D=Nodes[I];
            if(D.Weight<=0.)continue;
            const double Offset=(D.Bias-Mean)*D.Weight;
            while(!Inside(Form,At(D.X,D.Y,D.H+Offset*Gain),.004))
            {
                Gain*=.5;
                if(Gain<.012)return false;
            }
        }
        for(int I=0;I<Size;++I)
        {
            auto& D=Nodes[I];
            if(D.Weight<=0.)continue;
            const double Offset=(D.Bias-Mean)*D.Weight*Gain;
            D.H+=Offset;
            Move(I,Offset,(U*D.DX+V*D.DY)*(D.Weight*Gain));
        }
        return true;
    }
    // A vapour interface, not an extra parcel of liquid. Seat each radial
    // foot on the moving triangle directly beneath it. Keep the topology
    // constant through the birth, expansion and rupture of each pocket.
    template<class EmitPoint,class EmitFace>
    int Crowns(const QPour::Form& Form,EmitPoint Emit,EmitFace Face)const
    {
        int Visible=0;
        const Vec Rest=At(0.,0.,Nodes[0].H);
        for(int K=0;K<Slots;++K)
        {
            const auto& J=Spots[K];
            bool Show=J.R>.014 && J.H>.0045;
            Vec P[2*Sides+1],N[2*Sides+1];
            if(Show)
            {
                P[0]=At(J.X,J.Y,Sample(J.X,J.Y)+J.H);N[0]=Normal;
                Show=Inside(Form,P[0],.014);
                for(int I=0;Show && I<Sides;++I)
                {
                    const double A=I*(2.*Circle/Sides)+K*.7163;
                    const double X=std::cos(A),Y=std::sin(A);
                    const Vec D=U*X+V*Y;
                    for(int L=0;L<2;++L)
                    {
                        const int IndexV=1+I+L*Sides;
                        const double R=(L?1.:.761)*J.R;
                        const double Ux=J.X+X*R,Vy=J.Y+Y*R;
                        P[IndexV]=At(Ux,Vy,Sample(Ux,Vy)+(L?-.002:.615*J.H));
                        N[IndexV]=(Normal+D*((L?3.52:1.23)*J.H/J.R)).Unit();
                        if(!Inside(Form,P[IndexV],.014)){Show=false;break;}
                    }
                }
            }
            if(Show)++Visible;
            const int First=Emit(Show?P[0]:Rest,Normal,.05,Show?J.Light:0.);
            for(int I=1;I<=2*Sides;++I)
                Emit(Show?P[I]:Rest,Show?N[I]:Normal,I>Sides?.9:.41,Show?J.Light:0.);
            for(int I=0;I<Sides;++I)
            {
                const int A=First+1+I,B=First+1+(I+1)%Sides;
                Face(First,A,B);Face(A+Sides,B+Sides,B);Face(A+Sides,B,A);
            }
        }
        return Visible;
    }
};
}
