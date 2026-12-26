// Continuous separating-axis test for a translating oriented box.
// Same small kernel drives grab constraints, sliding doors and the bench test.
// Units are cm, centre-relative axes are orthonormal. No global tolerances.
#pragma once
#include <cmath>
namespace QClear
{
    struct V
    {
        double x=0.,y=0.,z=0.;
        V operator+(const V& b)const{return {x+b.x,y+b.y,z+b.z};}
        V operator-(const V& b)const{return {x-b.x,y-b.y,z-b.z};}
        V operator*(double t)const{return {x*t,y*t,z*t};}
        double dot(const V& b)const{return x*b.x+y*b.y+z*b.z;}
        double sq()const{return dot(*this);}
        V cross(const V& b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    };
    struct OBB
    {
        V c,half;
        V a[3]={{1,0,0},{0,1,0},{0,0,1}};
        double extent(const V& n)const
        {
            return half.x*std::abs(a[0].dot(n))+half.y*std::abs(a[1].dot(n))+half.z*std::abs(a[2].dot(n));
        }
    };
    struct Hit
    {
        double t=1.;
        V normal;
        bool blocked=false;
    };
    struct Clip
    {
        double lo=-1.e20,hi=1.e20,gap=-1.e20;
        V enter,nearAxis;
        const OBB &a,&b;
        V d,p;
        double pad;
        explicit Clip(const OBB& A,const OBB& B,V D,double P):a(A),b(B),d(D),p(A.c-B.c),pad(P){}
        bool test(V n,bool justGap)
        {
            const double n2=n.sq();
            if(n2<1.e-12)return true;
            n=n*(1./std::sqrt(n2));
            const double r=a.extent(n)+b.extent(n)+pad;
            const double s=p.dot(n),v=d.dot(n),g=std::abs(s)-r;
            if(g>gap){gap=g;nearAxis=n*(s<0.?-1.:1.);}
            if(justGap)return true;
            if(std::abs(v)<1.e-9)return g<=1.e-8;
            const double dir=v>0.?-1.:1.;
            const double begin=(dir*r-s)/v,end=(-dir*r-s)/v;
            if(begin>lo){lo=begin;enter=n*dir;}
            if(end<hi)hi=end;
            return lo<=hi+1.e-9 && hi>0. && lo<=1.;
        }
        bool axes(bool justGap)
        {
            for(int i=0;i<3;++i)
                if(!test(a.a[i],justGap) || !test(b.a[i],justGap))return false;
            for(const V& x:a.a)for(const V& y:b.a)
                if(!test(x.cross(y),justGap))return false;
            return true;
        }
        bool constrain(Hit& hit)
        {
            if(!axes(false))return false;
            // Permit the initial lift or a tangent slide over a support.
            // Treat a pre-existing shallow contact only as a one-way stop.
            const bool touching=gap<=1.e-7;
            V n=touching?nearAxis:enter;
            if(n.dot(d)>=-1.e-8)return false;
            const double seconds=touching?0.:lo;
            if(seconds<0. || seconds>hit.t)return false;
            hit={seconds,n,true};
            return true;
        }
    };
    inline double clearance(const OBB& a,const OBB& b)
    {
        Clip r(a,b,{},0.);
        r.axes(true);
        return r.gap;
    }
    inline void sweep(const OBB& a,V delta,const OBB& b,double margin,Hit& nearest)
    {
        const double scale=std::sqrt(a.half.sq())+std::sqrt(b.half.sq())+margin*2.+.03;
        const V diff=b.c-a.c;
        const double dd=delta.sq();
        const double t=dd>1.e-15?diff.dot(delta)/dd:0.;
        if((diff-delta*(t<=0.?0.:t>nearest.t?nearest.t:t)).sq()>scale*scale)return;
        Clip r(a,b,delta,margin);
        r.constrain(nearest);
    }
    // Clip successively against independent supports. Absorb only the component
    // into a surface. The hand can still pull parallel to a wall or a tabletop.
    template<typename Query>
    V slide(OBB a,V target,double margin,Query query,bool& stopped)
    {
        V shift=target-a.c;
        for(int i=0;i<4 && shift.sq()>1.e-9;++i)
        {
            Hit hit;
            query(a,shift,margin,hit);
            if(!hit.blocked)return a.c+shift;
            stopped=true;
            const double u=hit.t>1.e-6?hit.t-1.e-6:0.;
            a.c=a.c+shift*u;
            V remain=shift*(1.-u);
            shift=remain-hit.normal*remain.dot(hit.normal);
        }
        return a.c;
    }
}
