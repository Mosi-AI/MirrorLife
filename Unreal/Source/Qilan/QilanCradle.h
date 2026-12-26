#pragma once
#include <cmath>

// Centimetres. A guide for the handle target only. No transform, force,
// collision channel or body is changed by this class. The existing slide
// query and the physics constraint remain authoritative on every frame.
namespace QCradle
{
    template<class Point>
    struct TGuide
    {
        bool Active=false;
        bool Seated=false;
        double Height=0.;
        double Carry=0.;
        Point Rest{0.,0.,0.};
        Point Last{0.,0.,0.};


        // A precision socket has to be approached on axis in both directions.
        // The existing sweep and physical handle remain authoritative. All
        // dimensions here are cm and all decisions use the measured body.
        double Headroom=.82;
        bool Precision=false;
        bool Returning=false;
        double Dwell=0.;
        // The shelf must cover the full brim and its support before the
        // middle of the hat can move out of the guarded vertical channel.
        double Lip=7.8,Reach=10.,Upper=13.,Ceiling=0.;
        void Shelf(double Radial,double Capture,double MaxRise)
        {
            if(!Precision || Radial<7.8 || Capture<=Radial || MaxRise<=Height+Headroom)return;
            Lip=Radial;Reach=Capture;Upper=MaxRise+1.;Ceiling=MaxRise;
        }

        bool Axial() const {return Active && Precision && Seated;}

        static Point Approach(Point A,Point B,double Limit)
        {
            const double D0=B.X-A.X,D1=B.Y-A.Y,D2=B.Z-A.Z;
            const double D=std::sqrt(D0*D0+D1*D1+D2*D2);
            const double T=D>Limit?Limit/D:1.;
            return Point{A.X+T*D0,A.Y+T*D1,A.Z+T*D2};
        }

        bool Sleeve(Point Actual,Point Request,double Radians,double Step,Point& Goal)
        {
            const double Side=std::hypot(Actual.X-Rest.X,Actual.Y-Rest.Y);
            const double Span=std::hypot(Request.X-Rest.X,Request.Y-Rest.Y);
            const double Rise=Actual.Z-Rest.Z;
            const double Pull=Request.Z-Rest.Z;
            const double Over=Rest.Z+Height+Headroom;
            // 4.5 mm of pointing tolerance, narrowing to a measured 0.27 mm
            // before descent. The larger exit threshold prevents chatter.
            // Leave the final 1.6 mm to gravity. The lightest grip's static
            // deflection is 2.97 mm at 9.8 m/s^2 with the active spring law.
            const double Settle=std::fmin(.16,.25*Headroom);
            const bool Aim=Span<=(Returning?.68:.45) && Pull<=(Returning?1.8:1.05);
            if(Seated && Rise>=Height && !Aim)
            {
                Seated=false;Returning=false;Dwell=0.;
            }
            double Rate=118.;
            bool Straight=true;
            if(Seated)
            {
                if(!Aim)Returning=false;
                const double Lift=std::fmax(Pull,std::fmax(Span,std::fabs(Radians)*18.));
                Request=Rest;
                if(Returning)Request.Z+=Settle;
                else Request.Z+=std::fmin(Height+Headroom,Lift+std::fmin(Headroom,.5*Lift));
                Rate=Request.Z>Last.Z?45.:21.;
            }
            else if(Aim && Side<Reach && Rise<Upper)
            {
                Returning=true;
                Request=Rest;
                Request.Z=Over;
                if(Rise<Height && Side>.027)
                {
                    // An article brought back low must rise outside the lip
                    // before crossing the rim. Do not pull through the shell.
                    Request.X=Actual.X;Request.Y=Actual.Y;
                }
                const double Lead=std::hypot(Last.X-Rest.X,Last.Y-Rest.Y);
                if(Rise>=Height && Side<=.027 && Lead<.001)Dwell+=Step;
                else Dwell=0.;
                if(Dwell>=.04)
                {
                    Seated=true;Dwell=0.;Request=Rest;Request.Z+=Settle;Rate=21.;
                }
                else Rate=72.;
            }
            else
            {
                Returning=false;Dwell=0.;
                // Hold attitude through the approach, leaving wrist rotation
                // and unrestricted movement available away from the fixture.
                // A partial return (one scroll event at a time) needs clearance
                // before the brim reaches the stand, even without a full recenter.
                const bool Inward=Ceiling>0. && Span<Lip+3. && Side>Lip-1. &&
                                  Side<Reach && Rise<Upper;
                Straight=Side<(Ceiling>0.?Lip+4.5:8.) && Rise<Upper;
                if(Inward && Rise<Height)
                {
                    Request.X=Actual.X;Request.Y=Actual.Y;
                }
                if(Inward || (Side<(Ceiling>0.?Lip+4.5:7.8) && Rise<Upper))
                {
                    Request.Z=std::fmax(Request.Z,Over);
                    if(Ceiling>0.)Request.Z=std::fmin(Request.Z,Rest.Z+Ceiling);
                }
            }
            Point Near=Approach(Actual,Request,6.5);
            // Reserve spring travel for gravity before allocating the remaining
            // lead to a long horizontal reach. Keep the same 65 mm lead sphere.
            if(Ceiling>0. && !Seated && Rise<Upper && Request.Z>=Over && Near.Z<Over)
            {
                Near.Z=std::fmin(Actual.Z+6.5,Over);
                const double Dz=Near.Z-Actual.Z;
                const double Radius=std::sqrt(std::fmax(0.,6.5*6.5-Dz*Dz));
                const double X=Near.X-Actual.X,Y=Near.Y-Actual.Y;
                const double R=std::hypot(X,Y);
                if(R>Radius)
                {
                    Near.X=Actual.X+X*Radius/R;
                    Near.Y=Actual.Y+Y*Radius/R;
                }
            }
            Last=Approach(Last,Near,Rate*Step);
            Goal=Last;
            return Straight;
        }

        void Start(Point Centre,double Clearance,bool PrecisionSeat=false,double FreeLift=.82)
        {
            Headroom=std::fmax(0.,FreeLift);
            Precision=PrecisionSeat && Clearance>0.;Returning=false;Dwell=0.;
            Lip=7.8;Reach=10.;Upper=13.;Ceiling=0.;
            Height=Clearance;Carry=0.;
            Rest=Last=Centre;
            Active=Seated=Height>0.;
        }

        // A stationary pointer at pickup asks for zero motion. Dragging and
        // turning operate the guide. A blocked seat stays in its straight
        // channel until the *measured body*, not just the spring, is clear.
        bool Filter(Point Actual,Point Request,double Radians,double Dt,Point& Goal)
        {
            if(!Active){Goal=Request;return false;}
            const double Step=Dt<0.?0.:Dt>.04?.04:Dt;
            if(Precision)return Sleeve(Actual,Request,Radians,Step,Goal);
            const double X=Request.X-Rest.X,Y=Request.Y-Rest.Y;
            const double Z=Request.Z-Rest.Z;
            if(Seated && Actual.Z-Rest.Z>=Height-.026)
            {
                Seated=false;
                // Horizontal drags retain the height gained in the socket.
                // A downward correction remains fully under pointer control.
                Carry=std::fmax(0.,Last.Z-Request.Z);
            }
            if(Seated)
            {
                const double Lift=std::fmax(Z,std::fmax(std::hypot(X,Y),std::fabs(Radians)*18.));
                Request=Rest;
                // The hand is a spring. Reserve the supplied headroom above
                // the measured release plane for gravity and heavy grips.
                Request.Z+=std::fmin(Height+Headroom,std::fmax(0.,Lift)+std::fmin(Headroom,.5*Lift));
            }
            else Request.Z+=Carry;
            // Bound target travel across a missed frame and limit the lead
            // beyond an obstruction. Never teleport to the cursor on release.
            const Point Near=Approach(Actual,Request,6.5);
            Last=Approach(Last,Near,(Seated?45.:118.)*Step);
            Goal=Last;
            return Seated;
        }
    };
}
