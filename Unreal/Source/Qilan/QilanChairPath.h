// Work chair linkage in centimetres. Also compiled by the standalone tests.
#pragma once
#include "QilanClearance.h"
#include <array>
#include <algorithm>
#include <cmath>
namespace QOffice
{
    using QClear::V;
    using QClear::OBB;
    constexpr double HalfTurn=3.14159265358979323846,Rad=HalfTurn/180.;
    constexpr double Trail=1.4,Radius=3.175,HalfTrack=1.4,Travel=39.,Yaw=182.4*Rad;
    constexpr V Home{2538.2,427.,365.};
    constexpr int Pull=990,Park=991,Sit=992;
    constexpr int Tyres=5;
    enum Reason { Clear=0, Far=1, Hands=2, Rider=3, Body=4, Goods=5, Load=6, Aisle=7,
                  Moving=8, Frame=9, Command=10 };
    enum Area { Cushion=0, Rear=1, Handle=2, Strut=3, Caster=4 };
    constexpr double Spoke[Tyres]={7.,79.,151.,223.,295.};
    constexpr double Fork[Tyres]={-49.,102.,-62.,-31.,28.};
    inline double clamp(double v,double lo,double hi){return std::max(lo,std::min(v,hi));}
    inline V unit(V v){return v*(1./std::sqrt(v.sq()));}
    inline V dir(double a){return {std::cos(a),std::sin(a),0.};}
    inline V side(double a){return {-std::sin(a),std::cos(a),0.};}
    inline V yaw(V p,double a){return dir(a)*p.x+side(a)*p.y+V{0.,0.,p.z};}
    inline V shift(double cm){return {0.,cm,0.};}
    inline V pivot(int j){return Home+side(Yaw+Rad*Spoke[j])*30.7;}
    inline OBB axes(V p,V h,double a)
    {
        return {p,h,{dir(a),side(a),{0.,0.,1.}}};
    }
    inline OBB world(OBB p)
    {
        p.c=Home+yaw(p.c,Yaw);
        for(auto& v:p.a)v=yaw(v,Yaw);
        return p;
    }
    inline OBB shifted(OBB p,double t){p.c.y+=t;return p;}
    inline OBB flat(V p,V h){return {p,h};}
    inline OBB bar(V a,V b,double r,double w)
    {
        const V x=unit(b-a);
        const V y=unit((std::abs(x.z)>.99?V{1,0,0}:V{0,0,1}).cross(x));
        return {(a+b)*.5,{.5*std::sqrt((b-a).sq()),r,w},{x,y,x.cross(y)}};
    }
    inline double ray(const OBB& p,V eye,V forward,double pad=0.)
    {
        const V rel=eye-p.c;
        const double h[3]={p.half.x+pad,p.half.y+pad,p.half.z+pad};
        double t0=0.,t1=1e6;
        for(int j=0;j<3;++j)
        {
            const double d=forward.dot(p.a[j]),u=rel.dot(p.a[j]);
            if(std::abs(d)<1.e-8){if(std::abs(u)>h[j])return 1.e6;continue;}
            const double a=(-h[j]-u)/d,b=(h[j]-u)/d;
            t0=std::max(t0,std::min(a,b));t1=std::min(t1,std::max(a,b));
            if(t0>t1)return 1.e6;
        }
        return t0;
    }
    struct Twin
    {
        double angle=0.,spin[2]={};
        V hub(int sign)const{return side(angle)*Trail+dir(angle)*(HalfTrack*sign)+V{0.,0.,Radius};}
        void advance(double ds,int j)
        {
            // The swivel is 14 mm ahead of its axle. Lateral no-slip gives
            // d(theta)/ds = sin(theta)/trail. Integrate the two wheel paths
            // separately, including the offset on each side of the axle.
            if(std::abs(ds)<1.e-12)return;
            const double x=std::cos(.5*angle),y=std::sin(.5*angle)*std::exp(ds/Trail);
            const double d=ds-Trail*std::log(x*x+y*y);
            // One fifth degree of play prevents numerical lock when reversing
            // from a perfectly straight run. Never re-seed or reset the roll.
            const double toe=.0033+.00019*j;
            const double target=std::copysign(clamp(2.*std::atan2(std::abs(y),x),toe,HalfTurn-toe),angle);
            const double delta=target-angle;
            spin[0]-=(d-HalfTrack*delta)/Radius;
            spin[1]-=(d+HalfTrack*delta)/Radius;
            angle=target;
        }
    };
    struct TravelState
    {
        double pos=0.,goal=0.,speed=0.,elapsed=0.;
        Twin forks[Tyres];
        V hit{};
        bool captured=false,dragged=false;
        double grab=0.;
        int reason=Clear;
        TravelState()
        {
            for(int i=0;i<Tyres;++i)forks[i].angle=std::remainder(Yaw+Rad*(Spoke[i]+Fork[i]),2.*HalfTurn);
        }
        bool rolling()const{return std::abs(goal-pos)>1.e-5;}
        void stop(int why)
        {
            goal=pos;speed=0.;reason=why;captured=dragged=false;
        }
        void seek(double target)
        {
            goal=clamp(target,0.,Travel);
            if((goal-pos)*speed<=0.)speed=0.;
            if(!rolling())goal=pos;
            reason=Clear;
        }
        void hold(V surface)
        {
            stop(Clear);captured=true;
            hit=surface;grab=pos;elapsed=0.;
        }
        bool follow(V eye,V forward)
        {
            if(!captured)return false;
            // Closest points between the actual pointer ray and the horizontal
            // rail through the clicked point. Works from the side or behind.
            const V d=hit-eye;
            const double norm=forward.x*forward.x+forward.z*forward.z;
            if(norm<.018)return false;
            const double t=(d.x*forward.x+d.z*forward.z)/norm;
            if(t<8.||t>275.)return false;
            const double y=eye.y+t*forward.y-hit.y;
            if(!dragged && std::abs(y)<1.12)return false;
            dragged=true;seek(grab+y);
            return true;
        }
        void release(bool cancel)
        {
            if(!captured)return;
            captured=false;
            if(cancel)stop(Clear);
            else if(!dragged && elapsed<.66)seek(pos<Travel*.5?Travel:0.);
            dragged=false;
        }
        // Fractions are computed against a continuous sweep of the whole
        // queued step. Never advance a caster through the blocked remainder.
        void advance(double ds)
        {
            for(int i=0;i<Tyres;++i)forks[i].advance(ds,i);
            pos+=ds;
        }
        template<class Guard> bool tick(double frame,Guard test)
        {
            if(captured)elapsed+=std::max(0.,frame);
            if(!rolling())return false;
            const double initial=pos;
            double room=clamp(frame,0.,.45);
            while(room>1.e-8 && rolling())
            {
                const double dt=std::min(room,1./90.);
                room-=dt;
                const double delta=goal-pos;
                const double wish=std::min(46.,std::sqrt(310.*std::abs(delta)));
                const double next=std::min(std::abs(speed)+150.*dt,wish);
                const double ds=std::copysign(std::min(std::abs(delta),next*dt),delta);
                speed=std::copysign(next,delta);
                double permitted=1.;
                const int why=test(pos,ds,permitted);
                advance(ds*clamp(permitted,0.,1.));
                if(why!=Clear){stop(why);break;}
                if(!rolling()){pos=goal;speed=0.;}
            }
            return initial!=pos;
        }
    };
    struct Panel
    {
        OBB box;
        Area area;
    };
    struct Rig
    {
        static constexpr int Max=112;
        std::array<Panel,Max> cell{};
        int count=0,firstFork=0;
        OBB grip[3]{};
        void push(OBB b,Area region=Strut){cell[count++]={world(b),region};}
        Rig()
        {
            // Per-cell tangents from the actual upper weave. Each row has
            // centre height and both slopes. Mirror on X about the gas lift.
            struct Plane {double z,a,b;};
            constexpr double xs[]={6.1,14.8,19.8,23.75};
            constexpr double ys[]={-18.16,-12,-3.1,7,14,18.8,21.48};
            constexpr Plane fit[][4]={
                {{49.9696,-0,-0.137753},{50.5839,0.13652,-0.160408},{52.0088,0.306054,-0.21556},{53.6384,0.413186,-0.236825}},
                {{49.1805,0,-0.076205},{49.7047,0.115573,-0.082007},{50.8957,0.255543,-0.09784},{52.3216,0.387176,-0.11454}},
                {{48.8355,-0,0.001433},{49.3252,0.107427,-0.000175},{50.4286,0.23528,-0.00425},{51.7451,0.364174,-0.009833}},
                {{49.066,-0,0.041128},{49.5523,0.107097,0.041701},{50.6505,0.233425,0.043362},{51.9597,0.362569,0.04572}},
                {{48.8599,0,-0.188539},{49.3636,0.110611,-0.181037},{50.4984,0.242759,-0.165657},{51.8599,0.376298,-0.14145}},
                {{47.2846,-0,-0.771245},{47.8438,0.123687,-0.741368},{49.1308,0.28149,-0.66178},{50.6817,0.388516,-0.520074}},
            };
            for(int j=0;j<6;++j)for(int i=0;i<4;++i)
            {
                const double x0=i?xs[i-1]:-xs[0],x1=xs[i],y0=ys[j],y1=ys[j+1];
                const auto r=fit[j][i];
                for(double sign=1.;sign>=(i?-1.:1.);sign-=2.)
                {
                    const V u{1.,0.,sign*r.a},v{0.,1.,r.b};
                    const V n=unit(u.cross(v)),a=unit(u);
                    const V p{sign*(x0+x1)*.5,(y0+y1)*.5,r.z-.033};
                    push({p-n*.275,{.5*(x1-x0)*std::sqrt(u.sq())+.055,
                                      .5*(y1-y0)*std::sqrt(v.sq())+.067,.275},
                          {a,n.cross(a),n}},Cushion);
                }
            }
            constexpr double height[]={52.6,63.,77.,91.,100.};
            constexpr double chord[]={-25.6,-19.5,-24.,-28.7,-30.09};
            constexpr double width[]={19.4,23.,23.1,21.8};
            for(int j=0;j<4;++j)for(int i=-1;i<=1;++i)
            {
                const double curve=j==3?2.25:j==2?4.5:5.2;
                const V u{width[j]*2./3.,i*curve*8./9.,0.};
                const V v{0.,chord[j+1]-chord[j],height[j+1]-height[j]};
                const V a=unit(u),b=unit(v.cross(a));
                const V center{width[j]*i*2./3.,.5*(chord[j]+chord[j+1])+curve*(i*i*4./9.+.015),
                               .5*(height[j]+height[j+1])};
                push({center,{.5*std::sqrt(u.sq())+.3,1.02,.5*std::sqrt(v.sq())+.28},{a,b,a.cross(b)}},Rear);
                if(j==3)
                {
                    const V c{13.45*i,-30.27+1.25*i*i,99.51-.27*i*i};
                    const OBB rail=axes(c,{7.18,1.54,1.38},.168*i);
                    grip[i+1]=world(rail);
                    push(rail,Handle);
                }
            }
            push(flat({0.,-1.4,38.8},{8.4,10.4,3.15}));
            push(flat({0.,-6.5,39.7},{13.45,2.53,2.53}));
            push(flat({0.,0.,22.7},{3.42,3.42,13.81}));
            for(int s:{-1,1})
            {
                const double i=double(s);
                push(axes({i*29.157,-1.3,68.7},{4.35,11.73,1.73},-i*Rad*3.8),Handle);
                push(bar({i*29.18,-10.,53.8},{i*29.19,-8.4,67.6},1.92,2.46));
                push(bar({i*24.,-18.8,45.5},{i*29.2,-11.8,54.3},1.84,1.8));
                push(bar({i*10.7,-6.4,39.8},{i*24.2,-18.8,45.5},1.43,1.84));
                push(bar({i*5.,-4.5,39.8},{i*23.36,-10.7,46.25},1.77,1.81));
                push(bar({i*5.,4.5,39.8},{i*23.36,13.7,46.25},1.77,1.81));
                push(bar({i*8.8,-6.5,40.},{i*10.4,-20.4,46.6},1.95,1.64));
                push(bar({i*10.4,-20.4,46.6},{i*1.7,-30.5,57.8},1.48,1.67));
                push(bar({i*1.12,-31.06,56.9},{i*7.9,-30.2,65.6},1.48,1.72));
                push(bar({i*7.9,-30.2,65.6},{i*15.5,-27.4,70.9},1.32,1.49));
                push(bar({i*15.5,-27.4,70.9},{i*23.1,-20.8,75.4},1.32,1.79));
            }
            push(flat({0.,-31.13,60.04},{7.4,3.73,2.54}));
            for(double a:Spoke)
            {
                const V spoke=side(a*Rad);
                push(bar(spoke*2.4+V{0.,0.,12.91},spoke*30.7+V{0.,0.,9.12},1.96,1.6));
            }
            firstFork=count;
            for(int i=0;i<Tyres;++i)cell[count++]={flat(pivot(i)+V{0,0,4.1},{5.14,5.14,4.1}),Caster};
        }
        static OBB roller(const TravelState& t,int j,int sign)
        {
            const auto& wheel=t.forks[j];
            const V p=pivot(j)+shift(t.pos);
            if(!sign)return axes(p+side(wheel.angle)*.49+V{0,0,5.31},{.78,1.49,2.49},wheel.angle);
            return axes(p+wheel.hub(sign),{.791,Radius,Radius},wheel.angle);
        }
        int pick(const TravelState& t,V eye,V forward,double& distance)const
        {
            const V d=eye-Home-shift(t.pos);
            if(d.sq()>394.*394.)return -1;
            double nearest=1.e6,edge=1.e6;
            Area region=Strut;
            for(const auto& box:grip)edge=std::min(edge,ray(shifted(box,t.pos),eye,forward,.94));
            for(int j=0;j<firstFork;++j)
            {
                const double hit=ray(shifted(cell[j].box,t.pos),eye,forward);
                if(hit<nearest){nearest=hit;region=cell[j].area;}
            }
            for(int j=0;j<Tyres;++j)for(int s=-1;s<=1;++s)
            {
                const double hit=ray(roller(t,j,s),eye,forward);
                if(hit<nearest){nearest=hit;region=Caster;}
            }
            if(edge<distance && edge<=nearest+2.2 && edge<155.)
            {
                distance=edge;
                return t.pos<Travel*.5?Pull:Park;
            }
            if(nearest+.09>=distance || nearest<=1.1)return -1;
            distance=nearest;
            return region==Cushion && nearest<146.?Sit:-2;
        }
        static bool reachable(V eye,double p)
        {
            const V q=eye-Home-shift(p);
            // No interaction from the desktop, the other side of the shelves,
            // an adjacent guest chair, or outside the second-floor study.
            return q.x>=-83.5 && q.x<=49. && q.y>=-3. && q.y<=166. &&
                   q.z>44. && q.z<=196. && (q-V{0.,30.,99.}).sq()<144.*144.;
        }
        static bool seatLoad(double p,const OBB& item)
        {
            const OBB body=shifted(world(flat({0.,-.32,81.7},{20.4,18.8,35.4})),p);
            return QClear::clearance(body,item)<.12;
        }
        static OBB person(V foot){return flat(foot+V{0.,0.,84.1},{17.2,17.2,84.});}
        bool passes(double pos,const OBB& actor,V delta)const
        {
            const V d=actor.c-(Home+shift(pos)+V{0.,0.,51.});
            if(d.x*d.x+d.y*d.y>90.*90. || std::abs(d.z)>153.)return true;
            for(int i=0;i<count;++i)
            {
                const OBB q=shifted(cell[i].box,pos);
                const double gap=QClear::clearance(actor,q);
                OBB dst=actor;dst.c=dst.c+delta;
                if(gap<.06 && QClear::clearance(dst,q)<=gap+.000001)return false;
                if(gap<.06)continue;
                QClear::Hit h;
                QClear::sweep(actor,delta,q,.06,h);
                if(h.blocked)return false;
            }
            return true;
        }
        int constrain(double p,double ds,const OBB& obstacle,int reason,double& fraction)const
        {
            // At a reversal reserve each caster's complete turning disc. A
            // horizontal edge cannot enter the gap and get clipped by the
            // second tyre between two updates, even on a long streamed frame.
            const V step=shift(ds);
            if(reason==Goods && seatLoad(p,obstacle)){fraction=0.;return Load;}
            QClear::Hit limit;
            for(int i=0;i<count;++i)
            {
                const OBB q=shifted(cell[i].box,p);
                const double pad=reason==Body?.75:.21;
                const double d=q.half.x+q.half.y+q.half.z+std::sqrt(obstacle.half.sq())+std::abs(ds)+pad;
                if((q.c-obstacle.c).sq()>d*d)continue;
                if(reason==Goods && QClear::clearance(q,obstacle)<.044)
                {
                    const double dz=obstacle.c.z-q.c.z;
                    // Nothing balanced on a support can be dragged out from
                    // under it. A lateral pinch may still retreat.
                    if(dz>0. && obstacle.c.z-obstacle.extent({0.,0.,1.})>q.c.z)
                    {fraction=0.;return Load;}
                }
                QClear::sweep(q,step,obstacle,pad,limit);
                if(limit.blocked && limit.t<=0.)break;
            }
            if(!limit.blocked || limit.t>fraction)return Clear;
            fraction=std::max(0.,limit.t-.002);
            return reason;
        }
    };
    // Three independent places to get out. Default retains the original gaze
    // and aisle location. The other two are on the clear side of the desk.
    inline V exitAt(double pos,int index)
    {
        const V p=Home+shift(pos);
        if(index==1)return p+V{-56.,47.,0.};
        if(index==2)return p+V{-56.,11.,0.};
        return p+V{3.,64.6,0.};
    }
    template<class Test> int dismount(double pos,Test testWay)
    {
        const V corner=Home+shift(pos)+V{-56.,64.6,0.};
        for(int index=0;index<3;++index)
        {
            const V sideEntry=exitAt(pos,2),end=exitAt(pos,index);
            const V turn=index==0?corner:end;
            if(testWay(sideEntry,turn) && (index!=0 || testWay(turn,end)))return index;
        }
        return -1;
    }
}
