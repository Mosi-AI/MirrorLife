
#pragma once
#include "QilanMirrorDew.h"

// Standalone model. Distances are metres, flow rates are millilitres per
// second, and times are seconds. Each shower owns its own finite water ledger.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <utility>
#include <vector>

namespace QShower
{
    constexpr double Turn=6.283185307179586476925,Rad=Turn/360.,Gravity=9.81;
    constexpr int Top=164,Ports=188;
    inline double Bound(double X,double A,double B){return X<A?A:X>B?B:X;}
    inline double Unit(double X){return Bound(X,0.,1.);}
    inline double Ease(double X){X=Unit(X);return X*X*(3.-2.*X);}
    inline double Slide(double A,double B,double Step){return A+Bound(B-A,-Step,Step);}
    inline double Hash(uint32_t V)
    {
        V^=V>>16;V*=0x7feb352dU;V^=V>>15;V*=0x846ca68bU;V^=V>>16;
        return double(V&65535)/65536.;
    }
    struct V3
    {
        double X=0.,Y=0.,Z=0.;
        V3 operator+(V3 V)const{return {X+V.X,Y+V.Y,Z+V.Z};}
        V3 operator-(V3 V)const{return {X-V.X,Y-V.Y,Z-V.Z};}
        V3 operator*(double K)const{return {X*K,Y*K,Z*K};}
        V3 operator/(double K)const{return (*this)*(1./K);}
        double Dot(V3 V)const{return X*V.X+Y*V.Y+Z*V.Z;}
        V3 Cross(V3 V)const{return {Y*V.Z-Z*V.Y,Z*V.X-X*V.Z,X*V.Y-Y*V.X};}
        double Length()const{return std::sqrt(Dot(*this));}
        V3 Axis()const{const double L=Length();return L>1.e-10?(*this)/L:V3{0.,0.,1.};}
    };
    inline V3 RX(V3 P,double A)
    {
        const double C=std::cos(A),S=std::sin(A);
        return {P.X,C*P.Y-S*P.Z,S*P.Y+C*P.Z};
    }
    inline V3 RZ(V3 P,double A)
    {
        const double C=std::cos(A),S=std::sin(A);
        return {C*P.X-S*P.Y,S*P.X+C*P.Y,P.Z};
    }
    struct Rack
    {
        int Id=0;
        double Width=0.,Depth=0.,Inlet=0.,Glass=0.;
        V3 Plate,Clip;
        bool Deep()const{return Id==4;}
        V3 Frame(V3 V)const{return Deep()?V:V3{V.Y,-V.X,V.Z};}
        double Start()const{return Inlet+(Deep()?.028:.0492);}
        double Left()const{return Deep()?.012:.047;}
        double Right()const{return Width-.012;}
        double End()const{return Depth-(Deep()?.034:.012);}
        double Pitch()const{return Deep()?std::tan(.82*Rad):.0137/(Depth-Start());}
        double Surface(double Y)const
        {
            if(Y<Start())return Deep()?.0145:.011;
            return (Deep()?.0117+.001/std::cos(.82*Rad):.01)+(Y-Start())*Pitch();
        }
        double FrontWidth()const{return Glass-(Deep()?.02:.035);}
        double FrontStart()const{return Deep()?.01:.035;}
        // The B2 return starts six millimetres behind the back lining.
        // Both polished edges are 10 mm in from the ends of the 1.891 m rail.
        double SideStart()const{return .004;}
        double SideWidth()const{return Depth-.014;}
    };
    constexpr V3 Stub={0.,.101,-.411},Ferrule={0.,.173,-.092};
    struct Pose
    {
        V3 End=Ferrule;
        double Pan=0.,Tilt=0.;
        V3 Rotate(V3 V)const{return RZ(RX(V,Tilt),Pan);}
        V3 Transform(V3 P)const{return End+Rotate(P-Ferrule);}
        V3 Place(const Rack& Bay,V3 P)const{return Bay.Clip+Bay.Frame(Transform(P));}
        V3 Direction(const Rack& Bay,V3 D)const{return Bay.Frame(Rotate(D));}
    };
    // Pull through the open front of the U-clip first. The same curve is used
    // in reverse when the pointer is released. Tilt is relative to the socket.
    inline Pose Grasp(const Rack& Bay,double Travel,double Pan,double Rise)
    {
        const double Free=Ease((Travel-.20)/.80),Unseat=Ease(Travel/.22);
        const double Lateral=(Bay.Id==0?.025:.068)*Pan;
        Pose P;
        P.End=Ferrule+V3{-Lateral*Free,.049*Unseat+.176*Free,(-.172+.067*Rise)*Free};
        P.Pan=Free*Rad*Pan*(Bay.Id==0?14.:Bay.Deep()?46.:64.);
        P.Tilt=Free*Rad*(-12.+(Bay.Deep()?29.:22.)*Rise);
        // At the doorless entry the wall clip has an angled stop. Let the
        // wrist pitch down while crossing the opening and back up only over
        // the protected area of the pane. No invisible collision plane.
        if(!Bay.Deep() && Bay.Id!=0 && P.Pan>.0)
        {
            const double Aim=P.Pan/Rad;
            const double Towards=Ease((Aim-14.)/13.)*(1.-Ease((Aim-50.)/8.));
            P.Tilt=std::fmin(P.Tilt,Rad*(12.-59.*Towards));
        }
        return P;
    }
    struct Curve
    {
        V3 A,B,C,D,EndLead{};
        V3 Eval(double U)const
        {
            const double T=1.-U;
            const double V=U*U,W=V*V,Z=W*W;
            return A*(T*T*T)+B*(3.*T*T*U)+(C+EndLead*(Z*W*V))*(3.*T*U*U)+D*(U*U*U);
        }
        double Length()const
        {
            double R=0.;V3 P=A;
            for(int I=1;I<=51;I++){const V3 Q=Eval(I/51.);R+=(P-Q).Length();P=Q;}
            return R;
        }
    };
    inline Curve Tube(const Pose& P)
    {
        const V3 Tail{-.055,.04,-.54},Bend{.153,.161,-.943};
        static const double Cord=Curve{Stub,Stub+Tail,Ferrule+Bend,Ferrule}.Length();
        // Preserve the original hose length. The crimp at the moving end
        // turns with the handset. Keep its first bend clear of the wall tile.
        // A rotating crimp steers the first few centimetres while gravity
        // keeps the bottom of the loop broad, even at full wrist pitch.
        const V3 Arc=RZ(RX(Bend,.24*P.Tilt),.17*P.Pan);
        const V3 Swivel=(P.Rotate({.0,.0,-Bend.Length()})-Arc)*Ease((P.End.Y-.20)/.091);
        double Lo=.06,Hi=1.42;
        Curve Q{Stub,Stub+Tail,P.End+Arc,P.End};
        for(int I=0;I<16;I++)
        {
            const double Mid=(Lo+Hi)*.5;
            Q.B=Stub+Tail*Mid;Q.C=P.End+Arc*Mid;Q.EndLead=Swivel*Mid;
            if(Q.Length()>Cord)Hi=Mid;else Lo=Mid;
        }
        return Q;
    }

    struct Source
    {
        V3 P,D;
    };
    inline std::array<Source,Ports> Holes(const Rack& Bay)
    {
        std::array<Source,Ports> Q{};
        constexpr double Radii[8]={.0146,.031,.047,.064,.081,.101,.119,.133};
        constexpr int Count[8]={6,10,13,18,21,29,32,35};
        int J=0;
        for(int Ring=0;Ring<8;Ring++)
        {
            const double R=Radii[Ring];
            for(int I=0;I<Count[Ring];I++)
            {
                const double Angle=Turn*I/Count[Ring]+R*22.;
                const V3 D{R*std::cos(Angle),R*std::sin(Angle),0.};
                Q[J]={Bay.Plate+Bay.Frame(D)+V3{0.,0.,-.00545},
                      (Bay.Frame(D)*.391+V3{0.,0.,-1.}).Axis()};
                J++;
            }
        }
        for(int Row=0;Row<8;Row++)
            for(int Column=-1;Column<=1;Column++)
                Q[J++]={Ferrule+RX({Column*.006,.021,.207+Row*.01},-16.*Rad),
                         RX(V3{Column*.034,1.,(Row-3.5)*.0095}.Axis(),-16.*Rad)};
        return Q;
    }

    struct Valve
    {
        bool Open[2]={};
        double Stroke[2]={},Rate[2]={};
        int Set=3,Fine=0;
        double Knob=3.,Line=21.,Outlet=21.,HeatMl=0.,HotC=52.;
        static constexpr double Marks[5]={21.,29.,34.,37.,39.};
        double Setpoint()const{return Marks[Set]+Fine;}
        double Demand()const
        {
            // Fractions of a physical notch, not equal increments of angle.
            return Set==4?4.:Set+double(Fine)/(Marks[Set+1]-Marks[Set]);
        }
        void Detent(int J){Set=J;Fine=0;}
        void Nudge(int Sign)
        {
            const double Aim=Bound(Setpoint()+Sign,Marks[0],Marks[4]);
            Set=0;
            while(Set<4 && Aim>=Marks[Set+1])++Set;
            Fine=int(Aim-Marks[Set]);
        }
        double Dial(int I)const
        {
            if(!I)return (Knob-3.)*39.*Rad;
            return Ease(Stroke[I-1])*(-72.*Rad);
        }
        void Press(int Part)
        {
            if(Part==0)Detent((Set+1)%5);
            else if(Part==1 || Part==2)Open[Part-1]=!Open[Part-1];
        }
        bool Running()const{return Open[0]||Open[1]||Stroke[0]>0.||Stroke[1]>0.||Knob!=Demand();}
        void Advance(double Dt,double Pressure)
        {
            Knob=Slide(Knob,Demand(),6.*Dt);
            for(int I=0;I<2;I++)Stroke[I]=Slide(Stroke[I],Open[I]?1.:0.,Dt*4.1);
            const double Share=std::sqrt(Unit(Pressure)/(1.+.248*Ease(Stroke[0])*Ease(Stroke[1])));
            Rate[0]=134.*Share*Ease(Stroke[0]);Rate[1]=86.*Share*Ease(Stroke[1]);
            // A 264 mL branch between the mixer and the outlets. Exponential
            // flushing has an exact volume-averaged outlet temperature.
            const double DV=Dt*(Rate[0]+Rate[1]);
            const int I=Knob>=4.?3:int(Knob);
            const double Requested=Marks[I]+(Marks[I+1]-Marks[I])*(Knob-I);
            const double Mixed=(std::min)(Requested,HotC);
            Line=21.+(Line-21.)*std::exp(-Dt/129.);
            if(DV>1.e-9)
            {
                const double C=DV/264.,Turnover=-std::expm1(-C);
                Outlet=Mixed+(Line-Mixed)*Turnover/C;
                Line+=(Mixed-Line)*Turnover;
                if(HotC>16.)HeatMl+=DV*Unit((Mixed-16.)/(HotC-16.));
            }
            else Outlet=Line;
        }
    };

    enum class Surface : uint8_t {Free,Bed,Grate,Pane,Side,Wall,Seat,Room,Prop,Cup,Person};
    struct Touch
    {
        Surface Type=Surface::Free;
        double T=1.;
        V3 P{};
        void Hit(double Time,Surface Kind,V3 A,V3 Delta)
        {
            if(Time>=-.000001 && Time<=T){T=Unit(Time);P=A+Delta*T;Type=Kind;}
        }
    };
    inline void BoxFace(Touch& Hit,V3 A,V3 D,V3 L,V3 H,Surface Kind=Surface::Seat)
    {
        double LoT=0.,HiT=Hit.T;
        const auto Plane=[&](double P,double U,double Lo,double Hi)
        {
            if(std::fabs(U)<1.e-10)return P>=Lo&&P<=Hi;
            const double A0=(Lo-P)/U,B=(Hi-P)/U;
            LoT=std::fmax(LoT,std::fmin(A0,B));HiT=std::fmin(HiT,std::fmax(A0,B));
            return LoT<=HiT;
        };
        if(Plane(A.X,D.X,L.X,H.X)&&Plane(A.Y,D.Y,L.Y,H.Y)&&Plane(A.Z,D.Z,L.Z,H.Z))
            Hit.Hit(LoT,Kind,A,D);
    }
    inline Touch PlaneHit(const Rack& Bay,V3 A,V3 B)
    {
        Touch Hit;
        const V3 D=B-A;
        if(D.Z<0. && B.Z<.06)
        {
            const double Y0=Bay.Start(),Slope=Bay.Pitch();
            const double H=Bay.Surface(Y0)+(A.Y-Y0)*Slope;
            const double T=(H-A.Z)/(D.Z-Slope*D.Y);
            if(A.Y+D.Y*T>=Y0)Hit.Hit(T,Surface::Bed,A,D);
            const double Low=(Bay.Deep()?.014:.0108);
            const double Q=(Low-A.Z)/D.Z;
            if(A.Y+D.Y*Q<Y0)Hit.Hit(Q,Surface::Grate,A,D);
        }
        if(D.X<0. && B.X<Bay.Left())
        {
            const double T=((Bay.Deep()?.004:.045)-A.X)/D.X,Y=A.Y+D.Y*T;
            const bool Pane=Bay.Deep() && Y>=Bay.SideStart() && Y<=Bay.SideStart()+Bay.SideWidth();
            Hit.Hit(T,Pane?Surface::Side:Surface::Wall,A,D);
        }
        if(D.X>0. && B.X>=Bay.Width)Hit.Hit((Bay.Width-A.X)/D.X,Surface::Wall,A,D);
        if(D.Y<0. && B.Y<=(Bay.Deep()?.0:.191))Hit.Hit(((Bay.Deep()?.0:.191)-A.Y)/D.Y,Surface::Wall,A,D);
        if(Bay.Deep() && D.Y>0. && B.Y>=Bay.Depth-.017)
        {
            // The actual 11 x 14 mm edge extrusion seats into the 33 mm sole.
            // The adjacent walk-in opening remains open.
            if(B.Z<.055)
                BoxFace(Hit,A,D,{0.,Bay.Depth-.0165,.026},{Bay.Glass,Bay.Depth+.0165,.052},Surface::Wall);
            if(B.X<.064 || B.X>Bay.Glass-.064)
                for(double X:{.009,Bay.Glass-.009})
                    BoxFace(Hit,A,D,{X-.0055,Bay.Depth-.007,.0405},{X+.0055,Bay.Depth+.007,2.4435},Surface::Wall);
        }
        if(D.Y>0. && B.Y>=Bay.Depth-.004)
        {
            const double T=(Bay.Depth-.004-A.Y)/D.Y,X=A.X+D.X*T;
            const bool Glass=X>=Bay.FrontStart() && X<Bay.FrontStart()+Bay.FrontWidth();
            const bool Moulding=Bay.Deep() && X>=.0035 && X<Bay.Glass-.0035;
            Hit.Hit(T,Glass?Surface::Pane:(Moulding?Surface::Wall:Surface::Room),A,D);
        }
        // Vertical lip at the cut edge between the slot and first tile.
        if(Hit.Type==Surface::Free && B.Z<.018 && D.Y!=0.)
        {
            const double Q=(Bay.Start()-A.Y)/D.Y;
            if(Q>=0. && Q<=1. && A.Z+Q*D.Z<=std::fmax(Bay.Surface(Bay.Start()),Bay.Deep()?.014:.0108))
                Hit.Hit(Q,Surface::Grate,A,D);
        }
        if(B.Z<.51 && A.Z>.32)
        {
            if(Bay.Deep())BoxFace(Hit,A,D,{1.518,.0,.41},{2.62,.534,.484});
            else if(Bay.Id==1)BoxFace(Hit,A,D,{Bay.Width-1.12,.314,.389},{Bay.Width-.144,.691,.438});
            else if(Bay.Id==2)BoxFace(Hit,A,D,{Bay.Width-1.196,.202,.402},{Bay.Width-.02,.7,.506});
            else if(Bay.Id==3)BoxFace(Hit,A,D,{Bay.Width-.971,.28,.403},{Bay.Width-.105,.662,.445});
        }
        return Hit;
    }


    // A free surface in the falling direction J -> J-1. Tangential dilution,
    // deposition, evaporation and delivery into the next reach are all volumes.
    template<int NX,int NY> struct Sheet
    {
        static constexpr int W=NX,H=NY;
        std::array<double,NX*NY> Cell{};
        double Total=0.;
        int Index(int I,int J)const{return J*NX+I;}
        double At(int I,int J)const
        {
            if(I<0||J<0||I>=NX||J>=NY)return 0.;
            return Cell[Index(I,J)];
        }
        void Add(double X,double Y,double Ml)
        {
            if(!(Ml>0.))return;
            const double U=Bound(X*NX-.5,.0,NX-1.000001),V=Bound(Y*NY-.5,.0,NY-1.000001);
            const int A=int(U),B=int(V);
            const double DX=U-A,DY=V-B;
            Cell[Index(A,B)]+=Ml*(1.-DX)*(1.-DY);
            Cell[Index(A+1,B)]+=Ml*DX*(1.-DY);
            Cell[Index(A,B+1)]+=Ml*(1.-DX)*DY;
            Cell[Index(A+1,B+1)]+=Ml*DX*DY;
            Total+=Ml;
        }
        double Count()const
        {
            double Sum=0.;
            for(double V:Cell)Sum+=V;
            return Sum;
        }
        template<class Sink> void Run(double Dt,double Width,double Height,bool Vertical,double& Lost,Sink Down)
        {
            if(Total<1.e-11)return;
            double Next=0.;
            const double DY=Height/NY;
            const double One=Width/NX*DY*1000.; // volume of a 1 mm layer
            const double Left=One*(Vertical?.009:.018);
            const double Dry=One*Dt*(Vertical?.00125:.00116);
            std::array<double,NX*NY> New{};
            for(int J=0;J<NY;J++)
                for(int I=0;I<NX;I++)
                {
                    const int K=Index(I,J);
                    const double Raw=Cell[K];
                    if(Raw<=0.)continue;
                    const double Removed=std::fmin(Dry,Raw);
                    Lost+=Removed;
                    const double V=Raw-Removed;
                    if(V<=0.)continue;
                    // Water at rest makes a thin adhering trace. A thicker
                    // layer advects faster. No cell can debit more than it has.
                    const double Q=std::fmax(0.,V-Left);
                    const double Speed=Vertical?.108+.43*Unit(V/One):.089+.267*Unit(V/(One*.87));
                    const double Transfer=Q*std::fmin(.75,Speed*Dt/DY);
                    double Remaining=V-Transfer;
                    if(J>0)New[Index(I,J-1)]+=Transfer;
                    else if(Transfer>0.)Down((I+.5)/NX,Transfer);
                    for(int Dir:{-1,1})
                    {
                        if(I+Dir<0||I+Dir>=NX)continue;
                        const int M=Index(I+Dir,J);
                        const double Lateral=std::fmin(Remaining*.24,std::fmax(0.,Q-Cell[M])*Dt*(Vertical?.25:1.83));
                        New[M]+=Lateral;
                        Remaining-=Lateral;
                    }
                    New[K]+=Remaining;
                    Next+=V;
                    if(J==0)Next-=Transfer;
                }
            Cell=New;Total=Next;
        }
    };
    using Runoff=Sheet<37,28>;
    using Glass=Sheet<31,37>;
    struct Drop
    {
        V3 P,Speed;
        double Ml=0.,Age=0.;
        int Hole=0;
        uint32_t Seed=0;
    };
    struct Spray
    {
        V3 P,V;
        double Radius=0.;
    };
    struct Meter
    {
        double Mist=0.,Drawn=0.,Drained=0.,Vapor=0.,Taken=0.,Outside=0.,Fallen=0.;
        double Accumulated=0.,WetSkin=0.,Wetted=0.,GlassHits=0.,SeatRunoff=0.;
        double Debit()const{return Drained+Vapor+Taken+Outside+Fallen;}
    };
    struct Stream
    {
        Rack Bay{};
        Valve Mixer{};
        std::array<Source,Ports> Nozzle{};
        std::array<double,Ports> Pending{},Next{};
        std::array<uint32_t,Ports> Serial{};
        std::array<Spray,Ports> Origins{};
        std::vector<Drop> Live;
        Runoff Floor;
        Glass Front,Side;
        Pose Handle;
        Meter Reading;
        bool Held=false,Blocked=false;
        double Now=0.,Travel=0.,Pan=0.,Rise=0.,WantPan=0.,WantRise=0.;
        double InDrain=0.,LastHit=-9.,NearHand=-9.,SkinUntil=-9.;
        static constexpr double Period=1./32.;
        explicit Stream(const Rack& Site):Bay(Site),Nozzle(Holes(Bay))
        {
            for(int J=0;J<Ports;J++)Next[J]=Period*Hash(2813u+uint32_t(J));
        }
        void Restore()
        {
            auto V=std::move(Live);V.clear();
            *this=Stream(Bay);Live=std::move(V);
        }
        bool Busy()const
        {
            return Held||Travel>0.||Mixer.Running()||!Live.empty()||InDrain>.000001||
                Floor.Total+Front.Total+Side.Total>1.e-10;
        }
        double Flying()const
        {
            double Ml=0.;
            for(const auto& D:Live)Ml+=D.Ml;
            for(double V:Pending)Ml+=V;
            return Ml;
        }
        double Balance()const
        {
            return Reading.Drawn-Reading.Debit()-InDrain-Flying()-Floor.Count()-Front.Count()-Side.Count();
        }
        double PaneTop()const{return Bay.Deep()?2.441:2.341;}
        double PaneLow()const{return Bay.Deep()?.044:.027;}
        void WetBed(V3 P,double Ml)
        {
            if(P.Y<=Bay.Start())InDrain+=Ml;
            else Floor.Add((P.X-Bay.Left())/(Bay.Right()-Bay.Left()),(P.Y-Bay.Start())/(Bay.End()-Bay.Start()),Ml);
        }
        void Run(double Dt)
        {
            Front.Run(Dt,Bay.FrontWidth(),PaneTop()-PaneLow(),true,Reading.Vapor,[&](double X,double V)
                {WetBed({Bay.FrontStart()+Bay.FrontWidth()*X,Bay.End(),0.},V);});
            if(Bay.Deep())Side.Run(Dt,Bay.SideWidth(),PaneTop()-PaneLow(),true,Reading.Vapor,[&](double Y,double V)
                {WetBed({Bay.Left(),Bay.SideStart()+Y*Bay.SideWidth(),0.},V);});
            Floor.Run(Dt,Bay.Right()-Bay.Left(),Bay.End()-Bay.Start(),false,Reading.Vapor,[&](double,double V)
                {InDrain+=V;});
            // Short residence time at the removable grate, bounded trap flow.
            const double Out=std::fmin(InDrain,std::fmin(315.*Dt,InDrain<.005?InDrain:InDrain*(-std::expm1(-Dt/.138))));
            InDrain-=Out;Reading.Drained+=Out;
        }
        void Supply(double Dt)
        {
            const double Added=Dt*(Mixer.Rate[0]+Mixer.Rate[1]);
            Reading.Drawn+=Added;
            // The warm aerosol is a subset of the evaporation debit.
            // Do not credit it to the drain or to a cup intercepted below.
            const double Evap=QDew::Fraction(Mixer.Outlet);
            Reading.Mist+=Added*Evap;
            Reading.Vapor+=Added*Evap;
            for(int I=0;I<Ports;I++)
            {
                const bool Rain=I<Top;
                auto& E=Origins[I];
                const Source& T=Nozzle[I];
                const double Flow=Mixer.Rate[Rain?0:1]/(Rain?Top:Ports-Top);
                E.P=Rain?T.P:Handle.Place(Bay,T.P);
                const double Ratio=Flow/(Rain?134./Top:86./(Ports-Top));
                const double Speed=(Rain?1.511:2.719)*std::sqrt(Unit(Ratio))+.035;
                E.V=(Rain?T.D:Handle.Direction(Bay,T.D))*Speed;
                E.Radius=std::sqrt(Flow*1.e-6/(Speed*Turn*.5));
                Pending[I]+=Flow*Dt*(1.-Evap);
                if(Next[I]<Now-Period)Next[I]=Now+Period*Hash(2813u+uint32_t(I));
                if(Now<Next[I] && Flow>0.)continue;
                if(Pending[I]>0.)
                {
                    const uint32_t Tick=Serial[I]++;
                    const uint32_t Seed=(256u*Tick+uint32_t(I))*1031u+3079u;
                    const V3 V=E.V*(.982+.036*Hash(Seed))
                        +V3{Hash(Seed+1)-.5,Hash(Seed+2)-.5,Hash(Seed+3)-.5}*.023;
                    Live.push_back({E.P,V,Pending[I],0.,I,Seed});
                    Pending[I]=0.;
                }
                if(Flow<=0.)Next[I]=Now+Period*Hash(2813u+uint32_t(I));
                else
                {
                    if(Next[I]<Now-Period)Next[I]=Now;
                    Next[I]+=Period;
                }
            }
        }
        void Land(Drop D,const Touch& H)
        {
            LastHit=Now;
            if(H.Type==Surface::Cup){Reading.Taken+=D.Ml;NearHand=Now;return;}
            if(H.Type==Surface::Room){Reading.Outside+=D.Ml;return;}
            if(H.Type==Surface::Pane && H.P.Z>=PaneLow())
            {
                Front.Add((H.P.X-Bay.FrontStart())/Bay.FrontWidth(),(H.P.Z-PaneLow())/(PaneTop()-PaneLow()),D.Ml);
                Reading.GlassHits+=D.Ml;return;
            }
            if(H.Type==Surface::Side && H.P.Z>=PaneLow())
            {
                Side.Add((H.P.Y-Bay.SideStart())/Bay.SideWidth(),(H.P.Z-PaneLow())/(PaneTop()-PaneLow()),D.Ml);
                Reading.GlassHits+=D.Ml;return;
            }
            if(H.Type==Surface::Grate){InDrain+=D.Ml;return;}
            if(H.Type==Surface::Person){Reading.WetSkin+=D.Ml;SkinUntil=Now+.39;}
            if(H.Type==Surface::Prop){Reading.Wetted+=D.Ml;NearHand=Now;}
            if(H.Type==Surface::Seat)Reading.SeatRunoff+=D.Ml;
            if(H.Type==Surface::Bed && D.Hole>=0 && Hash(D.Seed+7)<.173 && D.Ml>.0005)
            {
                // A secondary droplet is carved out of the arriving volume.
                // It may hit the glass, a wet foot, or the sheet a second time.
                const double Angle=Turn*Hash(D.Seed+8);
                const double Spread=.43+.806*Hash(D.Seed+9);
                const V3 V{std::cos(Angle)*Spread,std::sin(Angle)*Spread,.49+.758*Hash(D.Seed+10)};
                const double Share=D.Ml*.115;
                D.Ml-=Share;
                Live.push_back({H.P+V3{0.,0.,.00055},V,Share,0.,-1,D.Seed+43});
            }
            if(H.Type==Surface::Seat && Bay.Deep())WetBed({H.P.X,.553,0.},D.Ml);
            else WetBed(H.P,D.Ml);
        }
        template<class Action> void Flight(double Dt,Action& Contact)
        {
            const V3 Fall{0.,0.,-Gravity};
            const size_t N=Live.size();
            size_t To=0;
            for(size_t I=0;I<N;I++)
            {
                Drop D=Live[I];
                const auto B=D.P+D.Speed*Dt+Fall*(.5*Dt*Dt);
                Touch Hit=PlaneHit(Bay,D.P,B);
                Contact(D.P,B,D.Ml,Hit);
                if(Hit.Type!=Surface::Free){Land(D,Hit);continue;}
                D.P=B;D.Speed=D.Speed+Fall*Dt;D.Age+=Dt;
                if(D.Age>1.46 || B.Z<-.002){Reading.Fallen+=D.Ml;continue;}
                Live[To++]=D;
            }
            const size_t After=Live.size();
            for(size_t I=N;I<After;I++)Live[To++]=Live[I];
            Live.resize(To);
        }
        template<class Action,class Safety> void Advance(double Seconds,double Pressure,Action Contact,Safety Allowed)
        {
            // Editor stalls and pause do not release a backlog of water.
            if(!(Seconds>0.))return;
            Seconds=std::fmin(Seconds,.12);
            if(!Busy())
            {
                Now+=Seconds;Mixer.Advance(Seconds,Pressure);
                return;
            }
            const int N=int(std::ceil(Seconds*90.));
            const double Dt=Seconds/N;
            for(int I=0;I<N;I++)
            {
                Now+=Dt;
                if(Held||Travel>0.)
                {
                    const double U=Slide(Travel,Held?1.:0.,Dt*1.97);
                    const double X=Slide(Pan,Held?WantPan:0.,Dt*3.7);
                    const double Y=Slide(Rise,Held?WantRise:0.,Dt*3.7);
                    const Pose Trial=Grasp(Bay,U,X,Y);
                    Blocked=!Allowed(Handle,Trial);
                    if(!Blocked){Travel=U;Pan=X;Rise=Y;Handle=Trial;}
                }
                Mixer.Advance(Dt,Pressure);
                Supply(Dt);
                Flight(Dt,Contact);
                Run(Dt);
            }
        }
    };
}
