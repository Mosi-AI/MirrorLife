#pragma once
// Metric pond feeder. The browser and render component never choose a fish,
// move a grain or remove food. All state is advanced in this shared model.
#include "QilanShoal.h"
#include "QilanWaves.h"
namespace QFeed
{
using QShoal::Point;
using QShoal::Track;
using QShoal::Pose;
using QShoal::Limit;
constexpr double Circle=6.283185307179586;
constexpr double D2R=Circle/360.;
constexpr double X0=33.187,Y0=29.282;
constexpr double StationX=35.821672241,StationY=30.430800510,StationZ=.079;
constexpr double Angle=221.;
constexpr int Pack=6,Grains=4;
constexpr double Lock=9.,Turn=1.56;
constexpr double Radius=.00485;
constexpr int Dose=970,Prime=971;
constexpr Point Pad{0.,0.,.270},Cog{-.076,.073,.214};
enum Reason { OK, Away, Hands, Frozen, Waiting, Empty, NotEmpty, Working };
enum Stage { Gone, Staged, Launched, Floating, Falling };
inline Point Site(double X,double Y,double Z)
{
    const double C=std::cos(Angle*D2R),S=std::sin(Angle*D2R);
    return {StationX+X*C-Y*S,StationY+X*S+Y*C,StationZ+Z};
}
inline Point At(Point A,Point B,double U)
{
    return {A.X+(B.X-A.X)*U,A.Y+(B.Y-A.Y)*U,A.Z+(B.Z-A.Z)*U};
}
inline double Sq(double X){return X*X;}
inline double Dist2(Point A,Point B){return Sq(A.X-B.X)+Sq(A.Y-B.Y)+Sq(A.Z-B.Z);}
inline double Smooth(double U){U=Limit(U,0.,1.);return U*U*(3.-2.*U);}
inline double Damp(double X,double To,double Dt,double Tau)
{
    return X+(To-X)*(1.-std::exp(-Dt/Tau));
}
inline double Sweep(double X,double To,double Dt,double Tau,double Max)
{
    return X+Limit(Damp(X,To,Dt,Tau)-X,-Max*Dt,Max*Dt);
}
inline Point Lips(const Pose& P,double Scale)
{
    // aquatic.carp lips are centred at (215,0,-9) mm. Include the lateral
    // head shim used by the UE Stroke shader at s=0 as well as pitch/roll.
    const double C=std::cos(P.Heading),S=std::sin(P.Heading);
    const double U=std::cos(P.Pitch),V=std::sin(P.Pitch);
    const double X=.215*Scale,Z=-.009*Scale;
    const double A=X*U-Z*std::cos(P.Bank)*V;
    const double Stroke=.0023*Scale*std::sin(P.Beat+1.1)*(.89+.11*std::cos(std::fmod(P.Beat,Circle)*.27));
    const double B=Z*std::sin(P.Bank)+Stroke;
    return {P.P.X+C*A-S*B,P.P.Y+S*A+C*B,P.P.Z+X*V+Z*std::cos(P.Bank)*U};
}
inline double Approach2(Point Nose0,Point Nose1,Point Food0,Point Food1)
{
    const Point A{Nose0.X-Food0.X,Nose0.Y-Food0.Y,Nose0.Z-Food0.Z};
    const Point B{Nose1.X-Food1.X,Nose1.Y-Food1.Y,Nose1.Z-Food1.Z};
    const double T=Limit((A.X*(A.X-B.X)+A.Y*(A.Y-B.Y)+A.Z*(A.Z-B.Z))/
                        (Dist2(A,B)+1.e-15),0.,1.);
    return Dist2(At(A,B,T),{});
}
struct Route
{
    Track Spec{};
    double Scale=1.;
    int Circuit()const{return Spec.Rx>2.?-1:Spec.Rx>1.3?0:1;}
};
struct Grain
{
    Stage State=Gone;
    int Circuit=0;
    Point Old{},P{},V{},Aim{};
    double Age=0.,Life=0.;
    bool Shown()const{return State==Launched || State==Floating || State==Falling;}
    // The fixed diverter points into two open sectors, angular scatter
    // constrained to the measured chute, with small per-dose variation.
    void Prepare(int Index,int Serial)
    {
        Circuit=Index%2;
        const double K=Index*1.979+Serial*4.578;
        const double S=std::sin(K),C=std::cos(K);
        const double Phase=(Circuit?(Index==1?-.33:.08):(Index==0?.138:-.064))+.021*S;
        const double RadiusX=(Circuit?.876:1.648)+.016*C;
        const double RadiusY=(Circuit?.714:1.493)+.015*S;
        Aim={X0+RadiusX*std::cos(Phase),Y0+RadiusY*std::sin(Phase),-.205};
        P=Old=Site(.129,Circuit?-.022:.022,.163);
        const double D=std::hypot(Aim.X-P.X,Aim.Y-P.Y);
        const double Rise=D*std::tan(D2R*(20.+1.49*C));
        const double T=std::sqrt(2.*(P.Z-Aim.Z+Rise)/9.81);
        V={(Aim.X-P.X)/T,(Aim.Y-P.Y)/T,Rise/T};
        Age=-.136-.081*Index;
        Life=16.9+S*1.01;
        State=Staged;
    }
};
struct Pursuit
{
    // Lead a visible target with a bounded heave and pitch. The unmodified
    // shoal retains trajectory, heading inertia and startle response.
    double Side=0.,Lift=0.,Tilt=0.,BiteWait=0.;
    double Beat=0.,Vigor=0.;
};
struct Lane
{
    double Phase=0.,Rate=0.;
    int Swimmer=-1,Target=-1;
    double Remaining=100.;
};
struct Pantry
{
    Route Paths[QShoal::Count]{};
    Pursuit Drive[QShoal::Count]{};
    Grain Food[Grains]{};
    Lane Group[2]{};
    int Stock=Pack,Sent=0,Wet=0,Eaten=0,Lost=0,Reloads=0;
    int LastFish=-1,Bites[QShoal::Count]{};
    Reason Denied=OK;
    double Since=999.,Reload=0.,Wait=0.,Explanation=0.,Pulse=0.;
    double MaxCapture=0.,Relax=0.;
    bool HasIssued=false;
    int Tally(Stage State)const
    {
        int N=0;
        for(const auto& G:Food)if(G.State==State)++N;
        return N;
    }
    bool Live()const{return Tally(Gone)!=Grains;}
    bool Busy()const{return Live()||Reload>0.||Since<.8||Explanation>0.||Pulse>0.;}
    double Push()const{return Smooth(Since/.122)*(1.-Smooth((Since-.345)/.222));}
    double Spring()const{return Reload>0.?Smooth(1.-Reload/Turn):0.;}
    double Index()const
    {
        const double Roll=Smooth((Since-.165)/.316);
        return Reload>0.?(1.-Spring())*Pack:double(Pack-Stock)-(1.-Roll);
    }
    Reason Request(int Button,int Season,bool Near=true,bool Holding=false)
    {
        Denied=OK;Explanation=0.;
        if(!Near)Denied=Away;
        else if(Holding)Denied=Hands;
        else if(Reload>0. || Since<.69)Denied=Working;
        else if(Button==Prime)
        {
            if(Stock)Denied=NotEmpty;
            else if(Live())Denied=Waiting;
            else Reload=Turn;
        }
        else if(Season==3)Denied=Frozen;
        else if(!Stock)Denied=Empty;
        else if(Wait>0. || Live())Denied=Waiting;
        else
        {
            for(int I=0;I<Grains;++I)Food[I].Prepare(I,Sent/Grains+1);
            --Stock;
            Sent+=Grains;
            Wait=Lock;Since=0.;
            HasIssued=true;
        }
        if(Denied!=OK)Explanation=2.35;
        return Denied;
    }

    void GrainsStep(QLiquid::Field& Water,double Dt,int Season,double Wind)
    {
        Since=Limit(Since+Dt,0.,999.);
        Wait=Limit(Wait-Dt,0.,Lock);
        Pulse=Limit(Pulse-Dt,0.,1.);
        Explanation=Limit(Explanation-Dt,0.,2.35);
        if(Explanation<=0.)Denied=OK;
        if(Reload>0.)
        {
            Reload=Limit(Reload-Dt,0.,Turn);
            if(Reload<=0.){Stock=Pack;++Reloads;}
        }
        for(auto& G:Food)
        {
            if(G.State==Gone)continue;
            G.Old=G.P;
            G.Age+=Dt;
            if(G.State==Staged)
            {
                if(G.Age<0.)continue;
                G.State=Launched;
            }
            if(G.State==Launched)
            {
                const double D=G.Age<Dt?G.Age:Dt;
                G.P.X+=D*G.V.X;G.P.Y+=D*G.V.Y;
                G.P.Z+=D*(G.V.Z-4.905*D);
                G.V.Z-=9.81*D;
                const double Surface=Water.Level+Water.Query(float(G.P.X),float(G.P.Y)).Height;
                if(G.P.Z>Surface+Radius || G.V.Z>0.)continue;
                const double T=Limit((G.Old.Z-Surface-Radius)/(G.Old.Z-G.P.Z+1.e-12),0.,1.);
                G.P=At(G.Old,G.P,T);
                G.P.Z=Surface+.0007;
                G.Old=G.P;
                ++Wet;
                G.State=Floating;G.Age=0.;
                G.V.X*=.037;G.V.Y*=.037;G.V.Z=0.;
                if(Season!=3)Water.Push(float(G.P.X),float(G.P.Y),.078f,-.064f);
                continue;
            }
            const auto Q=Water.Query(float(G.P.X),float(G.P.Y));
            const double Level=Water.Level+Q.Height;
            // Drift with the small gravity turn under a ripple and the
            // filtered residual current instead of following the camera.
            const double Air=Limit(Wind,0.,2.);
            const double U=.0021*std::cos(G.Age*.67+G.Aim.Y*4.5)*Air-.31*Q.DX;
            const double V=.0014*std::sin(G.Age*.53+G.Aim.X*5.1)*Air-.31*Q.DY;
            G.V.X=Damp(G.V.X,U,Dt,.118);
            G.V.Y=Damp(G.V.Y,V,Dt,.118);
            G.P.X+=Dt*G.V.X;G.P.Y+=Dt*G.V.Y;
            if(G.State==Floating)
            {
                G.P.Z=Level+.00064-.0024*std::exp(-G.Age*11.)*std::sin(29.*G.Age);
                if(G.Age>=G.Life || Season==3)
                {
                    G.State=Falling;
                    G.Age=0.;
                }
            }
            if(G.State==Falling)
            {
                G.V.Z=Damp(G.V.Z,Season==3?-.35:-.194,Dt,.291);
                G.P.Z+=G.V.Z*Dt;
                if(G.P.Z<=double(Water.Level)-Q.Depth+.004)
                {
                    ++Lost;G.State=Gone;
                }
            }
        }
    }


    void Course(int C,const QShoal::Pond& Pond,double Dt)
    {
        Lane& L=Group[C];
        L.Swimmer=L.Target=-1;L.Remaining=100.;
        for(int I=0;I<QShoal::Count;++I)
        {
            const auto& F=Pond.School[I];
            if(Paths[I].Circuit()!=C||!F.Exists||F.Body.Response>.21)continue;
            const auto& Spec=Paths[I].Spec;
            const auto M=Lips(F.Body,Paths[I].Scale);
            const double A=std::atan2((M.Y-Y0)/Spec.Ry,(M.X-X0)/Spec.Rx);
            for(int J=0;J<Grains;++J)
            {
                const auto& G=Food[J];
                if(G.State!=Floating||G.Circuit!=C)continue;
                const double Goal=std::atan2((G.P.Y-Y0)/Spec.Ry,(G.P.X-X0)/Spec.Rx);
                double Gap=std::remainder((Goal-A)*(Spec.Speed>0.?1.:-1.),Circle);
                if(Gap<-.028)Gap+=Circle;
                const double D=Gap*std::hypot(Spec.Rx*std::sin(A),Spec.Ry*std::cos(A));
                if(D<L.Remaining){L.Remaining=D;L.Swimmer=I;L.Target=J;}
            }
        }
        // Circuits keep their stagger and safe tangential clearance. A school
        // accelerates while a feeding fish controls the approach and glide.
        const double Gain=L.Target<0?0.:Smooth((L.Remaining-.082)/.59);
        const double Goal=Gain*(C?.451:-.317);
        L.Rate=Sweep(L.Rate,Goal,Dt,Gain>.76?.325:.174,1.32);
        if(std::abs(L.Rate)<1.e-6 && Goal==0.)L.Rate=0.;
        L.Phase=std::remainder(L.Phase+Dt*L.Rate,Circle);
    }

    void Steer(int I,QShoal::Pond& Pond,QLiquid::Field& Water,double Dt)
    {
        const Route& R=Paths[I];
        const int C=R.Circuit();
        if(C<0){Pond.Step(I,R.Spec);return;}
        auto& A=Pond.School[I];
        auto& D=Drive[I];
        const auto& L=Group[C];
        const double K=R.Scale;
        const Point Before=A.Body.P;
        const Point Prev=Lips(A.Body,K);
        const bool Existed=A.Exists;
        // Do not feed the added heave/pitch back into the gait smoother.
        A.Body.Pitch-=D.Tilt;
        Track T=R.Spec;T.Angle+=L.Phase;
        Pose P=Pond.Step(I,T);
        const double Direction=std::atan2((P.P.Y-Y0)/T.Ry,(P.P.X-X0)/T.Rx);
        const double NX=std::cos(Direction),NY=std::sin(Direction);
        const bool Reaching=I==L.Swimmer && L.Target>=0;
        const double Charge=Reaching?Smooth((.82-L.Remaining)/.60)*Smooth(1.-P.Response/.21):0.;
        const double TurnUp=Sweep(D.Tilt,Charge*(.512-P.Pitch),Dt,Charge>.12?.071:.279,1.98);
        D.Tilt=TurnUp;
        P.Pitch+=TurnUp;
        const double Other=std::abs(L.Rate)*(C?.812:1.56);
        D.Vigor=Damp(D.Vigor,Other*(Reaching?1.:.84)+Charge*.042,Dt,.187);
        D.Beat=std::remainder(D.Beat+Dt*D.Vigor*7.95,Circle);
        P.Beat+=D.Beat;
        const Point Rest=Lips(P,K);
        const Point Goal=Reaching?Food[L.Target].P:Rest;
        const double Cross=Limit((Goal.X-Rest.X)*NX+(Goal.Y-Rest.Y)*NY,-.144,.144);
        const double Gain=Limit(Goal.Z-.0055-Rest.Z,0.,.16);
        D.Side=Sweep(D.Side,Charge*Cross,Dt,Charge>.03?.068:.352,.327);
        D.Lift=Sweep(D.Lift,Charge*Gain,Dt,Charge>.03?.097:.227,.234);
        P.P.X+=D.Side*NX;P.P.Y+=D.Side*NY;
        P.P.Z+=D.Lift;
        P.Speed=Existed&&Dt>.00001?std::sqrt(Dist2(Before,P.P))/Dt:P.Speed;
        P.Effort=Limit(P.Effort+D.Vigor*.35+Charge*.50,0.,1.18);
        A.Body=P;
        D.BiteWait=Limit(D.BiteWait-Dt,0.,.32);
        if(!Existed || D.BiteWait>0. || !Reaching || Charge<.52)return;
        auto& GrainTarget=Food[L.Target];
        const Point Nose=Lips(P,K);
        const double D2=Approach2(Prev,Nose,GrainTarget.Old,GrainTarget.P);
        if(D2>Sq(.012*K+Radius))return;
        // Use the same physical lip ellipsoid as the model, 3 mm behind
        // the mouth opening. The axis sums with a spherical grain give a
        // conservative region of *actual* intersection, not an attraction radius.
        const double C1=std::cos(P.Heading),S1=std::sin(P.Heading);
        const double C2=std::cos(P.Pitch),S2=std::sin(P.Pitch);
        const double C3=std::cos(P.Bank),S3=std::sin(P.Bank);
        const auto Contact=[&](Point Lip,Point Particle)->Point{
            const double X=Particle.X-Lip.X,Y=Particle.Y-Lip.Y,Z=Particle.Z-Lip.Z;
            const double Ax=C1*X+S1*Y,Ay=-S1*X+C1*Y,Az=C2*Z-S2*Ax;
            return {(C2*Ax+S2*Z+.003*K)/(.004*K+Radius),
                    (C3*Ay-S3*Az)/(.009*K+Radius),
                    (C3*Az+S3*Ay)/(.0064*K+Radius)};
        };
        if(Approach2(Contact(Prev,GrainTarget.Old),Contact(Nose,GrainTarget.P),{},{})>1.)return;
        if(D2>MaxCapture*MaxCapture)MaxCapture=std::sqrt(D2);
        ++Eaten;++Bites[I];LastFish=I;Pulse=.51;
        GrainTarget.State=Gone;D.BiteWait=.24;
        Water.Push(float(Nose.X),float(Nose.Y),.084f,-.138f);
    }

    void Advance(QShoal::Pond& Pond,QLiquid::Field& Water,double Dt,int Season,double Wind)
    {
        Dt=Limit(Dt,0.,.5);
        if(Live())Relax=3.;
        else Relax=Limit(Relax-Dt,0.,3.);
        const int Steps=Relax>0. ? int(std::ceil(Dt*120.)):1;
        const int Frames=Steps>0?Steps:1;
        const double Step=Dt/Frames;
        for(int J=0;J<Frames;++J)
        {
            Pond.Begin(Step,Season);
            GrainsStep(Water,Step,Season,Wind);
            if(!HasIssued)
            {
                for(int I=0;I<QShoal::Count;++I)Pond.Step(I,Paths[I].Spec);
                continue;
            }
            Course(0,Pond,Step);Course(1,Pond,Step);
            for(int I=0;I<QShoal::Count;++I)Steer(I,Pond,Water,Step);
        }
    }
};
}
