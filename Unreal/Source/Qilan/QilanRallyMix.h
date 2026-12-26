#pragma once
#include "QilanRallyPcm.h"

namespace QRallyPcm
{
    // Metres. Dimensions at the exposed finishes, not the structure.
    // The per-face pressure coefficients are tuned, not measured absorption.
    struct RoomArrival
    {
        int plane=0,frame=0;
        double fraction=0.,gain=0.,pan=0.,cut=0.,left=0.,right=0.,pole=0.,filter=0.,prior=0.;
    };
    struct CourtRoom
    {
        RoomArrival paths[13]{};
        int count=0;
        static bool inside(V p)
        {
            return p.x>=21.09 && p.x<=28.41 && p.y>=-1.79 && p.y<=2.91 && p.z>=-7.06 && p.z<=-3.86;
        }
        static bool table(V p)
        {
            return p.x>23.38 && p.x<26.12 && p.y>-.2025 && p.y<1.3225;
        }
        static bool crosses(V a,V b)
        {
            // A path to the sports floor cannot go through the board.
            constexpr double lo[]={23.38,-.2025,-6.295};
            constexpr double hi[]={26.12,1.3225,-6.27};
            double enter=1.e-5,leave=1.-1.e-5;
            for(int j=2;j>=0;--j)
            {
                const double start=axis(a,j),step=axis(b,j)-start;
                if(std::abs(step)<1.e-9)
                {
                    if(start<=lo[j] || start>=hi[j])return false;
                    continue;
                }
                const double u=(lo[j]-start)/step,v=(hi[j]-start)/step;
                enter=std::max(enter,std::min(u,v));leave=std::min(leave,std::max(u,v));
                if(leave<=enter)return false;
            }
            return true;
        }
        static double axis(V p,int k){return k==0?p.x:(k==1?p.y:p.z);}
        static V patch(V p,int k,double v)
        {
            if(!k)p.x=v;
            else if(k==1)p.y=v;
            else p.z=v;
            return p;
        }
        static bool opening(V p)
        {
            return p.y>2.86 && p.x>21.815 && p.x<23.205 && p.z< -4.58;
        }
        void prepare(V p,Listener ear)
        {
            const V e=ear.metres;
            const double d=std::sqrt((p-e).sq());
            count=0;
            if(!inside(p)||!inside(e)||d<.06)return;
            constexpr double planes[]={21.137,28.363,-1.743,2.863,-7.03,-3.91,-6.27};
            constexpr double ratio[]={.448,.484,.428,.425,.629,.371,.237};
            constexpr double hz[]={3280.,3760.,3090.,3120.,4670.,2680.,5490.};
            for(int i=0;i<13;++i)
            {
                const bool twice=i>=7;
                const int f=twice?i-7:i,k=std::min(f/2,2);
                const double origin=axis(p,k),listen=axis(e,k);
                double h=planes[f];
                if(f==2 && !twice && origin> -1.661 && listen> -1.661)
                {
                    const V test=p+(e-p)*((origin+1.661)/(origin+listen+3.322));
                    if(test.x>=22.84 && test.x<=26.78 && test.z>=-5.89 && test.z<=-4.78)h=-1.661;
                }
                if((origin-h)*(listen-h)<=0. || std::abs(origin-h)<.002 ||
                    (f==6 && (origin<=h+.012 || listen<=h)))continue;
                const int other=f==6?6:(f^1);
                const double first=2.*h-origin;
                const double image=twice?2.*planes[other]-first:first;
                const V source=patch(p,k,image);
                const double base=image-listen,length=std::sqrt((source-e).sq());
                if(std::abs(base)<1.e-6 || length<=d+.023 || length-d>20.)continue;
                const double u=std::abs((origin-h)/base);
                V a=patch(p+(e-p)*u,k,h),b=a;
                double pressure=ratio[f],cut=hz[f];
                if(twice)
                {
                    b=patch(e+(p-e)*std::abs((listen-planes[other])/base),k,planes[other]);
                    if(opening(b)||crosses(a,b))continue;
                    pressure*=ratio[other]*.81;
                    cut=std::min(cut,hz[other])*.757;
                }
                if(opening(a))continue;
                if(f==6)
                {
                    if(!table(a))continue;
                    // Keep the sub-millisecond path below the dry attack.
                    pressure*=.27+.73*sat((length-d)*2.8);
                }
                else if(crosses(p,a)||crosses(b,e))continue;
                if(f==2 && h> -1.7)
                {
                    pressure=.53;
                    cut=4030.;
                }
                RoomArrival& r=paths[count++];
                const double blend=(twice?.498:.339)*pressure*std::sqrt((1.+.238*d*d)/(1.+.238*length*length));
                const double delay=Rate*(length-d)/343.;
                const auto delta=source-e;
                const double pan=.79*(delta.y*std::cos(ear.yawRadians)-delta.x*std::sin(ear.yawRadians))/(.21+length);
                r={i,int(delay),delay-int(delay),blend,pan,cut};
                r.left=blend*std::cos(Tau*.125*(1.+pan));
                r.right=blend*std::sin(Tau*.125*(1.+pan));
                r.pole=1.-std::exp(-Tau*cut/Rate);
            }
        }
    };

    // No audio callback, timers, retained PCM pointers or permanent stream.
    // A whole simulation tick is pre-mixed into one bounded stereo packet.
    class Mixer
    {
        struct Slot {const QRally::Impact* event=nullptr;int start=0;};
        static constexpr int Tail=4048;
        static_assert(MaxFrames>=int((.082+20./343.)*Rate)+LongFrames+Tail+513);
        Bank Clips;
        Pulse Source;
        float Stereo[2*MaxFrames]{};
        std::int16_t Output[2*MaxFrames]{};
        std::uint64_t Consumed=0;

        void add(const Voice& v,int start,int cluster,V origin,Listener ear)
        {
            const double level=.38*v.amplitude/std::pow(double(cluster),.78);
            const double angle=Tau*.125*(1.+v.pan);
            const double left=level*std::cos(angle),right=level*std::sin(angle);
            // Web Audio lowpass Q is in dB. Preserve the V3 source filter.
            const double w=Tau*v.cutoff/Rate,cs=std::cos(w);
            const double a=std::sin(w)/(2.*std::pow(10.,.58/20.)),q=1./(1.+a);
            const double b0=(1.-cs)*.5*q,b1=2.*b0,a1=-2.*cs*q,a2=(1.-a)*q;
            // Early reflections use the exposed B2 surfaces. Direct sound
            // keeps its original arrival. Fade the older, diffuse return
            // very slightly when a specular path is actually present.
            CourtRoom scene;
            scene.prepare(origin,ear);
            const double tail=scene.count?.86:1.;
            double z1=0.,z2=0.,soft=0.;
            for(int i=0;i<v.frames;++i)
            {
                const double x=Source.data[i],y=b0*x+z1;
                z1=b1*x-a1*y+z2;z2=b0*x-a2*y;
                const int d=2*(start+i);
                Stereo[d]+=float(y*left);Stereo[d+1]+=float(y*right);
                for(int j=0;j<scene.count;++j)
                {
                    auto& ray=scene.paths[j];
                    const double prior=ray.filter;
                    ray.filter+=ray.pole*(y-ray.filter);
                    const double val=level*(ray.filter+ray.fraction*(prior-ray.filter));
                    const int tap=d+2*ray.frame;
                    Stereo[tap]+=float(val*ray.left);
                    Stereo[tap+1]+=float(val*ray.right);
                }
                // Short, diffuse stereo return. The browser uses a full
                // convolution bus. Here the same send drives sparse early
                // reflections only, avoiding a global submix or new effects.
                soft+=.47*(y-soft);
                const double s=soft*v.room*level*tail;
                Stereo[d+2*661]   +=float(s*.015);Stereo[d+2*719+1] -=float(s*.016);
                Stereo[d+2*1149]  -=float(s*.048);Stereo[d+2*1237+1]+=float(s*.045);
                Stereo[d+2*1627]  +=float(s*.040);Stereo[d+2*1711+1]-=float(s*.043);
                Stereo[d+2*2243]  -=float(s*.029);Stereo[d+2*2121+1]+=float(s*.031);
                Stereo[d+2*3031]  +=float(s*.024);Stereo[d+2*3157+1]-=float(s*.021);
                Stereo[d+2*3797]  -=float(s*.017);Stereo[d+2*3923+1]+=float(s*.016);
            }
        }
    public:
        int contacts=0;
        const std::int16_t* pcm() const{return Output;}
        int render(const QRally::ImpactLog& log,std::uint64_t before,Listener ear)
        {
            contacts=0;
            const std::uint64_t head=log.impactId;
            if(head<=before||head<=Consumed)return 0;
            before=std::max(before,Consumed);Consumed=head;
            if(!finite(ear.metres)||!std::isfinite(ear.yawRadians)||!std::isfinite(log.impactTime))return 0;
            constexpr std::size_t Capacity=sizeof(log.impacts)/sizeof(log.impacts[0]);
            static_assert(Capacity==12);
            Slot slots[Capacity]{};
            int count=0;
            const std::uint64_t fresh=std::min<std::uint64_t>(head-before,Capacity);
            for(std::uint64_t offset=fresh;offset>0;--offset)
            {
                const auto id=head-offset+1;
                const auto& e=log.impacts[(id-1)%Capacity];
                const double age=log.impactTime-e.time;
                if(id!=e.id||!std::isfinite(age)||age<-.005||age>.24||e.time<0.||
                   int(e.kind)<1||int(e.kind)>10||!finite(e.p)||!std::isfinite(e.normal)||e.normal<=0.||
                   !std::isfinite(e.tangent)||e.tangent<0.||!std::isfinite(e.offset)||e.offset<0.)continue;
                if(count&&e.time<slots[count-1].event->time)continue;
                const double dist=std::sqrt((QRally::world(e.p)-ear.metres).sq());
                if(!(dist<=20.))continue;
                slots[count++]={&e,int(std::lround(Rate*dist/343.))};
            }
            if(!count)return 0;
            const double first=slots[0].event->time;
            const double span=slots[count-1].event->time-first;
            const double scale=span>.08?.08/span:1.;
            int extent=0;
            for(int j=0;j<count;++j)
            {
                slots[j].start+=int(std::lround((.002+scale*(slots[j].event->time-first))*Rate));
                extent=std::max(extent,slots[j].start+LongFrames+Tail);
            }
            if(extent>MaxFrames)return 0;
            std::fill_n(Stereo,2*extent,0.f);
            int used=0;
            for(int j=0;j<count;++j)
            {
                const auto v=Source.make(Clips,*slots[j].event,ear);
                if(!v.id)continue;
                int cluster=0;
                for(int m=0;m<count;++m)
                    if(std::abs(slots[j].start-slots[m].start)<384)++cluster;
                add(v,slots[j].start,cluster,QRally::world(slots[j].event->p),ear);
                used=std::max(used,slots[j].start+v.frames+Tail);
                ++contacts;
            }
            if(!used)return 0;
            // 512 stereo frames = one 1024-sample procedural callback.
            // Clear padding so an old packet cannot leak into the last block.
            const int frames=(used+511)&~511;
            for(int i=0;i<2*used;++i)Output[i]=std::int16_t(std::lround(
                std::clamp(double(Stereo[i]),-.94,.94)*32767.));
            std::fill(Output+2*used,Output+2*frames,std::int16_t(0));
            return frames;
        }
    };
}
