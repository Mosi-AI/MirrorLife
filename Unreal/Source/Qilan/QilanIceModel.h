#pragma once
// Millilitres, grams, degrees C and cm. This header is also built by the
// isolated CPU acceptance test. Rendering never selects a different ice count.
#include "QilanImmersion.h"

namespace QIce
{
    using QPour::Sat;
    using QPour::Bound;
    using QPour::Gravity;
    constexpr double Pi=QPour::Circle;
    constexpr int Cells=8,MaxPerCup=4;
    constexpr double SolidMl=7.94055982,IceDensity=.9167,Gram=SolidMl*IceDensity;
    constexpr double MeltJ=333.55,WaterCp=4.182,IceCp=2.09;
    constexpr double FreshG=QImmerse::FreshKgPerMl*1000.,WaterPerMl=WaterCp*FreshG;
    // The clear part is rounded out of stock 20.7 x 21.0 x 19.8 mm,
    // r=3.43. SolidMl is the signed-volume integral over all eight meshes.
    constexpr double HalfX=1.035,HalfY=1.050,HalfZ=.990,Rounding=.343;
    constexpr double Pusher=2.359,Back=34.916,Throat=36.6,Lip=13.4;
    constexpr double Rack=16.61,Race=4.4,Rail=32.2,Drop=.316;
    constexpr double IdleAir=21.5;
    inline double Ease(double V){V=Sat(V);return V*V*(3.-2.*V);}
    inline double Sq(double V){return V*V;}
    struct Point
    {
        double X=0.,Y=0.,Z=0.;
        Point operator+(Point B)const{return {X+B.X,Y+B.Y,Z+B.Z};}
        Point operator-(Point B)const{return {X-B.X,Y-B.Y,Z-B.Z};}
        Point operator*(double K)const{return {X*K,Y*K,Z*K};}
        double Dot(Point B)const{return X*B.X+Y*B.Y+Z*B.Z;}
        double Length()const{return std::sqrt(Dot(*this));}
        Point Limit(double Speed)const
        {
            const double Norm=Length();return Norm>Speed?(*this)*(Speed/Norm):*this;
        }
    };
    struct Thermal
    {
        // Joules per kelvin. The finite wall and the drink retain independent
        // energies. A small fruit/sugar/milk-solid term follows Mix::Extra;
        // fresh meltwater neither duplicates the pigment nor heats the wall.
        double Celsius=IdleAir,Wall=IdleAir,WallJ=0.,SoluteJ=0.;
        static double SolidHeat(const QPour::Mix& Q,int Type)
        {
            return 1.68*FreshG*Q.Dye*Q.Extra(Type);
        }
        double Capacity(double Ml)const{return WaterPerMl*Ml+SoluteJ;}
        double Joules(double Ml)const{return Capacity(Ml)*Celsius;}
        double Total(double Ml)const{return Joules(Ml)+WallJ*Wall;}
        void Feed(double Was,double Added,double Incoming,double Solids=0.)
        {
            if(Added<=0.)return;
            const double E=Joules(Was)+(Added*WaterPerMl+Solids)*Bound(Incoming,0.,100.);
            SoluteJ+=Solids;
            Celsius=Bound(E/Capacity(Was+Added),0.,100.);
        }
        void Couple(double Ml,double T)
        {
            // Exact two-lump exchange for this interval. The wall intercepts
            // the first small pour and subsequently moderates the ice melt.
            const double Liquid=Capacity(Ml);
            if(Liquid<=1.e-7 || WallJ<=1.e-7 || T<=0.)return;
            const double Inv=1./Liquid+1./WallJ;
            const double K=.242+2.29*Sat(std::sqrt(Ml/176.));
            const double J=(Celsius-Wall)*(1.-std::exp(-T*K*Inv))/Inv;
            Celsius-=J/Liquid;Wall+=J/WallJ;
        }
        void Idle(double Chamber,double Ml,double T)
        {
            if(T<=0.)return;
            const double Air=Bound(Chamber,.1,100.);
            const double Liquid=Capacity(Ml);
            if(WallJ>1.e-6)Wall+=(Air-Wall)*(1.-std::exp(-T*(.096+.00052*WallJ)/WallJ));
            if(Liquid>1.e-6)Celsius+=(Air-Celsius)*(1.-std::exp(-T*(.038+.087*Sat(Ml/158.))/Liquid));
            else Celsius=Wall;
            Couple(Ml,T);
        }
    };
    // A stove vessel uses its existing dry mass and 4.18 J/gK liquid model.
    // Commit the true incoming mass and energy together. Updating LiquidG
    // stops its next sensor sample adding the same water at room temperature.
    // No negative intermediate temperature occurs with a very cold empty pan.
    template<class Pot>
    inline void IntoPot(Pot& P,double NetJ,double AddedGrams)
    {
        if(NetJ==0. && AddedGrams==0.)return;
        const double E=P.C*P.HeatCapacity+NetJ;
        P.LiquidG+=AddedGrams;
        P.HeatCapacity+=4.18*AddedGrams;
        P.C=(std::max)(0.,E/(std::max)(1.,P.HeatCapacity));
    }
    enum class Space { RackCell,Falling,Cup,Resting,Empty };
    struct Piece
    {
        Point P,V;
        int Body=-1,Ignore=-1,Slot=0;
        double Age=0.,Mute=0.,Yaw=0.,Spin=0.,Settle=0.;
        double Mass=Gram,Scale=1.,Cold=18.*IceCp*Gram,Fraction=0.;
        Space Mode=Space::RackCell;
        void Escapement()
        {
            // Sliding shutter pulls on the underside before the ice clears
            // the lip. Scatter is mould-specific and never frame-dependent.
            V={2.11+.107*((Slot*5)%7),-.88+.215*((Slot*3)%8),-1.};
            Spin=.102*((Slot*5)%8-3.5);
        }
        double Celsius()const{return Mass>0.?-Cold/(Mass*IceCp):0.;}
        double Volume()const{return Mass/IceDensity;}
        bool Loose()const{return Mode==Space::Falling || Mode==Space::Resting;}
        bool Live()const{return Loose() || Mode==Space::Cup;}
        double Support(Point A)const
        {
            const double C=std::cos(Yaw),S=std::sin(Yaw);
            const double X=A.X*C+A.Y*S,Y=A.Y*C-A.X*S;
            return Scale*(Rounding+(HalfX-Rounding)*std::abs(X)+(HalfY-Rounding)*std::abs(Y)
                          +(HalfZ-Rounding)*std::abs(A.Z));
        }
        // Hydrostatic immersion model: the CDF of the vertical extent of an
        // oriented box integrated over projected width, then rescaled by the
        // real rounded volume. Tiny projected axes reduce to a flat slice.
        double Wet(Point N,double Level)const
        {
            if(Scale<1.e-6 || Mass<=0.)return 0.;
            const double C=std::cos(Yaw),S=std::sin(Yaw);
            double Extent[3]={2.*HalfX*std::abs(N.X*C+N.Y*S),
                              2.*HalfY*std::abs(N.Y*C-N.X*S),2.*HalfZ*std::abs(N.Z)};
            int D=0;double Total=0.,Den=1.;
            for(int I=0;I<3;++I)if(Extent[I]>.003)
            {
                Total+=Extent[I];Den*=Extent[I]*(D+1);Extent[D++]=Extent[I];
            }
            const double Height=(Level-P.Dot(N))/Scale;
            if(Height<=-.5*Total)return 0.;
            if(Height>=.5*Total)return 1.;
            const double W=.5*Total-std::abs(Height);
            double Cdf=0.;
            for(int I=0;I<(1<<D);++I)
            {
                double B=W,K=1.;
                for(int J=0;J<D;++J)if(I&(1<<J)){B-=Extent[J];K=-K;}
                if(B>0.)Cdf+=K*(D==3?B*B*B:D==2?B*B:B);
            }
            const double T=Sat(Cdf/Den);
            return Height>0.?1.-T:T;
        }
        void Contact(Point Normal,double Restitution,double Friction)
        {
            const double U=V.Dot(Normal);
            if(U>=0.)return;
            const Point Tangent=V-Normal*U;
            const double Loss=Sat(Friction*(-U)/(Tangent.Length()+1.e-8));
            V=Tangent*(1.-Loss)-Normal*(U*Restitution);
        }
        // Take heat from a finite bath and from room air. Cold is the energy
        // still needed to reach 0 C; phase change starts only after it is gone.
        double Exchange(Thermal& Bath,double Ml,double Air,double T,bool Supported)
        {
            if(Mass<=0. || T<=0.)return 0.;
            const double Ts=Celsius(),A=Scale*Scale;
            const double Area=Sat(Fraction);
            const double Steam=1.+.46*Sat(V.Length()*.039);
            const double Want=A*Area*1.255*Steam*(Bath.Celsius-Ts)*T;
            const double Budget=Cold+MeltJ*Mass;
            const double Liquid=Bound(Want,0.,(std::min)(Budget,(std::max)(0.,Bath.Joules(Ml))));
            const double Conduction=Supported?.126*(1.-.82*Area)*A*T:0.;
            const double Solid=Bath.WallJ>0. ?
                Bound(Conduction*(Bath.Wall-Ts),0.,(std::min)(Bath.Wall*Bath.WallJ,Budget-Liquid)):0.;
            if(Solid>0.)Bath.Wall-=Solid/Bath.WallJ;
            const double Gain=(.036*(1.-Area)*A*T+(Bath.WallJ<=0.?Conduction:0.))*(Air-Ts);
            const double Heat=Bound(Liquid+Solid+(std::max)(0.,Gain),0.,Budget);
            if(Heat<=Cold)
            {
                Cold-=Heat;
                if(Ml>0.)Bath.Celsius=(std::max)(0.,Bath.Celsius-Liquid/Bath.Capacity(Ml));
                return 0.;
            }
            const double Old=Mass;
            Mass=(std::max)(0.,Mass-(Heat-Cold)/MeltJ);
            Cold=0.;
            // The very last capillary speck (<0.02 mg) is below the solver's
            // film resolution. Transfer it into the same drip instead of loss.
            if(Mass<.00002)Mass=0.;
            const double MeltMl=(Old-Mass)/FreshG;
            Scale=Mass>0.?std::cbrt(Mass/Gram):0.;
            if(Ml+MeltMl>0.)Bath.Celsius=Bound((Bath.Joules(Ml)-Liquid)/Bath.Capacity(Ml+MeltMl),0.,100.);
            return MeltMl;
        }
    };
    // Telemetry reason codes are stable across the native and web layers.
    enum ENotice { Ready,Press,Served,Limited,Offline,DoorClosed,Missing,OffCentre,Out,Busy,Wait,
                   Remove,Collected,Warm,Stalled,EmptyCase };
    enum EPhase { Idle,Opening,Shed,Closing,Advance };
    struct Sensor
    {
        bool Power=true,Open=true,Water=true,Aligned=false,Held=false,Safe=false;
        int Body=-1;
        double Stroke=0.,Freezer=-18.,Cabinet=4.;
    };
    struct Feed
    {
        int Stage=Idle,Note=Ready,Count=Cells,Head=0,Servings=0,Replenished=0,Last=-1;
        int Claim=-1,InFlight=-1;
        bool Armed=true;
        double Shelf=0.,Gate=0.,ReturnFrom=0.,Turn=0.,Phase=0.,Pressed=0.,Timer=0.,Mould=0.,Freeze=0.;
        double Produced=0.,Cleared=0.,Melted=0.,Defrost=0.,Stored=-18.;
        // Once a frame receives a request, the mechanical cycle can only be
        // initiated by a held, aligned cup. Power-up, an unmanned press and
        // deleting loose ice cannot operate the gate.
        int Reason(const Sensor& A)const
        {
            if(!A.Power)return Offline;
            if(!A.Open)return DoorClosed;
            if(Stored>-.3)return Warm;
            if(!A.Held)return Missing;
            if(!A.Aligned)return OffCentre;
            if(!A.Safe)return Limited;
            if(Count==0)return Out;
            return Ready;
        }
        int Find(const Piece* Blocks,int Group)const
        {
            for(int I=0;I<Cells;++I)if(Blocks[I].Mode==Space::RackCell && Blocks[I].Slot==Group)return I;
            return -1;
        }
        static double Height(double Angle)
        {
            // A full 20.7 mm block drops through a 36.4 mm throat only on
            // its final 7 degrees of rotation, after clearing the support.
            return Rack-Drop*Ease(1.-std::abs(std::remainder(Angle,360.))/7.);
        }
        double Degrees()const{return 45.*(Head+Turn);}
        void Chill(Piece* Blocks,const Sensor& A,double Dt)
        {
            Stored+=(A.Freezer-Stored)*(1.-std::exp(-Dt/51.));
            if(Stored>0. && Count)
            {
                // An unpowered bin eventually drains its own thaw water. No
                // ice is fired into the room, even when the door is open.
                Defrost+=Stored*.020*Dt;
                if(Defrost>=Gram && Stage==Idle)
                {
                    const int Tail=Find(Blocks,(Head+Count-1)%Cells);
                    if(Tail>=0){Blocks[Tail].Mode=Space::Empty;--Count;Cleared+=Gram;}
                    Defrost=0.;
                }
            }
            else Defrost=0.;
            if(!A.Power || Stored>-3. || Count==Cells || Stage!=Idle)return;
            int Empty=-1;
            for(int I=0;I<Cells;++I)if(Blocks[I].Mode==Space::Empty){Empty=I;break;}
            if(Empty<0)return;
            if(Mould<Gram)
            {
                if(!A.Water)return;
                const double Water=(std::min)(Gram-Mould,Dt*2.7*FreshG);
                Mould+=Water;Produced+=Water;
                if(Mould<Gram-1.e-9)return;
            }
            // A small already-chilled pocket evaporator. Water runs only
            // during the fill, never to sustain a frozen charge.
            Freeze+=Dt*Bound((-Stored-2.)/16.,0.,1.25)/126.;
            if(Freeze<1.)return;
            Piece& B=Blocks[Empty];B=Piece{};B.Slot=(Head+Count)%Cells;
            B.Cold=-Stored*IceCp*Gram;
            ++Count;++Replenished;Freeze=Mould=0.;
        }
        // Called at <= 1/120 s. A spring restores the gate on loss of power.
        int Tick(Piece* Blocks,const Sensor& A,double Dt)
        {
            Chill(Blocks,A,Dt);
            Timer-=Dt;
            Shelf=Sat(A.Stroke);
            if(Stage==Idle)
            {
                if(Timer<=0.)Note=A.Held?(A.Aligned?Ready:OffCentre):Ready;
                if(Shelf<.19)
                {
                    Pressed=0.;Claim=-1;Armed=true;return -1;
                }
                if(!Armed)return -1;
                if(Shelf<.655){Pressed=0.;Claim=-1;return -1;}
                if(!A.Held){Armed=false;return -1;}
                if(Claim!=A.Body){Claim=A.Body;Pressed=0.;}
                const int Why=Reason(A);
                if(Why!=Ready){Note=Why;Timer=1.36;Pressed=0.;Armed=false;return -1;}
                Pressed+=Dt;
                if(Pressed+.00001<.071){Note=Press;return -1;}
                InFlight=Find(Blocks,Head);
                if(InFlight<0){Timer=2.;Note=Stalled;Armed=false;return -1;}
                Stage=Opening;Phase=Pressed=0.;Note=Busy;Armed=false;
            }
            Phase+=Dt;
            if(Stage==Opening)
            {
                const int Why=Reason(A);
                if(Why!=Ready || Claim!=A.Body || Shelf<.53)
                {
                    // Before the escapement clears its detent the block is
                    // retained at the upper lip of the guide.
                    Note=Why==Ready?Remove:Why;Timer=1.1;
                    ReturnFrom=Gate;Phase=0.;Stage=Gate>1.e-8?Closing:Idle;
                    InFlight=-1;return -1;
                }
                Gate=Ease(Phase/.105);
                if(Phase>=.105)
                {
                    const int I=InFlight;
                    Piece& B=Blocks[I];
                    B.Mode=Space::Falling;B.P={0.,Throat,Rack-Drop};B.Escapement();
                    B.Age=B.Yaw=B.Fraction=0.;B.Cold=(std::max)(0.,-Stored*IceCp*B.Mass);
                    Last=Claim;++Servings;--Count;Gate=1.;Stage=Shed;Phase=0.;
                    Note=Served;Timer=1.12;return I;
                }
            }
            else if(Stage==Shed && Phase>=.122){Phase=0.;ReturnFrom=Gate;Stage=Closing;}
            else if(Stage==Closing)
            {
                // An interrupted request slides shut from the attained opening.
                // The spring needs no power and a blocked mould stays indexed.
                Gate=ReturnFrom*(1.-Ease(Phase/.099));
                if(Phase>=.099){Phase=0.;Stage=InFlight<0?Idle:Advance;Gate=0.;}
            }
            else if(Stage==Advance)
            {
                if(!A.Power){Phase=(std::max)(0.,Phase-Dt);return -1;}
                Turn=Ease(Phase/.416);
                if(Phase>=.416)
                {
                    Turn=Phase=0.;Head=(Head+1)%Cells;Stage=Idle;InFlight=-1;
                }
            }
            return -1;
        }
    };
}

namespace QIce
{
    struct Bath
    {
        Thermal Heat;
        bool Stove=false;
        Point Centre,Submerged;
        double Displaced=0.,Grams=0.,Head=0.,Clearance=1.e6;
        int Count=0;
        double Filled(double Ml)const{return Ml+Displaced;}
        bool Any()const{return Count>0;}
    };
    struct Basin
    {
        Piece* B[Cells]{};
        int Count=0;
        void Collect(Piece* Blocks,int Body)
        {
            Count=0;
            for(int I=0;I<Cells;++I)
                if(Blocks[I].Mode==Space::Cup && Blocks[I].Body==Body)B[Count++]=Blocks+I;
        }
        static bool Open(const QPour::Form& Shape)
        {
            return Shape.N>1 && Shape.Orifice<=0. && Shape.Rim().R>1.89 &&
                   Shape.Rim().H-Shape.P[0].H>2.25;
        }
        // This is a dispenser interlock, never a clamp on liquid or
        // on ice already in flight. A later tip can still spill both.
        static bool CanServe(const QPour::Form& Shape,const Bath& Cup,double Ml)
        {
            if(!Open(Shape) || Cup.Count>=MaxPerCup)return false;
            if(Cup.Filled(Ml)+SolidMl+.32>=Shape.Capacity)return false;
            if(Cup.Count && Cup.Clearance<.18)return false;
            if(Cup.Grams/IceDensity+SolidMl>=Shape.Capacity*.51)return false;
            return Shape.Rim().H-Shape.P[0].H >= (Cup.Count>=2?4.4:2.25);
        }
        static double RadiusAt(const QPour::Form& Shape,double Z,double& Slope)
        {
            Slope=0.;
            // A foot seated within a floating point ulp of the floor still
            // feels the fillet gradient, rather than a vertical phantom wall.
            Z=(std::max)(Z,Shape.P[0].H);
            for(int I=1;I<Shape.N;++I)if(Z<Shape.P[I].H)
            {
                const auto& A=Shape.P[I-1];const auto& C=Shape.P[I];
                Slope=(C.R-A.R)/(C.H-A.H);
                return A.R+(Z-A.H)*Slope;
            }
            return Shape.Rim().R;
        }
        static bool Fits(const QPour::Form& Shape,const Piece& A,double Pad=.011)
        {
            const double C=std::cos(A.Yaw),S=std::sin(A.Yaw);
            const double X=std::abs(C*A.P.X+S*A.P.Y)+(HalfX-Rounding)*A.Scale;
            const double Y=std::abs(-S*A.P.X+C*A.P.Y)+(HalfY-Rounding)*A.Scale;
            return std::sqrt(X*X+Y*Y)+Rounding*A.Scale+Pad<Shape.Rim().R;
        }
        // Exact radial support of a rounded-square horizontal section against
        // the measured inner profile, including the concave foot transition.
        // Move along the local wall normal so neighbouring pieces can stack.
        static double Wall(Piece& A,const QPour::Form& Shape,bool Solve=true)
        {
            const double Floor=Shape.P[0].H,Z0=A.P.Z-HalfZ*A.Scale;
            const double E=Floor-Z0;
            if(E>0. && Solve)
            {
                A.P.Z+=E;
                A.Contact({0.,0.,1.},A.V.Z<-35.?.125:0.,.177);
            }
            if(Z0>Shape.Rim().H)return 0.;
            const double C=std::cos(A.Yaw),S=std::sin(A.Yaw);
            const double X=C*A.P.X+S*A.P.Y,Y=-S*A.P.X+C*A.P.Y;
            const double CornerX=X+std::copysign((HalfX-Rounding)*A.Scale,X);
            const double CornerY=Y+std::copysign((HalfY-Rounding)*A.Scale,Y);
            const double Far=std::hypot(CornerX,CornerY);
            double Gap=0.,Gradient=0.;
            const double Z=A.P.Z-HalfZ*A.Scale;
            for(double H:{0.,.031,.082,.152,.243,Rounding,.745,1.21,2.*HalfZ-Rounding,1.863,1.947})
            {
                if(Z+H*A.Scale>Shape.Rim().H)break;
                double Slope;
                const double Room=RadiusAt(Shape,Z+H*A.Scale,Slope);
                const double Dz=(std::max)(0.,std::abs(H-HalfZ)-HalfZ+Rounding);
                const double Edge=std::sqrt((std::max)(0.,Sq(Rounding)-Sq(Dz)))*A.Scale;
                const double Over=Far+Edge-Room+.006;
                if(Over>Gap){Gap=Over;Gradient=Bound(Slope,-4.,5.);}
            }
            if(Gap>0. && Solve)
            {
                const double T=1./std::sqrt(1.+Sq(Gradient));
                const Point N={-T*(C*CornerX-S*CornerY)/Far,-T*(S*CornerX+C*CornerY)/Far,T*Gradient};
                A.P=A.P+N*(Gap*T);
                A.Contact(N,A.V.Dot(N)<-42.?.151:0.,.028);
            }
            return (std::max)(Gap,E);
        }
        static double Pair(Piece& A,Piece& D,bool Solve=true)
        {
            const Point Dp=D.P-A.P;
            const double Pad=.014;
            double Best=(A.Scale+D.Scale)*HalfZ+Pad-std::abs(Dp.Z);
            if(Best<=0.)return 0.;
            Point N={0.,0.,Dp.Z>=0.?1.:-1.};
            const double Vertical=Best;
            const double AC=std::cos(A.Yaw),AS=std::sin(A.Yaw),DC=std::cos(D.Yaw),DS=std::sin(D.Yaw);
            Point Axes[]={{AC,AS,0.},{-AS,AC,0.},{DC,DS,0.},{-DS,DC,0.}};
            double Planar=1.e6;Point Lateral;
            for(const Point U:Axes)
            {
                const double Dist=U.Dot(Dp);
                const double D0=A.Support(U)+D.Support(U)+Pad-std::abs(Dist);
                if(D0<=0.)return 0.;
                if(D0<Planar){Lateral=U*(Dist<0.?-1.:1.);Planar=D0;}
            }
            // A rounded edge meeting a corner must convert some vertical
            // impact to a slide. Test the offset of both inset prism cores
            // against the sum of the two fillet radii on the active axes.
            const double Bead=Rounding*(A.Scale+D.Scale)+Pad;
            if(Vertical<Bead && Planar<Bead)
            {
                const double DG=Bead-Planar,DZ=Bead-Vertical;
                const double R=std::sqrt(DG*DG+DZ*DZ);
                if(R>=Bead)return 0.;
                Best=Bead-R;N=(Lateral*DG+N*DZ)*(1./R);
            }
            else if(Planar<Vertical){N=Lateral;Best=Planar;}
            if(Solve)
            {
                const double Weight=D.Mass/(A.Mass+D.Mass);
                A.P=A.P-N*(Weight*Best);D.P=D.P+N*((1.-Weight)*Best);
                const double Closing=(A.V-D.V).Dot(N);
                if(Closing>0.)
                {
                    const double Speed=Closing*(Closing>23.?1.145:1.);
                    Point Impulse=N*Speed;
                    // Approximate the roll of a rounded face after a wet
                    // off-centre impact. Couple equal and opposite lateral
                    // momenta; never inject a kick into a stationary stack.
                    if(std::abs(N.Z)>.985 && Closing>3.1)
                    {
                        const double Span=std::hypot(Dp.X,Dp.Y);
                        const double Fraction=Sat((Span-.025)/.66);
                        if(Fraction>0.)
                        {
                            const double Slide=(std::min)(19.,Closing*.241)*Fraction;
                            Impulse=Impulse+Point{Dp.X,Dp.Y,0.}*(Slide/Span);
                        }
                    }
                    A.V=A.V-Impulse*Weight;D.V=D.V+Impulse*(1.-Weight);
                }
            }
            return Best;
        }
        double Occupancy(Point N,double H)const
        {
            double Ml=0.;
            for(int I=0;I<Count;++I)Ml+=B[I]->Volume()*B[I]->Wet(N,H);
            return Ml;
        }
        // Invert the live freeboard integral, not the ice mass added to the
        // liquid balance. Dry ice on the foot of an empty tumbler draws no
        // water. Floating ice approaches displaced mass/rho in equilibrium.
        void Surface(Bath& Cup,const QPour::Form& Shape,double Ml,Point N)
        {
            Cup.Count=Count;Cup.Displaced=Cup.Grams=0.;Cup.Clearance=1.e6;Cup.Centre={};Cup.Submerged={};
            for(int I=0;I<Count;++I)
            {
                auto& A=*B[I];Cup.Grams+=A.Mass;
                Cup.Clearance=(std::min)(Cup.Clearance,Shape.Rim().H-A.P.Z-HalfZ*A.Scale);
                Cup.Centre=Cup.Centre+A.P*A.Mass;
            }
            if(Cup.Grams>1.e-8)Cup.Centre=Cup.Centre*(1./Cup.Grams);
            if(!Count)return;
            if(Ml<1.e-7)
            {
                Cup.Head=Shape.P[0].H;
                for(int I=0;I<Count;++I)B[I]->Fraction=0.;
                return;
            }
            const double Lateral=QPour::RadiusFactor(N.Z);
            double Low=1.e6,High=-1.e6;
            for(int I=0;I<Shape.N;++I)
            {
                Low=(std::min)(Low,Shape.P[I].H*N.Z-Lateral*Shape.P[I].R);
                High=(std::max)(High,Shape.P[I].H*N.Z+Lateral*Shape.P[I].R);
            }
            for(int I=0;I<17;++I)
            {
                const double H=.5*(High+Low);
                if(Shape.Below(N.Z,H)-Occupancy(N,H)<Ml)Low=H;
                else High=H;
            }
            Cup.Head=.5*(High+Low);
            for(int I=0;I<Count;++I)
            {
                auto& A=*B[I];A.Fraction=A.Wet(N,Cup.Head);
                const double MlBelow=A.Volume()*A.Fraction;
                Cup.Displaced+=MlBelow;
                Cup.Submerged=Cup.Submerged+(A.P-N*((1.-A.Fraction)*A.Support(N)))*MlBelow;
            }
            if(Cup.Displaced>1.e-8)Cup.Submerged=Cup.Submerged*(1./Cup.Displaced);
        }
        // Integrate ice relative to its host. N is the sloshing free-surface
        // normal in the host frame, G the upward gravity direction there.
        // Dt <= 1/150 s. Returned quantity is *water*, independent of lift.
        double Step(Bath& Cup,const QPour::Form& Shape,double Ml,Point N,Point G,Point Accel,
                    double Density,double Room,double Dt)
        {
            Surface(Cup,Shape,Ml,N);
            double Melt=0.;
            for(int I=0;I<Count;++I)
            {
                auto& A=*B[I];
                const bool Touch=A.P.Z<=Shape.P[0].H+HalfZ*A.Scale+.04;
                Melt+=A.Exchange(Cup.Heat,Ml+Melt,Room,Dt,Touch);
                if(A.Mass<=0.)continue;
                A.Age+=Dt;
                const double Buoy=A.Fraction*Density/IceDensity;
                const Point Force=N*(Gravity*Buoy)-G*Gravity-Accel.Limit(980.)*(1.-.68*A.Fraction);
                const double Drag=1.18+6.8*A.Fraction+.064*A.Fraction*A.V.Length();
                A.V=(A.V+Force*Dt)*(1./(1.+Dt*Drag));
                A.P=A.P+A.V*Dt;
                A.Yaw+=A.Spin*Dt;A.Spin/=1.+Dt*(1.4+3.1*A.Fraction);
            }
            for(int K=0;K<25;++K)
            {
                double Worst=0.;
                for(int I=0;I<Count;++I)
                {
                    Piece& A=*B[I];if(A.Mass<=0.)continue;
                    for(int J=I+1;J<Count;++J)if(B[J]->Mass>0.)
                        Worst=(std::max)(Worst,Pair(A,*B[J]));
                }
                for(int I=0;I<Count;++I)if(B[I]->Mass>0.)
                    Worst=(std::max)(Worst,Wall(*B[I],Shape));
                if(Worst<.001)break;
            }
            return Melt;
        }
    };
    inline QPour::Discharge Flow(const QPour::Form& Bowl,const Bath& Cup,double Nz,
                                 double Ml,double Edge,double Dt)
    {
        if(Ml<=1.e-8)return {};
        auto Jet=QPour::Outlet(Bowl,Nz,Cup.Filled(Ml),Edge,Dt);
        const double Excess=Cup.Filled(Ml)-Bowl.Capacity;
        if(Excess>Jet.Amount)
        {
            Jet.Amount=Excess;
            Jet.Speed=(std::max)(Jet.Speed,std::sqrt(2.*Gravity*Excess/(Pi*Sq(Bowl.Rim().R))));
        }
        Jet.Amount=Bound(Jet.Amount,0.,Ml);
        return Jet;
    }
}
