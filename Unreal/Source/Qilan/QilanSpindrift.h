#pragma once
#include "QilanSnowtrack.h"

// Short-lived fragments lifted from a newly compacted rim. Metres and seconds.
// No weather mass source and no coupling to camera, random weather or day speed.
namespace QSnow
{
    struct Spindrift
    {
        static constexpr int Limit=16;
        static constexpr double Gravity=9.81;
        struct Grain
        {
            double X=0.,Y=0.,Z=0.,VX=0.,VY=0.,VZ=0.;
            double Age=0.,Life=0.,Span=0.,Ratio=0.,Seed=0.,Spin=0.,Phase=0.,Opacity=0.;
            bool Aloft()const{return Life>Age;}
            // Two unequal axes of a tumbling sliver in WORLD space. The soft
            // flake kernel clips the corners. No round sprite or facing pivot.
            struct Plane {double A,B,C,D,E,F,Alpha;};
            Plane Shape()const
            {
                const double t=Phase+Age*Spin;
                const double c=std::cos(t),s=std::sin(t);
                const double pitch=.53*std::sin(1.37*t+Seed);
                const double tilt=.78*std::cos(2.41*t+3.23*Seed);
                const double h=Span*Ratio;
                const double a=Span/std::sqrt(1.+pitch*pitch);
                const double b=h/std::sqrt(1.+tilt*tilt);
                const double alpha=Opacity*Ramp(Age/.022)*Ramp((Life-Age)/.056);
                return {a*c,a*s,a*pitch,b*(-s-.16*c),b*(c-.16*s),b*tilt,alpha};
            }
        };
        std::array<Grain,Limit> Bits{};
        int Live=0,Released=0,Kicks=0;
        bool Ready=false;
        double LastX=0.,LastY=0.;
        void Reset()
        {
            if(Live)for(auto& P:Bits)P.Life=0.;
            Ready=false;Live=0;
        }
        void Clear(){Reset();Released=Kicks=0;}

        // The weather atlas stores the supporting turf at -75 mm, not the
        // visible crust. Match Studio/winter.py and stay clear of the turned
        // perimeter where a second shovelled bank hides the underlying mesh.
        static double Edge(double X,double Y)
        {
            if(X>15. && X<24.2 && Y>20. && Y<32.)return 1.5;
            // Rim of WinterTurf/OrchardSnow in millimetres, 6 mm chord fit.
            static constexpr int Rim[][2]={
            {14024,17233},{13914,17246},{13810,17278},{13713,17328},{13628,17395},{13526,17519},{13478,17617},
            {13448,17722},{13437,17830},{13438,33097},{13459,33298},{13523,33457},{13588,33548},{13688,33643},
            {13792,33708},{14058,33837},{14440,33954},{14897,34047},{16300,34243},{18424,34566},{19239,34653},
            {19622,34676},{20027,34686},{20464,34677},{20877,34648},{21264,34602},{21711,34526},{22126,34431},
            {22507,34322},{22912,34180},{23312,34012},{23704,33817},{24084,33593},{24487,33315},{24839,33029},
            {25170,32715},{25471,32376},{25735,32015},{25955,31634},{26110,31275},{26220,30875},{26265,30462},
            {26243,30015},{26177,29609},{25890,28362},{25827,27943},{25812,27533},{25848,27133},{25928,26735},
            {26039,26354},{26189,25938},{26355,25536},{26891,24308},{27045,23899},{27166,23494},{27239,23102},
            {27248,23011},{27254,22662},{27189,22282},{27050,21916},{26866,21591},{26613,21241},{26323,20901},
            {26000,20558},{25359,19905},{25051,19572},{24479,18921},{24166,18590},{23853,18306},{23552,18084},
            {23201,17895},{22853,17766},{22440,17665},{22012,17606},{21571,17582},{21124,17585},{20674,17610},
            {20226,17650},{18530,17844},{18135,17873},{17727,17885},{17293,17872},{16862,17832},{16431,17761},
            {15948,17650},{15009,17396},{14572,17295},{14180,17237},
            };
            double d=2.25;
            bool inside=false;
            double u=Rim[0][0]*.001-X,v=Rim[0][1]*.001-Y;
            constexpr int Count=int(sizeof(Rim)/sizeof(Rim[0]));
            for(int i=1;i<=Count;++i)
            {
                const double x=Rim[i%Count][0]*.001-X,y=Rim[i%Count][1]*.001-Y;
                const double a=x-u,b=y-v;
                if((v>0.)!=(y>0.) && u-v*(a/b)>0.)inside=!inside;
                if((std::abs(x)<2. || std::abs(u)<2. || x*u<=0.) &&
                   (std::abs(y)<2. || std::abs(v)<2. || y*v<=0.))
                {
                    const double f=Unit(-(a*u+b*v)/(a*a+b*b));
                    d=std::min(d,Sqr(u+a*f)+Sqr(v+b*f));
                }
                u=x;v=y;
            }
            return inside?std::sqrt(d):0.;
        }
        static double Crust(double X,double Y,double Side)
        {
            const double Top=.0083*std::sin(.971*X+.164*Y)+.0048*std::sin(1.69*Y-.442*X)
                +.0047*std::cos(.481*X-2.4*Y)+.0031*std::cos(3.13*X+4.76*Y)
                +.002511*std::cos(8.61*X-4.917*Y)+.001121*std::sin(11.71*Y+.39*X);
            const double Bank=Side>1.38?0.:std::exp(-Sqr((Side-.34)/.398))*(.029+.018*std::sin(3.42*X+1.111*Y));
            return Top*Unit(Side*4.)-.018+Bank;
        }
        static double Ground(const Field& BedMap,double X,double Y)
        {
            const double Side=Edge(X,Y);
            if(Side<.21)return 1.;
            const int i=int((X-U0)*Density),j=int((Y-V0)*Density);
            // Partial displacement of the 31 mm winter triangles, not the
            // full-resolution pressed tread. Depth fade covers the final mm.
            const double z=.4*BedMap.Height(i,j)+.15*(BedMap.Height(i-3,j)+BedMap.Height(i+3,j)
                +BedMap.Height(i,j-3)+BedMap.Height(i,j+3));
            return Crust(X,Y,Side)+std::clamp(.532*z,-.0114,.0021);
        }
        // Integrate drag and gravity analytically. Subdivide only for
        // terrain contact, including the final return to the packed rim.
        template<class Lookup>
        static bool Drift(Grain& P,const Field& BedMap,double Dt,double WX,double WY,Lookup At)
        {
            const double drag=2.3+1.42*P.Seed;
            double left=Dt;
            while(left>1.e-9)
            {
                const double h=std::min(left,1./72.);
                const double q=-std::expm1(-drag*h);
                P.X+=WX*h+(P.VX-WX)*q/drag;
                P.Y+=WY*h+(P.VY-WY)*q/drag;
                P.VX+=(WX-P.VX)*q;P.VY+=(WY-P.VY)*q;
                P.Z+=h*(P.VZ-.5*Gravity*h);P.VZ-=Gravity*h;
                P.Age+=h;left-=h;
                if(!P.Aloft() || At(P.X,P.Y)!=Bed::Powder || P.Z<=Ground(BedMap,P.X,P.Y)+.0006)
                {P.Life=0.;return false;}
            }
            return true;
        }
        template<class Lookup>
        void Throw(const Field& BedMap,const Strike& Hit,double Speed,double Delay,double WX,double WY,Lookup At)
        {
            const double Fresh=Ramp((Hit.FreshMl-37.)/188.);
            if(Fresh<.065 || Hit.Step<0 || At(Hit.X,Hit.Y)!=Bed::Powder)return;
            std::uint32_t B=std::uint32_t(Hit.Step)*0x9e3779b9u+0x63d83595u;
            auto Rand=[&B](){
                B^=B<<13;B^=B>>17;B^=B<<5;
                return double(B>>8)*(1./16777216.);
            };
            const double Run=Unit((Speed-.34)/2.65);
            const int Count=int(Fresh*((Hit.Impact?4.02:1.78)+1.19*Run+1.12*Rand())+Rand());
            const int Was=Live;
            for(int j=0;j<Count && Live<Limit;++j)
            {
                const bool Toe=j%3!=1;
                // Probe a ray through the newly stamped field, not a nominal
                // ellipse. Start in the ball/heel and find the positive ridge.
                const double Theta=j==0?(Rand()-.5)*1.41:((j&1)?1.:-1.)*(.46+1.42*Rand());
                const double a=(Toe?1.:-1.)*std::cos(Theta),b=Hit.Side*std::sin(Theta);
                const double ux=Hit.A*a-Hit.B*b,uy=Hit.B*a+Hit.A*b;
                const double f=Toe?.079:-.086,c=Toe?-.008*Hit.Side:0.;
                const double x0=Hit.X+f*Hit.A-c*Hit.B,y0=Hit.Y+f*Hit.B+c*Hit.A;
                double rim=.00064,X=0.,Y=0.;
                for(int k=7;k<=22;++k)
                {
                    const int i=int((x0+ux*k*.004-U0)*Density),n=int((y0+uy*k*.004-V0)*Density);
                    const double z=BedMap.Height(i,n);
                    if(z>rim){rim=z;X=U0+(i+.5)/Density;Y=V0+(n+.5)/Density;}
                }
                if(X==0. || At(X,Y)!=Bed::Powder)continue;
                const double Surface=Ground(BedMap,X,Y);
                if(Surface>.09 || Surface<-.042)continue;
                int slot=0;
                while(slot<Limit && Bits[slot].Aloft())++slot;
                if(slot==Limit)break;
                auto& P=Bits[slot];
                P.X=X;P.Y=Y;P.Z=Surface+.0014;P.Age=0.;
                const double Tip=j==0?1.:Rand();
                const double SpeedOut=.21+.34*Tip+.19*Rand()+.124*Run;
                P.VX=SpeedOut*ux;P.VY=SpeedOut*uy;
                P.VZ=(.428+.423*Tip+.107*Rand()+.081*Run+(Hit.Impact?.218:0.))*(.85+.15*Fresh);
                P.Life=std::min(.282,2.*P.VZ/Gravity+.017);
                P.Seed=Rand();P.Phase=Rand()*6.283185307;
                P.Spin=(Rand()>.5?1.:-1.)*(4.1+9.7*Rand());
                P.Span=.0021+.00323*Rand()+.00062*Tip;
                P.Ratio=.299+.258*Rand();
                P.Opacity=(.49+.293*Rand())*(.66+.34*Fresh);
                // If the stamp was crossed mid-frame, it has already travelled
                // through the remaining fraction of the movement interval.
                if(Drift(P,BedMap,Delay*Hit.Fraction,WX,WY,At)){++Released;++Live;}
            }
            if(Live>Was)++Kicks;
        }
        template<class Lookup>
        void Tick(const Field& BedMap,double Dt,double X,double Y,bool Powder,bool Down,double WX,double WY,Lookup At)
        {
            if(!Powder || !(Dt>0. && Dt<=.29)){Reset();return;}
            const double delta2=Sqr(X-LastX)+Sqr(Y-LastY);
            LastX=X;LastY=Y;
            if(!Ready || !(delta2<=.404*.404)){Reset();Ready=Down;return;}
            if(!Live && !BedMap.Struck)return;
            // Only a fraction of the courtyard wind reaches the top 8 cm.
            const double scale=.147/(1.+std::sqrt(WX*WX+WY*WY)*.133);
            WX*=scale;WY*=scale;
            if(Live)for(auto& P:Bits)if(P.Aloft() && !Drift(P,BedMap,Dt,WX,WY,At))--Live;
            if(!Down)return;
            const double speed=std::sqrt(delta2)/std::max(.002,std::min(.1,Dt));
            for(int j=0;j<BedMap.Struck;++j)Throw(BedMap,BedMap.Strikes[j],speed,std::min(.1,Dt),WX,WY,At);
        }
    };
}
