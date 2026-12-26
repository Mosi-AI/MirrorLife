#pragma once
// Fruit conserve is an adhesive film. Lengths in cm, volume in cm^3 (mL).
// The fluid outlet, wipe and rack only remove the condiment, never add it to a drink.
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace QTart
{
    constexpr double Area=.08*.08, Sugar=1.256, Pi=3.14159265358979323846;
    constexpr double Null=-90., Rim=2.146, Bottom=-1.646;
    constexpr double TipY=10.21, TipZ=-.34, PourY=.421;
    constexpr double Depth=1.716, MaxCoat=.58,FloorGuard=.016,MinDose=.0158;
    inline double Clip(double x,double a,double b){return x<a?a:(x>b?b:x);}
    inline double Sat(double x){return Clip(x,0.,1.);}
    inline double Sq(double x){return x*x;}
    inline double Ease(double x){x=Sat(x);return x*x*(3.-2.*x);}
    struct V
    {
        double X=0.,Y=0.,Z=0.;
        V operator+(V b)const{return {X+b.X,Y+b.Y,Z+b.Z};}
        V operator-(V b)const{return {X-b.X,Y-b.Y,Z-b.Z};}
        V operator*(double k)const{return {X*k,Y*k,Z*k};}
        double Flat()const{return std::sqrt(X*X+Y*Y);}
        double Size()const{return std::sqrt(X*X+Y*Y+Z*Z);}
    };
    inline V Mix(V a,V b,double t){return a+(b-a)*t;}
    struct Frame
    {
        V P,I{1.,0.,0.},J{0.,1.,0.},K{0.,0.,1.};
        V At(V q)const{return P+I*q.X+J*q.Y+K*q.Z;}
        V Tip()const{return At({0.,TipY,TipZ});}
        Frame Blend(const Frame& b,double t)const
        {return {Mix(P,b.P,t),Mix(I,b.I,t),Mix(J,b.J,t),Mix(K,b.K,t)};}
    };
    template<int Nx,int Ny,int X0,int Y0> struct Grid
    {
        static constexpr int W=Nx,H=Ny,N=Nx*Ny;
        static constexpr double Left=X0*.01,Front=Y0*.01;
        std::array<double,N> Z{};
        int Index(double x,double y)const
        {
            const double u=(x-Left)*12.5+.5,v=(y-Front)*12.5+.5;
            return u>=0. && v>=0. && u<Nx && v<Ny?int(v)*Nx+int(u):-1;
        }
        static double X(int i){return Left+.08*(i%Nx);}
        static double Y(int i){return Front+.08*(i/Nx);}
        V Point(int i)const{return {X(i),Y(i),Z[i]};}
        bool Import(const std::uint8_t* bytes,int length,int threshold)
        {
            if(length!=N*2)return false;
            int valid=0;
            for(int i=0;i<N;++i)
            {
                const int z=bytes[i*2]+int(bytes[i*2+1])*256;
                Z[i]=z?(z-32768)*.001:Null;
                if(z)++valid;
            }
            return valid>=threshold;
        }
    };
    using Blade=Grid<29,53,-112,680>;
    using Crust=Grid<181,97,-720,-416>;
    // Equal angular sectors with exact annular quadrature weights. Each
    // spoonful leaves a shallow depression and a thin film on the glass.
    struct Jar
    {
        static constexpr int Sectors=48,Rows=15,N=Sectors*Rows;
        static constexpr double Radius=1.9225;
        static constexpr double Face=Pi*Radius*Radius;
        // A small heel below the knife path fills the concavity of the pressed
        // glass. Its volume is the integral of a truncated cone plus the
        // central flat. The two rings are drawn explicitly in the mesh.
        static constexpr double HeelR=1.40,HeelZ=-1.792;
        static constexpr double Heel=Pi*(Bottom-HeelZ)*(Radius*Radius+Radius*HeelR+HeelR*HeelR)/3.;
        static constexpr double Bulk=Face*(.354-Bottom),Start=Bulk+Heel;
        std::array<double,N> Column{},X{},Y{},A{};
        double Left=0.;
        static int At(int i,int j){return i*Sectors+(j%Sectors);}
        void Reset()
        {
            double v=0.;
            for(int i=0;i<Rows;++i)for(int j=0;j<Sectors;++j)
            {
                const double r=(i+.5)/Rows,a=(j+.5)*(2.*Pi/Sectors);
                const double x=r*std::cos(a),y=r*std::sin(a);
                const int k=At(i,j);
                X[k]=x*Radius;Y[k]=y*Radius;
                A[k]=Face*double(2*i+1)/(Sectors*Rows*Rows);
                Column[k]=.354-Bottom+.103*std::pow(r,7)+.023*std::sin(14.7*x+.35*a)+
                    .034*std::sin(23.4*y+14.*x)-.277*std::exp(-13.*(Sq(x-.291)+Sq(y+.112)));
                v+=A[k]*Column[k];
            }
            for(double& h:Column)h*=Bulk/v;
            Left=Start;
        }
        double Integral()const
        {
            double m=Heel;for(int k=0;k<N;++k)m+=A[k]*Column[k];return m;
        }
        double Level(double x,double y)const
        {
            const double w=Clip(std::sqrt(x*x+y*y)/Radius*Rows-.5,0.,Rows-1.);
            const double t=std::atan2(y,x)*(Sectors/(2.*Pi))+Sectors-.5;
            const int i=int(w),j=int(t),l=i<Rows-1?i+1:i;
            const double a=Column[At(i,j)]*(1.-(t-j))+Column[At(i,j+1)]*(t-j);
            const double b=Column[At(l,j)]*(1.-(t-j))+Column[At(l,j+1)]*(t-j);
            return Bottom+a+(b-a)*(w-i);
        }
        double Take(double ml,V centre)
        {
            if(ml<=1.e-10 || Left<=Heel+1.e-9)return 0.;
            // Pressure redistributes the bulk as the edge lifts away. Keep
            // a coherent meniscus between passes even in a tilted spoon mark.
            std::array<double,N> w{};
            double total=0.;
            for(int i=0;i<N;++i)
            {
                const double d=Sq((X[i]-centre.X)*.84)+Sq((Y[i]-centre.Y)*1.42);
                w[i]=Column[i]*(.819+.87/(1.+1.73*d*d));
                total+=w[i]*A[i];
            }
            if(total<1.e-9)return 0.;
            const double ratio=(ml<Left-Heel?ml:Left-Heel)/total;
            double removed=0.;
            for(int i=0;i<N;++i)
            {
                const double dh=Clip(w[i]*ratio,0.,Column[i]);
                Column[i]-=dh;removed+=dh*A[i];
            }
            Left-=removed;
            // As the blade leaves, a little preserve slides back into the
            // cut. Relax by withdrawn volume, not by frame count, retaining
            // a visible scoop while avoiding a permanently empty central well.
            const double relax=1.-std::exp(-.46*removed);
            const double mean=(Left-Heel)/Face;
            for(double& h:Column)h+=(mean-h)*relax;
            return removed;
        }
    };
    struct Track
    {
        std::array<double,Blade::N> Layer{};
        double Ml=0.;
        bool Loaded=false;
        bool Full()const{return Ml>(Loaded?MinDose:.060);}
        double Integral()const{double s=0.;for(double h:Layer)s+=h;return s*Area;}
    };
    enum class Drain : int { Faucet=0,Cloth,Machine };
    struct Meal
    {
        Crust Cake,Guard;
        Blade Knife;
        Jar Pot;
        Track Tool[2];
        std::array<double,Crust::N> Fruit{};
        double Garnish=0.,Out[3]{};
        int Applied=0;
        unsigned Update=0;
        void Reset()
        {
            Pot.Reset();Tool[0]={};Tool[1]={};Fruit.fill(0.);
            Garnish=Out[0]=Out[1]=Out[2]=0.;Applied=0;++Update;
        }
        double Balance()const
        {return Jar::Start-Pot.Left-Tool[0].Ml-Tool[1].Ml-Garnish-Out[0]-Out[1]-Out[2];}
        double AreaCm()const{return Area*Applied;}
        double Pick(int n,const Frame& axis,double dt)
        {
            if(n<0 || n>1 || dt<=0. || axis.J.Z>-.984 || Pot.Left<Jar::Heel+.002)return 0.;
            auto& t=Tool[n];
            if(t.Ml>=MaxCoat-.00001)return 0.;
            const V tip=axis.Tip();
            if(tip.Flat()>1.041 || tip.Z<Bottom+.29)return 0.;
            const double speed=1.-std::exp(-8.75*Clip(dt,0.,.12));
            double total=0.;
            V weighted;
            std::array<double,Blade::N> layer{};
            for(int i=0;i<Blade::N;++i)
            {
                if(Knife.Z[i]<-2.)continue;
                const V b=Knife.Point(i);
                const V p=axis.At(b);
                if(p.Z<Bottom-.01 || p.Z>.66 || p.Flat()>1.64)continue;
                const double depth=Pot.Level(p.X,p.Y)-p.Z;
                if(depth<=.0)continue;
                const double wave=.183+.016*std::cos(16.*b.X-7.*b.Y)+.012*std::sin(17.*b.Y+3.*b.X);
                const bool edge=i<Blade::W || i+Blade::W>=Blade::N || Knife.Z[i-1]<-2. ||
                    Knife.Z[i+1]<-2. || Knife.Z[i+Blade::W]<-2. || Knife.Z[i-Blade::W]<-2.;
                const double target=wave*Ease(depth/.37)*(.87+.18*Ease(depth))*(edge?.64:1.);
                const double add=Clip((target-t.Layer[i])*speed,0.,.245);
                total+=add;layer[i]=add;
                weighted=weighted+p*add;
            }
            if(total<=1.e-9)return 0.;
            const double take=Pot.Take(Clip(total*Area,0.,MaxCoat-t.Ml),weighted*(1./total));
            if(take<=1.e-9)return 0.;
            const double factor=take/(total*Area);
            for(int i=0;i<Blade::N;++i)t.Layer[i]+=factor*layer[i];
            t.Ml+=take;t.Loaded=true;++Update;return take;
        }

        // Height correction from the actual measured face of the blade to
        // the folded crust. A rigid support below it provides the backstop.
        double Support(int n,const Frame& axis)const
        {
            double highest=Null;
            for(int i=0;i<Blade::N;++i)
            {
                if(Knife.Z[i]<-2.)continue;
                const V p=axis.At(Knife.Point(i));
                const int k=Cake.Index(p.X,p.Y);
                if(k<0 || Guard.Z[k]<-.82)continue;
                const double rise=Guard.Z[k]+.048+Fruit[k]*.52+Tool[n].Layer[i]*.23-p.Z;
                if(rise>highest)highest=rise;
            }
            return highest;
        }
        double Stroke(int n,const Frame& axis,double distance)
        {
            if(n<0 || n>1 || Tool[n].Ml<.00005 || distance<=.0005 || axis.K.Z>-.79)return 0.;
            auto& t=Tool[n];
            std::array<double,Blade::N> weights{};
            std::array<int,Blade::N> nodes{};
            double total=0.;
            for(int i=0;i<Blade::N;++i)
            {
                const double film=t.Layer[i];
                if(film<=.00025 || Knife.Z[i]<-2.)continue;
                const V p=axis.At(Knife.Point(i));
                const int j=Cake.Index(p.X,p.Y);
                if(j<0 || Cake.Z[j]<-.21 || Fruit[j]>=.254)continue;
                const double gap=p.Z-Cake.Z[j]-Fruit[j];
                if(gap<-.072 || gap>film+.067)continue;
                const double squeeze=Ease((film+.067-gap)/(.029+.73*film));
                const double gain=Clip(1.0-Fruit[j]*3.7,0.,1.);
                const double w=squeeze*gain*film;
                total+=w;weights[i]=w;nodes[i]=j;
            }
            if(total<=1.e-8)return 0.;
            // Stroke carries the gel toward the contact line. Do not apply
            // any dose on dwell or put gel straight into gaps between folds.
            const double path=Clip(distance,0.,.16);
            const double flow=(.051+.034*Sat(total*.49))*path*Sat(t.Ml/.090)*Sat(total*9.8);
            double sum=0.;
            for(int i=0;i<Blade::N;++i)
            {
                if(weights[i]<=0.)continue;
                const int j=nodes[i];
                const double ask=weights[i]*flow/(Area*total);
                // Let viscous fruit squeeze a couple of millimetres across
                // the flake in contact. Do not bridge a steep fold.
                double coeff[25]{};
                double norm=0.;
                for(int b=-2;b<=2;++b)for(int a=-2;a<=2;++a)
                {
                    const int k=j+b*Crust::W+a;
                    if(k<0 || k>=Crust::N || std::abs(k%Crust::W-j%Crust::W)>2)continue;
                    const double d=Cake.Z[k]-Cake.Z[j];
                    if(d>.074 || d<-.185)continue;
                    const double w=Sat(1.-.178*Sq(a)-.188*Sq(b))*
                        Sat(1.-Sq(d/.19))*(1.-.33*Ease((d+.014)/.064));
                    coeff[5*b+a+12]=w;norm+=w;
                }
                if(norm<=0.)continue;
                for(int l=0;l<25;++l)if(coeff[l]>0.)
                {
                    const int k=j+(l/5-2)*Crust::W+l%5-2;
                    const double dh=Clip(ask*coeff[l]/norm,0.,.254-Fruit[k]);
                    if(Fruit[k]<=.004 && Fruit[k]+dh>.004)++Applied;
                    Fruit[k]+=dh;sum+=dh;
                }
            }
            const double take=Area*sum;
            if(take<1.e-15)return 0.;
            const double ratio=Clip(1.-take/t.Ml,0.,1.);
            for(double& h:t.Layer)h*=ratio;
            t.Ml-=take;t.Loaded=false;Garnish+=take;++Update;
            return take;
        }
        // Work in the pastry frame, so carrying the plate or the whole table
        // does not count as a stroke. Reject discontinuous changes of pose.
        double Sweep(int n,const Frame& before,const Frame& after,double seconds)
        {
            if(n<0 || n>1 || seconds<=0.)return 0.;
            const double length=(after.Tip()-before.Tip()).Flat();
            if(length<.003 || length>2.02 || length>seconds*35.+.19 ||
                (before.J-after.J).Size()>.075 || (before.K-after.K).Size()>.075)return 0.;
            const int count=1+int(length/.043);
            const double lo=Support(n,before),hi=Support(n,after);
            if(lo<-.068 && hi<-.068)return 0.;
            const bool tracking=std::abs(lo)<.06 && std::abs(hi)<.06;
            double got=0.;
            for(int i=0;i<count;++i)
            {
                auto q=before.Blend(after,(i+.5)/count);
                if(tracking)q.P.Z+=Clip(Support(n,q),-.056,.067);
                got+=Stroke(n,q,length/count);
            }
            return got;
        }
        template<class Weight> double Clean(int n,Drain where,double dose,Weight touch)
        {
            if(n<0 || n>1 || dose<=0. || Tool[n].Ml<=0.)return 0.;
            auto& t=Tool[n];
            double total=0.;
            for(int i=0;i<Blade::N;++i)
            {
                if(t.Layer[i]<=0.)continue;
                const double amount=Sat(touch(Knife.Point(i)))*dose;
                if(amount<=1.e-9)continue;
                double h=t.Layer[i]*std::exp(-amount);
                if(h<.00041)h=0.;
                total+=t.Layer[i]-h;t.Layer[i]=h;
            }
            if(total<=0.)return 0.;
            const double loss=total*Area;
            t.Ml-=loss;t.Loaded=false;
            if(std::abs(t.Ml)<1.e-11)t.Ml=0.;
            Out[int(where)]+=loss;++Update;return loss;
        }
        double Rinse(int n,V point,double ml)
        {
            if(ml<=0. || point.Y<5.95 || std::abs(point.X)>1.421 || std::abs(point.Z)>1.09)return 0.;
            // The impingement core and a limited skirt of running water.
            // A jet on the handle cannot strip jam from the point.
            return Clean(n,Drain::Faucet,.080*ml,[&](V q)
            {
                const double d=std::sqrt(Sq((q.X-point.X)*.90)+Sq((q.Y-point.Y)*.77));
                return Ease((2.33-d)/1.71)*(.88+.12*Ease((point.Z+.48)/.40));
            });
        }
        double Cycle(int n,double wash,double heat,double rinse)
        {
            const double rate=Clip(wash,0.,3.)*.92+.50*Clip(heat,0.,1.26*wash)+Clip(rinse,0.,3.)*.98;
            return Clean(n,Drain::Machine,rate,[](V){return 1.;});
        }
    };
}
