#pragma once
#include "QilanRallyFlight.h"

namespace QRally
{
    enum Phase { Ready,Rising,Playing,Between,Game };
    enum Reason { OK,MoveCloser,FreeHands,StepUp,NoFeed,Busy,Already,Early,Late,Moving,Restart,Deadline,Stalled,Occupied };
    enum Button { Join=1100,Strike,Practice,Reset,Hold,Depart,Lights,Port,Centre,Starboard,Limit };
    constexpr double Handle=.1748;
    constexpr V HomeNest{.919,1.04,.0581};
    constexpr V ParkBall{HomeNest.x,HomeNest.y,HomeNest.z+Radius+Rubber};
    constexpr V RigRoot{0.,-2.47,-.136};
    constexpr double Link=.574;
    struct Pose { V p,normal,handle; };
    inline Pose pose(int side,V p,V n)
    {
        const V axis=side==Home ? V{.966,.198,-.372} : V{-.956,-.128,-.317};
        n=unit(n);
        return {p,n,unit(axis-n*axis.dot(n),{1,0,0})};
    }
    inline Pose neutral(int side)
    {
        return pose(side,{side==Home?.437:-.07,side*1.815,.194},{.112,-side*1.,.128});
    }
    inline Pose park(int side)
    {
        if(side==Home)return {HomeNest,{0.,0.,1.},{0.,1.,0.}};
        return pose(Away,{-.085,-1.875,.140},{.116,.629,.768});
    }
    inline Pose service(int side)
    {
        return pose(side,{.169*side,1.598*side,.169},{0.,0.,1.});
    }
    inline Pose blend(Pose a,Pose b,double u)
    {
        const V n=unit(mix(a.normal,b.normal,u));
        const V w=mix(a.handle,b.handle,u);
        return {mix(a.p,b.p,u),n,unit(w-n*w.dot(n),b.handle)};
    }
    // The free-hand mesh uses the centre of a 40 mm ball resting on the
    // open palm as its local origin. X is handle, Y = normal cross handle.
    struct OpenService
    {
        static constexpr int LiftSteps=60,ClearSteps=204;
        static constexpr double Speed=2.327;
        static V release(){return service(Home).p+V{0.,0.,Radius+Rubber};}
        static Pose bat(int tick)
        {
            const double u=ease(double(tick)/LiftSteps);
            return pose(Home,{.467+.050*u,1.703+.061*u,.210-.012*u},
                             {.167+.053*u,-.91,.345-.085*u});
        }
        static Ball lift(int tick)
        {
            if(tick>=LiftSteps)return {release(),{0.,0.,Speed},{}};
            constexpr double T=LiftSteps*Interval;
            const double u=bound(double(tick)/LiftSteps),u2=u*u,u3=u2*u;
            // Contact starts at rest. The terminal acceleration tends to -g,
            // so support vanishes as the palm reaches the release velocity.
            const double v=Speed*(3.*u2-2.*u3)+Gravity*T*(u2-u3);
            const double dz=Speed*T*(u3-.5*u*u3-.5)+Gravity*T*T*(u3/3.-u*u3*.25-1./12.);
            return {release()+V{0.,0.,dz},{0.,0.,v},{}};
        }
        static Pose palm(V origin,double retreat)
        {
            const double theta=.5585053606381855-.32*retreat;
            const double pitch=.14*retreat;
            const double c=std::cos(theta),s=std::sin(theta),d=std::sin(pitch);
            return {origin,{s*d,-c*d,std::cos(pitch)},{c,s,0.}};
        }
        static Pose hand(int tick)
        {
            if(tick<=LiftSteps)return palm(lift(tick).p,0.);
            const double t=(tick-LiftSteps)*Interval;
            // Follow the release briefly, then clear the service lane. The
            // ball itself is advanced solely by Ball::fly after lift-off.
            const double a=bound(1.-t/.238),u=ease((t-.010)/.322);
            return palm(release()+V{-.357*u,.596*ease(t/.318),
                        Speed*t*a*a*a-.454*ease((t-.025)/.309)},u);
        }
        static Pose approach(double elapsed)
        {
            const double u=ease((1.12-elapsed)/.40);
            const V tucked=release()+V{-.357,.596,-.454};
            return palm(mix(lift(0).p,tucked,u),u);
        }
    };
    // Right-hand grip, local to the Home blade. Centres and independent radii
    // are in 0.01 mm, fitted to AngleG/shape1 fingertips, joints and palm.
    // A 0.53 mm contact skin is included. Open wrist seam, no forearm proxy.
    struct GripSkin
    {
        struct Cell {std::int16_t x,y,z,r;};
        inline static constexpr Cell cells[]={
            {13527,-888,1984,719},{5888,-2491,1731,900},{6431,1029,1889,1055},{5508,3247,-2522,985},
            {13668,1070,2009,711},{8897,-2981,-80,803},{11343,-951,2640,900},{8906,-1219,2800,970},
            {3740,1410,-1413,571},{12581,1565,-6042,2248},{6133,-993,1752,982},{13865,-2337,559,257},
            {5677,-4416,1946,436},{7623,3947,1587,1240},{4601,1088,-2010,605},{10059,2477,-6939,2241},
            {14097,2962,1103,587},{13664,-2496,1157,262},{11173,-2643,358,702},{5607,-3646,1595,579},
            {13226,1066,-7633,1747},{9112,-2523,-1870,486},{3401,369,-1651,336},{6958,3053,1565,990},
            {9403,2714,1702,1365},{11210,-2361,-901,717},{13477,2172,-3224,1461},{4558,2504,-1227,511},
            {6398,4357,-3468,1072},{11420,2480,-7130,2249},{6010,-4426,2428,206},{8903,107,2510,1034},
            {13851,2939,-1312,853},{10345,2819,-5736,2229},{11401,1803,-6639,2249},{3926,221,-2073,327},
            {11442,-2490,-2496,197},{12868,1730,-4636,2053},{14156,3601,574,457},{8853,-3036,466,773},
            {6285,39,1846,1041},{8633,-2019,2014,806},{13308,736,2335,569},{10716,3014,-3329,1747},
            {5746,-1929,1512,734},{11644,2341,-5280,2249},{10014,3275,-1208,1476},{13476,-1403,1697,697},
            {11643,-1983,-2218,481},{9140,-2226,-1522,683},{11120,-2006,1456,757},{7907,4461,253,1267},
            {13887,2010,1528,629},{6691,5091,-3665,945},{4935,2159,-1871,959},{11409,-123,2369,967},
            {12505,2503,1727,647},{9657,2859,-6193,2109},{5300,-4569,1820,199},{9391,-2372,-2329,294},
            {6817,5197,-4833,759},{13522,1991,-1703,1068},{6150,-3389,2211,452},{9633,3192,682,1442},
            {12597,1510,-7336,2173},{3221,817,-1452,298},{9456,3724,-4336,1517},{8943,4158,-2263,1160},
            {8973,-2722,-745,741},{10715,2615,-7211,2244},{13804,-2645,841,209},{12310,2613,-1547,1401},
            {8633,3271,-6216,1486},{6746,2014,1675,1054},{5675,-3039,1566,688},{13694,1287,-6083,1300},
            {12203,2334,-3309,1857},{13682,-1641,975,416},{8399,4203,-509,1361},{10378,1760,-7257,1862},
            {7301,4396,-6152,561},{7952,4411,768,1257},{13187,1636,-3290,1515},{12186,1593,2060,620},
            {11076,-108,-8802,553},{12624,3387,1254,316},{4909,3315,-1196,200},{7107,5908,-4272,274},
            {9917,241,-8848,552},{8731,854,-9029,411},{11900,-360,-8885,553},{12937,2985,-7985,953},
            {12267,3354,186,552},{14157,3753,-203,288},{8959,2387,-9196,288},{9451,3351,-9175,288},
            {6945,5126,-5679,407},{6557,4573,-3047,949},{8424,3566,1924,1009},{9152,3463,-5258,1736},
            {7877,4812,-1640,803},{6689,4479,749,281},{9113,4157,-3602,1145},{9300,-2149,-1961,558},
            {10871,2831,-4580,2022},{7552,4595,-360,953},{10410,3473,-8414,953},{7467,4150,-5855,824},
            {6658,5102,-4150,931},{9658,3070,1421,1282},{13881,2779,-2467,867},{11710,3650,-8283,953},
            {11792,-1838,-1956,448},{9157,1304,2237,953},{9031,589,-8978,552},{14100,1831,-4447,949},
            {11341,-2518,-1861,373},{7949,3535,-7009,548},{11249,-1358,2272,831},{5736,-4051,1746,600},
            {10587,2218,-6551,2249},{8912,-544,2702,1013},{13772,317,-3602,307},{8723,3912,-110,1398},
            {13361,2373,-1403,1278},{11651,-2067,-2528,295},{3689,464,-1738,489},{10681,3044,-2770,1647},
            {3687,154,-1947,311},{6085,3946,-2794,960},{12362,1621,-5644,2249},
        };
        static V point(const Pose& pose,V q)
        {
            return pose.p+pose.handle*q.x+pose.normal.cross(pose.handle)*q.y+pose.normal*q.z;
        }
        static V relative(const Pose& pose,V worldPoint)
        {
            const V d=worldPoint-pose.p;
            return {d.dot(pose.handle),d.dot(pose.normal.cross(pose.handle)),d.dot(pose.normal)};
        }
        static bool sweep(Ball& b,V start,const Pose& from,const Pose& to,Trace trace)
        {
            // Express both endpoints in the moving hand. Linear relative
            // motion is used only for the current 1/600 s substep.
            const V a=relative(from,start),z=relative(to,b.p);
            if(std::max(a.x,z.x)<.007||std::min(a.x,z.x)>.175||
               std::max(a.y,z.y)<-.071||std::min(a.y,z.y)>.085||
               std::max(a.z,z.z)<-.118||std::min(a.z,z.z)>.060)return false;
            const V d=z-a;
            const double speed2=d.sq();
            double first=2.,radius=0.;
            V centre{};
            for(const auto& c:cells)
            {
                const V mid{c.x*.00001,c.y*.00001,c.z*.00001};
                const double span=Radius+c.r*.00001;
                const V delta=a-mid;
                const double along=delta.dot(d),outside=delta.sq()-span*span;
                if(along>=0.)continue;
                const double det=along*along-speed2*outside;
                if(det<0.)continue;
                const double t=outside<=0.?0.:outside/(-along+std::sqrt(det));
                if(t>1.||t>=first)continue;
                first=t;radius=c.r*.00001;centre=mid;
            }
            if(first>1.)return false;
            const V radial=unit(a+d*first-centre);
            const V localSkin=centre+radial*radius;
            const V before=point(from,localSkin),after=point(to,localSkin);
            const V contact=mix(before,after,first);
            const V n=unit(contact-mix(point(from,centre),point(to,centre),first));
            const V moving=(after-before)*(1./Interval);
            const V velocity=b.v-moving;
            const double closing=-n.dot(velocity);
            if(closing<=0.)return false;
            const V tangent=velocity+n*closing+b.w.cross(n*(-Radius));
            const V spinBefore=b.w;
            const double incoming=b.v.y;
            // Compliant pads transfer less normal energy than the handle.
            // Dorsal knuckles are firmer than the palm. Speeds for sound
            // below are attenuated separately from the actual impulse.
            const double firm=ease((localSkin.z+.025)/.048);
            const double bounce=.145+.095*firm-.04*ease(closing/10.);
            b.p=contact+n*(Radius+.00005);
            b.impact(n,bounce,.54-.08*firm,{},HitKind::Handle,moving,.46,.51+.18*firm);
            const double left=(1.-first)*Interval;
            b.p=b.p+b.v*left;
            trace.turn(spinBefore*(-1.),left);trace.turn(b.w,left);
            trace.t+=first*Interval;
            const double offset=std::sqrt(localSkin.x*localSkin.x+localSkin.y*localSkin.y);
            trace.hit(HitKind::Handle,contact,.19*closing,.19*std::sqrt(tangent.sq()),offset,incoming);
            return true;
        }
    };
    struct Rig { V base,joint,wrist; };
    inline Rig follower(Pose face)
    {
        // Twin links with their shoulder on a linear motor. Choose the upper
        // elbow so the head never demands an impossible change of link length.
        const V wrist=face.p+face.handle*Handle;
        const V base{wrist.x,RigRoot.y,RigRoot.z};
        const V span=wrist-base;
        const double h=std::sqrt(std::max(0.,Link*Link-.25*span.sq()));
        return {base,(wrist+base)*.5+unit({0.,-span.z,span.y})*h,wrist};
    }
    inline Pose limitRig(Pose face)
    {
        // The reach circle also applies during preparation, on a whiff
        // and while returning to the cradle, not just at a legal hit.
        const V wrist=face.p+face.handle*Handle;
        const V radius{0.,wrist.y-RigRoot.y,wrist.z-RigRoot.z};
        const double maximum=2.*Link-.001;
        if(radius.sq()>maximum*maximum)
            face.p=face.p+radius*(maximum/std::sqrt(radius.sq())-1.);
        return face;
    }
#include "RobotRallyMotion.inl"
    // Side and handle contacts are separate from a timed strike. The ellipse,
    // rubber and grip use the same metres and basis as Studio/rally.py.
    inline bool batObstacle(Ball& b,const Pose& bat,Trace trace={},bool woodSide=false)
    {
        const V d=b.p-bat.p;
        if(d.sq()>.205*.205)return false;
        const V u=bat.handle,n=bat.normal,v=n.cross(u);
        const double x=d.dot(u),y=d.dot(v),z=d.dot(n);
        if(x< -BladeAlong-Radius || std::abs(z)>=Radius+GripDepth || std::abs(y)>=Radius+BladeAcross)return false;
        V nearPoint{},normal{},motion=unit(b.v,{});
        double best=-1.;
        HitKind kind=HitKind::Blade;
        const auto considerPoint=[&](double px,double py,double pz,HitKind k)
        {
            const V q=bat.p+u*px+v*py+n*pz;
            const V delta=b.p-q;
            const double gap=delta.sq();
            if(gap>=Radius*Radius)return;
            // A raised grip and a sheet of rubber can both be inside the
            // current ball. Use the earliest surface along its incoming ray.
            const double approach=motion.dot(delta);
            const double depth=approach<0.?approach+std::sqrt(approach*approach+Radius*Radius-gap):
                                        Radius-std::sqrt(gap);
            if(depth<=best)return;
            best=depth;nearPoint=q;kind=k;
            normal=unit(approach<0.?delta-motion*depth:delta,unit(motion*(-1.),n));
        };
        if(x<=Shoulder+Radius)
        {
            // Project onto the rubber ellipse, clipped across the neck.
            const double a=BladeAlong*BladeAlong,c=BladeAcross*BladeAcross;
            double X=x,Y=y;
            if(x*x/a+y*y/c>1.)
            {
                double l=0.;
                for(int i=0;i<5;++i)
                {
                    const double co=x*x*a/((a+l)*(a+l)),si=y*y*c/((c+l)*(c+l));
                    l+=(co+si-1.)/(2.*(co/(a+l)+si/(c+l)));
                }
                X=x*a/(a+l);Y=y*c/(c+l);
            }
            if(X>Shoulder)
            {
                const double h=BladeAcross*std::sqrt(1.-Shoulder*Shoulder/a);
                X=Shoulder;Y=bound(y,-h,h);
            }
            considerPoint(X,Y,bound(z,-Rubber,Rubber),HitKind::Blade);
        }
        if(x>Shoulder-Radius&&x<GripEnd+Radius)
        {
            // The narrow bare wood below the straight rubber cut is thinner.
            const double h=BladeAcross*std::sqrt(1.-Shoulder*Shoulder/(BladeAlong*BladeAlong));
            const V d2{BladeAlong-Shoulder,GripHalf-h,0.};
            const V r{x-Shoulder,std::abs(y)-h,0.};
            const double t=bound(r.dot(d2)/d2.sq());
            const double a=bound(r.x/d2.x);
            const bool inside=r.y<=a*d2.y;
            considerPoint(Shoulder+(inside?a:t)*d2.x,inside?y:sign(y)*(h+t*d2.y),
                  bound(z,-.0029,.0029),HitKind::Handle);
            if(std::abs(y)<GripHalf+Radius)
            {
                // Elliptical cheeks on either side of a 5.8 mm wooden core.
                // The first 18.5 mm taper into the blade, not a square heel.
                const auto cheek=[&](double px)
                {
                    constexpr V ribs[]={{Shoulder,.012,.0002},{.063,.013,.0041},
                        {.069,.0148,.0071},{BladeAlong,.01597,.00881},{.106,.01431,.00960},
                        {.120,.01395,.00942},{.149,.01492,.00911},{.173,GripHalf,.00894},
                        {GripEnd,.0154,.0071}};
                    int j=0;while(j<7&&px>ribs[j+1].x)++j;
                    const V r=mix(ribs[j],ribs[j+1],(px-ribs[j].x)/(ribs[j+1].x-ribs[j].x));
                    const double a2=r.y*r.y,c2=r.z*r.z;
                    const double dz=std::max(0.,std::abs(z)-.0029);
                    double lo=0.,hi=0.;
                    if(y*y/a2+dz*dz/c2>1.)
                    {
                        hi=r.y*std::sqrt(y*y+dz*dz);
                        for(int i=0;i<12;++i)
                        {
                            const double q=.5*(lo+hi);
                            if(y*y*a2/((a2+q)*(a2+q))+dz*dz*c2/((c2+q)*(c2+q))>1.)lo=q;
                            else hi=q;
                        }
                    }
                    considerPoint(px,y*a2/(a2+hi),bound(z,-.0029,.0029)+sign(z)*dz*c2/(c2+hi),HitKind::Handle);
                };
                cheek(bound(x,Shoulder,GripEnd));
                if(x<BladeAlong){cheek(.069);cheek(BladeAlong);}
            }
        }
        if(best<0.)return false;
        b.p=nearPoint+normal*(Radius+.000002);
        const V pos=nearPoint-bat.p;
        const double offset=std::sqrt(std::max(0.,pos.sq()-pos.dot(n)*pos.dot(n)));
        if(kind==HitKind::Blade && std::abs(normal.dot(n))>.985)b.strike(normal,{},offset,trace);
        else b.impact(normal,.40,.29,trace,woodSide?HitKind::Handle:kind,{},.4,.86,offset);
        return true;
    }
    inline bool guard(Ball& b,const Pose& localBat,const Pose& remoteBat,Trace trace={},bool woodSide=false,bool clearBat=false,const RobotTrack* robots=nullptr)
    {
        if(std::abs(b.p.y)<1.31)return false;
        bool contact=false;
        // A shallow edge strike can be adjacent to the robot wrist. Resolve
        // the two constraints together before the next 600 Hz flight step.
        for(int j=0;j<3;++j)
        {
            bool touch=(!clearBat||j>0)&&batObstacle(b,b.p.y>0.?localBat:remoteBat,trace,woodSide&&j==0);
            const bool close=b.p.y>0.;
            const int side=close?1:0;
            if(robots && robots[side].enabled && std::abs(b.p.y)>1.38)
            {
                const RobotPose arms(close?localBat:remoteBat,robots[side],close);
                if(arms.guard(b,trace))touch=true;
            }
            else if(b.p.y< -1.38)
            {
                const auto r=follower(remoteBat);
                if(b.bar(r.base,r.joint,.037,trace))touch=true;
                if(b.bar(r.joint,r.wrist,.032,trace))touch=true;
                if(b.bar(r.base,r.base-V{0.,0.,.37},.058,trace))touch=true;
            }
            if(!touch)break;
            contact=true;
        }
        return contact;
    }
#include "QilanRallyRim.inl"
    constexpr double PlayerReach=1.056;
    constexpr double Earliest=.469;
    constexpr double LastEasy=.071,LastMatch=.089;
    struct Swing
    {
        Gate gate;
        int side=Home;
        bool armed=false;
        double lastCue=0.,start=0.;
        Pose from{},impact{};
        Ball outgoing;
        V faceSpeed{};
        double offset(V point)const
        {
            const V q=point-impact.p;
            const double z=q.dot(impact.normal);
            return std::sqrt(std::max(0.,q.sq()-z*z));
        }
        static bool clearsHeel(double u,double v,double z)
        {
            const double y=std::abs(v);
            const double heel=.069-std::sqrt(Radius*Radius-
                              (Radius+Rubber-GripDepth)*(Radius+Rubber-GripDepth));
            if(y>GripHalf+Radius || u<=heel)return true;
            // Only reconsider a centre already tangent to the flat rubber.
            // Its polished straight cut ends beyond 59.50 mm (Studio/rally.py).
            if(u>.05950 || std::abs(z-(Radius+Rubber))>.000002)return false;
            // Separating planes (-a,+/-b,2) against both wooden cheeks.
            // In these directions the supporting section is always the 63
            // or 69 mm rib, with an elliptical crown above a 2.9 mm core.
            // A single positive separation proves clearance. Otherwise
            // keep the original rejection, including grazes at the heel.
            for(const V axis : {V{-1.,0.,2.},V{-.992,.13,2.},V{-.976,.25,2.},V{-.946,.40,2.}})
            {
                const auto support=[&](double x,double width,double height)
                {
                    const double w=axis.y*width,h=axis.z*height;
                    return axis.x*x+axis.z*.0029+std::sqrt(w*w+h*h);
                };
                const double limit=std::max(support(.063,.013,.0041),support(.069,.0148,.0071));
                if(axis.dot({u,y,z})>limit+(Radius+.000005)*std::sqrt(axis.sq()))return true;
            }
            return false;
        }
        bool meets(const Ball& ball,Pose at)const
        {
            const V delta=ball.p-at.p;
            const double normal=delta.dot(at.normal);
            const double u=delta.dot(at.handle),v=delta.dot(at.normal.cross(at.handle));
            return std::abs(normal-(Radius+Rubber))<=.0016 &&
                   u<=Shoulder && clearsHeel(u,v,normal) &&
                   (ball.v-surface()).dot(at.normal)<-.1 &&
                   u*u/(BladeAlong*BladeAlong)+v*v/(BladeAcross*BladeAcross)<=1.;
        }
        V surface()const{return faceSpeed;}
        void prepare(int receiver,Gate target,Pose origin)
        {
            *this=Swing();
            side=receiver;gate=target;from=origin;
        }
        void aim(Aimpoint choice,bool serve,bool guided,double jitter,double now)
        {
            if(!gate.valid)return;
            if(now>0.){from=at(now);start=now;}
            armed=true;lastCue=now;
            // Solve for a rubber pose and a moving face, not a replacement
            // ball. For a hollow sphere, dw = -1.5 n cross dv / radius.
            const Ball wish=leave(gate.p,side,choice,serve,jitter,guided);
            const V impulse=wish.v-gate.v;
            const V axis=unit(impulse,{0.,-1.*side,0.});
            const double strength=std::max(.01,std::sqrt(impulse.sq()));
            V tilt=axis.cross(gate.w-wish.w)*(Radius/(1.5*strength));
            if(tilt.sq()>.36)tilt=unit(tilt)*.60;
            const V n=unit(axis*std::sqrt(1.-tilt.sq())+tilt);
            impact=pose(side,gate.p-n*(Radius+Rubber),n);
            const double impulseN=impulse.dot(n);
            const V sweep=impulse-n*impulseN;
            const double tangent=std::sqrt(sweep.sq());
            double closing=impulseN*.56,grip=.70;
            for(int i=0;i<6;++i)
            {
                closing=impulseN/(1.+Ball::bladeE(closing));
                grip=Ball::bladeGrip(tangent/grip);
            }
            faceSpeed=gate.v+n*closing+gate.w.cross(n*(-Radius))+sweep*(1./grip);
            if(faceSpeed.sq()>100.)faceSpeed=unit(faceSpeed)*10.;
            // Contact moves around the sweet spot. Wide, hurried shots
            // approach the rim; the actual reach and the heel still limit it.
            const double late=serve?0.:ease((.243-(gate.eta-now))/.165);
            const double along=.010+.008*choice.lane+.014*late+.006*side*gate.p.x;
            const double across=.023*(bound(choice.power)-.43)+.078*jitter+
                                choice.lane*(.012+late*.017);
            impact.p=impact.p-impact.handle*along-n.cross(impact.handle)*across;
            const double reach=serve?2.:side==Away?
                (guided?1.93:2.72)*std::max(.01,gate.eta-(guided?.141:.105)) :
                (guided?3.96:3.54)*std::max(.01,gate.eta-.087);
            // The human side has room for a small lateral step. The other
            // side remains constrained by the carriage and its end stops.
            const double span=side==Home?PlayerReach:.885;
            const double x=bound(impact.p.x,std::max(-span,from.p.x-reach),std::min(span,from.p.x+reach));
            // Slide on the paddle plane. A ball passing from this plane
            // outside the blade remains free, even when swing was requested.
            if(std::abs(impact.handle.x)>.01)
                impact.p=impact.p+impact.handle*((x-impact.p.x)/impact.handle.x);
            if(side==Away)impact=limitRig(impact);
            outgoing=Ball{gate.p,gate.v,gate.w};
            outgoing.strike(n,faceSpeed,offset(gate.p));
        }
        Pose at(double t)const
        {
            if(!gate.valid)return from;
            const double eta=gate.eta;
            const double lead=std::max(.014,std::min({.128,(eta-lastCue)*.57,.33/std::max(1.,std::sqrt(faceSpeed.sq()))}));
            const double u=ease((t-start)/(eta-start-lead));
            if(!armed)
            {
                // Read the flight before starting a forward stroke. The
                // waiting blade stays behind the ball until the player taps.
                auto wait=neutral(side);
                // Keep an unplayed ball clear of the dormant rubber as it passes.
                // Offset toward the backhand so the protruding handle also stays out of its path.
                const double gap=gate.p.x>.68?-.221:.132;
                wait.p={bound(gate.p.x+gap,-.993,.993),1.759*side,gate.p.z+.056};
                return blend(from,wait,u);
            }
            Pose back=impact;
            // The derivative of a²(1.29-.29a) at contact is 1.71.
            back.p=impact.p-faceSpeed*(lead/1.71);
            // The carriage has end buffers. Keep the handle pivot within the
            // soft stops even on the widest backhand preparation.
            if(side==Away)back.p.x=bound(back.p.x,-.899,.899);
            if(t<eta-lead)return blend(from,back,u);
            const double a=bound((t-(eta-lead))/lead);
            return blend(back,impact,a*a*(1.29-.29*a));
        }
    };
    struct Match : ImpactLog
    {
        RobotTrack robots[2]{};
        double robotWait=0.;
        void robotStep(double dt)
        {
            const double lead=flying() && swing.gate.valid?ease(timeLeft()/.20)*.85:0.;
            robots[0].follow(other,ball,false,dt,swing.gate.p.x,swing.side==Away?lead:0.);
            robots[1].follow(home,ball,true,dt,-swing.gate.p.x,swing.side==Home?lead:0.);
        }
        Score score;
        Exchange play;
        Swing swing;
        Pose home=park(Home),other=park(Away);
        V ball=ParkBall,carry{};
        double follow=0.;
        bool present=false,guided=true,power=true,paused=false;
        // Drive from the same visibility decision as the local grip mesh.
        bool homeHandVisible=false;
        // Keep possession through the end of the game, even if the player
        // glances away. A seated wrist cannot reach the distant side cradle.
        bool endInHand=false,rematchQueued=false;
        bool gripAllowed()const{return !score.complete() || endInHand;}
        Pose restingGrip()const
        {
            // Match the next opening stance exactly so New Game cannot
            // move the blade or wrist by a single frame.
            return score.first==Home?neutral(Home):OpenService::bat(0);
        }
        Pose recoverGrip(double elapsed)const
        {
            const Pose target=restingGrip();
            if(elapsed>=1.06)return target;
            const double u=ease((elapsed-.059)/1.001);
            Pose q=blend(swing.from,target,u);
            // Allow the ball to pass, bring the elbow back first, and
            // let the hand settle slightly before taking up its stance.
            const double arch=16.*u*u*(1.-u)*(1.-u);
            q.p.y+=.084*arch;
            q.p.z-=.053*arch;
            return q;
        }
        // Negative outside a two-hand serve. Only the short lift is a
        // constrained contact. The gate and free flight start at release.
        int palmTick=-1;
        bool readyToServe()const
        {
            return present&&power&&phase==Ready&&score.service()==Home;
        }
        Pose framingPose()const
        {
            return readyToServe()?OpenService::bat(0):home;
        }
        bool syncService()
        {
            if(!readyToServe())return false;
            const Pose idle=homeHandVisible?OpenService::bat(0):service(Home);
            const V resting=homeHandVisible?OpenService::lift(0).p:OpenService::release();
            if((home.p-idle.p).sq()+(ball-resting).sq()<1.e-24)return false;
            home=idle;ball=resting;
            return true;
        }
        bool freeHand(Pose& left)const
        {
            if(!present||!power||!homeHandVisible||score.complete()||score.service()!=Home)return false;
            if(phase==Ready)left=OpenService::hand(0);
            else if(phase==Between&&timer>=.72)left=OpenService::approach(timer);
            else if(phase==Rising&&palmTick>=0&&palmTick<=OpenService::LiftSteps+OpenService::ClearSteps)
                left=OpenService::hand(palmTick);
            else return false;
            return true;
        }
        bool lifting()const{return phase==Rising&&palmTick>=0&&palmTick<OpenService::LiftSteps;}
        int phase=Ready,why=OK,hits=0,best=0,points=0,serial=0,contact=0;
        double fraction=0.,timer=0.,reset=0.,feedback=0.,duration=0.;
        int outcome=Live,lets=0,provisional=0;
        double spin=0.;
        double markAge=0.,tapAge=0.;
        V lastLanding{},lastCross{};
        int markSide=0;
        std::uint32_t seed=2741525u;
        double random()
        {
            seed=seed*1664525u+1013904223u;
            return (seed>>8)*(2./16777215.)-1.;
        }
        bool reject(int code){why=code;feedback=1.6;return false;}
        bool flying()const{return phase==Rising || phase==Playing;}
        bool live()const{return flying() || phase==Between;}
        bool active()const{return live() && !paused && power && present;}
        double timeLeft()const
        {
            const double lead=lifting()?(OpenService::LiftSteps-palmTick)*Interval:0.;
            return swing.gate.valid?swing.gate.eta-play.age+lead:0.;
        }
        bool waiting()const{return phase==Playing && swing.side==Home && !swing.armed && swing.gate.valid;}
        bool canTap()const
        {
            const double t=timeLeft();
            return waiting() && (guided || t<=Earliest) && t>=(guided?LastEasy:LastMatch);
        }
        Pose& pad(int side){return side==Home?home:other;}
        void show()
        {
            palmTick=-1;home=park(Home);other=park(Away);ball=ParkBall;
            carry={};ballX={1.,0.,0.};ballZ={0.,0.,1.};spin=0.;
            rematchQueued=false;
            if(!present || !power || phase!=Game)endInHand=false;
            if(endInHand)
            {
                home=restingGrip();
                // Empty cradle: rest the ball on felt, one blade below
                // ParkBall. Leaving the court restores the parked pair.
                ball.z-=2.*Rubber;
            }
            if(present && power && phase==Game && robots[1].enabled)
            {
                // Recover to the next server's stance during the point
                // interval. A rematch then needs no hand or chassis jump.
                pad(-score.first)=service(-score.first);
                pad(score.first)=neutral(score.first);
                ball=pad(-score.first).p+V{0.,0.,Radius+Rubber};
            }
            if(!present || !power || phase==Game)return;
            const int server=score.service();
            pad(server)=service(server);
            pad(-server)=neutral(-server);
            ball=pad(server).p+V{0.,0.,Radius+Rubber};
            syncService();
        }
        void standby()
        {
            phase=score.complete()?Game:Ready;
            paused=false;timer=fraction=0.;markAge=0.;
            play=Exchange();swing=Swing();show();++serial;
        }
        void occupy(bool on)
        {
            if(present==on)return;
            present=on;why=OK;reset=0.;
            standby();
        }
        void supply(bool on)
        {
            if(power==on)return;
            power=on;why=power?OK:NoFeed;reset=0.;
            standby();
        }
        void restart()
        {
            const int first=score.complete()?-score.first:Home;
            score=Score();score.first=first;points=hits=best=0;duration=0.;
            contact=lets=outcome=provisional=markSide=0;
            reset=0.;why=OK;
            standby();
        }
        bool option(int button)
        {
            if(!power)return reject(NoFeed);
            if(!present)return reject(StepUp);
            why=OK;
            if(button==Reset)
            {
                // A double-confirmed reset during the final recovery should
                // not teleport the wrist across the table. Finish this same
                // fixed-step motion before arming the next serve.
                if(endInHand && phase==Between && (reset>0. || rematchQueued))
                {
                    rematchQueued=true;reset=0.;paused=false;
                    return true;
                }
                if(phase==Game || reset>0.){restart();return true;}
                reset=2.8;return reject(Restart);
            }
            reset=0.;
            if(button==Hold)
            {
                if(!live())return reject(Busy);
                paused=!paused;return true;
            }
            if(button==Practice)
            {
                if(flying())return reject(Busy);
                guided=!guided;return true;
            }
            return false;
        }
        Aimpoint opponent(bool serve)
        {
            const double pace=serve?.43:guided?.32:.60;
            // The two exhibition machines aim a little inside the lines.
            // Manual practice keeps its full original return spread.
            const double spread=serve?.51:robots[1].enabled?.58:guided?.846:.965;
            const double corner=bound(home.p.x*1.64,-1.,1.);
            const double urge=random();
            const double lane=bound(std::sin(urge*1.41)*(guided?.90:.915)-(guided?.135:.23)*corner,-.991,.991);
            return {lane*spread,pace+random()*(guided?.18:.256)};
        }
        bool cue(Aimpoint pick={})
        {
            if(!power)return reject(NoFeed);
            if(!present)return reject(StepUp);
            if(paused)return reject(Stalled);
            if(phase==Game)return reject(Restart);
            if(phase==Between)return reject(Busy);
            reset=0.;why=OK;tapAge=.134;
            if(phase==Ready)
            {
                syncService();
                const int side=score.service();
                phase=Rising;hits=0;timer=0.;outcome=Live;provisional=0;markSide=0;
                palmTick=side==Home&&homeHandVisible?0:-1;
                const Ball toss{palmTick>=0?OpenService::release():ball,{0.,0.,2.327},{}};
                play.start(toss,side,true);
                Ball preview=toss;
                for(int i=1;i<=450;++i)
                {
                    preview.fly(Interval);
                    if(preview.v.z<0. && preview.p.z<=.231)
                    {
                        const Pose origin=palmTick>=0?OpenService::bat(OpenService::LiftSteps):pad(side);
                        swing.prepare(side,{preview.p,preview.v,i*Interval,true},origin);
                        swing.aim(side==Home?pick:opponent(true),true,guided,0.,0.);
                        break;
                    }
                }
                if(palmTick==0)
                {
                    home=OpenService::bat(0);
                    play.ball=OpenService::lift(0);ball=play.ball.p;
                }
                ++serial;
                return true;
            }
            if(phase!=Playing || swing.side!=Home)return reject(Early);
            if(!swing.gate.valid)return reject(Moving);
            if(swing.armed)return reject(Already);
            if(!guided && timeLeft()>Earliest)return reject(Early);
            if(timeLeft()<(guided?LastEasy:LastMatch))return reject(Late);
            const double timing=guided?bound((timeLeft()-.24)/.25,-1.,1.):
                                         bound((timeLeft()-.225)/.14,-1.,1.);
            const double drag=std::abs(timing);
            pick.power+=drag*(guided?.033:.146);
            swing.aim(pick,false,guided,timing*(guided?.022:.125),play.age);
            ++serial;
            return true;
        }
        void finish()
        {
            const bool server=play.service;
            outcome=play.end;provisional=play.winner;
            if(play.end==Let)++lets;
            score.award(play.winner);
            if(play.winner)++points;
            if(score.complete())
            {
                swing.from=home;
                endInHand=homeHandVisible;
            }
            phase=Between;timer=0.;why=OK;reset=0.;++serial;
            if(server && play.end==Let)markAge=.68;
        }
        void refreshOffer()
        {
            if((why==Early || why==Already || why==Moving || why==Busy) && canTap())
            {
                why=OK;feedback=0.;++serial;
            }
        }
        void stroke(bool serve)
        {
            const int side=swing.side;
            Ball outgoing=play.ball;
            carry=swing.surface();
            // Decelerate sooner on a low ball or a fully extended robot.
            // A shorter follow-through preserves the measured contact speed.
            follow=.059;
            const Pose& bat=pad(side);
            if(carry.y*side<-.01)
                follow=bound(2.*(side*bat.p.y-1.466)/std::abs(carry.y),0.,follow);
            if(side==Away)
            {
                const Rig arm=follower(bat);
                const V reach=arm.wrist-arm.base;
                const V travel{0.,carry.y,carry.z};
                const double a=travel.sq(),b=reach.dot(travel);
                const double spare=(2.*Link-.004)*(2.*Link-.004)-reach.sq();
                if(a>1.e-9 && spare>0.)
                    follow=std::min(follow,2.*(std::sqrt(b*b+a*spare)-b)/a);
                else if(spare<=0.)follow=0.;
            }
            outgoing.strike(swing.impact.normal,carry,swing.offset(outgoing.p),{this,impactTime});
            play.start(outgoing,side,serve);
            phase=Playing;
            ++hits;++serial;best=std::max(hits,best);
            swing.prepare(-side,predict(play),pad(-side));
            refreshOffer();
            if(swing.side==Away && swing.gate.valid)
            {
                const double jump=std::abs(swing.gate.p.x-other.p.x);
                const double error=random()*(.009+.088*jump*jump);
                swing.aim(opponent(false),false,guided,error,0.);
            }
        }
        void step()
        {
            if(!active())return;
            const Trace trace{this,impactTime};
            impactTime+=Interval;
            const Trace now{this,impactTime};
            const Pose previousHome=home,previousOther=other;
            const Ball beforeStep=play.ball;
            const V previousBall=beforeStep.p;
            const auto previousEvent=impactId;
            const auto incidental=[&](bool hand=false)
            {
                if(hand || impactId!=previousEvent)return guard(play.ball,home,other,now,false,false,robots);
                return guardFlight(play.ball,beforeStep,previousHome,previousOther,home,other,now,robots);
            };
            const bool grip=homeHandVisible&&gripAllowed();
            if(phase==Between)
            {
                play.step(Interval,trace,robots[0].enabled);
                timer+=Interval;
                const bool done=score.complete() && !robots[1].enabled;
                const int server=score.complete() && robots[1].enabled?-score.first:score.service();
                const Pose next=done?park(Home):server==Home?
                                (grip?OpenService::bat(0):service(Home)):neutral(Home);
                const Pose across=done?park(Away):server==Away?service(Away):neutral(Away);
                if(done && endInHand)home=recoverGrip(timer);
                else if(done)
                {
                    // Lift clear before rolling the handle over the table.
                    // Level the blade over the tray before the final descent.
                    const Pose& origin=swing.from;
                    const double crest=std::max(.305,origin.p.z+.024);
                    home=blend(origin,next,ease((timer-.190)/.700));
                    home.p.z=origin.p.z+(crest-origin.p.z)*ease(timer/.220)
                             +(next.p.z-crest)*ease((timer-.850)/.250);
                }
                else
                {
                    // Ease a long reach back once our return has crossed the net.
                    // Keep the original close-ball recovery for a missed catch.
                    const bool clear=grip && play.hitter==Home && play.crossed;
                    const double rate=clear?9.3*ease(timer/.31):8.;
                    home=blend(home,next,Interval*rate);
                }
                other=limitRig(blend(other,across,Interval*8.));
                const bool hand=grip&&GripSkin::sweep(play.ball,previousBall,previousHome,home,trace);
                incidental(hand);ball=play.ball.p;
                if(timer>1.12)
                {
                    if(rematchQueued)restart();
                    else standby();
                }
                return;
            }
            if(lifting())
            {
                ++palmTick;
                home=OpenService::bat(palmTick);
                play.ball=OpenService::lift(palmTick);
                ball=play.ball.p;
                return;
            }
            const bool serve=phase==Rising;
            if(serve&&palmTick>=0)++palmTick;
            if(serve)
            {
                trace.turn(play.ball.w,Interval);
                play.ball.fly(Interval);play.age+=Interval;
            }
            else
            {
                const int previous=play.contacts;
                const bool crossed=play.crossed;
                play.step(Interval,trace,robots[0].enabled);
                if(previous!=play.contacts)
                {
                    lastLanding=play.ball.p;markAge=.4;
                    markSide=sign(lastLanding.y);++contact;
                }
                if(!crossed && play.crossed)lastCross=play.ball.p;
            }
            ball=play.ball.p;
            spin=std::fmod(spin+play.ball.w.x*Interval,6.283185307179586);
            if(play.end!=Live)
            {
                const bool hand=grip&&GripSkin::sweep(play.ball,previousBall,previousHome,home,trace);
                incidental(hand);ball=play.ball.p;finish();return;
            }
            refreshOffer();
            if(play.age<follow && !serve)
            {
                auto& back=pad(-swing.side);
                const double delta=1.-(play.age-.5*Interval)/follow;
                back.p=back.p+carry*(Interval*delta);
                const double endStop=swing.side==Home?.899:PlayerReach+.014;
                back.p.x=bound(back.p.x,-endStop,endStop);
                if(swing.side==Home)back=limitRig(back);
            }
            if(swing.gate.valid)
            {
                auto& toward=pad(swing.side);
                toward=swing.at(play.age);
                if(swing.side==Away)toward=limitRig(toward);
            }
            // The hand can meet a missed ball a few steps before the handle.
            // Retain the existing ruling for an incidental failed interception.
            if(grip&&GripSkin::sweep(play.ball,previousBall,previousHome,home,trace))
            {
                if(serve)play.lose(Home,Illegal);
                else if(play.hitter==Home)play.lose(Home,Obstruction);
                else if(play.offered())play.lose(Home,swing.armed?Obstruction:Unreturned);
                else play.lose(Away,Wide);
                swing.gate.valid=false;
                ball=play.ball.p;finish();return;
            }
            if(swing.gate.valid&&timeLeft()<=Interval*.25)
            {
                if(swing.armed&&swing.meets(play.ball,pad(swing.side)))stroke(serve);
                else
                {
                    swing.gate.valid=false;
                    if(serve){play.lose(swing.side,Illegal);finish();return;}
                }
            }
            // A failed interception does not remove the equipment. Do not
            // award a return for a ricochet, or credit an out ball as a hit.
            if(!serve && !swing.gate.valid && play.ball.p.y*swing.side>1.31 &&
               incidental())
            {
                const bool played=play.offered();
                play.lose(played?swing.side:play.hitter,played?(swing.armed?Obstruction:Unreturned):Wide);
                ball=play.ball.p;finish();
            }
        }
        // Use ordinary service and return decisions. Neither a forced hit
        // nor a prerecorded flight is inserted. The same 600 Hz integration
        // decides the ball, spin, table, net, edge contacts and both scores.
        void exhibit(double dt)
        {
            if(!std::isfinite(dt) || dt<=0.)return;
            if(!present || !power || paused){tick(dt);return;}
            // Keep the decision interval short even at a low display rate.
            // A suspended stream must not replay an unbounded backlog.
            double remaining=std::min(.25,dt);
            while(remaining>1.e-9)
            {
                const double h=std::min(remaining,1./90.);
                remaining-=h;
                if(phase==Game)
                {
                    robotWait+=h;
                    if(robotWait>1.65){restart();robotStep(Interval);robotWait=0.;}
                }
                else if(phase==Ready)
                {
                    robotWait+=h;
                    if(robotWait>.48)
                    {
                        cue({.35*std::sin(points*.89),.42});
                        robotWait=0.;
                    }
                }
                else if(canTap() && timeLeft()<=.25)
                    cue({.64*std::sin((hits+3*points)*1.007),.38});
                tick(h);
            }
        }
        void tick(double dt)
        {
            if(!(dt>0.) || !std::isfinite(dt))return;
            if(phase==Ready)syncService();
            tapAge=std::max(0.,tapAge-dt);
            feedback=std::max(0.,feedback-dt);
            reset=std::max(0.,reset-dt);
            if(feedback<=0. && power)why=OK;
            if(!active())return;
            // A long suspended game frame must not silently concede a point.
            if(dt>1.5){paused=true;reject(Deadline);return;}
            const double elapsed=dt*(guided?.712:1.);
            fraction+=elapsed;
            while(fraction+1.e-11>=Interval && active())
            {
                fraction-=Interval;
                markAge=std::max(0.,markAge-Interval);
                if(flying())duration+=Interval;
                step();
                robotStep(Interval);
            }
        }
    };
}
