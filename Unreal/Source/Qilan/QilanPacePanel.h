#pragma once
#include "QilanPace.h"
#include "QilanClearance.h"

namespace QPace
{
    using QClear::V;
    using QClear::OBB;
    // All tests run in local metres. The active surface is tilted to the
    // runner. Keep the release above the guard as it clears its detent.
    constexpr V Origin{CentreX,CentreY,Slab};
    constexpr V EyePoint{0.,.098,1.704};
    constexpr V Landing{-.732,.343,0.};
    constexpr V RightLanding{.716,.343,0.};
    inline V aisle(int side){return side==1?RightLanding:Landing;}
    inline int side(V at){return at.x>.57?1:-1;}
    constexpr V Latch{.011,.127,1.047};
    constexpr V Hook{.351,-.122,1.028};
    inline V normal(){return {0.,std::sin(Incline),std::cos(Incline)};}
    inline V row(){return {0.,std::cos(Incline),-std::sin(Incline)};}
    inline V face(int i){return {ConsoleX[i],ConsoleY,ConsoleZ};}
    inline V fob(double u)
    {
        const V P=face(3);
        const double eject=smooth(4.*u),forward=smooth((u-.18)*2.3),lower=smooth((u-.562)/.438);
        return P+normal()*(.052*eject)+V{.068*forward,.072*forward,-.167*lower};
    }
    inline V clip(double amount)
    {
        // Slide the steel tongue out of the clasp before moving across it.
        const V start=Hook-V{.021,0.,0.}*smooth(amount/.184);
        const double t=smooth((amount-.184)/.816);
        return start*(1.-t)+Latch*t+V{0.,.064,.076}*(4.*t*(1.-t));
    }
    // A soft 660 mm safety lead. Preserve both ferrule tangents. Under
    // tension allow a little extension, under gravity solve the slack at
    // the same 27 links that the renderer actually draws.
    struct Lead
    {
        V key,b,h,k;
        double sag=0.;
        V point(double part)const
        {
            const double q=1.-part;
            return key*(q*q*q)+h*(3.*q*q*part)+k*(3.*part*part*q)+b*(part*part*part)
                -V{0.,0.,sag*16.*part*part*q*q};
        }
        double length()const
        {
            V a=key;double total=0.;
            for(int i=1;i<=Links;++i)
            {
                const V p=point(double(i)/Links);
                total+=std::sqrt((p-a).sq());
                a=p;
            }
            return total;
        }
        Lead(double u,double on)
        {
            key=fob(u)+normal()*.014;b=clip(on);
            h=key+V{-.007,.065,.132};k=b+V{-.078,.142,-.061};
            const double over=length()-.660;
            const double target=.660+.5*(over+std::sqrt(over*over+.000036));
            double a=0.,c=.388;
            for(int i=0;i<12;++i)
            {
                sag=.5*(a+c);
                if(length()<target)a=sag;
                else c=sag;
            }
            sag=.5*(a+c);
        }
    };
    inline V lensNormal(){return {0.,std::cos(Pi*14./180.),std::sin(Pi*14./180.)};}
    inline V lensUp(){const auto n=lensNormal();return {0.,-n.z,n.y};}
    inline V lcd(){return V{0.,-.651,1.328}+lensNormal()*.02666;}
    inline V prompt(int id){return lcd()+V{id==Walk?-.111:.111,0.,0.}-lensUp()*.081;}
    inline bool zone(V q)
    {
        return q.x>=-1.035 && q.x<=1.01 && q.y>=-.035 && q.y<=1.575 &&
               q.z>1.11 && q.z<1.93 && q.sq()-q.z*q.z<2.52;
    }
    inline int pick(V eye,V direction,double& distance,double pulled,bool rider)
    {
        int hit=-1;
        auto plane=[&](V center,V n,double taut,int id,double u,double v,bool round)
        {
            const double den=direction.dot(n);
            if(den>-.07)return;
            const V offset=center-eye;
            const double t=offset.dot(n)/den;
            if(t<.04 || t>=distance || t>taut)return;
            const V d=direction*t-offset;
            if(round?d.sq()>u*u:(std::abs(d.x)>u || d.sq()-d.x*d.x>v*v))return;
            distance=t;hit=id;
        };
        for(int i=0;i<6;++i)
        {
            const bool magnet=i==3;
            const V point=(magnet?fob(pulled):face(i))+normal()*(magnet?.013:.0048);
            plane(point,normal(),1.54,Mains+i,magnet?.033:i==0?.022:.027,.024,true);
        }
        if(rider)
        {
            for(int id:{Walk,RunFast})plane(prompt(id),lensNormal(),1.23,id,.085,.022,false);
        }
        else
        {
            // Access via the rear half of a stationary belt. The front is
            // protected by the handrails and console mast.
            plane({0.,.577,.181},{0.,0.,1.},1.94,Board,.257,.296,false);
        }
        return hit;
    }
    inline bool approach(V at)
    {
        return std::abs(at.x)>.624 && at.y>.188 && at.y<.966;
    }
    inline OBB deck(){return {{0.,.116,1.015},{.273,.813,.839}};}
    inline bool intercept(int sideChoice,const OBB& item)
    {
        // The tread is 180 mm above the slab. Step back before traversing
        // the 190 mm foot rails to the floor. Never use the bed as a floor
        // in general walking mode, nor walk through the console stanchions.
        if(!sideChoice)return QClear::clearance(deck(),item)<.002;
        const V anchor=aisle(sideChoice);
        const OBB turn={{0.,(anchor.y+EyePoint.y)*.5,1.057},{.172,(anchor.y-EyePoint.y)*.5+.172,.884}};
        const OBB cross={{anchor.x*.5,anchor.y,1.057},{std::abs(anchor.x)*.5+.172,.172,.884}};
        const OBB foot={{anchor.x,anchor.y,.951},{.172,.172,.948}};
        return QClear::clearance(turn,item)<.002 || QClear::clearance(cross,item)<.002 ||
               QClear::clearance(foot,item)<.002;
    }
}
