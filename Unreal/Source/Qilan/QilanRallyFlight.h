// SI coordinates, tabletop at zero. +Y is the home end, +X the player's right.
#pragma once
#include "QilanClearance.h"
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace QRally
{
    using QClear::V;
    constexpr double Width=.7625,Length=1.370,Height=.760,Post=.915,Net=.1525;
    constexpr double Radius=.020,Mass=.00270,Rubber=.00665;
    constexpr double BladeAlong=.0785,BladeAcross=.075,GripEnd=.1785,GripHalf=.017,GripDepth=.0125,Shoulder=.060;
    constexpr double PostCentre=.904,PostRadius=.011,TapeHalf=.00117;
    constexpr double Interval=1./600.,Gravity=9.80665;
    constexpr double XC=24.750,YC=.560,ZC=-7.03+Height;
    constexpr int Home=1,Away=-1;
    constexpr V Seat{0.,2.598,.856},Aim{0.,.182,.057},Aisle{-.658,2.509,-Height};
    inline V world(V a){return {XC+a.y,YC-a.x,ZC+a.z};}
    inline V local(V p){return {YC-p.y,p.x-XC,p.z-ZC};}
    inline V basis(V q){return {q.y,-q.x,q.z};}
    inline V incoming(V q){return {-q.y,q.x,q.z};}
    inline double bound(double q,double a=0.,double b=1.){return std::max(a,std::min(b,q));}
    inline double ease(double u){u=bound(u);return u*u*(3.-2.*u);}
    inline V mix(V a,V b,double t){return a+(b-a)*t;}
    inline V unit(V a,V fallback={0.,0.,1.}){return a.sq()>.0000000001?a*(1./std::sqrt(a.sq())):fallback;}
    inline int sign(double x){return x>=0.?1:-1;}
    enum Finish { Live,NetBall,Wide,HomeHalf,Double,Unreturned,Let,Illegal,Obstruction };
    enum class HitKind : std::uint8_t
    {
        Blade=1,Table=2,Edge=3,NetCloth=4,Tape=5,Post=6,Floor=7,Handle=8,Frame=9,Wall=10
    };
    struct Impact
    {
        std::uint64_t id=0;
        HitKind kind=HitKind::Table;
        double time=0.;
        V p{};
        double normal=0.,tangent=0.,offset=0.;
        double pushY=0.; // incoming ball velocity, m/s along local Y
        // One-based recording number. Zero means a procedural voice
        // or a legacy impact that had no choice attached.
        std::uint8_t take=0;
    };

    // An actual impact, never a path prediction or a listener, advances
    // this small queue. The two materials have independent histories.
    struct TakeQueue
    {
        std::uint8_t slots[9]{1,2,3,4,5,6,7,8,9};
        std::uint32_t state=0;
        struct Recall
        {
            float x=0.,y=0.,z=0.,normal=0.,slip=0.;
            std::uint8_t take=0;
        };
        Recall played[32]{};
        unsigned cursor=0;
        std::uint8_t pick(bool blade,V contact={},double speed=0.,double slip=0.)
        {
            // A point can contain more than four hits of the same material.
            // Keep the last two takes for a similar impact out of the draw
            // even after a long rally. No RNG or memory in a predicted path.
            std::uint8_t avoid[2]{};
            int matches=0;
            for(unsigned j=0;j<32u && matches<2;++j)
            {
                const auto& v=played[(cursor-1u-j)&31u];
                if(!v.take)break;
                const V delta=contact-V{v.x,v.y,v.z};
                if(delta.sq()<.26*.26 && std::abs(speed-v.normal)<1.4 && std::abs(slip-v.slip)<2.3)
                    avoid[matches++]=v.take;
            }
            state=state*1664525u+1013904223u;
            const int ticket=int(((state>>16)*15u)>>16);
            int i=ticket<5?0:ticket<9?1:ticket<12?2:ticket<14?3:4;
            // Five candidates, at most two spatial exclusions and one similar
            // attack. The last four recordings remain outside these slots.
            const int stride=1+int((state>>12)&3u);
            for(int j=0;j<4;++j)
            {
                const bool twins=blade && slots[i]<=2 && (slots[8]<=2 || slots[7]<=2);
                if(!twins && slots[i]!=avoid[0] && slots[i]!=avoid[1])break;
                i=(i+stride)%5;
            }
            const std::uint8_t take=slots[i];
            for(int j=i;j<8;++j)slots[j]=slots[j+1];
            slots[8]=take;
            played[cursor++&31u]={float(contact.x),float(contact.y),float(contact.z),float(speed),float(slip),take};
            return take;
        }
    };
    struct ImpactLog
    {
        TakeQueue rubberTakes{{3,6,1,9,4,8,2,7,5},2967341u};
        TakeQueue tableTakes{{5,2,8,1,9,4,6,7,3},1867157u};
        std::uint64_t impactId=0;
        double impactTime=0.;
        Impact impacts[12]{};
        V ballX{1.,0.,0.},ballZ{0.,0.,1.};
        void roll(V w,double dt)
        {
            const double s=std::sqrt(w.sq());
            if(s*dt<1.e-12)return;
            const V axis=w*(1./s);
            const double a=s*dt,c=std::cos(a),sn=std::sin(a);
            const auto rotate=[&](V v){return v*c+axis.cross(v)*sn+axis*(axis.dot(v)*(1.-c));};
            ballX=unit(rotate(ballX),{1.,0.,0.});
            const V z=rotate(ballZ);
            ballZ=unit(z-ballX*ballX.dot(z));
        }
    };
    // Passed explicitly by Match only. Ball, Exchange, Gate and all previews
    // remain freely copyable and never retain a reference to live callbacks.
    struct Trace
    {
        ImpactLog* log=nullptr;
        double t=0.;
        // Acoustic coupling into a resonating surface. Scaling this
        // trace leaves the incoming velocity and physical impulse untouched.
        double transfer=1.;
        Trace damped(double ratio)const{return {log,t,transfer*ratio};}
        void hit(HitKind k,V p,double speed,double slip,double offset,double incomingY)const
        {
            speed*=transfer;slip*=transfer;
            if(!log || speed<.057)return; // ignore resting support and depenetration
            // Adjacent tensioned threads share one vibration. Record the
            // leading impact once, leaving all impulses and distinct
            // contacts with tape, clamp or playing surface independent.
            if(k==HitKind::NetCloth && log->impactId)
            {
                const Impact& last=log->impacts[(log->impactId-1)%12];
                if(last.kind==k && t>=last.time && t-last.time<.002 && (p-last.p).sq()<Radius*Radius)return;
            }
            const std::uint64_t id=++log->impactId;
            const std::uint8_t take=k==HitKind::Blade?log->rubberTakes.pick(true,p,speed,slip):
                k==HitKind::Table?log->tableTakes.pick(false,p,speed,slip):std::uint8_t(0);
            log->impacts[(id-1)%12]={id,k,t,p,speed,slip,offset,incomingY,take};
        }
        void turn(V w,double dt)const{if(log)log->roll(w,dt);}
    };

    namespace Air
    {
        // SI. Conti et al., arXiv:2606.28805, eq. (2), Tables I–III.
        // Bound extrapolation outside their sample, blend the rounded fits
        // near each spin breakpoint to avoid discontinuous lift.
        constexpr double Scale=1.203*3.141592653589793*Radius*Radius/Mass;
        struct DragRow
        {
            double crest,valley,tail,a,b,c,d;
            double at(double r)const
            {
                if(r<crest)return a+(b-a)*bound((r-.4)/(crest-.4));
                if(r<valley)return b+(c-b)*(r-crest)/(valley-crest);
                return c+(d-c)*bound((r-valley)/(tail-valley));
            }
        };
        inline double drag(double speed,double ratio)
        {
            constexpr DragRow fits[]={
                {.70,.95,1.50,.55,.55,.55,.55},
                {.75,1.1,1.30,.49,.55,.48,.53},
                {.62,.95,1.30,.47,.53,.41,.48},
                {.50,.84,1.20,.47,.51,.37,.45}};
            const double row=bound((speed-2.5)/5.,0.,3.);
            const int i=std::min(2,static_cast<int>(row));
            const double a=fits[i].at(ratio);
            return a+(row-i)*(fits[i+1].at(ratio)-a);
        }
        struct LiftRow
        {
            double speed,threshold,start,slope,a,b,c;
            double at(double w)const
            {
                const double first=start+slope*w;
                const double second=(a*w+b)*w+c;
                return std::max(0.,first+(second-first)*ease(.5+(w-threshold)/32.));
            }
        };
        inline double lift(double speed,double spin)
        {
            constexpr LiftRow fits[]={
                {2.,150.,.080,0.,-1.852e-7,-1.296e-4,.0983},
                {3.5,200.,.310,-.0011,-1.667e-7,-3.333e-5,.100},
                {7.5,350.,.370,-.0008,-2.000e-7,1.700e-4,.0587},
                {10.5,440.,.375,-.000658,-2.604e-7,3.646e-4,-.0225},
                {13.5,550.,.383,-.00056,-3.571e-7,5.357e-4,-.0893},
                {17.,650.,.371,-.000448,-1.000e-7,2.300e-4,-.0375}};
            int i=0;
            while(i<4 && speed>fits[i+1].speed)++i;
            const auto& a=fits[i];const auto& b=fits[i+1];
            const double t=bound((speed-a.speed)/(b.speed-a.speed));
            return a.at(spin)*(1.-t)+b.at(spin)*t;
        }
        inline V force(V v,V w)
        {
            const double speed=std::sqrt(v.sq()),spin=std::sqrt(w.sq());
            const double cd=drag(speed,Radius*spin/std::max(.15,speed));
            const double cm=lift(speed,spin);
            return v*(-.5*Scale*cd*speed)+w.cross(v)*(Scale*Radius*(4./3.)*cm)-V{0.,0.,Gravity};
        }
    }

    // Shared by continuous contacts and recovery from initial overlap.
    struct Sideline
    {
        // Metres in court coordinates. The uninterrupted lip, the soft strip
        // on its crown and the felt bed have different heights and losses.
        // Dimensions, radii and pivots follow basket() in Studio/rally.py.
        struct Pad
        {
            V c,span;
            double bevel,rebound,transfer;
            V half()const{return span*.5-V{bevel,bevel,bevel};}
            V core(V p)const
            {
                const V v=p-c,h=half();
                return c+V{bound(v.x,-h.x,h.x),bound(v.y,-h.y,h.y),bound(v.z,-h.z,h.z)};
            }
        };
        static constexpr Pad nest[]={
            // Stays (behind the playing face), walnut and felt.
            {{.844,1.032,-.056},{.189,.074,.034},.0058,.57,.91},
            {{.900,1.032,-.004},{.058,.069,.080},.0045,.57,.91},
            {{.919,1.019,.03895},{.207,.148,.019},.009,.51,.82},
            {{.919,1.019,.04995},{.192,.137,.003},.001,.22,.16},
            // Brass side rails and independent rubber crowns.
            {{.826,1.021,.0525},{.007,.127,.0086},.002,.59,1.},
            {{1.012,1.021,.0525},{.007,.127,.0086},.002,.59,1.},
            {{.826,1.021,.057},{.0064,.124,.0028},.001,.33,.35},
            {{1.012,1.021,.057},{.0064,.124,.0028},.001,.33,.35},
            // Reserve ball carrier and its bracket.
            {{.911,.833,.023},{.102,.205,.045},.0094,.51,.82},
            {{.911,.828,.046},{.091,.187,.004},.0018,.22,.16},
            {{.837,.850,-.026},{.163,.106,.054},.0061,.57,.91}
        };
        // Outer profile of the turned ball rests. A spare ball always
        // occupies the bore. Reduce closest distance to its axial section,
        // avoiding square corners sticking out from the round collars.
        static V seatPoint(V p,V centre)
        {
            const V d=p-centre;
            const double rho=std::sqrt(d.x*d.x+d.y*d.y);
            const V radial=rho>1.e-10?V{d.x/rho,d.y/rho,0.}:V{1.,0.,0.};
            constexpr double rim[][2]={{0.,.046},{.022,.046},{.023,.0502},{.02292,.051},
                {.0204,.0542},{.01721,.05618},{.0167,.05636},{0.,.05636}};
            V best{};double r2=1.e20;
            for(int i=1;i<8;++i)
            {
                const double x=rim[i-1][0],z=rim[i-1][1],a=rim[i][0]-x,b=rim[i][1]-z;
                const double t=bound(((rho-x)*a+(p.z-z)*b)/(a*a+b*b));
                const V q=V{centre.x,centre.y,z+b*t}+radial*(x+a*t);
                if((p-q).sq()<r2){best=q;r2=(p-q).sq();}
            }
            return best;
        }
        static constexpr QClear::OBB rail{{-.86,1.146,-.058},{.1175,.0225,.014}};
        static constexpr QClear::OBB pivot{{-.976,1.1353,-.023},{.0204,.0204,.034}};
        static constexpr QClear::OBB casing{{0.,0.,-.014},{.124,.082,.01777}};
        static constexpr V origin{-.976,1.153,.043},out{0.,.4694715627858908,.882947592858927};
        static constexpr V along{0.,out.z,-out.y};
        static V spare(int i){return {.919,.777+i*.052,.07061};}
        static V tilt(V v){return {v.x,v.dot(along),v.dot(out)};}
        static V untilt(V v){return V{v.x,0.,0.}+along*v.y+out*v.z;}
    };

    // Closest point on a solid finite cylinder. Axis must be unit.
    inline V pinPoint(V p,V centre,V axis,double half,double radius)
    {
        const V d=p-centre;
        const double t=d.dot(axis);
        const V r=d-axis*t;
        return centre+axis*bound(t,-half,half)+(r.sq()<=radius*radius?r:r*(radius/std::sqrt(r.sq())));
    }

    // Closest point on a regular polygonal shaft in local Z. The
    // vertices start on +X (geo.tube), so each side normal is half a
    // sector ahead. In its sector we need one face and at most one ridge.
    template<int Sides>
    inline V collarPoint(V p,double half,double radius,double taper)
    {
        static_assert(Sides>=3);
        struct Ring
        {
            V axis[Sides];
            double c,s;
            Ring()
            {
                const double a=std::acos(-1.)/Sides;
                c=std::cos(a);s=std::sin(a);
                for(int i=0;i<Sides;++i)
                    axis[i]={std::cos((2*i+1)*a),std::sin((2*i+1)*a),0.};
            }
        };
        static const Ring ring;
        V face=ring.axis[0];
        for(int i=1;i<Sides;++i)
            if(p.dot(ring.axis[i])>p.dot(face))face=ring.axis[i];
        const double x=p.dot(face),y=p.y*face.x-p.x*face.y;
        const double h=2.*half,z=bound(p.z,-half,half);
        if(x<=ring.c*(radius+taper*((z+half)/h)))return {p.x,p.y,z};
        const double dx=taper*ring.c,dz=(p.z+half)*h;
        double t=bound((dz+(x-radius*ring.c)*dx)/(h*h+dx*dx));
        double b=y;
        if(std::abs(y)>ring.s*(radius+taper*t))
        {
            // Orthogonal projection fell outside the trapezoid. The
            // inclined edge, including either endpoint, is now nearest.
            t=bound((dz+(x*ring.c+std::abs(y)*ring.s-radius)*taper)/(h*h+taper*taper));
            b=std::copysign(ring.s*(radius+taper*t),y);
        }
        const double a=ring.c*(radius+taper*t);
        return {a*face.x-b*face.y,a*face.y+b*face.x,h*t-half};
    }

    // Project onto just the octant surrounding this three-axis corner.
    // The corner triangles follow geo.cubegrid, including the diagonal
    // winding on negative faces. A circular fillet can intercept a ball
    // that should clear a jaw and continue into the mesh.
    inline V bevelCorner(V delta,double radius,int steps)
    {
        const V d=delta*(1./radius);
        V result{};
        double best=d.sq();
        const auto update=[&](V v)
        {
            const double test=(d-v).sq();
            if(test<best){best=test;result=v;}
        };
        const auto face=[&](V a,V b,V c)
        {
            const V ab=b-a,ac=c-a,n=ab.cross(ac);
            const auto outside=[&](V v,V edge)
            {
                if(n.dot(edge.cross(d-v))>=0.)return false;
                update(v+edge*bound((d-v).dot(edge)/edge.sq()));
                return true;
            };
            const bool e0=outside(a,ab),e1=outside(b,c-b),e2=outside(c,a-c);
            if(!e0 && !e1 && !e2)update(d-n*((d-a).dot(n)/n.sq()));
        };
        const auto patch=[&](V n,V u,V v)
        {
            const int x0=d.dot(u)<0.?-steps:0,y0=d.dot(v)<0.?-steps:0;
            for(int i=x0;i<x0+steps;++i)
                for(int j=y0;j<y0+steps;++j)
                {
                    const V origin=n*double(steps)+u*double(i)+v*double(j);
                    const V a=unit(origin),c=unit(origin+u+v);
                    face(a,unit(origin+u),c);
                    face(a,c,unit(origin+v));
                }
        };
        const V x{1.,0.,0.},y{0.,1.,0.},z{0.,0.,1.};
        const double sx=sign(d.x),sy=sign(d.y),sz=sign(d.z);
        patch(x*sx,y*sx,z);
        patch(y*sy,x*(-sy),z);
        patch(z*sz,x,y*sz);
        return result*radius;
    }

    // Project onto the bevel chords of geo.cubegrid instead of an
    // enclosing fillet. Flat faces are unchanged.
    inline V roundedBlock(V p,V half,double r,int steps)
    {
        const V q{bound(p.x,r-half.x,half.x-r),bound(p.y,r-half.y,half.y-r),
                  bound(p.z,r-half.z,half.z-r)};
        const V d=p-q;
        if(d.sq()<=r*r)return p;
        if(d.x*d.y*d.z!=0.)return q+bevelCorner(d,r,steps);
        const bool xy=d.z==0.,yz=!xy && d.x==0.;
        const double a=xy?d.x:yz?d.y:d.z,b=xy?d.y:yz?d.z:d.x;
        const bool swap=std::abs(a)<std::abs(b);
        const double x=std::abs(swap?b:a),y=std::abs(swap?a:b);
        const double i=std::min(double(steps-1),std::floor(y*steps/x));
        const V start=unit({double(steps),i,0.})*r;
        const V edge=unit({double(steps),i+1.,0.})*r-start;
        const V v=start+edge*bound((V{x,y,0.}-start).dot(edge)/edge.sq());
        const double u=std::copysign(swap?v.y:v.x,a),w=std::copysign(swap?v.x:v.y,b);
        return q+(xy?V{u,w,0.}:yz?V{0.,u,w}:V{w,0.,u});
    }

    // One profile drives both CCD and resting overlap correction. A grazing
    // ball can enter and leave a small bearing within a single 600 Hz step.
    struct TableSupports
    {
        // The fascia is thinner than the structural side rail and stops
        // above its lower edge. Do not extrude its footprint to full depth.
        template<class Probe>
        static void rails(V p,V d,double end,const Probe& probe)
        {
            if(std::abs(p.z+.067)>.063+std::abs(d.z) || end*p.y<-.025-std::abs(d.y) ||
               std::abs(p.y)>1.386+std::abs(d.y) || std::abs(p.x)>.775+std::abs(d.x))return;
            const double side=sign(p.x);
            const auto block=[&](V c,V half,double r,int steps=1)
            {
                const V q=p-c;
                if(std::abs(q.x)>half.x+Radius+std::abs(d.x) ||
                   std::abs(q.y)>half.y+Radius+std::abs(d.y) ||
                   std::abs(q.z)>half.z+Radius+std::abs(d.z))return;
                probe([&](V here){return c+roundedBlock(here-c,half,r,steps);},.55);
            };
            if(std::abs(p.x-side*.736)<.038+std::abs(d.x))
            {
                const V x{side*.736,end*.684,-.0545};
                block(x,{.014,.673,.0295},.00315,3);
                block({side*.7507,x.y,-.05},{.0014,.64,.017},.00125,2);
                block({side*.7505,x.y,-.0722},{.000715,.666,.0033},.0005);
                block({side*.75085,x.y,-.077},{.00089,.654,.000755},.00046);
                for(double stud:{.071,.438,.944,1.285})
                {
                    if(std::abs(p.y-end*stud)>.028+std::abs(d.y) ||
                       std::abs(p.z+.049)>.028+std::abs(d.z))continue;
                    const auto boss=[&](int sides,double position,double half,double radius,double taper)
                    {
                        const V c{side*position,end*stud,-.049};
                        probe([&](V here)
                        {
                            const V a=here-c;
                            const V local{side*a.y,a.z,side*a.x};
                            const V v=sides==17?collarPoint<17>(local,half,radius,taper):
                                sides==14?collarPoint<14>(local,half,radius,taper):collarPoint<6>(local,half,radius,taper);
                            return c+V{side*v.z,side*v.x,v.y};
                        },.55);
                    };
                    boss(17,.752295,.000145,.0078,0.);
                    boss(14,.75243+.00395*.085,.00395*.175,.00395,-.00395*.012);
                    boss(6,.75243+.00395*.2625,.00395*.0325,.00395*.493,0.);
                }
                for(double clip:{.0285,1.341})
                    block({x.x,end*clip,-.0555},{.0151,.0109,.0315},.0025,2);
            }
            block({0.,end*1.338,-.0555},{.722,.0175,.0305},.0036,3);
            block({0.,end*1.357,-.0519},{.7045,.00225,.0185},.00145,2);
            block({0.,end*1.3561,-.078},{.681,.00135,.00305},.00078);
            block({0.,end*1.3576,-.0797},{.676,.00055,.000675},.00042);
            block({side*.616,end*1.3597,-.052},{.0775,.0013,.017},.00092);
            block({0.,end*.141,-.063},{.722,.0255,.0375},.004);
            block({side*.558,end*.63425,-.049},{.0215,.63425,.024},.0031);
            if(std::abs(p.y-end*.944)<.052+std::abs(d.y))
            {
                block({0.,end*.944,-.067},{.486,.0305,.042},.00145,2);
                block({side*.5355,end*.944,-.0635},{.04975,.0305,.0385},.0013);
                block({side*.6535,end*.944,-.067},{.0685,.0305,.042},.00145);
            }
        }
        template<class Probe>
        static void visit(V p,V d,double end,const Probe& probe)
        {
            rails(p,d,end,probe);
            const double y=end*.944,side=sign(p.x);
            // The inclined grip ribs stand clear of the spun foot. They
            // are the first surface touched by a shallow floor rebound.
            if(std::abs(p.z+Height-.01222)<.0215+std::abs(d.z) &&
               std::abs(p.y-y)<.084+std::abs(d.y))
            {
                constexpr double step=.3490658503988659,tilt=.23911010752322313; // 20 and 13.7 degrees
                for(int i=0;i<18;++i)
                {
                    const V out{std::cos(i*step),std::sin(i*step),0.};
                    const V c=V{side*.5829,y,-Height+.01222}+out*.0611;
                    const V q=p-c;
                    if(std::abs(q.x)>.023+std::abs(d.x) || std::abs(q.y)>.023+std::abs(d.y))continue;
                    const V x=out*std::cos(tilt)-V{0.,0.,std::sin(tilt)};
                    const V t{-out.y,out.x,0.},up=x.cross(t);
                    probe([&](V here)
                    {
                        const V a=here-c;
                        return c+x*bound(a.dot(x),-.002775,.002775)+t*bound(a.dot(t),-.000985,.000985)
                            +up*bound(a.dot(up),-.00055,.00055);
                    },.36);
                }
            }
            if(std::abs(std::abs(p.x)-.558)>.107+std::abs(d.x) ||
               std::abs(p.y-y)>.453+std::abs(d.y) || p.z>-.018+std::abs(d.z))return;
            if(std::abs(p.x-side*.525)<.037+std::abs(d.x) && p.z>-.218-std::abs(d.z))
            {
                const V lower{side*.525,end*.8775,-.206+.0665*.154/.417};
                const V upper{side*.525,end*.527,-.052};
                const V axis=unit(upper-lower),normal=axis.cross({1.,0.,0.});
                const double length=std::sqrt((upper-lower).sq());
                const double offset=(p-lower).dot(axis),travel=std::abs(d.dot(axis));
                const auto rod=[&](double a,double b,double radius,double taper,bool sleeve)
                {
                    const double h=.5*(b-a)*length,mid=.5*(a+b)*length;
                    if(std::abs(offset-mid)>h+Radius+travel)return;
                    probe([&](V here)
                    {
                        const V local=here-lower;
                        const V q{local.x,local.dot(normal),local.dot(axis)-mid};
                        const V v=sleeve?collarPoint<16>(q,h,radius,taper):collarPoint<14>(q,h,radius,taper);
                        return lower+V{v.x,0.,0.}+normal*v.y+axis*(v.z+mid);
                    },.55);
                };
                rod(.015,.986,.00945,-.00083,false);
                rod(.18,.656,.0145,-.00077,true);
                for(double t:{.188,.648})rod(t-.006,t+.006,.01495,0.,true);
                for(bool high:{false,true})
                {
                    const V pivot=high?upper:lower;
                    if(std::abs(offset-(high?length:0.))>.033+travel)continue;
                    const double half=high?.0098:.0118;
                    const auto bearing=[&](V c,double h,double radius,bool screw)
                    {
                        probe([&](V here)
                        {
                            const V q=here-c;
                            const V local{q.y*side,q.z,q.x*side};
                            const V v=screw?collarPoint<14>(local,h,radius*.988,radius*.012):
                                            collarPoint<18>(local,h,radius,0.);
                            return c+V{v.z*side,v.x*side,v.y};
                        },.55);
                    };
                    bearing(pivot,half,high?.0128:.0117,false);
                    bearing(pivot-V{side*(half+.000561),0.,0.},.001155,.0066,true);
                }
            }
            // Inclined timber leg. The timber has three bevel subdivisions.
            // The metal collars and their thin brass bands have only one.
            if(std::abs(p.y-y)>.075+std::abs(d.y))return;
            // Sweep the levelling nut before the splayed ferrule above it.
            // Both are within a ball diameter of the underside of the leg.
            const V nut{side*.5829,y,-Height+.0502};
            if(std::abs(p.z-nut.z)<.0258+std::abs(d.z))
                probe([&](V here){return nut+collarPoint<6>(here-nut,.0058,.0195,0.);},.55);
            const V origin{side*.558,y,-.403};
            const V horizontal{.9964928592495044,0.,side*.08367784333231548};
            const V vertical{-horizontal.z,0.,horizontal.x};
            const double z=(p-origin).dot(vertical),travel=std::abs(d.dot(vertical));
            const auto band=[&](double mid,V half,double r,int steps=1)
            {
                if(std::abs(z-mid)>half.z+Radius+travel)return;
                const V c=origin+vertical*mid;
                probe([&](V here)
                {
                    const V q=here-c;
                    const V v=roundedBlock({q.dot(horizontal),q.y,q.dot(vertical)},half,r,steps);
                    return c+horizontal*v.x+vertical*v.z+V{0.,v.y,0.};
                },.53);
            };
            for(double h:{-.131,.012,.153})
            {
                constexpr double r=.00431;
                if(std::abs(z-h)>.0244+travel || std::abs(p.y-y)>.0244+std::abs(d.y))continue;
                const double sd=sign((p-origin).dot(horizontal));
                const V hub=origin+horizontal*(sd*.0375)+vertical*h;
                const auto head=[&](double a,double b,bool socket)
                {
                    const V c=hub+horizontal*(sd*r*(a+b)*.5);
                    probe([&](V here)
                    {
                        const V q=here-c;
                        const V local{sd*q.y,vertical.dot(q),sd*horizontal.dot(q)};
                        const double half=r*(b-a)*.5;
                        const V v=socket?collarPoint<6>(local,half,r*.493,0.):collarPoint<14>(local,half,r,-r*.012);
                        return c+horizontal*(sd*v.z)+V{0.,sd*v.x,0.}+vertical*v.y;
                    },.53);
                };
                head(-.09,.26,false);
                head(.23,.295,true);
            }
            band(0.,{.0375,.0515,.28},.0067,3);
            band(.273,{.0435,.0545,.029},.002);
            band(-.261,{.0415,.0545,.036},.002);
            band(.23,{.0405,.0545,.0035},.002);
            band(-.222,{.0405,.0545,.0025},.002);
        }
    };

    // First contact of a swept sphere with a solid box. Clamping the box
    // changes the closest feature at most six times on a straight segment.
    // Solve the squared distance on each interval, including all corners.
    struct Sweep
    {
        double time=1.0000001,transmission=1.;
        V n{},point{};
        HitKind kind=HitKind::Table;
        void box(V p,V d,V centre,V half,HitKind k,double skin=0.)
        {
            const double r=Radius+skin;
            const V a=p-centre;
            if(std::abs(a.x)>half.x+r+std::abs(d.x) || std::abs(a.y)>half.y+r+std::abs(d.y) ||
               std::abs(a.z)>half.z+r+std::abs(d.z))return;
            double cuts[8]={0.,1.};
            int used=2;
            const auto add=[&](double x,double h,double v)
            {
                if(std::abs(v)<1.e-14)return;
                for(int j=0;j<(h==0.?1:2);++j)
                {
                    const double t=((j?h:-h)-x)/v;
                    if(t<=0. || t>=1.)continue;
                    int slot=used++;
                    while(slot>0 && t<cuts[slot-1]){cuts[slot]=cuts[slot-1];--slot;}
                    cuts[slot]=t;
                }
            };
            add(a.x,half.x,d.x);add(a.y,half.y,d.y);add(a.z,half.z,d.z);
            const auto delta=[&](V q)
            {
                return V{q.x-bound(q.x,-half.x,half.x),q.y-bound(q.y,-half.y,half.y),q.z-bound(q.z,-half.z,half.z)};
            };
            for(int i=1;i<used;++i)
            {
                const double lo=cuts[i-1],hi=cuts[i];
                if(lo>=time || hi-lo<1.e-12)continue;
                const V start=delta(a+d*lo);
                const V span=delta(a+d*hi)-start;
                const double aa=span.sq(),bb=start.dot(span),cc=start.sq()-r*r;
                if(aa<1.e-25 || bb>=0.)continue;
                const double det=bb*bb-aa*cc;
                if(det<0.)continue;
                const double local=cc<=0.?0.:cc/(-bb+std::sqrt(det));
                if(local>1.+1.e-9)continue;
                const double u=lo+bound(local)*(hi-lo);
                if(u>=time)return;
                const V v=start+span*local;
                const V normal=unit(v);
                if(normal.dot(d)>=-1.e-12)continue;
                time=u;n=normal;point=p+d*u-v+n*skin;kind=k;
                return;
            }
        }
        // Advance along the swept segment to the support plane of the
        // convex lathed collar. The spare excludes the centre of its top.
        void seat(V p,V d,V centre)
        {
            if(std::abs(p.x-centre.x)>.043+std::abs(d.x) ||
               std::abs(p.y-centre.y)>.043+std::abs(d.y) ||
               std::abs(p.z-.051)>.026+std::abs(d.z))return;
            double u=0.;
            for(int i=0;i<28 && u<time && u<=1.;++i)
            {
                const V here=p+d*u,q=Sideline::seatPoint(here,centre),normal=unit(here-q);
                const double advance=-normal.dot(d);
                if(advance<1.e-12)return;
                const double gap=std::sqrt((here-q).sq())-Radius;
                if(gap<=1.e-9)
                {
                    time=u;n=normal;point=q;kind=HitKind::Frame;return;
                }
                u+=gap/advance;
            }
        }
        // At 600 Hz a fast incoming centre can travel more than one radius
        // in a single step. Sweep the tilted terminal in its own coordinates.
        double sideline(V p,V d)
        {
            if(std::abs(p.x)+std::abs(d.x)<.72 || std::abs(p.y-.98)>.33+std::abs(d.y))return 0.;
            using F=Sideline;
            const double before=time;
            const auto solid=[&](const QClear::OBB& q){box(p,d,q.c,q.half,HitKind::Frame);};
            if(p.x>0.)
            {
                double elasticity=0.;
                for(const auto& pad:F::nest)
                {
                    const double t=time;
                    box(p,d,pad.c,pad.half(),HitKind::Frame,pad.bevel);
                    if(time<t){elasticity=pad.rebound;transmission=pad.transfer;}
                }
                for(int i=0;i<3;++i)
                {
                    const V centre=F::spare(i);
                    const double t=time;
                    box(p,d,centre,{},HitKind::Frame,Radius);
                    if(time<t){elasticity=.36;transmission=.75;}
                    const double old=time;
                    seat(p,d,centre);
                    if(time<old){elasticity=.41;transmission=.56;}
                }
                return elasticity;
            }
            else
            {
                solid(F::rail);solid(F::pivot);
                const double prior=time;
                box(F::tilt(p-F::origin),F::tilt(d),F::casing.c,F::casing.half,HitKind::Frame);
                if(time<prior){point=F::origin+F::untilt(point);n=F::untilt(n);}
            }
            return time<before?.55:0.;
        }
        void desk(V p,V d)
        {
            const double previous=time;
            // The playing plane stays full-size. Below the ABS return
            // the gasket, edge band and wood core step progressively
            // inwards. A strike on any of these is out.
            const double half=std::min(p.z,p.z+d.z)>-.01682?.0125:.00841;
            box(p,d,{0.,0.,-half},{Width,Length,half},HitKind::Table);
            if(time<previous)
            {
                if(n.z<=.00001)kind=HitKind::Frame; // a vertical side is out
                else if(n.z<.999999999 || std::abs(point.x)>=Width-.00005 ||
                        std::abs(point.y)>=Length-.00005)kind=HitKind::Edge;
            }
            if(std::min(p.z,p.z+d.z)>-.01682 || std::max(p.z,p.z+d.z)<-.045)return;
            const auto layer=[&](double top,double bottom,double inset,double r)
            {
                const double h=(bottom-top)*.5;
                box(p,d,{0.,0.,-(top+h)},{Width-inset-r,Length-inset-r,h-r},HitKind::Frame,r);
            };
            layer(.01682,.01886,.00043,.00022);
            layer(.01886,.02169,.00012,.00031);
            layer(.02169,.02382,.00073,.00019);
            layer(.02234,.025,.00175,.00091);
        }
        // Convex support planes bound first contact. A round spindle
        // takes any unit axis. Faceted rods align with local Z, the
        // horizontal plane, or a weft span. Taper = top minus base radius.
        template<int Sides=0>
        void spindle(V p,V d,V centre,V axis,double half,double radius,double taper=0.)
        {
            const V a=p-centre;
            const double z=a.dot(axis),dz=d.dot(axis);
            if(std::abs(z)>half+Radius+std::abs(dz))return;
            const V r=a-axis*z,dr=d-axis*dz;
            if(std::abs(r.x)>radius+Radius+std::abs(dr.x) ||
               std::abs(r.y)>radius+Radius+std::abs(dr.y) ||
               std::abs(r.z)>radius+Radius+std::abs(dr.z))return;
            surface(p,d,HitKind::Post,[&](V here)
            {
                if constexpr(Sides==0)return pinPoint(here,centre,axis,half,radius);
                else
                {
                    // Same sector zero as geo.tube for vertical shafts and
                    // the crossbar ends. Tilted yarns follow the XZ plane.
                    const V u0=axis.z>.99?V{1.,0.,0.}:unit({-axis.y,axis.x,0.});
                    const V v0=axis.cross(u0);
                    const V q=here-centre;
                    const V v=collarPoint<Sides>({q.dot(u0),q.dot(v0),q.dot(axis)},half,radius,taper);
                    return centre+u0*v.x+v0*v.y+axis*v.z;
                }
            });
        }
        template<class Nearest>
        void surface(V p,V d,HitKind k,const Nearest& nearest)
        {
            double u=0.;
            for(int i=0;i<18 && u<time && u<=1.;++i)
            {
                const V closest=nearest(p+d*u);
                const V gap=p+d*u-closest;
                const double length=std::sqrt(gap.sq());
                if(length<1.e-12)return;
                const V normal=gap*(1./length);
                const double closing=-normal.dot(d);
                if(closing<1.e-12)return;
                if(length<=Radius+1.e-10)
                {
                    time=u;n=normal;point=closest;kind=k;return;
                }
                u+=(length-Radius)/closing;
            }
        }
        double support(V p,V d)
        {
            double rebound=0.;
            for(double end:{-1.,1.})
                TableSupports::visit(p,d,end,[&](const auto& nearest,double e)
                {
                    const double previous=time;
                    surface(p,d,HitKind::Frame,nearest);
                    if(time<previous){rebound=e;transmission=1.;}
                });
            return rebound;
        }
        // At the clamps a fast diagonal shot can skim along the web
        // before it hits metal. Resolve the individual 9.885 mm warp
        // columns and 9.47 mm weft rows on the same lifted course as
        // Studio/rally.py. The 40 mm ball spans several threads.
        void strands(V p,V d)
        {
            constexpr double pitch=.009885;
            const auto lift=[](double a)
            {
                const double u=bound(std::min(std::abs(a)-.685,.816-std::abs(a))/.027);
                return .00843*u*u*u*(10.+u*(-15.+6.*u));
            };
            const double lo=std::min(p.z,p.z+d.z),hi=std::max(p.z,p.z+d.z);
            if(lo>.160 || hi<-.020)return;
            const double previous=time;
            const int from=std::max(-89,int(std::ceil((std::min(p.x,p.x+d.x)-.0205)/pitch)));
            const int to=std::min(89,int(std::floor((std::max(p.x,p.x+d.x)+.0205)/pitch)));
            for(int j=from;j<=to;++j)
            {
                const double foot=.0028+lift(j*pitch)*(.1375-.0028)/.13738;
                spindle<6>(p,d,{j*pitch,.000228,.5*(.13976+foot)},{0.,0.,1.},
                           .5*(.13976-foot),.000453+.000016*std::cos((j+90)*3.11));
            }
            // Split each shoulder into short spans. A single height taken
            // at y=0 misses the 8.43 mm rise on a ball travelling along it.
            const double side=sign(p.x);
            const double u0=side*p.x,u1=side*(p.x+d.x);
            const double begin=std::min(u0,u1)-Radius-.0005,finish=std::max(u0,u1)+Radius+.0005;
            const auto span=[&](double a,double b)
            {
                if(b<begin || a>finish)return;
                const double ha=lift(a),hb=lift(b);
                for(int i=0;i<15 && a<.8875;++i)
                {
                    const double z=.00473+i*.00947;
                    const double slope=(.1375-z)/.13738;
                    const double za=z+ha*slope,zb=z+hb*slope;
                    if(std::max(za,zb)<lo-.0205 || std::min(za,zb)>hi+.0205)continue;
                    const double end=std::min(.8875,b);
                    const V axis{end-a,0.,side*(zb-za)};
                    const double length=std::sqrt(axis.sq());
                    spindle<6>(p,d,{side*(a+end)*.5,-.000223,(za+zb)*.5},axis*(1./length),length*.5,.000464);
                }
                if(lo>.033)return;
                const V delta{b-a,0.,side*(hb-ha)*(.1375-.00214)/.13738};
                const double length=std::sqrt(delta.sq());
                const V t=delta*(1./length),up{-t.z,0.,t.x};
                const V mid{side*(a+b)*.5,0.,.00214+.5*(ha+hb)*(.1375-.00214)/.13738};
                const auto apply=[&](V v){return V{v.dot(t),v.y,v.dot(up)};};
                const auto restore=[&](V v){return t*v.x+V{0.,v.y,0.}+up*v.z;};
                const double prior=time;
                box(apply(p-mid),apply(d),{},{length*.5,.00106,.00202*t.x},HitKind::NetCloth);
                if(time<prior){point=mid+restore(point);n=restore(n);}
            };
            span(0.,.685);
            span(.712,.789);
            span(.816,.89285);
            for(double a:{.685,.789})
                for(int j=0;j<12;++j)span(a+.00225*j,a+.00225*(j+1));
            if(time<previous)kind=HitKind::NetCloth;
        }
        void net(V p,V d)
        {
            if(std::abs(p.y)>Radius+.043+std::abs(d.y) ||
               p.z>Net+Radius+std::abs(d.z) || p.z<-.157-std::abs(d.z))return;
            // Keep just the first approaching contact on the full assembly.
            const double previous=time;
            // Sweep each of the folded headband's eight facet strips all
            // the way to the stationary bindings. A zero-depth oriented
            // rectangle also covers both finite ends and shared ridges.
            constexpr double reach=.89285;
            const auto fold=[&](V a,V b)
            {
                const double span=std::sqrt((b-a).sq());
                for(double side:{-1.,1.})
                {
                    const V mid{0.,side*(a.y+b.y)*.5,(a.z+b.z)*.5};
                    const V t{0.,side*(b.y-a.y)/span,(b.z-a.z)/span},f{0.,-t.z,t.y};
                    const auto apply=[&](V q){return V{q.x,t.dot(q),f.dot(q)};};
                    const auto restore=[&](V q){return V{q.x,0.,0.}+t*q.y+f*q.z;};
                    const double prior=time;
                    box(apply(p-mid),apply(d),{},{reach,.5*span,0.},HitKind::Tape);
                    if(time<prior){point=mid+restore(point);n=restore(n);}
                }
            };
            if(p.z+std::abs(d.z)>.14964 && std::abs(p.y)<=Radius+TapeHalf+std::abs(d.y) &&
               std::abs(p.x)<=reach+Radius+std::abs(d.x))
            {
                constexpr V profile[]={{0.,0.,Net},{0.,.00047,.15241},{0.,.000824,.15212},
                                       {0.,.00109,.15164},{0.,TapeHalf,.14964}};
                for(int i=0;i<4;++i)fold(profile[i],profile[i+1]);
            }
            if(std::abs(p.y)<=.02132+std::abs(d.y))
            {
                // The unconstrained middle panel deforms as one web. The
                // two rigid outboard strips ride on the clamp assemblies.
                constexpr double start=.659,warp=69.*.009885;
                box(p,d,{0.,0.,.07482},{start,TapeHalf,.07482},HitKind::NetCloth);
                if(std::abs(p.x)+std::abs(d.x)>start)
                {
                    // Narrow each face into a vertical warp. A square exposed
                    // box end would kick low balls back sideways at this join.
                    if(std::abs(p.x)-std::abs(d.x)<warp+Radius && p.z-std::abs(d.z)<.1575)
                    {
                        const double side=sign(p.x);
                        const auto skin=[&](double a,double b,double ya,double yb)
                        {
                            const V axis{side*(b-a),yb-ya,0.};
                            const double span=std::sqrt(axis.sq());
                            const V u=axis*(1./span),v{-u.y,u.x,0.};
                            const V mid{side*(a+b)*.5,(ya+yb)*.5,.06875};
                            const auto apply=[&](V q){return V{u.dot(q),v.dot(q),q.z};};
                            const auto restore=[&](V q){return u*q.x+v*q.y+V{0.,0.,q.z};};
                            const double prior=time;
                            box(apply(p-mid),apply(d),{},{span*.5,0.,.06875},HitKind::NetCloth);
                            if(time<prior){point=mid+restore(point);n=restore(n);}
                        };
                        const double y=sign(p.y)*TapeHalf;
                        skin(start,warp,y,.000228);
                    }
                    strands(p,d);
                    if(std::abs(p.z-.145)<.028+std::abs(d.z))
                    {
                        // Fold the underside of the tape down to the warp.
                        // Its two pentagonal seams protrude on both sides.
                        fold({0.,TapeHalf,.1383},{0.,.00111,.13778});
                        fold({0.,.00111,.13778},{0.,.00078,.1375});
                        box(p,d,{0.,0.,.14397},{reach,TapeHalf,.00567},HitKind::Tape);
                        box(p,d,{0.,0.,.1375},{reach,.00078,0.},HitKind::Tape);
                        for(double side:{-1.,1.})
                        {
                            spindle<5>(p,d,{0.,side*.001152,.13934},{1.,0.,0.},reach,.000167);
                            spindle<5>(p,d,{0.,side*.001152,.14892},{1.,0.,0.},reach,.000111);
                        }
                    }
                }
            }
            if(time<previous && point.z>=Net-.015-1.e-10)kind=HitKind::Tape;
            if(std::abs(p.x)+std::abs(d.x)<.656)return;
            // The post, rail and table clamp are all part of the net assembly
            // (ITTF 2.2.1). A clip on the 8.465 mm jaw is not a desk bounce.
            const double s=sign(p.x);
            const V up{0.,0.,1.},across{0.,1.,0.};
            if(std::abs(p.x-s*PostCentre)<.035+std::abs(d.x))
            {
                spindle<34>(p,d,{s*PostCentre,0.,.06957},up,.07857,.01096,-.00008);
                for(double h:{.0007,.14237})
                    spindle<32>(p,d,{s*PostCentre,0.,h},up,.004625,.01099);
                spindle<32>(p,d,{s*PostCentre,0.,.1484},up,.000805,.01095);
                spindle<32>(p,d,{s*PostCentre,0.,.15086},up,.00164,.0108,-.0007);
                for(double z:{.023,.122})
                    spindle(p,d,{s*PostCentre,0.,z},across,.0118,.00318);
                // The upper return cord passes around one side of the cap.
                const V a{s*.8998,-.0105,.15},b{s*.9116,-.0096,.14871};
                spindle(p,d,(a+b)*.5,unit(b-a),std::sqrt((b-a).sq())*.5,.00061);
            }
            // Alternate link planes. The ball spans several links, so only
            // the crowns, shoulders and two free ends can touch it.
            if(std::abs(p.x-s*.9178)<.0225+std::abs(d.x) &&
               std::abs(p.y)<.0225+std::abs(d.y) &&
               std::abs(p.z-.10656)<.053+std::abs(d.z))
            {
                // The thin cord turns around the outside of the hook.
                const V a{s*.9116,-.0096,.14871},b{s*.9178,0.,.14};
                spindle(p,d,(a+b)*.5,unit(b-a),std::sqrt((b-a).sq())*.5,.00061);
                spindle(p,d,{s*.9178,0.,.1383},up,.0017,.000591);
                const double lo=std::min(p.z,p.z+d.z),hi=std::max(p.z,p.z+d.z);
                for(int i=0;i<12;++i)
                {
                    const double z=.13384-i*.00496;
                    if((i>1 && lo>z+.00496) || (i<10 && hi<z-.00496))continue;
                    const V along=(i&1)?V{1.,0.,0.}:across;
                    box(p,d,{s*.9178,0.,z},along*.00188,HitKind::Post,.000458);
                    for(double side:{-1.,1.})
                    {
                        if((side>0.?hi-z:z-lo)<.00215)continue;
                        box(p,d,{s*.9178,0.,z+side*.001519},along*.001694,HitKind::Post,.000458);
                        if((side>0. && i<2 && hi>z+.008) || (side<0. && i>9 && lo<z-.008))
                            box(p,d,{s*.9178,0.,z+side*.002736},along*.001172,HitKind::Post,.000458);
                    }
                }
            }
            for(double z:{.0775,.14})
                spindle<14>(p,d,{s*.91585,0.,z},{s,0.,0.},.00195,.00303);
            // Use the bevel radii, keeping the original outer dimensions.
            const auto plate=[&](V c,V half,double r)
            {
                const V a=p-c;
                if(std::abs(a.x)>half.x+Radius+std::abs(d.x) ||
                   std::abs(a.y)>half.y+Radius+std::abs(d.y) ||
                   std::abs(a.z)>half.z+Radius+std::abs(d.z))return;
                surface(p,d,HitKind::Post,[&](V here){return c+roundedBlock(here-c,half,r,2);});
            };
            plate({s*.7506,0.,.00539},{.0397,.02115,.003075},.0013);
            box(p,d,{s*.842,0.,-.0102},{.07551,.01221,.00463},HitKind::Post,.00329);
            box(p,d,{s*.845,0.,-.00157},{.07393,.01252,.00078},HitKind::Post,.00087);
            const V jaw{s*.7756,0.,-.0484};
            if(std::abs(p.x-jaw.x)<.033+std::abs(d.x) && std::abs(p.z-jaw.z)<.072+std::abs(d.z))
                surface(p,d,HitKind::Post,[&](V here)
                {
                    return jaw+roundedBlock(here-jaw,{.012635,.0214,.0512},.0047,3);
                });
            if(p.z<.001+std::abs(d.z) && std::abs(p.x-s*.7756)<.025+std::abs(d.x))
                for(double z:{-.02366,-.081})spindle(p,d,{s*.7756,0.,z},across,.02269,.00453);
            if(p.z<-.002+std::abs(d.z))
            {
                box(p,d,{s*.848,0.,-.01897},{.06357,.01036,.000395},HitKind::Post,.00064);
                plate({s*.7351,0.,-.09654},{.05205,.02225,.00555},.00243);
                if(std::abs(p.x-s*.7042)<.035+std::abs(d.x))
                {
                    spindle<23>(p,d,{s*.7042,0.,-.0834},up,.0455,.00507);
                    spindle(p,d,{s*.7042,0.,-.0644},up,.0258,.00591);
                    spindle<6>(p,d,{s*.7042,0.,-.1054},up,.0045,.0111);
                    spindle<14>(p,d,{s*.7042,0.,-.1269},across,.0291,.00485);
                    for(double side:{-1.,1.})
                        spindle<17>(p,d,{s*.7042,side*.0331,-.1269},across*side,.0045,.0081,-.0002);
                }
                if(std::abs(p.x-s*.862)<.035+std::abs(d.x))
                {
                    spindle(p,d,{s*.862,0.,-.022},up,.0043,.0088);
                    // The height wheel has a flat 30-sided hub and nineteen
                    // separate vertical ribs. A single larger cylinder fills
                    // their valleys and misses the outer knuckle of each rib.
                    const V knob{s*.862,0.,-.04243};
                    spindle<30>(p,d,knob,up,.00341,.01327);
                    if(std::abs(p.y)<.034+std::abs(d.y) && std::abs(p.z-knob.z)<.02304+std::abs(d.z))
                    {
                        V r{.01309,0.,0.};
                        for(int i=0;i<19;++i)
                        {
                            spindle<7>(p,d,knob+r,up,.00303,.000822);
                            constexpr double c=.945817241700635,sn=.324699469204683;
                            r={c*r.x-sn*r.y,sn*r.x+c*r.y,0.};
                        }
                    }
                }
            }
        }
    };

    struct Ball
    {
        V p,v,w;
        V accel() const{return Air::force(v,w);}
        void fly(double dt)
        {
            // Midpoint integration for drag, lift and spin decay in SI units.
            const V vm=v+accel()*(.5*dt);
            const V wm=w*(1.-.125*dt);
            p=p+vm*dt;v=v+Air::force(vm,wm)*dt;
            w=w-wm*(.25*dt);
        }
        bool supported()const
        {
            return p.z>=Radius-.000001 && p.z<=Radius+.000001 && std::abs(v.z)<.00003 &&
                   std::abs(p.x)<=Width && std::abs(p.y)<=Length;
        }
        void roll(double dt)
        {
            // Resolve slip with a bounded support impulse, then dissipate
            // rolling resistance. Keep the net in the swept contact path.
            const V arm{0.,0.,-Radius};
            const V slip=v+w.cross(arm);
            const V dv=slip*(-std::min(.4,.25*Gravity*dt/std::max(1.e-9,std::sqrt(slip.sq()))));
            const V before=v;
            v=v+dv;v.z=0.;
            w=w+arm.cross(dv)*(1.5/(Radius*Radius));
            const double k=std::max(0.,1.-dt*.33/std::max(.00001,std::sqrt(v.sq())));
            v=v*k;
            w={w.x*k,w.y*k,w.z*std::max(0.,1.-dt*2.)};
            if(v.sq()<1.e-8&&w.sq()<.00001){v={};w={};}
            p=p+(before+v)*(.5*dt);p.z=Radius;
        }
        static double rebound(double speed)
        {
            // 0.300 m clear drop -> 0.230 m clear rebound, with air drag.
            // Outside the standard drop, normal losses grow with impact speed.
            return bound(.911994-.0144*(speed-2.370734),.55,.923)*ease(speed/.24);
        }
        bool impact(V n,double e,double mu,Trace trace={},HitKind kind=HitKind::Frame,
                    V moving={},double grip=.4,double normalSpin=1.,double off=0.)
        {
            const V rel=v-moving;
            const double vn=rel.dot(n);
            if(vn>=0.)return false;
            const V arm=n*(-Radius);
            const V contact=rel-n*vn+w.cross(arm);
            const double slip=std::sqrt(contact.sq());
            const double impulse=-vn*(1.+e);
            const V dv=contact*(-std::min(grip,mu*impulse/std::max(1.e-12,slip)));
            trace.hit(kind,p+arm,-vn,slip,off,v.y);
            v=v+n*impulse+dv;
            w=w+arm.cross(dv)*(1.5/(Radius*Radius))-n*(w.dot(n)*(1.-normalSpin));
            return true;
        }
        bool deck(V n,Trace trace={},HitKind kind=HitKind::Table)
        {
            const double vn=-v.dot(n);
            if(vn<=0.)return false;
            const V planar=v+n*vn;
            const V tangent=planar+w.cross(n*(-Radius));
            const double relative=planar.dot(tangent)/std::max(.20,std::sqrt(planar.sq()));
            // A thin spherical shell reaches rolling at 2/5 of the slip.
            // Earlier cutoff is Coulomb sliding. Axial spin does not kick
            // a flat ideal table sideways but does still curve free flight.
            const double mu=bound(.2526+.00396*relative,.17,.328);
            return impact(n,rebound(vn),mu,trace,kind,{},.4,.985);
        }
        bool table(V old,double dt=Interval)
        {
            Sweep sweep;
            sweep.desk(old,p-old);
            if(sweep.time>1. || sweep.kind==HitKind::Frame || sweep.n.dot(v)>=0.)return false;
            // The preview may take a larger step. Reconstruct the state
            // at first touch, then advance the unspent fraction after it.
            const double after=std::max(0.,dt*(1.-sweep.time));
            if(after>0.)fly(-after);
            p=sweep.point+sweep.n*Radius;
            const bool hit=deck(sweep.n,{},sweep.kind);
            if(after>0.)fly(after);
            return hit;
        }
        static double bladeE(double speed){return bound(.878-.020*speed,.44,.86);}
        static double bladeGrip(double slip){return .4*(1.+bound(.819-.010*slip,.25,.819));}
        bool strike(V n,V moving,double off=0.,Trace trace={})
        {
            const V rel=v-moving;
            const double closing=-rel.dot(n);
            if(closing<=0.)return false;
            const double speed=std::sqrt((rel+n*closing+w.cross(n*(-Radius))).sq());
            const double outer=ease((off-.038)/.040);
            return impact(n,bladeE(closing)*(1.-.177*outer),.87-.249*outer,
                          trace,HitKind::Blade,moving,bladeGrip(speed)*(1.-.129*outer),.805,off);
        }
        bool obstacle(V nearPoint,double skin=0.,double restitution=.55,Trace trace={},HitKind kind=HitKind::Frame)
        {
            const V delta=p-nearPoint;
            const double r=Radius+skin;
            if(delta.sq()>=r*r)return false;
            const V n=unit(delta,unit(v*(-1.)));
            p=nearPoint+n*(r+.000002);
            impact(n,restitution,.19,trace,kind);
            return true;
        }
        bool box(V centre,V half,Trace trace={})
        {
            const V t=p-centre;
            return obstacle(centre+V{bound(t.x,-half.x,half.x),bound(t.y,-half.y,half.y),bound(t.z,-half.z,half.z)},0.,.55,trace);
        }
        bool bar(V from,V to,double skin,Trace trace={})
        {
            const V span=to-from;
            return obstacle(from+span*bound((p-from).dot(span)/std::max(1.e-8,span.sq())),skin,.55,trace);
        }
        // Padded nests and terminal sit outside the white lines. A wide shot
        // can reach them before it falls below the edge. Never count them as a bounce.
        bool fixtures(Trace trace={})
        {
            using F=Sideline;
            const auto solid=[&](const QClear::OBB& q){return box(q.c,q.half,trace);};
            if(p.x>.720 && p.x<1.052 && p.y>.65 && p.y<1.17)
            {
                // Resolve the deepest overlapping face. The underlying
                // rail must not mask its narrower, higher rubber cap.
                double depth=0.,skin=0.,elasticity=0.,factor=1.;
                V point{};
                const auto test=[&](V c,double r,double e,double gain)
                {
                    const double overlap=Radius+r-std::sqrt((p-c).sq());
                    if(overlap>depth)
                    {
                        point=c;skin=r;elasticity=e;factor=gain;depth=overlap;
                    }
                };
                for(const auto& pad:F::nest)
                    test(pad.core(p),pad.bevel,pad.rebound,pad.transfer);
                for(int i=0;i<3;++i)
                {
                    const V c=F::spare(i);
                    test(c,Radius,.36,.75);
                    if(std::abs(p.x-c.x)<.043 && std::abs(p.y-c.y)<.043 && std::abs(p.z-.051)<.026)
                        test(F::seatPoint(p,c),0.,.41,.56);
                }
                if(depth>0.)return obstacle(point,skin,elasticity,trace.damped(factor));
            }
            if(p.x<-.72 && p.y>.99 && p.y<1.31)
            {
                if(solid(F::rail) || solid(F::pivot))return true;
                const V d=F::tilt(p-F::origin)-F::casing.c,h=F::casing.half;
                const V q{bound(d.x,-h.x,h.x),bound(d.y,-h.y,h.y),bound(d.z,-h.z,h.z)};
                return obstacle(F::origin+F::untilt(F::casing.c+q),0.,.55,trace);
            }
            return false;
        }
        void supportFrame(double sd,Trace trace)
        {
            // Resolve adjacent pieces together to avoid firing two sounds
            // for the same strike.
            double depth=0.,elasticity=0.,skin=0.;
            V point{};
            const auto shape=[&](V c,double e,double radius=0.)
            {
                const double d2=(p-c).sq(),r=Radius+radius;
                if(depth>=r || d2>=(r-depth)*(r-depth)-1.e-15)return;
                point=c;depth=r-std::sqrt(d2);skin=radius;elasticity=e;
            };
            const auto commit=[&]()
            {
                if(depth>0.)obstacle(point,skin,elasticity,trace);
                depth=0.;
            };
            const double y=sd*.944;
            TableSupports::visit(p,{},sd,[&](const auto& nearest,double e){shape(nearest(p),e);});
            commit();
            box({0.,y,-.592},{.5375,.031,.0335},trace);
            if(std::abs(p.y-y)>.09 || std::abs(std::abs(p.x)-.558)>.12)return;
            const double side=sign(p.x);
            const V origin{side*.558,y,-.403};
            const V vertical{-side*.08367784333231548,0.,.9964928592495044};
            const double z=(p-origin).dot(vertical);
            if(z>.234)
                shape(pinPoint(p,origin+vertical*.268+V{0.,sd*.05592,0.},{0.,1.,0.},.00152,.01165),.53);
            if(p.z<-.663)
            {
                const V foot{side*.5829,y,-Height};
                const V direction{p.x-foot.x,p.y-foot.y,0.};
                // Ball centres at or above the floor touch the sloped rim,
                // never a full-height cylinder out to the widest flange.
                if(p.z+Height<.043)
                {
                    const double rho=std::sqrt(direction.sq());
                    const V outward=rho>1.e-9?direction*(1./rho):V{1.,0.,0.};
                    constexpr double rim[][2]={{.06676,.00975},{.0645,.01148},{.05281,.01482},
                        {.04623,.01482},{.0286,.0187},{.0205,.0201},{.0155,.0224},{.0141,.0285}};
                    for(int i=1;i<8;++i)
                    {
                        const double start=rim[i-1][0],h0=rim[i-1][1],dx=rim[i][0]-start,dz=rim[i][1]-h0;
                        const double t=bound(((rho-start)*dx+(p.z+Height-h0)*dz)/(dx*dx+dz*dz));
                        const V c=foot+outward*(start+dx*t)+V{0.,0.,h0+dz*t};
                        shape(c,.36);
                    }
                }
                shape(pinPoint(p,foot+V{0.,0.,.036},{0.,0.,1.},.018,.0137),.55);
            }
            commit();
        }
        // Only a spent ball reaches the south opening. Sweep the true
        // 40 mm ball past the two jambs, soffit and back of the wall.
        // CAD coordinates here are world metres, Z above the gym finish.
        void gymExit(Trace trace,double dt,double fitnessOffset)
        {
            Ball earlier=*this;
            earlier.fly(-dt);
            V start=earlier.p;
            const double slide=std::isfinite(fitnessOffset)?bound(fitnessOffset,0.,1.181):0.;
            // One sampled sliding panel may close over a slow ball between
            // ticks. Correct only overlap without adding velocity or sound.
            const V last=world(start);
            if(last.y>7.043 && last.y<7.157 && last.z< -4.566 && last.x>22.179 && last.x<23.501)
            {
                const double edge=22.179+slide;
                const double dx=std::max(0.,edge-last.x);
                const double dy=std::max(0.,std::abs(last.y-7.10)-.037);
                if(dx*dx+dy*dy<Radius*Radius)
                {
                    V shift{};
                    if(slide>.04001 && last.x<edge+.03 && dy==0.)shift.y=edge-Radius-.000002-last.x;
                    else shift.x=last.y-(last.y<7.10?7.042998:7.157002);
                    start=start+shift;p=p+shift;
                }
            }
            for(int j=0;j<4 && dt>1.e-11;++j)
            {
                Sweep contact;
                const V travel=p-start;
                const auto boxW=[&](double x,double y,double z,double X,double Y,double Z,HitKind k=HitKind::Wall)
                {
                    contact.box(start,travel,local({(x+X)*.5,(y+Y)*.5,(z+Z)*.5-7.03}),
                                {(Y-y)*.5,(X-x)*.5,(Z-z)*.5},k);
                };
                // The narrow casing returns on BOTH sides of a 180 mm wall.
                // Its 1.391 m clear width is less than the rough opening.
                boxW(20.91,2.855,-.12,21.814,3.090,3.30);
                boxW(23.206,2.855,-.12,28.59,3.090,3.30);
                for(double x:{21.7655,23.2055})boxW(x,2.8435,-.01,x+.049,3.1565,2.456);
                boxW(21.766,2.844,2.450,23.254,3.156,2.622);
                boxW(21.755,2.863,2.622,23.265,3.09,3.30);
                if(std::min(start.x,p.x)<-2.51)
                {
                    // Gym walls, overhead, and principal exercise-equipment
                    // envelopes. Keep clear air between rack and treadmill.
                    boxW(20.85,3.09,-.12,21.09,7.01,3.30);
                    boxW(28.365,3.09,-.12,28.59,7.01,3.30);
                    boxW(21.09,3.09,3.25,28.41,7.01,3.45);
                    boxW(21.172,4.,0.,21.658,5.32,.839,HitKind::Frame);
                    boxW(21.09,3.935,.992,21.229,5.279,1.863,HitKind::Frame);
                    boxW(23.646,3.822,0.,24.548,5.929,.357,HitKind::Frame);
                    for(double x:{23.648,24.44})boxW(x,4.02,.30,x+.106,4.906,1.137,HitKind::Frame);
                    boxW(23.725,4.09,.994,24.469,4.347,1.446,HitKind::Frame);
                    boxW(25.078,4.165,0.,25.714,5.519,.585,HitKind::Frame);
                    boxW(25.123,4.229,.47,25.669,4.735,1.218,HitKind::Frame);
                    boxW(25.299,4.871,.44,25.493,5.295,.991,HitKind::Frame);
                    boxW(24.162,6.512,0.,26.165,6.965,.489,HitKind::Frame);
                    boxW(26.618,3.588,0.,27.738,3.784,.163,HitKind::Frame);
                    // Closed by default. A measured partial slide can
                    // expose the real gym exit and the gallery behind it.
                    boxW(19.4,7.01,-.12,22.179,7.19,3.30);
                    boxW(23.5005,7.01,-.12,35.09,7.19,3.30);
                    boxW(22.13,7.01,2.464,23.55,7.19,3.30);
                    boxW(22.179+slide,7.063,0.,23.5005+slide,7.137,2.464);
                    if(slide>0. || std::min(start.x,p.x)< -6.5)
                    {
                        boxW(19.38,7.01,-.12,19.50,9.29,3.30);
                        boxW(34.91,7.01,-.12,35.09,9.29,3.30);
                        boxW(19.49,9.11,-.12,34.92,9.29,3.30);
                        boxW(19.49,7.19,3.25,34.92,9.11,3.45);
                    }
                }
                if(contact.time>1.)return;
                dt*=1.-contact.time;
                const V prior=w;
                fly(-dt);
                trace.turn((prior+w)*(-.5),dt);
                Trace at=trace;at.t-=dt;
                p=contact.point+contact.n*Radius;
                impact(contact.n,.47,.19,at,contact.kind);
                p=p+contact.n*.000002;start=p;
                const V spin=w;
                fly(dt);
                trace.turn((spin+w)*.5,dt);
            }
        }
        void settle(Trace trace={},double dt=Interval,double fitnessOffset=0.,bool mobile=false)
        {
            // The tabletop and the complete net are already swept each step.
            fixtures(trace);
            if(p.z<-.005 && std::abs(p.y)<1.41 && std::abs(p.x)<.776)
            {
                supportFrame(-1.,trace);supportFrame(1.,trace);
            }
            if(p.y< -1.671)
            {
                if(!mobile)box({0.,-2.47,-.619},{1.361,.117,.043},trace);
                box({1.388,-1.882,.513},{.2965,.037,.113},trace);
                bar({1.388,-1.882,-.739},{1.388,-1.882,.446},.0211,trace);
            }
            const bool portal=p.x< -2.20 && (p.x< -2.405 || (p.y> -3.10 && p.y< -1.38));
            if(portal)gymExit(trace,dt,fitnessOffset);
            if(p.z<=-Height+Radius)
            {
                p.z=-Height+Radius;
                impact({0.,0.,1.},v.z<-.35?.55:0.,.32,trace,HitKind::Floor,{},.4,.94);
                if(std::abs(v.z)<.018)
                {
                    v.z=0.;
                    const double q=std::sqrt(v.sq());
                    const double roll=std::max(0.,1.-dt*.52/std::max(1.e-7,q));
                    v=v*roll;
                    w={w.x*roll,w.y*roll,w.z*std::max(0.,1.-dt*5.)};
                    if(v.sq()<1.e-7 && w.sq()<.003){v={};w={};}
                }
            }
            if(portal)return;
            if(std::abs(p.x)>2.275)
            {
                const double nx=sign(p.x);p.x=2.275*nx;impact({-nx,0.,0.},.47,.19,trace,HitKind::Wall);
            }
            if(std::abs(p.y)>3.59)
            {
                const double ny=sign(p.y);p.y=3.59*ny;impact({0.,-ny,0.},.47,.19,trace,HitKind::Wall);
            }
        }
    };
    struct Exchange
    {
        Ball ball;
        int hitter=Home,contacts=0,winner=0,end=Live;
        bool service=false,crossed=false,kiss=false;
        double age=0.,height=0.;
        V first{},landing{};
        double fitnessOffset=0.; // Measured PocketFitness travel in metres.
        bool offered()const{return contacts>=(service?2:1);}
        void start(Ball b,int side,bool serve)
        {
            const double slide=fitnessOffset;
            *this=Exchange();ball=b;hitter=side;service=serve;fitnessOffset=slide;
        }
        void lose(int side,int why){winner=-side;end=why;}
        void crossing(V old)
        {
            if(crossed || end!=Live || old.y*hitter<0. || ball.p.y*hitter>=0.)return;
            const double u=old.y/(old.y-ball.p.y);
            height=mix(old,ball.p,u).z;
            if(service && !contacts){lose(hitter,Illegal);return;}
            crossed=true;
        }
        void bounce()
        {
            if(end!=Live)return;
            if(offered()){lose(-hitter,Double);return;}
            if(service && !contacts)
            {
                if(crossed || ball.p.y*hitter<=0.){lose(hitter,Illegal);return;}
                first=ball.p;
            }
            else
            {
                if(!crossed || ball.p.y*hitter>=0.){lose(hitter,HomeHalf);return;}
                landing=ball.p;
            }
            ++contacts;
            if(service && kiss && offered()){winner=0;end=Let;}
        }
        void segment(double dt,Trace trace,bool mobile=false)
        {
            const bool wasLive=end==Live;
            double left=dt;
            age+=dt;
            for(int count=0;left>1.e-11 && count<5;++count)
            {
                const V old=ball.p,before=ball.w;
                const bool support=ball.supported();
                Ball next=ball;
                if(support)next.roll(left);else next.fly(left);
                const V d=next.p-old;
                Sweep s;
                if(!support)s.desk(old,d);
                s.net(old,d);
                double accessory=s.sideline(old,d);
                if(old.z<-.005+std::abs(d.z))
                    if(const double elastic=s.support(old,d);elastic>0.)accessory=elastic;
                if(s.time>1.)
                {
                    ball=next;trace.turn((before+ball.w)*.5,left);trace.t+=left;left=0.;
                    crossing(old);break;
                }
                const double part=s.time*left;
                if(support)ball.roll(part);else ball.fly(part);
                trace.turn((before+ball.w)*.5,part);
                trace.t+=part;left-=part;
                ball.p=s.point+s.n*Radius;
                crossing(old);
                if(s.kind==HitKind::Table || s.kind==HitKind::Edge)
                {
                    if(ball.deck(s.n,trace,s.kind))bounce();
                    if(s.n.z>.99999 && ball.v.z<.035 && ball.v.z>=0.)
                    {
                        // Static support replaces micro-bounces. Leave the
                        // unspent time to the next sweep, including the net.
                        ball.v.z=0.;ball.p.z=Radius;
                        continue;
                    }
                }
                else if(s.kind==HitKind::Frame)
                {
                    ball.impact(s.n,accessory>0.?accessory:.57,accessory>0.?.19:.24,trace.damped(s.transmission),s.kind);
                    if(end==Live)lose(offered()?-hitter:hitter,offered()?Unreturned:Wide);
                }
                else
                {
                    const bool post=s.kind==HitKind::Post;
                    const bool tape=s.kind==HitKind::Tape;
                    const double approach=-ball.v.dot(s.n);
                    const bool touched=ball.impact(s.n,post?.53:tape?.185:.105,
                        post?.195:tape?.186:.324,trace,s.kind,{},.4,post?.85:tape?.72:.48);
                    if(touched && tape)
                    {
                        // Flexing webbing absorbs part of the speed along
                        // its upper curve. Suppress this for a mere graze.
                        const V tangent{0.,-s.n.z,s.n.y};
                        const double loss=.38*ease(approach/3.);
                        ball.v=ball.v-tangent*(loss*ball.v.dot(tangent));
                    }
                    if(touched && end==Live)
                    {
                        if(service && !contacts){lose(hitter,Illegal);}
                        else
                        {
                            kiss=true;
                            if(ball.v.y*hitter>=-.02 && !crossed)lose(hitter,NetBall);
                        }
                    }
                }
                // Keep the next sweep on the separating side of the feature.
                ball.p=ball.p+s.n*.0000002;
            }
            trace.t+=left;
            if(!wasLive || end!=Live){ball.settle(trace,dt,fitnessOffset,mobile);return;}
            if(ball.fixtures(trace))
            {
                lose(offered()?-hitter:hitter,offered()?Unreturned:Wide);
                return;
            }
            const V p=ball.p;
            if(p.z<-.001 || std::abs(p.x)>1.39 || std::abs(p.y)>1.984 || age>1.75)
            {
                if(offered())lose(-hitter,Unreturned);
                else lose(hitter,Wide);
            }
        }
        void step(double dt=Interval,Trace trace={},bool mobile=false)
        {
            if(!(dt>0.) || !std::isfinite(dt))return;
            while(dt>1.e-11)
            {
                double span=std::min(dt,Interval);
                // Only a spent ball below the playing surface can glance off
                // a leg and reach a parallel face before the next 600 Hz tick.
                // Preserve live-ball integration, including net and edge calls.
                if(end!=Live && ball.p.z<-.02 && std::abs(ball.p.x)<.79 && std::abs(ball.p.y)<1.42)
                {
                    const double speed2=ball.v.sq();
                    if(speed2*span*span>.0035*.0035)
                        span=std::min(span,std::max(Interval*.125,.0035/std::sqrt(speed2)));
                }
                segment(span,trace,mobile);trace.t+=span;dt-=span;
            }
        }
    };
    struct Aimpoint
    {
        double lane=0.,power=.44; // lateral fraction [-1,1], pace [0,1]
    };
    inline Ball leave(V p,int side,Aimpoint pick,bool serve,double error=0.,bool guided=true)
    {
        // Requested exit state for the swing controller, never assigned to
        // the live ball. The actual impulse follows from face velocity.
        const double pace=bound(pick.power);
        const double aimX=pick.lane*(serve?.714:.784)+error;
        const double d=serve?.776+.37*pace:.695+.51*pace+.214*bound((pace-.885)/.115);
        const double distance=p.y*side+d;
        // Short placement is a softer, flatter stroke and can catch the tape.
        const double cut=ease((.167-pace)/.167);
        const double drive=ease((pace-.31)/.67);
        const double attack=bound((p.z-.065)/.115);
        const double swing=(guided?1.87:4.41)*drive*(.56+.44*attack);
        const double speed=serve?6.91+1.56*pace-2.03*cut:5.79+3.04*pace+swing;
        const V spin={side*(serve?-96.+156.*pace:-129.+369.*pace+drive*(guided?105.:250.)),
                       0.,side*pick.lane*(serve?87.:124.+drive*36.)};
        const double t=(std::exp(.145*distance)-1.)/(.145*speed);
        V v{(aimX-p.x)*speed/distance,-side*speed,serve?-1.86-.08*pace+.181*cut:(Radius-p.z)/t+Gravity*t*.53};
        // Account for drag, spin and slip on the first service bounce.
        for(int pass=0;pass<4;++pass)
        {
            Ball preview{p,v,spin};
            double time=0.;
            for(int i=0;i<204 && side*preview.p.y> -d;++i)
            {
                const V old=preview.p;
                const double dt=bound((side*old.y+d)/std::max(.42,-side*preview.v.y),0.,1./180.);
                preview.fly(dt);time+=dt;
                if(serve && old.y*side>0.)preview.table(old,dt);
                if(dt<.00001)break;
            }
            const double inv=1.035/std::max(.2,time);
            v.x+=(aimX-preview.p.x)*inv;
            if(!serve)v.z+=(Radius-preview.p.z)*inv;
        }
        if(!serve)v.z-=cut*.847;
        return {p,v,spin};
    }
    struct Gate
    {
        V p,v;
        double eta=0.;
        bool valid=false;
        V w{};
    };
    inline Gate predict(const Exchange& play)
    {
        Exchange preview=play;
        for(int i=0;i<825;++i)
        {
            preview.step();
            if(preview.end!=Live)break;
            const Ball& b=preview.ball;
            // Step in for a low descending serve. Higher bouncing drives
            // carry deeper before contact; do not invent a bounce or a lift.
            const double distance=1.506+.112*ease((b.p.z-.058)/.240);
            if(preview.offered() && -preview.hitter*b.p.y>=distance)
            {
                const bool reach=b.p.z>=.043 && b.p.z<.615 && std::abs(b.p.x)<1.079;
                return {b.p,b.v,preview.age,reach,b.w};
            }
        }
        return {};
    }
    struct Score
    {
        int us=0,them=0,first=Home,last=0;
        int service()const
        {
            const int n=us+them;
            return first*((n<20?((n/2)%2):(n%2))?-1:1);
        }
        bool complete()const{return std::max(us,them)>=11 && std::abs(us-them)>=2;}
        void award(int side)
        {
            if(!side || complete())return;
            last=side;
            if(side==Home)++us;else ++them;
        }
    };
}
