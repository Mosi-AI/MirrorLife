#pragma once
#include <cmath>

// All values are in the hands' centimetres. This filter moves a *target*.
// It never warps the pan, teleports the food, or disables the rigid contacts.
namespace QOvenGuide
{
struct V
{
    double X=0.,Y=0.,Z=0.;
    V operator+(V P)const{return {X+P.X,Y+P.Y,Z+P.Z};}
    V operator-(V P)const{return {X-P.X,Y-P.Y,Z-P.Z};}
    V operator*(double F)const{return {X*F,Y*F,Z*F};}
    double Norm()const{return std::sqrt(X*X+Y*Y+Z*Z);}
    double Plan()const{return std::sqrt(X*X+Y*Y);}
    V Limited(double MaxSpeed)const
    {
        const double N=Norm();return N>MaxSpeed?*this*(MaxSpeed/N):*this;
    }
};
inline double Limit(double X,double Low,double High){return X<Low?Low:X>High?High:X;}
inline double Wrap(double A)
{
    A=std::fmod(A,360.);
    if(A>180.)A-=360.;
    if(A< -180.)A+=360.;
    return A;
}
struct Motion
{
    V Origin,Pointer,Target,Speed;
    double Yaw=0.;
    bool Sheet=false,Out=false,Departed=false,Returning=false,Aligned=false;
    void Begin(V Start,V Grip,double Degrees,bool IsPan,bool Lift)
    {
        Origin=Target=Start;Pointer=Grip;Speed=V();
        Yaw=Degrees;Sheet=IsPan;Out=!Lift;Departed=!Lift;Returning=Aligned=false;
    }
    void Aim(V Grip,V Actual,V Seat,double Degrees,double BodyYaw,bool CanSeat,double Seconds,double Load)
    {
        const V Pull=Grip-Pointer;
        const V Asked=Origin+Pull;
        const V Delta=Asked-Seat;
        const V Offset=Actual-Seat;
        const double Lift=Sheet?3.31:4.85;
        if(!Out && Actual.Z>Origin.Z+(Sheet?1.96:2.15))Out=true;
        if(Out && Pull.Norm()>5.3)Departed=true;
        // A 180-degree turn is also legal. Keep the shorter turn.
        const double DockYaw=std::round(BodyYaw/180.)*180.;
        const double Arc=std::abs(Wrap(DockYaw-BodyYaw));
        Returning=Sheet && CanSeat && Departed && Out && Delta.Plan()<(Returning?7.5:4.92)
            && std::abs(Delta.Z)<(Returning?6.82:4.95) && Arc<31. && Offset.Plan()<12.6;
        Aligned=Returning && Offset.Plan()<.197 && Arc<.61 && Speed.Plan()<2.31;
        V Goal=Asked;
        if(!Out)Goal=Origin+V{0.,0.,Lift};
        else if(!Departed)
        {
            Goal=Origin+V{Pull.X*.19,Pull.Y*.19,Lift+Pull.Z*.33};
            if(Sheet && Goal.Z<Origin.Z+2.27)Goal.Z=Origin.Z+2.27;
        }
        else if(Returning)Goal=Seat+V{0.,0.,Aligned?.018:3.13};
        // Approximate static sag of the tuned acceleration drive. The
        // measured supported load changes as bread is removed or falls off.
        const double Kg=Sheet?.966:.078;
        Goal.Z+=981.*(1.+.472*Kg)*(1.+Load/Kg)/(57.5*57.5);
        const double Acc=Sheet?125.:370.;
        const double MaxStep=Limit(Seconds,0.,.055);
        const bool Loaded=Sheet && Load>.001;
        const double MaxSpeed=Loaded?Limit(.51/(MaxStep+.000001),1.,45.):Sheet?45.:87.;
        const double Rotation=Loaded?Limit(.625/(MaxStep+.000001),1.,37.):Sheet?37.:91.;
        // Bound the command relative to the measured body, not the last
        // desired pose. A delayed streaming frame cannot kick a loaded pan.
        Target=Actual+(Target-Actual).Limited(Sheet?3.85:7.45);
        double Time=Limit(Seconds,0.,Sheet?.055:.081);
        while(Time>.00000001)
        {
            const double Dt=Limit(Time,0.,.004);
            const V Error=Goal-Target;
            const double Brake=std::sqrt(Error.Norm()*1.31*Acc);
            const V Want=(Error*8.1).Limited(Brake<MaxSpeed?Brake:MaxSpeed);
            Speed=Speed+(Want-Speed).Limited(Dt*Acc);
            Target=Target+Speed*Dt;
            const double ErrorYaw=Wrap((Returning?DockYaw:Degrees)-Yaw);
            Yaw+=Limit(ErrorYaw,-Rotation*Dt,Rotation*Dt);
            Time-=Dt;
        }
    }
};
struct Latch
{
    enum class EResult : unsigned char { Free, Guard, Wait, Missing };
    // This helper is shared with the low-rate trajectory regression.
    static EResult Permit(bool Door,double Goal,double DoorFraction,double DoorGoal,
                          double ShelfFraction,bool Stowed)
    {
        if(Door)
        {
            if(Goal>.5)return EResult::Free;
            if(!Stowed)return EResult::Missing;
            return ShelfFraction>1.e-7?EResult::Wait:EResult::Free;
        }
        if(Goal<.5 && !Stowed)return EResult::Missing;
        if(Goal>.5 && DoorGoal<.5)return EResult::Guard;
        return DoorFraction<.999999?EResult::Wait:EResult::Free;
    }
    static bool Landed(V Shift,V Half,double Yaw,double Up,double Speed,double Spin)
    {
        const double C=std::abs(std::cos(Yaw)),S=std::abs(std::sin(Yaw));
        return std::abs(Shift.X)+C*Half.X+S*Half.Y<19.565 &&
               std::abs(Shift.Y)+C*Half.Y+S*Half.X<13.77 &&
               Shift.Z>-.202 && Shift.Z<.202 && Up>.999956 &&
               Speed<9.2 && Spin<.131;
    }
};
}
