#pragma once
#include "QilanRallyMatch.h"

// Optional outgoing stroke for the Home player. Units are metres, seconds,
// radians. This controller plans only the paddle. The real ball still crosses
// the moving hand and reaches Swing::meets and Match::stroke at 600 Hz.
namespace QRally::Brush
{
    enum class Stroke : std::uint8_t { Normal, Loop, Chop };

    namespace Detail
    {
        // A reference is the first bounce of the ordinary timing-dependent
        // shot, not a click on the felt. Never save an out ball or a tape clip.
        inline bool first(const Ball& shot,V& point)
        {
            Exchange x;
            x.start(shot,Home,false);
            while(!x.offered() && x.end==Live && x.age<.95)x.step();
            if(!x.offered() || x.end!=Live || x.kiss || x.height-Net-Radius<.006)return false;
            point=x.landing;
            return std::abs(point.x)<Width-.006 && -point.y<Length-.006;
        }

        // Solve the tangential velocity of the rubber from the required
        // linear impulse. The pitch goal is expressed as rim speed in m/s.
        // For a spherical shell, delta omega = -3/(2r) n cross delta v.
        // Limit the ratio of tangential to total impulse BEFORE the inversion.
        // Both the preview and the actual contact run the original strike().
        inline bool paddle(Swing& plan,const Swing& basic,V velocity,double rim,bool guided)
        {
            const Gate& g=basic.gate;
            const V change=velocity-g.v;
            const double strength=std::sqrt(change.sq());
            if(strength<2. || change.y>=-1.)return false;
            const V f=change*(1./strength);
            const V across=unit({-f.y,f.x,0.});
            const V up=f.cross(across);
            const double scale=1.5*strength;
            // Keep the lateral roll component of the ordinary placement.
            const double yaw=bound((basic.outgoing.w-g.w).dot(up)*Radius/scale,-.225,.225);
            const double limit=std::sqrt(.595*.595-yaw*yaw);
            const double pitch=bound((g.w.dot(across)*Radius-rim)/scale,-limit,limit);
            const V n=f*std::sqrt(1.-yaw*yaw-pitch*pitch)+up*pitch+across*yaw;

            const V spot=GripSkin::relative(basic.impact,g.p);
            Pose face=pose(Home,g.p-n*(Radius+Rubber),n);
            face.p=face.p-face.handle*spot.x-n.cross(face.handle)*spot.y;
            // Preserve the original reach, timing and the impact point on the
            // sheet. Do not slide the swing to rescue a late, off-centre hit.
            const double reach=(guided?3.96:3.54)*std::max(.01,g.eta-.087);
            if(std::abs(face.p.x)>PlayerReach||std::abs(face.p.x-basic.from.p.x)>reach+.000001)return false;
            plan.impact=face;
            const double offset=plan.offset(g.p);
            if(offset>.055)return false;
            const double outside=ease((offset-.038)/.040);
            const double normal=n.dot(change);
            const V tangent=change-n*normal;
            const double shear=std::sqrt(tangent.sq());
            if(normal<=0. || shear>(.87-.249*outside)*normal)return false;
            double closing=normal*.56,grip=.70;
            for(int j=0;j<7;++j)
            {
                closing=normal/(1.+Ball::bladeE(closing)*(1.-.177*outside));
                grip=Ball::bladeGrip(shear/grip)*(1.-.129*outside);
            }
            plan.faceSpeed=g.v+n*closing+g.w.cross(n*(-Radius))+tangent*(1./grip);
            if(plan.faceSpeed.sq()>100. || !plan.meets({g.p,g.v,g.w},face))return false;
            plan.outgoing={g.p,g.v,g.w};
            return plan.outgoing.strike(n,plan.faceSpeed,offset);
        }

        // The greatest speed of the cubic approach is 1.5 * chord/time.
        // Swing::at's final segment peaks at contact. Late commands should not
        // sneak in an arbitrarily fast backswing during the preparation phase.
        inline bool room(const Swing& plan)
        {
            const double span=plan.gate.eta-plan.lastCue;
            const double lead=std::max(.014,std::min({.128,span*.57,
                               .33/std::max(1.,std::sqrt(plan.faceSpeed.sq()))}));
            const double time=plan.gate.eta-plan.start-lead;
            const V back=plan.at(plan.gate.eta-lead).p;
            return time>0. && back.y>1.466 && (back-plan.from.p).sq()*2.25<=100.*time*time;
        }

        // Shoot a free preview to the original contact depth. Only the launch
        // request is corrected. Never reset velocity or spin during flight.
        inline bool arc(Swing& plan,const Swing& basic,V point,bool guided,Stroke how,double blend)
        {
            const Ball& normal=basic.outgoing;
            const double pace=-normal.v.y;
            const bool loop=how==Stroke::Loop;
            // A soft cut to the short part of the table can bounce twice.
            // A deeper request keeps a longer pushing stroke. No dependence
            // on whether the machine will be able to reach the next shot.
            const double soft=ease((.73+point.y)/.15);
            const double speedScale=1.+(loop?.068:(-.172-.048*soft))*blend;
            const double rim=loop ? bound(3.55+pace*.545,6.,9.9) : -3.65;
            V desired{normal.v.x*speedScale,normal.v.y*speedScale,normal.v.z};
            V transverse=unit({-normal.v.y,normal.v.x,0.});
            const double was=normal.w.dot(transverse)*Radius;
            const double request=was+(rim-was)*blend;
            for(int pass=0;pass<6;++pass)
            {
                if(!paddle(plan,basic,desired,request,guided))return false;
                Ball q=plan.outgoing;
                double t=0.;
                for(int i=0;i<174 && q.p.y>point.y+.000001 && t<.95;++i)
                {
                    if(q.v.y>=-1.)return false;
                    const double dt=std::min(1./180.,(q.p.y-point.y)/-q.v.y);
                    q.fly(dt);
                    t+=dt;
                }
                if(t<.080||t>=.95||q.p.y>point.y+.000001)return false;
                const double dx=point.x-q.p.x,dz=Radius-q.p.z;
                if(dx*dx+dz*dz<.00004*.00004)break;
                desired.x+=dx*1.09/t;
                desired.z+=dz*1.05/t;
            }
            if(!room(plan) || (loop?plan.faceSpeed.z<=0.:plan.faceSpeed.z>=0.))return false;
            const Ball& b=plan.outgoing;
            transverse=unit({-b.v.y,b.v.x,0.});
            const double got=b.w.dot(transverse)*Radius;
            if(loop ? (got<2.2 || got-was<.95) : (got>-.95 || was-got<.95))return false;
            V check;
            return first(b,check) && (check-point).sq()<=.002*.002;
        }

        inline bool adjust(Swing& basic,bool guided,Stroke how)
        {
            const Gate& g=basic.gate;
            if(!g.valid||!basic.armed||basic.side!=Home||
               !basic.meets({g.p,g.v,g.w},basic.impact))return false;
            V point;
            if(!first(basic.outgoing,point))return false;
            Swing plan=basic;
            for(double blend:{1.,.78,.57})
            {
                if(!arc(plan,basic,point,guided,how,blend))continue;
                basic=plan;
                return true;
            }
            return false;
        }
    }

    // The return value is exactly Match::cue's acceptance. Optional applied
    // reports the stroke that was armed, not a guaranteed contact or score.
    // No persistent selector, serve change or modification of Match layout.
    inline bool cue(Match& match,Aimpoint pick,Stroke requested=Stroke::Normal,Stroke* applied=nullptr)
    {
        const bool ok=match.cue(pick);
        if(applied)*applied=Stroke::Normal;
        if(!ok || match.phase!=Playing || (requested!=Stroke::Loop&&requested!=Stroke::Chop))return ok;
        const bool changed=Detail::adjust(match.swing,match.guided,requested);
        if(changed && applied)*applied=requested;
        return ok;
    }
}
