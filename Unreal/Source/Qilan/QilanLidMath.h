#pragma once
#include "QilanJetSkin.h"
#include "QilanClosure.h"
#include <vector>

// Vessel-local coordinates, cm. The hinge programmes run in the same time
// and gravity frame as the pour. No frame-number assumptions or world axes.
namespace QLid
{
    using QJet::Point;
    struct Sphere{Point Centre;double Radius=0.;};
    struct Bar{int Index=-1;Point From,To;double Radius=0.;};
    struct Plate{double Radius=0.,Low=0.,High=0.;};
    struct Joint
    {
        Point Pivot,Axis;
        double Radians=0.,A=0.,B=1.;
        std::vector<Sphere> Tests;
        QClosure::Collar Screw;
        double Angle(double U)const{return Radians*QJet::S((U-A)/(B-A));}
        Point Transform(Point P,double U,bool Inverse=false)const
        {
            if(Screw.Present())return Screw.At(U).Map(P,Inverse);
            const double T=Angle(U)*(Inverse?-1.:1.);
            if(T==0.)return P;
            const double C=std::cos(T),S=std::sin(T);
            const auto V=P-Pivot;
            return Pivot+V*C+Axis.Cross(V)*S+Axis*((1.-C)*Axis.Dot(V));
        }
    };
    inline double Cylinder(Point O,Point D,const Plate& P,double Pad,double Limit)
    {
        double Lo=0.,Hi=Limit;
        if(std::abs(D.Z)<1.e-10){
            if(O.Z<P.Low-Pad || O.Z>P.High+Pad)return Limit;
        }else{
            double A=(P.Low-Pad-O.Z)/D.Z,B=(P.High+Pad-O.Z)/D.Z;
            Lo=QJet::Max(Lo,QJet::Min(A,B));Hi=QJet::Min(Hi,QJet::Max(A,B));
            if(Hi<Lo)return Limit;
        }
        const double A=D.X*D.X+D.Y*D.Y;
        const double B=O.X*D.X+O.Y*D.Y;
        const double C=O.X*O.X+O.Y*O.Y-(P.Radius+Pad)*(P.Radius+Pad);
        if(A<1.e-12)return C<=0.?Lo:Limit;
        const double Disc=B*B-A*C;
        if(Disc<0.)return Limit;
        const double Root=std::sqrt(Disc);
        Lo=QJet::Max(Lo,(-B-Root)/A);Hi=QJet::Min(Hi,(-B+Root)/A);
        return Hi>=Lo?Lo:Limit;
    }
    struct Plan
    {
        std::vector<Joint> Joints;
        std::vector<Bar> Bars;
        std::vector<Plate> Plates;
        double Duration=.8,U=0.;
        bool Goal=false,Blocked=false;
        bool Open()const{return U>=1.-1.e-6;}
        bool Shut()const{return U<=1.e-6;}
        bool Bottle()const{return !Joints.empty() && Joints[0].Screw.Present();}
        bool CanTilt()const{return Bottle()?(Goal && Open()):Shut();}
        // A released, lifted cap still shields the neck until its edge
        // has swung fully clear of the outlet. Drops remain physical.
        bool Sealed()const{return Bottle() && U<.66;}
        bool Raised()const{return !Joints.empty() && U>Joints.back().A+.002;}
        void Close(){if(Goal)Blocked=false;Goal=false;}
        void Toggle(){Goal=!Goal;Blocked=false;}
        void Reset(){Goal=Blocked=false;U=0.;}
        template<class Trace> bool Advance(double Dt,bool MayOpen,Trace&& Touch)
        {
            Blocked=false;
            if((Goal?Open():Shut()) || !(Dt>0.))return false;
            if((Goal || Bottle()) && !MayOpen){Blocked=true;return false;}
            const double Initial=U;
            const double Aim=QJet::Unit(U+(Goal?Dt:-Dt)/Duration);
            // Sphere sweeps span at most ~4 degrees of rotation. Allow for
            // the sagitta between checked endpoints, even on slow clients.
            while(std::abs(Aim-U)>1.e-8){
                const double Interval=Bottle()?.014:.021;
                const double Next=U+QJet::Clamp(Aim-U,-Interval,Interval);
                for(const auto& J:Joints){
                    if(J.Screw.Present()){
                        if(J.Screw.Blocked(U,Next,J.Tests,Touch)){
                            Blocked=true;return U!=Initial;
                        }
                        continue;
                    }
                    const double Turn=J.Angle(Next)-J.Angle(U);
                    if(std::abs(Turn)<1.e-10)continue;
                    for(const auto& G:J.Tests){
                        const auto V=G.Centre-J.Pivot;
                        const double Margin=std::sqrt(V.Dot(V))*(1.-std::cos(.5*Turn));
                        if(Touch(J.Transform(G.Centre,U),J.Transform(G.Centre,Next),G.Radius+Margin)){
                            Blocked=true;return U!=Initial;
                        }
                    }
                }
                U=Next;
            }
            U=Aim;return U!=Initial;
        }
        // Before accepting a mouth hit, check the real bridge, knob and
        // hinged lid. Unlike the carrying envelope, these rotate with U.
        double First(Point A,Point B,double Pad)const
        {
            const auto V=B-A;
            const double Length=std::sqrt(V.Dot(V));
            if(Joints.empty() || Length<1.e-8)return Length;
            const auto D=V*(1./Length);
            double Best=Length;
            for(const auto& Rod:Bars){
                const auto P=Rod.Index<0?Rod.From:Joints[Rod.Index].Transform(Rod.From,U);
                const auto Q=Rod.Index<0?Rod.To:Joints[Rod.Index].Transform(Rod.To,U);
                Best=QJet::Capsule(A,D,P,Q,Rod.Radius+Pad,Best);
            }
            const auto& Lid=Joints.back();
            if(Lid.Screw.Present()){
                const auto S=Lid.Screw.At(U);
                for(int I=0;I<2;++I)
                    Best=QJet::Capsule(A,D,S.Link[I],S.Link[I+1],.068+Pad,Best);
            }
            const auto Start=Lid.Transform(A,U,true);
            const auto Dir=(Lid.Transform(B,U,true)-Start)*(1./Length);
            for(const auto& P:Plates)Best=Cylinder(Start,Dir,P,Pad,Best);
            return Best;
        }
    };
}
