#pragma once
#include <cmath>

// Screen-plane clutch for a single captured cabinet front. Pixel axes use
// viewport widths in both dimensions. The engine still moves each leaf and
// its passengers through the normal collision-checked path.
namespace QPull
{
inline double Limit(double X,double Lo,double Hi){return X<Lo?Lo:(X>Hi?Hi:X);}
inline double Phase(double U){return U*U*(3.-2.*U);}
inline double TimeAt(double Fraction)
{
    if(Fraction<=0.)return 0.;
    if(Fraction>=1.)return 1.;
    return .5-std::sin(std::asin(1.-2.*Fraction)/3.);
}
struct V
{
    double X=0.,Y=0.;
    V operator+(V B)const{return {X+B.X,Y+B.Y};}
    V operator-(V B)const{return {X-B.X,Y-B.Y};}
    V operator*(double A)const{return {X*A,Y*A};}
    double Dot(V B)const{return X*B.X+Y*B.Y;}
    double Norm()const{return std::sqrt(Dot(*this));}
};
constexpr int Segments=8;
using Path=V[Segments+1];
struct Rail
{
    V Axis{0.,1.};
    double Marks[Segments+1]{};
    void Fit(const Path& P,V Escape)
    {
        const V Chord=P[Segments]-P[0];
        const double Length=Chord.Norm();
        Axis=Length>.0095 ? Chord*(1./Length) :
            (Escape.Norm()>.001?Escape*(1./Escape.Norm()):V{0.,1.});
        // Real perspective is useful up to the point where an edge turns
        // back toward a hinge. Regularise the projected arc so there is one
        // answer throughout the travel, also for a face-on drawer.
        const double Width=Limit(Length,.124,.316);
        const double Mix=Limit((Length-.046)*6.5,0.,.6);
        Marks[0]=0.;
        for(int I=1;I<=Segments;++I)
            Marks[I]=Marks[I-1]+Limit((P[I]-P[I-1]).Dot(Axis),0.,Width*.45);
        const double Sum=Marks[Segments];
        for(int I=1;I<=Segments;++I)
        {
            const double A=double(I)/Segments;
            Marks[I]=Width*(Sum>1.e-6?A+Mix*(Marks[I]/Sum-A):A);
        }
    }
    double Position(double A)const
    {
        if(A<=0.)return 0.;
        if(A>=1.)return Marks[Segments];
        const double T=A*Segments;
        const int I=int(T);
        return Marks[I]+(T-I)*(Marks[I+1]-Marks[I]);
    }
    double Fraction(double X)const
    {
        for(int I=0;I<Segments;++I)
            if(X<Marks[I+1])return (I+(X-Marks[I])/(Marks[I+1]-Marks[I]))/Segments;
        return 1.;
    }
};
struct Drag
{
    Rail Guide;
    V Origin,Previous;
    int Index=-1,Edge=0,LastDirection=0;
    double Aspect=.5625,Distance=0.,Age=0.,Dwell=0.,Expected=0.;
    bool Moved=false,OffAxis=false,Denied=false,Halted=false,Stepped=false,Fresh=false,Waiting=false;
    bool Active()const{return Index>=0;}
    void Begin(int Slot,double U,double Prior,V Cursor,double Ratio,const Rail& Route)
    {
        *this=Drag{};
        Index=Slot;Expected=Prior;Guide=Route;Aspect=Ratio;
        Origin=Previous=Cursor;Distance=Guide.Position(Phase(U));
    }
    double Aim()const{return Guide.Fraction(Distance);}
    bool IsTap()const{return !Moved && !OffAxis && Age<.54 && !Denied;}
    int AtEdge(V Cursor,double Change)const
    {
        const V A=Guide.Axis;
        const double X=Cursor.X,Y=Cursor.Y/Aspect;
        auto On=[=](double Sign)
        {
            return (X<=.003 && Sign*A.X<-.18) || (X>=.997 && Sign*A.X>.18) ||
                   (Y<=.003 && Sign*A.Y<-.18) || (Y>=.997 && Sign*A.Y>.18);
        };
        if(On(1.) && On(-1.))return Change>0.?1:(Change<0.?-1:Edge);
        return On(1.)?1:(On(-1.)?-1:0);
    }
    bool Point(V Cursor)
    {
        if(Denied || !Active())return false;
        const V Shift=Cursor-Previous;
        const double Delta=Shift.Dot(Guide.Axis);
        const int Rim=AtEdge(Cursor,Delta);
        const double From=(Cursor-Origin).Dot(Guide.Axis);
        if(!Moved)
        {
            if((Cursor-Origin).Norm()>.012)OffAxis=true;
            if(std::abs(From)<.008 && !(Rim*From>.0019))return false;
            Moved=true;
        }
        Previous=Cursor;
        if(Rim!=Edge){Dwell=0.;Edge=0;}
        if(std::abs(Delta)<1.e-9)return false;
        if(Rim*Delta>0. && (Rim!=Edge || Rim*Delta>.00045)){Dwell=0.;Edge=Rim;}
        if(Edge*Delta<-.00045){Dwell=0.;Edge=0;}
        if(Halted && Delta*LastDirection>=0.)return false;
        Halted=false;
        const double Old=Distance;
        Distance=Limit(Distance+Delta,0.,Guide.Marks[Segments]);
        return Distance!=Old;
    }
    bool Nudge(double Amount)
    {
        if(Denied || !Active())return false;
        Edge=0;Dwell=0.;Moved=true;
        if(Halted && Amount*LastDirection>=0.)return false;
        Halted=false;
        const double Old=Distance;
        Distance=Guide.Position(Limit(Aim()+Amount,0.,1.));
        return Distance!=Old;
    }
    void Stop(double U)
    {
        Distance=Guide.Position(Phase(U));
        Edge=0;Dwell=0.;Halted=true;
    }
    bool Tick(double Seconds)
    {
        if(!Active())return false;
        Age+=Seconds;
        if(Edge==0 || Halted || Denied)return false;
        // The pointer cannot travel beyond the video frame. Only continue
        // after a deliberate outward stroke and a short hold at that edge.
        const double Before=Dwell;
        Dwell+=Limit(Seconds,0.,.12);
        if(Dwell<=.20)return false;
        const double Step=Limit(Dwell-.20,0.,Dwell-Before);
        const double Old=Distance;
        Distance=Guide.Position(Limit(Aim()+Edge*Step*.345,0.,1.));
        return Distance!=Old;
    }
};
struct Motor
{
    enum class Mode : unsigned char { Automatic, Pulling, Arriving, Closing };
    Mode State=Mode::Automatic;
    double Expected=0.;
    bool Managed(double Target)const{return State!=Mode::Automatic && Expected==Target;}
    bool Soft()const{return State==Mode::Closing;}
    static double Catch(double Degrees,double Centimetres)
    {
        return Degrees>.001?Limit(7./Degrees,.046,.128):Limit(3.6/Limit(Centimetres,1.,300.),.048,.132);
    }
    void Set(double& Target,double Goal,Mode Next)
    {
        State=Next;Target=Expected=Goal;
    }
    void Detach(double& Target,double U,double Angle,double Stroke,bool Reverse=false)
    {
        if(!Managed(Target))return;
        if(Phase(Reverse?1.-Target:Target)<=Catch(Angle,Stroke))Set(Target,Reverse?1.:0.,Mode::Closing);
        else State=Mode::Arriving;
        if(Target==U)State=Mode::Automatic;
    }
    double Step(double U,double Target,double Duration,double Degrees,double Stroke)const
    {
        const double A=Phase(U),Want=Phase(Target);
        const double Gate=Catch(Degrees,Stroke);
        const double Gap=std::abs(A-Want);
        const bool Back=Target>.5;
        if(Soft() && Gap<=Gate)
        {
            // Final 7 degrees / 36 mm use an overdamped draw-in. Snap only
            // the last two tenths of one millimetre at typical scale.
            const double Next=Gap*std::exp(-10.2*Duration);
            return Next<Gate*.0035?Target:TimeAt(Back?1.-Next:Next);
        }
        const double Seconds=Degrees>.001?Limit(Degrees/213.,.30,.74):Limit(Stroke/109.,.24,.78);
        const double Delta=Duration/Seconds;
        if(Soft() && Gap>Gate && Gap-Delta<=Gate)return TimeAt(Back?1.-Gate*.999999:Gate*.999999);
        if(std::abs(Want-A)<=Delta)return Target;
        return TimeAt(A+(Want>A?Delta:-Delta));
    }
};
}
