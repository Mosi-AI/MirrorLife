#pragma once
// Geometry for a free jet, radially spreading film and ballistic rebound. All
// points are metre offsets from the aerator. There are no camera-facing sheets.
#include "QilanJet.h"
#include <vector>

namespace QJet
{
struct Point
{
    double X=0.,Y=0.,Z=0.;
    Point operator+(Point b)const{return {X+b.X,Y+b.Y,Z+b.Z};}
    Point operator-(Point b)const{return {X-b.X,Y-b.Y,Z-b.Z};}
    Point operator*(double t)const{return {X*t,Y*t,Z*t};}
    double Dot(Point b)const{return X*b.X+Y*b.Y+Z*b.Z;}
    Point Cross(Point b)const{return {Y*b.Z-Z*b.Y,Z*b.X-X*b.Z,X*b.Y-Y*b.X};}
    Point Normal(Point backup)const
    {
        const double n=Dot(*this);
        return n<1.e-26?backup:*this*(1./std::sqrt(n));
    }
};
// Entry-distance tests for local oriented rigid boxes and the moving lever.
// Positions and lengths use a caller-selected common unit. Rays are normalised.
// The lips are tested by the drink subsystem, independently of these proxies.
inline double Slab(Point p,Point d,Point half,double limit)
{
    double lo=0.,hi=limit;
    const auto step=[&](double a,double b,double h)
    {
        if(std::abs(b)<1.e-10)return std::abs(a)<=h;
        const double nearFace=(-h-a)/b,farFace=(h-a)/b;
        lo=Max(lo,Min(nearFace,farFace));hi=Min(hi,Max(nearFace,farFace));
        return lo<=hi;
    };
    if(!step(p.X,d.X,half.X)||!step(p.Y,d.Y,half.Y)||!step(p.Z,d.Z,half.Z))return limit;
    return lo;
}
inline double Capsule(Point eye,Point ray,Point a,Point b,double r,double limit)
{
    const auto sphere=[&](Point center)
    {
        const Point p=eye-center;
        const double h=p.Dot(ray);
        const double q=p.Dot(p)-r*r;
        const double det=h*h-q;
        if(q<=0.)return 0.;
        if(h>=0. || det<0.)return limit;
        return Min(limit,-h-std::sqrt(det));
    };
    double best=Min(sphere(a),sphere(b));
    const Point span=b-a;
    const double length=std::sqrt(span.Dot(span));
    if(length<1.e-9)return best;
    const Point up=span*(1./length);
    const Point p=eye-a;
    const double d=up.Dot(ray),f=up.Dot(p);
    const double k=1.-d*d,t=p.Dot(ray)-d*f,q=p.Dot(p)-f*f-r*r;
    if(q<=0. && f>=0. && f<=length)return 0.;
    const double det=t*t-k*q;
    if(k>1.e-12 && det>=0.)
    {
        const double u=(-t-std::sqrt(det))/k;
        if(u>=0. && f+u*d>=0. && f+u*d<=length)best=Min(best,u);
    }
    return best;
}

constexpr Point Up{0.,0.,1.};
constexpr Point Front{1.,0.,0.};
inline Point Polar(double a){return {std::cos(a),std::sin(a),0.};}
template<int N> inline const std::array<Point,N>& Sectors()
{
    static const std::array<Point,N> table=[](){
        std::array<Point,N> q{};
        for(int i=0;i<N;++i)q[i]=Polar(Circle*i/double(N));
        return q;
    }();
    return table;
}
struct Sample
{
    Point P,N,Color;
    double Alpha=0.,Detail=0.;
};
struct Mesh
{
    std::vector<Sample> Vert;
    std::vector<int> Order;
    int Size()const{return int(Vert.size());}
    void Begin(int vertices,int faces)
    {
        Vert.clear();Order.clear();Vert.reserve(vertices);Order.reserve(3*faces);
    }
    int Add(Point p,Point n,Point tint,double opacity,double detail)
    {
        const int index=Size();
        Vert.push_back({p,n,tint,Unit(opacity),Unit(detail)});
        return index;
    }
    void Face(int a,int b,int c)
    {
        // UE front faces are clockwise. Keep the cross-product convention
        // everywhere except at this one boundary.
        Order.push_back(a);Order.push_back(c);Order.push_back(b);
    }
    void Join(int a,int b,int n)
    {
        for(int i=0;i<n;++i)
        {
            const int j=(i+1)%n;
            Face(a+i,b+i,b+j);Face(a+i,b+j,a+j);
        }
    }
    void Fan(int center,int first,int n,bool reverse)
    {
        for(int i=0;i<n;++i)
        {
            const int a=first+i,b=first+(i+1)%n;
            if(reverse)Face(center,b,a);else Face(center,a,b);
        }
    }
    void SmoothGrid(int start,int rows,int columns)
    {
        for(int i=0;i<rows;++i)
        {
            const int row=start+i*columns;
            for(int j=0;j<columns;++j)
            {
                const int k=row+j;
                const Point du=Vert[row+(j+1)%columns].P-Vert[row+(j+columns-1)%columns].P;
                const Point dv=Vert[i+1<rows?k+columns:k].P-Vert[i?k-columns:k].P;
                Vert[k].N=dv.Cross(du).Normal(Vert[k].N);
            }
        }
    }
    void Bead(Point p,Point velocity,double radius,double aspect,double air,double strength)
    {
        // A small ellipsoid with the long axis aligned to the parcel velocity.
        // Fixed topology even for an expired slot. Empty slots fold to a point.
        constexpr int N=7;
        const Point t=velocity.Normal(Up);
        const Point x=(std::abs(t.Z)<.86?Up:Front).Cross(t).Normal(Front);
        const Point y=t.Cross(x);
        const Point tone{.081,.128,.157};
        const double opacity=strength*(.189+.093*air);
        const int bottom=Add(p-t*(radius*aspect),t*(-1.),tone,opacity,air);
        const int start=Size();
        for(double z:{-.427,.427})
        {
            for(Point v:Sectors<N>())
            {
                const Point rim=(x*v.X+y*v.Y)*.90425;
                Add(p+(rim+t*(aspect*z))*radius,(rim+t*(z/aspect)).Normal(t),tone,opacity,air);
            }
        }
        const int top=Add(p+t*(radius*aspect),t,tone,opacity,air);
        Fan(bottom,start,N,true);Join(start+N,start,N);Fan(top,start+N,N,false);
    }
};

inline double Noise(std::uint32_t n)
{
    // Repeatable phase offsets in the splash distribution.
    n^=n>>16;n*=0x21f0aaadU;n^=n>>15;n*=0x735a2d97U;n^=n>>15;
    return double(n&0x00ffffffU)/16777216.;
}
inline double Velocity(double v0,double time){return v0+Earth*time;}
inline double Charge(double q,double age)
{
    // The last trickle at low line pressure naturally necks and separates.
    // The cycle-average area of the separated slugs is the original area.
    const double fade=1.-Smooth(.18,2.15,q);
    const double pulse=Max(0.,std::cos(121.4*age));
    return q*Mix(1.,4.*pulse*pulse,fade);
}

struct Skin
{
    Mesh Thread,Spray,Film;
    static constexpr int Levels=36;
    static constexpr int Sides=18;
    static constexpr int AirCount=15;
    static constexpr int Droplets=25;

    void Column(const Line& line,double end,double dt,double seed,bool landed)
    {
        Thread.Begin(1024,1930);
        if(end<.00005 || line.Now()-line.LastSource>.31)return;
        const double travel=TimeTo(line.Exit,end);
        const double now=line.Now();
        const double shutter=1./(1.+Sq(25.*dt));
        const double speed0=line.Exit;
        const double front=Max(0.,now-line.FirstSource);
        int wet=0;
        for(int j=0;j<=Levels;++j)
        {
            // Equal flight-time spacing makes the moving striations accelerate
            // with the parcels, and keeps the taper independent of frame rate.
            const double f=double(j)/Levels;
            const double t=travel*f;
            const double emit=now-t;
            const double z=Fall(speed0,t);
            const double q=line.Feed.Read(emit).Rate;
            const double speed=Velocity(speed0,t);
            const double broken=Mix(q,Charge(q,emit+seed),Smooth(.008,.081,t));
            const double size=Radius(broken,speed);
            const double core=Unit(q/line.Rating);
            const double twist=seed+.159*std::sin(23.*emit)+.093*std::cos(51.*emit);
            const double spread=Smooth(.008,.106,t);
            const double push=std::sin(Circle*.5*f)*spread*size;
            const Point shift{.034*push*std::sin(26.3*emit+seed),.051*push*std::cos(33.2*emit+seed),-z};
            const double lead=landed?1.:.41+.59*Smooth(0.,.006,front-t);
            const double ridge=.021*std::cos(37.1*emit+seed)+.014*shutter*std::sin(112.7*emit+1.17);
            if(size>.000064)++wet;
            for(int i=0;i<Sides;++i)
            {
                const Point radial=Sectors<Sides>()[i];
                const double theta=i*(Circle/Sides);
                const double fluting=.022*std::sin(theta*6.+twist)+.014*std::sin(theta*3.-twist*2.1);
                const double crest=.027*spread*std::sin(theta*2.-emit*39.6+seed)+ridge;
                const double r=size*(1.+fluting+crest)*lead;
                const double air=Sq(.5+.5*std::sin(theta*5.+twist*4.27+seed));
                const double density=.009+.038*air+.033*spread*core*air;
                const double alpha=.077+.042*core+.049*spread+.071*air*core;
                Thread.Add(shift+radial*r,radial,{.069,.112,.137},alpha,density);
            }
            if(j>0)Thread.Join((j-1)*Sides,j*Sides,Sides);
        }
        if(!wet){Thread.Begin(0,0);return;}
        Thread.SmoothGrid(0,Levels+1,Sides);
        const int top=Thread.Add({},Up,{.087,.154,.189},.163,.064);
        const int tip=Thread.Add({0.,0.,-end},Up*(-1.),{.074,.132,.149},.127,landed?.086:.011);
        Thread.Fan(top,0,Sides,false);
        Thread.Fan(tip,Levels*Sides,Sides,true);
        // Bubbles entrained in the aerator follow the same clock as the water.
        for(int j=0;j<AirCount;++j)
        {
            const double span=.259;
            const double phase=now/span+Noise(unsigned(j*253+11))+seed;
            const double t=(phase-std::floor(phase))*span;
            const double z=Fall(speed0,t);
            const double q=line.Feed.Read(now-t).Rate;
            const double density=Smooth(1.8,line.Rating*.53,q)*Smooth(.0001,.007,z)*Smooth(.0001,.009,end-z);
            const double r=(.000154+.000239*Noise(unsigned(j*41+3)))*density;
            const double v=Velocity(speed0,t);
            const Point offset=Polar(j*2.39996323+seed+.041*std::cos(44.*t));
            Thread.Bead(offset*(.834*Radius(q,v)*density)-Up*Min(end,z),Up*(-v),r,1.13+.48*v,.342,density);
        }
    }

    void Rebound(const Line& line,const Receiver& surface,double drop,double seed)
    {
        Spray.Begin(576,1144);
        const double t=line.Now(),age=t-line.LastHit;
        if(age>.185||line.LastHit<0.)return;
        const double delay=TimeTo(line.Exit,drop);
        const double impact=Speed(line.Exit,drop);
        const double pressure=std::sqrt(Unit(line.LastStrength));
        const double core=Radius(line.LastStrength*line.Rating,impact);
        const double unsettled=pressure*(1.-Smooth(0.,.036,age));
        const double stamp=Max(0.,t-line.FirstHit);
        const double head=unsettled*Smooth(.0,.018,stamp);
        // A low turning sheet with a lobed edge. Both ends return to the
        // sampled bed, with no static disc visible through the fall.
        constexpr int Crown=28;
        for(int j=0;j<4;++j)
        {
            for(int i=0;i<Crown;++i)
            {
                const double theta=Circle*i/Crown;
                const double crest=.5+.5*std::sin(theta*5.-37.64*t+seed);
                const double split=.5+.5*std::cos(theta*9.+22.3*t+.44);
                const double ragged=Sq(.49*crest+.51*split);
                const double r=head*(core*(j==0?.81:j==1?1.32:j==2?2.17:3.31)+j*.00072*ragged);
                const double splash=(j==0?.00138:j==1?.0025+ragged*.00194:j==2?.00311+ragged*.0054:.00048);
                const double h=surface.Sample(r,theta)+head*splash;
                const Point p=Sectors<Crown>()[i]*r+Up*(h-drop);
                Spray.Add(p,Up,{.123,.164,.17},.152+.077*ragged,j==3?.064:.173+.238*ragged);
            }
            if(j)Spray.Join((j-1)*Crown,j*Crown,Crown);
        }
        Spray.SmoothGrid(0,4,Crown);
        // Ballistic micro-splash. Age, speed, direction and thickness all
        // differ between parcels. Retire a drop when it reaches the real
        // bowl slope. No random calls or heap allocations in the frame loop.
        for(int i=0;i<Droplets;++i)
        {
            const double period=.208;
            const double phase=t/period+(i+.587*Noise(unsigned(57*i+211)))/Droplets;
            const double flight=(phase-std::floor(phase))*period;
            const double birth=t-flight;
            const std::uint32_t slot=std::uint32_t(std::floor(phase))*1667U+unsigned(i*17);
            const double q=birth<line.FirstHit?0.:line.Feed.Read(birth-delay).Rate;
            const double gain=Unit(q/line.Rating);
            const double theta=Circle*(Noise(slot+1U)+seed);
            const double exit=Mix(.085,.515,Noise(slot+2U))*std::sqrt(gain);
            const double vz=impact*(.069+.182*Noise(slot+3U))*std::sqrt(gain);
            const double start=.0048+.0036*Noise(slot+4U);
            const double r=start+flight*exit;
            const double z=surface.Sample(start,theta)+.0026+flight*(vz-.5*Earth*flight);
            const double clearance=z-surface.Sample(r,theta);
            double strength=Smooth(.0,.0015,clearance)*Smooth(.0,.003,flight);
            strength*=1.-Smooth(.87*surface.Reach,surface.Reach,r);
            strength*=Smooth(.011,.24,gain);
            const double radius=(.000279+.000719*Sq(Noise(slot+5U)))*strength;
            const Point radial=Polar(theta);
            const Point p=strength>0.?radial*r+Up*(z-drop):Up*(-drop);
            const Point velocity=radial*exit+Up*(vz-Earth*flight);
            Spray.Bead(p,velocity,radius,1.06+.443*velocity.Dot(velocity),
                       .044+.092*Noise(slot+6U),strength);
        }
    }

    void Sheet(const Line& line,const Receiver& surface,double drop,double seed)
    {
        Film.Begin(Knots+1,Knots*2);
        const double wet=line.Wetness();
        if(surface.Bath || wet<.002 || line.LastHit<0.)return;
        const double t=line.Now(),age=t-line.FirstHit;
        const double v=Speed(line.Exit,drop);
        const double q=wet*line.Rating*1.e-6;
        // Two capillary-gravity modes on the spreading film. Dispersion of a
        // finite-depth liquid uses omega^2=(g k + gamma/rho k^3)*tanh(k h).
        const auto wave=[&](double wavelength,double depth)
        {
            const double k=Circle/wavelength;
            return std::sqrt((Earth+7.26e-5*k*k)*k*std::tanh(k*depth));
        };
        const double omega1=wave(.019,.00112),omega2=wave(.028,.00172);
        const double jump=.0056+.0246*std::sqrt(wet)*std::sqrt(line.Rating/122.);
        const double energy=Smooth(0.,.04,age)*std::sqrt(wet);
        Film.Add({0.,0.,-drop+.00131*energy},Up,{.028,.052,.064},.152*wet,.041);
        for(int i=1;i<=Rings;++i)
        {
            const double s=double(i)/Rings;
            const double r=s*surface.Reach;
            const double radialVelocity=.041+.59*v/(1.+Sq(35.*r));
            const double depth=Clamp(q/(Circle*r*radialVelocity),.00014,.0021);
            const double prop=Smooth(0.,.036,age-r/Max(.21,.72*radialVelocity));
            const double fringe=1.-Smooth(.68,1.,s);
            for(int j=0;j<Around;++j)
            {
                const double theta=Circle*j/Around;
                const double base=surface.At(i,j);
                const double slope=Unit(1.-Max(0.,base-.002)*109.);
                const double a=.79+.21*std::sin(3.*theta+seed+.313*std::cos(6.51*t));
                const double capillary=.197*std::sin(Circle*r/.019-omega1*age+.67*std::cos(3.*theta+seed))+
                                      .272*std::cos(Circle*r/.028-omega2*age+.33*std::sin(7.*theta));
                const double rim=.00092*std::exp(-Sq((r-jump*(.94+.06*a))/.0045))*a;
                const double alpha=wet*fringe*prop*slope;
                const double h=Max(.00028,(depth*(1.+capillary)+rim)*prop*energy);
                const Point p=Sectors<Around>()[j]*r+Up*(base-drop+h);
                Film.Add(p,Up,{.021,.037,.051},(.116+.044*a+.033*capillary)*alpha,.037+.037*s);
            }
            if(i==1)Film.Fan(0,1,Around,false);
            else Film.Join(1+(i-2)*Around,1+(i-1)*Around,Around);
        }
        Film.SmoothGrid(1,Rings,Around);
    }
    void Build(const Line& line,const Receiver& surface,double end,double drop,double dt,double seed,bool caught)
    {
        Column(line,end,dt,seed,caught||line.Now()-line.LastHit<.028);
        if(caught)
        {
            Spray.Begin(0,0);Film.Begin(0,0);
        }
        else
        {
            Rebound(line,surface,drop,seed);
            Sheet(line,surface,drop,seed);
        }
    }
};
}
