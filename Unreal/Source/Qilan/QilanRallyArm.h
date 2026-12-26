#pragma once
#include "QilanRallyMatch.h"

// In the fixed B2 court frame, metres. The grip follows the collision pose
// exactly. Only the sleeve beyond the cuff is allowed to bend at the elbow.
namespace QRally
{
    struct SleevePath
    {
        V wrist{},roll{},base{},fore{},upper{};
        static V from(const Pose& f,V local)
        {
            return f.handle*local.x+f.normal.cross(f.handle)*local.y+f.normal*local.z;
        }
        static V midway(V a,V b,double u){return unit(mix(a,b,u),a);}
        static V bottom(V forward,V up,double vf){return unit(up+forward*vf)*(-1.);}
        static constexpr int Stations=56;
        SleevePath(const Pose& p,V below,bool left=false)
        {
            if(left)
            {
                wrist=p.p+from(p,{.0018,.0734,-.027});
                base=unit(from(p,{.032,1.,.046}));
                roll=p.normal;
            }
            else
            {
                wrist=p.p+from(p,{.118057,.017218,-.086438});
                base=unit(from(p,{.20135,.0697,-.97704}));
                roll=from(p,{.208,.972,.112});
            }
            roll=unit(roll-base*roll.dot(base));
            const V direction=left?unit({-.45,.802,-.386}):
                                   unit({.179-.089*bound(wrist.x,-1.,1.),.886,-.43});
            const double edge=(Seat-wrist).dot(below)+.083;
            const V out=unit(below+V{left?-.118:.118,0.,0.});
            fore=midway(midway(base,direction,.74),out,.87*ease((edge-.341)/.172));
            // Restrict the wrist angle; a high lob should not fold the cuff.
            constexpr double Limit=.48;
            if(base.dot(fore)<Limit)
            {
                const V across=unit(fore-base*base.dot(fore),roll);
                fore=unit(base*Limit+across*std::sqrt(1.-Limit*Limit));
            }
            upper=unit({left?-.162:.162,.975,.174});
            const double need=bound((edge-.074*base.dot(below)-.195*fore.dot(below))/.322,0.,.999);
            if(upper.dot(below)<need)
                upper=below*need+unit(upper-below*upper.dot(below))*std::sqrt(1.-need*need);
        }
        V tangent(double x)const
        {
            return midway(midway(base,fore,ease((x-.036)/.092)),upper,ease((x-.193)/.138));
        }
        struct Band{V p,a,b,d;double h,rx,ry,width;};
        void bands(Band* out)const
        {
            constexpr V node[]={{.0305,.865,0.},{.036,.962,0.},{.042,1.081,0.},
                {.050,1.14,0.},{.059,1.16,0.},{.071,1.12,0.},{.083,1.198,0.},
                {.096,1.173,0.},{.118,1.216,0.},{.135,1.277,0.},{.187,1.409,0.},
                {.233,1.414,0.},{.258,1.36,0.},{.274,1.44,0.},{.320,1.51,0.},
                {.427,1.667,0.},{.514,1.845,0.},{.591,1.9,0.},{.592,1.73,0.},{.593,.54,0.},{.5937,.01,0.}};
            V v=roll,w=wrist;
            double last=0.;
            int k=0;
            for(int i=0;i<Stations;++i)
            {
                const double x=i==0?.0305:i==1?.036:i<20?.042+.0055*(i-2):
                              i<44?.143+.00885*(i-20):i<53?.355+.0295*(i-44):node[i-35].x;
                while(k<19&&node[k+1].x<x)++k;
                const double size=mix(node[k],node[k+1],bound((x-node[k].x)/(node[k+1].x-node[k].x))).y;
                w=w+tangent(.5*(x+last))*(x-last);
                const V axis=tangent(x);
                v=unit(v-axis*axis.dot(v),roll);
                const double cuff=ease((x-.04)/.25);
                out[i]={w,v,axis.cross(v),axis,x,.0293+.0031*cuff,.0366-.0036*cuff,size};
                last=x;
            }
        }
        static V vertex(const Band& b,double c,double s,double theta)
        {
            const double x=b.h;
            const V span=b.a*(b.rx*c)+b.b*(b.ry*s);
            const double crumple=std::exp(-((x-.08)*(x-.08))/.003481);
            const double bend=std::exp(-((x-.263)*(x-.263))/.004761);
            const double bias=ease((x-.036)/.023)*(1.-ease((x-.561)/.03));
            const double height=bias*(.0038*std::cos(3.*theta+35.*x)+.004*s)+.0015*c;
            const double ripple=bias*(.017*std::sin(5.*theta+21.*x)+.009*std::cos(3.*theta-12.*x)
                +crumple*(.048*std::sin(157.*x+3.4*s+1.2*c)+.04*std::cos(84.*x-3.*c-.6*s))
                +bend*(.057*std::sin(118.*x+2.1*s)+.039*std::cos(220.*x+2.75*c)));
            return b.p+span*(b.width+ripple)+b.d*height;
        }
    };
}
