#pragma once

// Standalone swept passage geometry. Centimetres, including the architectural
// thresholds. All transforms below are rigid and use the jamb as local X.
#include "QilanClearance.h"
#include <array>
#include <cmath>
#include <cstdint>

namespace QPortal
{
    using QClear::V;
    using QClear::OBB;
    constexpr double Pi=3.14159265358979323846,Rad=Pi/180.,Far=1.e9;
    constexpr double Radius=17.2;
    inline double Clamp(double X,double A,double B){return X<A?A:X>B?B:X;}
    inline double Unit(double X){return Clamp(X,0.,1.);}
    inline double Ease(double X){X=Unit(X);return X*X*(3.-2.*X);}
    inline V Abs(V P){return {std::abs(P.x),std::abs(P.y),std::abs(P.z)};}
    inline V Direction(const OBB& F,V S){return {F.a[0].dot(S),F.a[1].dot(S),F.a[2].dot(S)};}
    inline V Unplace(const OBB& F,V P){return Direction(F,P-F.c);}
    inline V Axis(const OBB& F,V P){return F.a[0]*P.x+F.a[1]*P.y+F.a[2]*P.z;}
    inline V Place(const OBB& F,V P){return F.c+Axis(F,P);}
    inline double Ray(const OBB& F,V P,V D,V Tolerance={})
    {
        const V A=Unplace(F,P),U=Direction(F,D),H=F.half+Tolerance;
        double Near=0.,End=Far;
        const auto AxisHit=[&](double Origin,double Slope,double Extent)
        {
            if(std::abs(Slope)<1.e-10)return std::abs(Origin)<=Extent;
            const double X=(-Extent-Origin)/Slope,Y=(Extent-Origin)/Slope;
            Near=std::fmax(Near,std::fmin(X,Y));
            End=std::fmin(End,std::fmax(X,Y));
            return Near<=End;
        };
        return AxisHit(A.x,U.x,H.x)&&AxisHit(A.y,U.y,H.y)&&AxisHit(A.z,U.z,H.z)?Near:Far;
    }
    enum class Type:uint8_t{Oak,Felt,Sky,Pivot,Patio,Vent};
    enum class Mode:uint8_t{Auto,Open,Closed,Gap};
    enum class Halt:uint8_t{None,Person,Item,Arm};
    struct Leaf
    {
        Type Kind=Type::Oak;
        OBB Frame{}; // Closed leaf origin, along rail, outside normal, up.
        double Half=0.,Height=0.,Travel=0.;
        bool Wet=false;
        bool Turns()const{return Kind==Type::Pivot||Kind==Type::Vent;}
        bool Passage()const{return Kind==Type::Pivot||Kind==Type::Patio;}
        double Center()const{return Kind==Type::Pivot?54.055:0.;}
        double Ground()const{return Frame.c.z-(Kind==Type::Vent?Height:0.);}
        double GripX()const
        {
            if(Kind==Type::Patio)return (Travel>0.?-1.:1.)*(Half-7.6);
            if(Kind==Type::Pivot)return 108.6;
            if(Kind==Type::Vent)return 0.;
            return (Travel>0.?-1.:1.)*(Half-4.95-(Kind==Type::Sky?4.1:Kind==Type::Felt?8.4:6.2));
        }
        double HandZ()const
        {
            if(Kind==Type::Pivot)return 112.14;
            if(Kind==Type::Patio)return 105.7;
            if(Kind==Type::Vent)return -Height+5.6;
            return Kind==Type::Sky?104.:Kind==Type::Felt?103.8:104.1;
        }
        double MaxWidth()const{return Half-4.95+(Kind==Type::Sky?.20:Kind==Type::Felt?.045:0.);}
        double HeightLo()const{return Kind==Type::Sky?.03:Kind==Type::Felt?.05:1.2;}
        double HeightHi()const{return Kind==Type::Sky?244.45:Height-(Kind==Type::Felt?5.6:5.5);}
        double Stroke()const{return std::abs(Travel);}
        OBB At(double Opening)const
        {
            OBB T=Frame;
            const double Amount=Opening*Travel;
            if(!Turns()){T.c=Place(Frame,{Amount,0.,0.});return T;}
            const double C=std::cos(Amount*Rad),S=std::sin(Amount*Rad);
            if(Kind==Type::Pivot)
            {
                T.a[0]=Frame.a[0]*C+Frame.a[1]*S;
                T.a[1]=Frame.a[1]*C-Frame.a[0]*S;
            }
            else
            {
                // Top hinge about local X. The foot swings out toward -Y.
                T.a[1]=Frame.a[1]*C-Frame.a[2]*S;
                T.a[2]=Frame.a[2]*C+Frame.a[1]*S;
            }
            return T;
        }
    };
    struct Skin
    {
        std::array<OBB,8> Part{};
        int Count=0;
        OBB Root{},Pick{},Back{};
        bool TwoPicks=false;
        void Add(V Local,V Half)
        {
            auto& Q=Part[Count++];
            Q=Root;Q.c=Place(Root,Local);Q.half=Half;
        }
        explicit Skin(const Leaf& Spec,double Opening)
        {
            Root=Spec.At(Opening);
            if(Spec.Kind==Type::Pivot)
            {
                // Five different thicknesses. Keep the space behind each
                // pull open between the two supporting bronze standoffs.
                Add({54.60,0.,130.805},{68.95,6.56,131.295});
                Add({-14.60,0.,130.65},{.845,.845,129.85});
                Add({108.60,0.,130.30},{4.20,7.36,130.11});
                Add({118.5,0.,101.8},{2.85,8.61,7.61});
                for(const double Z:{65.1,157.3})Add({108.6,0.,Z},{2.9,13.9,2.9});
                for(const double Side:{-1.,1.})Add({108.6,13.9*Side,112.13},{2.21,2.21,57.49});
                Pick=Part[6];Back=Part[7];TwoPicks=true;
                Pick.half=Back.half=Pick.half+V{1.41,.10,.84};
                return;
            }
            if(Spec.Kind==Type::Vent)
            {
                Add({0.,0.,-.5*(Spec.Height+.90)},{Spec.Half,1.51,.5*(Spec.Height-.90)});
                Add({0.,4.15,Spec.HandZ()},{9.66,2.86,1.62});
                for(const double Side:{-1.,1.})Add({Side*(Spec.Half-13.1),0.,0.},{3.31,.77,.77});
                Pick=Part[1];Pick.half=Pick.half+V{.84,.19,1.62};
                return;
            }
            if(Spec.Kind==Type::Patio)
            {
                Add({0.,0.,.5*(Spec.Height-6.4)},{Spec.Half-3.25,1.81,.5*(Spec.Height-13.)});
                Add({Spec.GripX(),0.,Spec.HandZ()},{2.81,2.50,17.46});
                Pick=Part[1];Pick.half=Pick.half+V{1.20,.12,1.62};
                return;
            }
            const double Low=Spec.HeightLo(),High=Spec.HeightHi();
            const bool Soft=Spec.Kind==Type::Felt;
            const bool Sky=Spec.Kind==Type::Sky;
            Add({0.,0.,.5*(Low+High)},{Spec.MaxWidth(),Sky?3.25:Soft?3.052:3.051,.5*(High-Low)});
            Add({Spec.GripX(),0.,Spec.HandZ()},{Sky?1.48:Soft?3.2:2.1,Sky?4.055:3.72,Sky?10.7:Soft?15.9:11.85});
            Pick=Part[1];
            Pick.half=Pick.half+V{1.62,.12,1.67};
            if(Spec.Wet)Add({Spec.GripX(),0.,81.7},{1.8,4.16,1.8});
        }
    };
    struct Trace
    {
        double Hit=Far,Action=Far;
        int Index=-1;
        void Test(const Skin& Body,int I,V Eye,V UnitRay)
        {
            double Nearest=Far;
            for(int J=0;J<Body.Count;J++)Nearest=std::fmin(Nearest,Ray(Body.Part[J],Eye,UnitRay));
            double Grip=Ray(Body.Pick,Eye,UnitRay);
            if(Body.TwoPicks)Grip=std::fmin(Grip,Ray(Body.Back,Eye,UnitRay));
            Hit=std::fmin(Hit,Nearest);
            // Avoid targeting the far-side pull through the facing slab.
            if(Grip<=280. && Grip<Action && Grip<Nearest+.25){Action=Grip;Index=I;}
        }
        int Result(double& Existing)const
        {
            if(Index>=0 && Action<Existing && Action<Hit+.25){Existing=Action;return Index;}
            if(Hit+.025<Existing){Existing=Hit;return -2;}
            return -1;
        }
    };
    struct Observer
    {
        V Eye{},Forward{},Finger{};
        bool Carry=false;
    };
    struct Demand
    {
        bool Standing=false,Nearby=false,Facing=false;
        double Range=Far,Along=Far;
        Demand(const Leaf& Spec,const Observer& Who,bool Instant)
        {
            const V P=Unplace(Spec.Frame,Who.Eye),D=Direction(Spec.Frame,Who.Forward);
            if(Spec.Kind==Type::Vent)return;
            Range=std::abs(P.y);Along=std::abs(P.x-Spec.Center());
            if(P.z<=-6.||P.z>=Spec.Height+17.)return;
            Standing=Range<29.5 && Along<Spec.Half+18.;
            Nearby=Range<69. && Along<Spec.Half+20.;
            Facing=D.y*P.y<0. && std::abs(D.y)>.62 && Range<159. &&
                Along<Spec.Half+37. && std::abs(P.x-P.y*D.x/D.y)<Spec.Half+21. &&
                (!Instant||Range<116.);
        }
    };
    // Stop brushes overlap the bronze edge by 5.45 mm. The score listener
    // measures the clear aperture after this overlap, not the motor position.
    constexpr double HallOverlap=.545; // cm
    inline double UnEase(double X)
    {
        if(X<=0.)return 0.;
        if(X>=1.)return 1.;
        return .5-std::sin(std::asin(1.-2.*X)/3.);
    }
    template<typename Char>
    inline int ReadGap(const Char* Text,int Count)
    {
        if(!Text || (Count!=4 && Count!=5) || Text[0]!='g' || Text[1]!='a' || Text[2]!='p')return -1;
        int N=0;
        for(int I=3;I<Count;++I)
        {
            if(Text[I]<'0' || Text[I]>'9')return -1;
            N=N*10+int(Text[I]-'0');
        }
        return N>0?N:-1;
    }
    struct Motion
    {
        Mode Rule=Mode::Auto;
        Halt Stop=Halt::None;
        double Progress=0.,Hold=0.,DemandTime=0.;
        bool Want=false;
        double Opening()const{return Ease(Progress);}
        int GapPercent=-1;
        double GapFrom=0.,GapGoal=0.,GapTrial=0.;
        bool Running()const{return Rule==Mode::Gap?Progress!=GapGoal:std::abs(Progress-(Want?1.:0.))>1.e-7;}
        int ClearGap(const Leaf& Spec)const
        {
            // Match AQilanPawn::FSlider::Alpha and HallMix's 1/10000 reading.
            const double Stroke=Spec.Stroke();
            const double Width=Stroke*Ease(float(Progress))-HallOverlap;
            const int Net=int(Unit(Width/(Stroke-HallOverlap))*10000.+.5);
            return Width>0. && Net==0?1:Net; // Do not report shut with an open path.
        }
        bool SetGap(const Leaf& Spec,int Percent)
        {
            if(Percent<1 || Percent>99 || Spec.Kind!=Type::Felt || !(Spec.Stroke()>HallOverlap))return false;
            if(Rule==Mode::Gap && GapPercent==Percent)return true;
            const double Stroke=Spec.Stroke();
            const double Goal=UnEase((HallOverlap+(Stroke-HallOverlap)*(.01*Percent))/Stroke);
            // Keep the approach on a moving slider. Reverse only on a new request.
            if(Rule!=Mode::Gap || !Running() || Stop!=Halt::None || (Goal-Progress)*(GapGoal-Progress)<=0.)
                GapFrom=Opening();
            Rule=Mode::Gap;Stop=Halt::None;Hold=DemandTime=0.;
            GapPercent=Percent;GapGoal=Goal;GapTrial=Progress;
            Want=Progress<=GapGoal;
            return true;
        }
        void Set(Mode Choice)
        {
            Rule=Choice;Stop=Halt::None;GapPercent=-1;
            Hold=DemandTime=0.;
            Want=Choice==Mode::Open || (Choice==Mode::Auto&&Progress>.5);
        }
        void Click()
        {
            if(Rule==Mode::Gap)Set(Want?Mode::Closed:Mode::Open);
            else Set(Rule==Mode::Closed?Mode::Open:(Want||Progress>.5)?Mode::Closed:Mode::Open);
        }
        // Only deliberate forward travel toward this opening raises the
        // anti-entrapment request. Standing in the hall does not cancel privacy.
        void Ask(const Leaf& Spec,V A,V B,double Floor,double Carry=0.)
        {
            if(Rule!=Mode::Closed || Floor<Spec.Frame.c.z-29. || Floor>Spec.Frame.c.z+29.)return;
            if(Spec.Kind==Type::Vent)return;
            const V P=Unplace(Spec.Frame,A),Q=Unplace(Spec.Frame,B);
            const bool Pivot=Spec.Kind==Type::Pivot;
            const double Range=Pivot&&P.y>0.?179.+Carry:83.;
            if(std::abs(Q.x-Spec.Center())>Spec.Half-11. || std::abs(Q.y)>Range ||
               std::abs(P.y)<=std::abs(Q.y)+.006)return;
            DemandTime=1.5;
        }
        struct Step
        {
            double Next=0.;
            bool Target=false;
        };
        Step Plan(const Leaf& Spec,const Observer& Who,double Dt,bool Instant)
        {
            if(Rule==Mode::Gap)
            {
                // Camera cuts must neither skip the body sweep nor teleport a
                // moving door. Retry the exact rejected sweep until it clears.
                if(Instant || !(Dt>0.) || !Running())return {Progress,Want};
                if(Stop!=Halt::None)return {GapTrial,Want};
                const double Delta=Ease(GapGoal)-GapFrom;
                GapTrial=GapGoal;
                if(std::abs(Delta)>1.e-12)
                {
                    // Smoothstep over the remaining stroke from the accepted pose.
                    // Duration scales with sqrt(distance): the original full-stroke
                    // peak acceleration bounds the start and the stop.
                    const double Phase=UnEase((Opening()-GapFrom)/Delta);
                    const double U=Phase+Dt*(Want?1.48:.985)/std::sqrt(std::abs(Delta));
                    if(U<1.)GapTrial=UnEase(GapFrom+Delta*Ease(U));
                }
                return {GapTrial,Want};
            }
            if(Instant)Hold=DemandTime=0.;
            const Demand D(Spec,Who,Instant);
            const bool Private=Rule==Mode::Closed;
            const bool Sensor=Spec.Passage()||D.Nearby||D.Facing;
            const bool Request=Rule==Mode::Open || (Rule==Mode::Auto&&Sensor) ||
                (Private&&(D.Standing||DemandTime>0.));
            DemandTime=std::fmax(0.,DemandTime-Dt);
            Hold=Request?1.38:std::fmax(0.,Hold-Dt);
            Want=Hold>0.;
            Stop=Private&&Want?Halt::Person:Halt::None;
            // Never jump to a sensor fraction mid-travel. A sprint may pause
            // briefly at the stile while measured clearance is being made.
            const double Speed=Spec.Kind==Type::Pivot?.765:Spec.Kind==Type::Vent?.83:Spec.Kind==Type::Patio?.84:1.;
            const double Next=Instant?(Want?1.:0.):Unit(Progress+Dt*Speed*(Want?1.48:-.985));
            return {Next,Want};
        }
    };
    inline bool Walk(const Skin& Body,V A,V B,double Base,double Top)
    {
        // Match the walking radius used by the architecture. A continuous
        // sweep also handles sprinting between frames and narrow open leaves.
        const OBB Person{{A.x,A.y,.5*(Top+Base)},{Radius,Radius,.5*(Top-Base)}};
        const V Delta{B.x-A.x,B.y-A.y,0.};
        for(int I=0;I<Body.Count;I++)
        {
            OBB Part=Body.Part[I];
            // Wait far enough back for the thicker lock escutcheon to slide
            // past. Test the actual width at every frame, even at a sprint.
            if(I==0)Part.half.y=std::fmax(Part.half.y,4.16)+.28;
            if(std::abs(Part.c.z-Person.c.z)>Part.extent({0.,0.,1.})+Person.half.z)continue;
            QClear::Hit Hit;
            QClear::sweep(Person,Delta,Part,.0,Hit);
            if(Hit.blocked&&Hit.t<1.)return false;
        }
        return true;
    }
    inline bool SwingWait(const Leaf& Spec,const Motion& State,V From,V To,double Carry=0.)
    {
        if(Spec.Kind!=Type::Pivot || State.Progress>=.999 || (State.DemandTime<=0. && !State.Want))return false;
        const V A=Unplace(Spec.Frame,From),B=Unplace(Spec.Frame,To);
        if(A.y<=0. || B.y>=A.y || std::abs(B.x-Spec.Center())>Spec.Half-10.)return false;
        // Start the swing while the user is still outside the tip arc. The
        // same advance is reserved for a cup held in front of the body.
        const double Line=146.+Carry;
        return B.y<Line;
    }
    inline Halt Guard(const Skin& A,const Skin& B,const Observer& Who,bool Instant)
    {
        const OBB Person{{Who.Eye.x,Who.Eye.y,Who.Eye.z-66.},{Radius,Radius,74.}};
        for(int I=0;I<A.Count;I++)
        {
            const OBB& Part=A.Part[I];
            const V Delta=B.Part[I].c-Part.c;
            if(!Instant)
            {
                QClear::Hit Touch;
                QClear::sweep(Part,Delta,Person,.12,Touch);
                if(Touch.blocked&&Touch.t<1.)return Halt::Person;
            }
            if(Who.Carry)
            {
                OBB Swept=Part;
                Swept.c=Part.c+Delta*.5;
                Swept.half=Part.half+Abs(Direction(Part,Delta))*.5;
                const V Arm=Who.Finger-Who.Eye;
                const V Margin{1.94,1.94,1.94};
                if(Ray(Swept,Who.Eye,Arm,Margin)<=1. && Ray(Part,Who.Eye,Arm,Margin)>1.)return Halt::Arm;
            }
        }
        return Halt::None;
    }
    inline bool Intercepts(const Skin& A,const Skin& B,const OBB& Article)
    {
        for(int K=0;K<A.Count;K++)
        {
            QClear::Hit Touch;
            QClear::sweep(A.Part[K],B.Part[K].c-A.Part[K].c,Article,.029,Touch);
            if(Touch.blocked&&Touch.t<1.)return true;
        }
        return false;
    }
    // Tight enclosing box of a short turn. The half-angle frame contains all
    // corners of both end poses. Arc sagitta covers the intermediate points.
    inline OBB ArcBox(const OBB& Start,const OBB& End,V Hinge,double Angle)
    {
        OBB Q=Start;
        Q.c=(Start.c+End.c)*.5;
        const double R=std::sqrt((Start.c-Hinge).sq())+std::sqrt(Start.half.sq());
        const double Sag=R*(1.-std::cos(.5*Angle))+.00001;
        double H[3]{};
        for(int J=0;J<3;J++)
        {
            const auto D=Start.a[J]+End.a[J];
            const auto N=D*(1./std::sqrt(std::fmax(1.e-12,D.sq())));
            Q.a[J]=N;
            H[J]=std::fmax(Start.extent(N),End.extent(N))+.5*std::abs(N.dot(End.c-Start.c))+Sag;
        }
        Q.half={H[0],H[1],H[2]};
        return Q;
    }
    inline OBB MidArc(const OBB& A,const OBB& Span,V Hinge)
    {
        OBB M=Span;M.half=A.half;
        M.c=Hinge+Axis(M,Direction(A,A.c-Hinge));
        return M;
    }
    inline bool EnterArc(const OBB& A,const OBB& B,const OBB& Span,const OBB& Target,double Pad,V Hinge,double Angle)
    {
        if(QClear::clearance(Span,Target)>Pad)return false;
        const double Initial=QClear::clearance(A,Target);
        const double Finish=QClear::clearance(B,Target);
        // A resting contact may separate. A shallow bounding-box overlap in
        // a fast moving leaf is resolved by splitting only the ambiguous arc.
        if(Initial<=Pad)return Finish<Initial-.000001;
        if(Finish<=Pad || Angle<.000022)return true;
        const OBB M=MidArc(A,Span,Hinge);
        return EnterArc(A,M,ArcBox(A,M,Hinge,Angle*.5),Target,Pad,Hinge,Angle*.5) ||
               EnterArc(M,B,ArcBox(M,B,Hinge,Angle*.5),Target,Pad,Hinge,Angle*.5);
    }
    inline bool ArmArc(const OBB& A,const OBB& B,const OBB& Span,V Eye,V Arm,V Hinge,double Angle)
    {
        constexpr V Margin{1.94,1.94,1.94};
        if(Ray(Span,Eye,Arm,Margin)>1.)return false;
        const double U=Ray(A,Eye,Arm,Margin),V1=Ray(B,Eye,Arm,Margin);
        if(U<=1.)return V1<U-.000001;
        if(V1<=1. || Angle<.000022)return true;
        const OBB M=MidArc(A,Span,Hinge);
        return ArmArc(A,M,ArcBox(A,M,Hinge,Angle*.5),Eye,Arm,Hinge,Angle*.5) ||
               ArmArc(M,B,ArcBox(M,B,Hinge,Angle*.5),Eye,Arm,Hinge,Angle*.5);
    }
    template<class FItems>
    inline Halt Turn(const Leaf& Spec,double From,double To,const Observer& Who,bool Instant,const FItems& Check)
    {
        const double Angle=std::abs(To-From)*std::abs(Spec.Travel)*Rad;
        if(Angle<1.e-10)return Halt::None;
        const int Samples=int(std::ceil(Angle/(2.0*Rad)));
        const OBB Person{{Who.Eye.x,Who.Eye.y,Who.Eye.z-66.},{Radius,Radius,74.}};
        const V Arm=Who.Finger-Who.Eye;
        Skin A(Spec,From);
        for(int I=1;I<=Samples;I++)
        {
            const Skin B(Spec,From+(To-From)*I/Samples);
            for(int K=0;K<A.Count;K++)
            {
                const auto& U=A.Part[K];
                const auto& V1=B.Part[K];
                const auto Span=ArcBox(U,V1,Spec.Frame.c,Angle/Samples);
                if(Instant)
                {
                    if(I==Samples && QClear::clearance(V1,Person)<0.)return Halt::Person;
                }
                else if(EnterArc(U,V1,Span,Person,.12,Spec.Frame.c,Angle/Samples))return Halt::Person;
                if(Who.Carry && ArmArc(U,V1,Span,Who.Eye,Arm,Spec.Frame.c,Angle/Samples))return Halt::Arm;
                if(Check(U,V1,Span,Spec.Frame.c,Angle/Samples))return Halt::Item;
            }
            A=B;
        }
        return Halt::None;
    }
    inline double Reach(const Skin& S,V Eye,V End)
    {
        double T=1.;
        for(int J=0;J<S.Count;J++)
        {
            const double U=Ray(S.Part[J],Eye,End-Eye,{1.7,1.7,1.7});
            if(U>.00001&&U<T)T=U;
        }
        return T;
    }
}
