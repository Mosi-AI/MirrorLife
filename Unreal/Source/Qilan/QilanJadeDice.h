#pragma once
// Two identical ivory dice in a closed cylindrical tumbler. World units
// are centimetres and seconds, relative to the inside of the floor. The
// same rotation puts the coloured pips on screen and determines the roll.
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace QJade
{
struct V3
{
    double X=0.,Y=0.,Z=0.;
    V3 operator+(V3 B) const{return {X+B.X,Y+B.Y,Z+B.Z};}
    V3 operator-(V3 B) const{return {X-B.X,Y-B.Y,Z-B.Z};}
    V3 operator*(double K) const{return {X*K,Y*K,Z*K};}
    double Dot(V3 B)const{return X*B.X+Y*B.Y+Z*B.Z;}
    V3 Cross(V3 B)const{return {Y*B.Z-Z*B.Y,Z*B.X-X*B.Z,X*B.Y-Y*B.X};}
    double Length()const{return std::sqrt(Dot(*this));}
    V3 Unit()const{const double L=Length();return L>1.e-10?(*this)*(1./L):V3{};}
};
struct Spin3
{
    V3 XYZ;
    double W=1.;
    static Spin3 Axis(V3 N,double Angle)
    {return {N*std::sin(.5*Angle),std::cos(.5*Angle)};}
    Spin3 operator*(const Spin3& B)const
    {return {B.XYZ*W+XYZ*B.W+XYZ.Cross(B.XYZ),W*B.W-XYZ.Dot(B.XYZ)};}
    Spin3 Unit()const
    {const double S=1./std::sqrt(W*W+XYZ.Dot(XYZ));return {XYZ*S,W*S};}
    V3 Rotate(V3 V)const{return V+XYZ.Cross(XYZ.Cross(V)+V*W)*2.;}
};
struct Stone
{
    V3 P,U,Omega;
    Spin3 Q;
    static constexpr double H=.6900,Bevel=.159,Core=H-Bevel;
    // Approximate inertia of a unit-mass 13.8 mm filleted cube.
    static constexpr double InvI=3.236;
    using Axes=std::array<V3,3>;
    Axes Basis()const{return {Q.Rotate({1.,0.,0.}),Q.Rotate({0.,1.,0.}),Q.Rotate({0.,0.,1.})};}
    int Top(V3* Normal=nullptr)const
    {
        const auto A=Basis();
        constexpr int Pip[3]={3,2,1};
        int TopAxis=0;
        for(int I=1;I<3;++I)if(std::abs(A[I].Z)>std::abs(A[TopAxis].Z))TopAxis=I;
        const V3 N=A[TopAxis];
        if(Normal)*Normal=N.Z<0.?N*(-1.):N;
        return N.Z<0.?7-Pip[TopAxis]:Pip[TopAxis];
    }
    bool Down()const
    {
        V3 N;Top(&N);
        return std::abs(P.Z-H)<.019 && N.Z>.99954 && U.Dot(U)<9. && Omega.Dot(Omega)<5.5;
    }
    void Rest()
    {
        V3 Normal;Top(&Normal);
        const V3 Tilt=Normal.Cross({0.,0.,1.});
        Q=(Spin3{Tilt,1.+Normal.Z}.Unit()*Q).Unit();
        U=Omega=V3{};P.Z=H;
    }
    void Integrate(double Dt)
    {
        U.Z-=980.665*Dt;
        U=U*(1.-.55*Dt);Omega=Omega*(1.-1.1*Dt);
        P=P+U*Dt;
        const double R=Omega.Length();
        if(R>1.e-10)Q=(Spin3::Axis(Omega*(1./R),R*Dt)*Q).Unit();
    }
    V3 Velocity(V3 Arm)const{return U+Omega.Cross(Arm);}
    static double Mass(V3 Arm,V3 N){const V3 T=Arm.Cross(N);return 1.+InvI*T.Dot(T);}
    void Impulse(V3 Arm,V3 J){U=U+J;Omega=Omega+Arm.Cross(J)*InvI;}
    static V3 Corner(const Axes& A,int I)
    {
        return A[0]*((I&1)?Core:-Core)+A[1]*((I&2)?Core:-Core)+A[2]*((I&4)?Core:-Core);
    }
    static double Radius(const Axes& A,V3 N)
    {return Bevel+Core*(std::abs(A[0].Dot(N))+std::abs(A[1].Dot(N))+std::abs(A[2].Dot(N)));}
    static V3 Support(const Axes& A,V3 N)
    {
        V3 R=N*Bevel;
        for(const V3 V:A)
        {
            const double T=V.Dot(N);
            if(std::abs(T)>.0007)R=R+V*(T>0.?Core:-Core);
        }
        return R;
    }
};

struct Dome
{
    static constexpr double Rim=3.405,Lid=3.320,OriginY=-1.8,Floor=.4;
    static constexpr double Dt=1./420.;
    Stone A[2]{};
    bool Shaking=false;
    int Spins=0,SoundId=0,Hits=0,Pairs=0,TopHits=0,RimHits=0,FloorHits=0,Pulses=0;
    double Age=0.,Carry=0.,Quiet=0.,NextKick=0.,LastClick=0.,Strength=0.;
    std::uint32_t Seed=1;
    Dome()
    {
        constexpr double Rad=.017453292519943295;
        A[0].P={-1.30,.30,Stone::H};A[1].P={1.20,.10,Stone::H};
        A[0].Q=Spin3::Axis({0.,0.,1.},13.*Rad)*Spin3::Axis({0.,1.,0.},-90.*Rad);
        A[1].Q=Spin3::Axis({0.,0.,1.},-23.*Rad)*Spin3::Axis({1.,0.,0.},-90.*Rad);
    }
    double Sample()
    {
        Seed^=Seed<<13;Seed^=Seed>>17;Seed^=Seed<<5;
        return double(Seed)*(2./4294967296.)-1.;
    }
    void Strike()
    {
        // The eccentric impeller under the floor delivers an impulse. No
        // target roll, target orientation or preselected face exists.
        ++Pulses;
        for(int I=0;I<2;++I)
        {
            Stone& D=A[I];
            const double Phase=Sample()*3.141592653589793;
            D.U=V3{std::cos(Phase)*71.-18.*D.P.X,std::sin(Phase)*71.-18.*D.P.Y,
                (D.P.Z<Lid*.58?1.:-1.)*(85.+15.*Sample())};
            D.Omega=V3{Sample()*88.,Sample()*88.,Sample()*56.};
        }
        Quiet=0.;
        NextKick=Age+(Pulses<5?.192+.046*Sample():1.567);
    }
    void Start(std::uint32_t Value)
    {
        Seed=Value?Value:1u;
        Shaking=true;
        ++Spins;Age=Carry=Quiet=Strength=0.;LastClick=-1.;Pulses=0;
        Pairs=Hits=RimHits=TopHits=FloorHits=0;
        Strike();
    }
    void Contact(Stone& D,Stone* Other,V3 R,V3 S,V3 N,double Elastic,double Friction,int Type)
    {
        auto Relative=[&](){return D.Velocity(R)-(Other?Other->Velocity(S):V3{});};
        auto Mass=[&](V3 Axis){return Stone::Mass(R,Axis)+(Other?Stone::Mass(S,Axis):0.);};
        auto Apply=[&](V3 Force){D.Impulse(R,Force);if(Other)Other->Impulse(S,Force*(-1.));};
        const double Incoming=-Relative().Dot(N);
        if(Incoming<=1.e-8)return;
        const double J=Incoming*(Incoming>17.?1.+Elastic:1.)/Mass(N);
        Apply(N*J);
        const V3 V=Relative(),T=V-N*V.Dot(N);
        const double Speed=T.Length();
        if(Speed>.00001)
        {
            const V3 Along=T*(1./Speed);
            Apply(Along*(-std::min(Friction*J,Speed/Mass(Along))));
        }
        if(Incoming>15.)
        {
            ++Hits;
            if(Type==0)++FloorHits;
            if(Type==1)++RimHits;
            if(Type==2)++TopHits;
            if(Type==3)++Pairs;
            if(Age-LastClick>.041){++SoundId;LastClick=Age;Strength=0.;}
            Strength=std::max(Strength,std::min(1.,Incoming/130.));
        }
    }
    void Bounds(Stone& D,const Stone::Axes& Basis,int Reverse)
    {
        // Corners of the support core plus the bevel radius exactly cover
        // the extreme points against a plane or the enclosing round wall.
        for(int I=0;I<8;++I)
        {
            const V3 R=Stone::Corner(Basis,I^Reverse);
            const V3 P=D.P+R;
            const double Rho2=P.X*P.X+P.Y*P.Y;
            for(int K=0;K<2;++K)
            {
                V3 Normal;
                double Depth;
                int Type;
                if(K==0)
                {
                    if(P.Z<=Stone::Bevel+.00013){Normal={0.,0.,1.};Depth=Stone::Bevel-P.Z;Type=0;}
                    else if(P.Z>=Lid-Stone::Bevel-.00013){Normal={0.,0.,-1.};Depth=P.Z+Stone::Bevel-Lid;Type=2;}
                    else continue;
                }
                else
                {
                    if(Rho2<(Rim-Stone::Bevel-.00013)*(Rim-Stone::Bevel-.00013))continue;
                    const double Rho=std::sqrt(Rho2);
                    Normal=V3{-P.X/Rho,-P.Y/Rho,0.};Depth=Rho+Stone::Bevel-Rim;Type=1;
                }
                if(Depth>0.)D.P=D.P+Normal*Depth;
                Contact(D,nullptr,R-Normal*Stone::Bevel,{},Normal,Type==0?.28:.43,Type==0?.49:.23,Type);
            }
        }
    }
    // SAT of the two shrunken cores inflated by the spherical bevel.
    static double Overlap(const Stone& Left,const Stone& Right,V3* Normal=nullptr)
    {
        const V3 V=Left.P-Right.P;
        if(V.Dot(V)>4.8)return -1.;
        const auto L=Left.Basis(),R=Right.Basis();
        double Best=1.e6;
        auto Try=[&](V3 N)
        {
            const double T=V.Dot(N);
            const double H=Stone::Radius(L,N)+Stone::Radius(R,N)-std::abs(T);
            if(H<Best)
            {
                Best=H;
                if(Normal)*Normal=T>0.?N:N*(-1.);
            }
            return H>=-.00013;
        };
        for(auto N:L)if(!Try(N))return Best;
        for(auto N:R)if(!Try(N))return Best;
        for(auto X:L)for(auto Y:R)
        {
            const auto V0=X.Cross(Y);
            if(V0.Dot(V0)>.0000001&&!Try(V0.Unit()))return Best;
        }
        return Best;
    }
    void Pair(const Stone::Axes& L,const Stone::Axes& R)
    {
        V3 N;
        const double D=Overlap(A[0],A[1],&N);
        if(D<-.00013)return;
        if(D>0.)
        {
            A[0].P=A[0].P+N*(.5*D);
            A[1].P=A[1].P-N*(.5*D);
        }
        const auto Q=(A[0].P+Stone::Support(L,N*(-1.))+A[1].P+Stone::Support(R,N))*.5;
        Contact(A[0],A+1,Q-A[0].P,Q-A[1].P,N,.44,.31,3);
    }
    static bool Bounded(const Stone& D,const Stone::Axes& Basis)
    {
        constexpr double Epsilon=.00054;
        constexpr double Limit=Rim-Stone::Bevel+Epsilon;
        for(int K=0;K<8;++K)
        {
            const auto R=D.P+Stone::Corner(Basis,K);
            if(R.Z<Stone::Bevel-Epsilon||R.Z>Lid-Stone::Bevel+Epsilon||
               R.X*R.X+R.Y*R.Y>Limit*Limit)return false;
        }
        return true;
    }
    void Step()
    {
        const Stone Previous[2]={A[0],A[1]};
        if(Age>=NextKick)Strike();
        Age+=Dt;
        for(auto& D:A)D.Integrate(Dt);
        const auto L=A[0].Basis(),R=A[1].Basis();
        for(int K=0;K<6;++K)
        {
            const int Reverse=K&1?7:0;
            Bounds(A[0],L,Reverse);Bounds(A[1],R,Reverse);Pair(L,R);
        }
        // In a rare three-way squeeze the lid, a corner and the other die
        // can leave a positional residual. Retain the last admissible poses
        // and damp the residual impulse. Do not render a die through the glass.
        if(!Bounded(A[0],L)||!Bounded(A[1],R))
        {
            for(int I=0;I<2;++I)
            {
                A[I].P=Previous[I].P;A[I].Q=Previous[I].Q;
                A[I].U=A[I].U*.61;A[I].Omega=A[I].Omega*.66;
            }
            Quiet=0.;return;
        }
        // A die propped against a wall or its neighbour is not a legal
        // throw. Continue physical settling or give the plate another pulse.
        if(Pulses>=5 && A[0].Down() && A[1].Down())Quiet+=Dt;
        else Quiet=0.;
        if(Quiet<.114)return;
        for(auto& D:A)D.Rest();
        const auto X=A[0].Basis(),Y=A[1].Basis();
        for(int K=0;K<12;++K){Bounds(A[0],X,0);Bounds(A[1],Y,0);Pair(X,Y);}
        if(Bounded(A[0],X)&&Bounded(A[1],Y)&&A[0].Down()&&A[1].Down()&&Overlap(A[0],A[1])<.00001)
            Shaking=false;
        else{A[0]=Previous[0];A[1]=Previous[1];Quiet=0.;}
    }
    void Advance(double Seconds)
    {
        if(!Shaking||Seconds<=0.||!std::isfinite(Seconds))return;
        Carry+=Seconds;
        while(Shaking&&Carry+1.e-12>=Dt){Carry-=Dt;Step();}
    }
    int Value(int I)const{return Shaking?0:A[I].Top();}
    int TotalPips()const{return Value(0)+Value(1);}
};
}
