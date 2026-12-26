#pragma once
#include "QilanMist.h"
#include "QilanBrowning.h"

// Release only the water already debited by the five-layer model. The latent
// budget uses simulated seconds; the attached wisp then drifts in real time.
// This drawing aid cannot add heat, remove mass a second time or affect play.
namespace QGrillMist
{
constexpr int N=5;
using V=QMist::FPoint;
inline V Vec(QBrowning::Point p){return {p.X,p.Y,p.Z};}
inline double Dot(V a,V b){return a.X*b.X+a.Y*b.Y+a.Z*b.Z;}
struct FEmitter
{
    QMist::FCloud Cloud;
    double Seconds=0.,Joules=0.,Strength=0.,Time=0.;
    V Port;
    void Accumulate(double step,double latent)
    {
        Seconds+=step;
        Joules+=std::max(0.,latent);
    }
    void Hide()
    {
        Strength=0.;
        if(Cloud.Valid || Cloud.Count)Cloud=QMist::FCloud{};
        Seconds=Joules=0.;
    }
    // The direction of release changes over the food rather than following
    // a fixed emitter at the centre of each skewer. Restrict it to columns
    // still driving off moisture. Dense meat vents at the nearest perimeter.
    void Locate(const QBrowning::Portion& item,const QBrowning::Pose& frame,int index)
    {
        const auto& cols=item.Cells();
        const int count=int(cols.size());
        if(!count)return;
        const int first=int(QMist::FCloud::Rand(std::floor(Time*5.47)+17.*index)*count);
        const int sign=frame.Z.Z>=0.?1:-1;
        auto release=frame.Base+frame.Z*(item.Half.Z*sign);
        for(int j=0;j<count;++j)
        {
            const auto& col=cols[(j+first)%count];
            const auto active=[&](int side)
            {
                const auto& s=col.S[side];
                return s.H.Plate>=0 && s.Moist>0. && s.Moist<s.Start && col.T[side?4:0]>=97.85;
            };
            if(!active(0) && !active(1))continue;
            auto local=col.Loc;
            local.Z=sign>0?col.High:col.Low;
            if(!item.Vegetable)local.X+=((local.X>=0.?1.:-1.)*item.Half.X-local.X)*.58;
            release=frame.At(local);
            break;
        }
        Port=Vec(release)+V{0.,0.,.24};
    }
    void Step(int index,const QBrowning::Portion& item,const QBrowning::Pose& frame,
              double dt,double cover,V eye,V facing,double wind)
    {
        const V to=Vec(frame.Base)-eye;
        const double r2=to.Norm2();
        if(dt<=0. || dt>.5 || cover>.245 || r2>=590.*590. || Dot(facing,to)<-28. ||
           frame.Base.X<1463. || frame.Base.X>1541. || frame.Base.Y<466. || frame.Base.Y>523. ||
           frame.Base.Z<836.3 || frame.Base.Z>854.)
        {
            Hide();
            return;
        }
        const double rate=Seconds>0.?Joules/(2257.*Seconds):0.;
        Seconds=Joules=0.;
        // At 0.01 g/s from one slice this is a faint, local ripple. The
        // thermal multiplier alone must not turn it into a white plume.
        const double target=(1.-std::exp(-rate/.0175))*(1.-QBoil::Smooth((cover-.037)/.208));
        Strength+=(target-Strength)*(1.-std::exp(-dt*(target>Strength?11.:4.8)));
        if(Strength<.0032 && target<.0032){Hide();return;}
        Time+=dt;
        if(target>.0001)Locate(item,frame,index);
        QMist::FSource s;
        const double breeze=.48+QBoil::Bound(wind,0.,2.);
        s.P=Port;s.Out={0.,0.,1.};
        s.Air={breeze*(2.37+1.48*std::sin(Time*.803)),breeze*(.76+.69*std::cos(Time*1.128)),.19};
        s.Range=std::sqrt(r2);s.Width=item.Vegetable?.68:1.03;
        s.Strength=Strength;s.Enable=true;s.Humidity=.42;
        Cloud.Step(s,dt,5+index);
    }
    double Opacity(const QMist::FDrop& d)const
    {
        if(!d.Live() || d.Opacity<.0001)return 0.;
        return std::min(.657,1.23*std::sqrt(d.Opacity))*QBoil::Smooth(Strength/.058);
    }
};
} // namespace QGrillMist
