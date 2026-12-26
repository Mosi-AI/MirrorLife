#pragma once
// Standalone C++20, game-thread only. Physical input is QRally::ImpactLog.
// One mixer per occupied local court. No I/O, threads or audio-device calls.
#include "QilanRallyFlight.h"
#include <array>
#include <cstddef>

namespace QRallyPcm
{
    constexpr int Rate=48000, LongFrames=6144, MaxFrames=18432;
    constexpr double Tau=6.2831853071795864769;
    using QRally::V;
    inline double sat(double x){return std::clamp(x,0.,1.);}
    inline bool finite(V p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
    struct Listener {V metres{};double yawRadians=0.;};
    struct Voice
    {
        std::uint64_t id=0;
        int kind=0,start=0,frames=0;
        double amplitude=0.,pan=0.,cutoff=0.,room=0.;
    };

    // CC0-1.0, el_boss, freesound.org/people/el_boss/sounds/628635/ and /628637/.
    // Same eighteen paired-rate, mu-law takes as the browser. The fixed-size data
    // are tiny enough to ship compiled in, with no cooked SoundWave dependency.
    class Bank
    {
        #include "QilanRallyTakes.inl"
        std::array<std::array<float,2976>,18> Decoded{};
        bool Ready[18]{};
        static int digit(char c)
        {
            if(c>='A'&&c<='Z')return c-'A';
            if(c>='a'&&c<='z')return c-'a'+26;
            if(c>='0'&&c<='9')return c-'0'+52;
            return c=='+'?62:63;
        }
    public:
        const auto& get(std::uint64_t id,bool bat,int take=0)
        {
            const double code=double(id)*.38196601125;
            const int index=(bat?0:9)+(take>=1 && take<=9?take-1:int(9.*(code-std::floor(code))));
            auto& data=Decoded[index];
            if(Ready[index])return data;
            float raw[1344]{};
            for(int i=0;i<448;++i)
            {
                const char* s=Encoded[index]+4*i;
                const int bytes=(digit(s[0])<<18)|(digit(s[1])<<12)|(digit(s[2])<<6)|digit(s[3]);
                for(int j=0;j<3;++j)
                {
                    const int q=((bytes>>(16-8*j))&255)-128;
                    raw[i*3+j]=float((q<0?-1.:1.)*(std::pow(256.,std::abs(q)/127.)-1.)/255.);
                }
            }
            std::copy_n(raw,480,data.begin());
            for(int i=384;i<2976;++i)
            {
                const double j=(i-384)/3.+480.;
                const int k=int(j);
                const double a=raw[k],b=k<1343?raw[k+1]:0.;
                const double tail=a+(b-a)*(j-k);
                data[i]=float(data[i]+(tail-data[i])*sat((i-384)/96.));
            }
            Ready[index]=true;
            return data;
        }
    };

    struct Pulse
    {
        std::array<float,LongFrames> data{};
        int length=0,kind=0;
        double tune=1.,sustain=1.;
        std::uint32_t seed=0;
        double noise()
        {
            seed=seed*1664525u+1013904223u;
            return seed/2147483648.-1.;
        }
        void mode(double hz,double amp,double ms)
        {
            const double w=Tau*hz*(tune+.005*noise())/Rate;
            if(amp==0.)return;
            const double d=std::exp(-1000./(Rate*ms*sustain)),a=2.*d*std::cos(w),b=d*d;
            double u=0.,z=amp*std::sin(w);
            const int stop=length==LongFrames?std::min(length,int(std::ceil(ms*Rate*.008))):length;
            for(int i=1;i<stop;++i)
            {
                data[i]=float(data[i]+z);const double h=a*z-b*u;u=z;z=h;
            }
        }
        void grain(double hz,double q,double amp,double ms,int skip=0)
        {
            if(amp<.001)return;
            const double w=Tau*hz*(1.+.046*noise())/Rate,h=std::sin(w)/(2.*q);
            const double a=2.*std::cos(w)/(1.+h),b=(1.-h)/(1.+h),c=h/(1.+h);
            const double d=std::exp(-1000./(Rate*ms)),lp=1.-std::exp(-w*(kind==4?1.06:1.82));
            double e=amp*std::sqrt(3./c)*((kind==1||kind==2)?.8:1.),u=0.,z=0.,f=0.,g=0.,s=0.;
            const int end=std::min(length,skip+int(std::ceil(7.*Rate*ms*.001)));
            for(int i=skip;i<end;++i)
            {
                const double r=noise(),m=c*(r-g)+a*z-b*u;
                s+=lp*(m-s);data[i]=float(data[i]+s*e);
                e*=d;u=z;z=m;g=f;f=r;
            }
        }
        static double sample(const std::array<float,2976>& clip,double j)
        {
            const int i=int(j);
            if(i>=2975)return 0.;
            return clip[i]+(double(clip[i+1])-clip[i])*(j-i);
        }
        Voice make(Bank& bank,const QRally::Impact& e,Listener ear)
        {
            static constexpr double Levels[]={0.,.45,.37,.39,.14,.21,.34,.28,.39,.32,.24};
            const int k=int(e.kind);
            if(!e.id||k<1||k>10||!finite(e.p)||!finite(ear.metres)||!std::isfinite(ear.yawRadians)||
               !std::isfinite(e.normal)||!std::isfinite(e.tangent)||!std::isfinite(e.offset)||
               e.normal<=0.||e.tangent<0.||e.offset<0.)return {};
            const V p=QRally::world(e.p),delta=p-ear.metres;
            const double dist=std::sqrt(delta.sq());
            if(!(dist<=20.))return {};
            const double n=std::min(e.normal,35.),slip=sat(e.tangent/(n+3.)),v=sat(n/12.),hard=sat((n-5.5)/5.);
            const bool brush=k==4||k==5,bat=k==1;
            const double touch=sat((n+.16*std::min(e.tangent,7.)*(brush?1.:bat?.5:.08))/(brush?5.:(k==2||k==7)?6.:11.));
            const double strength=std::pow(touch,.63);
            const double volume=1./(1.+.238*dist*dist);
            double amp=Levels[k]*strength*volume;
            if(amp<.00015)return {};
            const double side=std::abs(p.y-.56),end=std::abs(p.x-24.75),height=p.z+6.27;
            const bool frame=k==9&&side<.778&&end<1.39&&height<=.002&&height>-.76;
            const bool apron=frame&&height>-.116;
            const bool timber=frame&&!apron&&std::abs(side-.558)<.088&&std::abs(end-.944)<.079;
            const double post=sat((side-.42)*2.06);
            const double coupled=k==8?.66:k==3?.52:k==6?.38:brush?(k==5?.23:.094)*post:
                                 apron?.73:timber?.49:frame?.24:0.;
            length=(bat||k==2||coupled>.01)?LongFrames:(brush||k==6)?3456:2688;
            std::fill_n(data.begin(),length,0.f);
            kind=k;
            seed=std::uint32_t(e.id)*0x9e3779b1u ^ std::uint32_t(k)*0x85ebca6bu;
            // The training head is held in a clamp, unlike the home blade.
            const bool clamped=bat && p.x<24.75;
            tune=1.+.009*noise()+(clamped?.024:0.);
            sustain=(1.+.08*noise())*(clamped?.81:1.);
            // One unconstrained edge and a free corner have different modes.
            const double ex=sat((end/1.37-.60)*2.5),ey=sat((side/.7625-.60)*2.5);
            const double corner=k==2?ex*ey:0.,distal=sat(e.offset/.078);
            const double rim=bat?1.38*distal/(distal+.38):std::max(ex,ey);
            const double ratio=std::min(e.tangent,35.)/(.48*n+1.65);
            const double scrub=ratio*ratio/(1.+ratio*ratio);
            if(bat)
            {
                mode(190,.095,6);mode(648,-.12-.25*rim,5.4);
                mode(832,.62-.31*rim,6.3);mode(1040,.41-.13*rim,5.7);mode(1688,.12+.18*rim,3.2);
                grain(3220,1,.30+.22*v+.15*rim,.78);
            }
            else if(k==2)
            {
                mode(281,.22-.15*rim,8);mode(473,.31-.16*rim,6.8);
                mode(716,.138*corner,6.2);mode(1971,-.41*corner,4.9);
                mode(3082,.18*corner,2.8);
                mode(923,.19,4.6);mode(1395,-.27-.11*rim,4.3);mode(2270,.11+.17*rim,2.7);
                grain(3710,1,.28+.17*v+.13*rim,1.1);grain(1860,.72,.10*slip,2.4,15);
            }
            else if(k==3)
            {
                mode(492,.18,5);mode(1580,.37,4.2);mode(2760,-.26,3);
                grain(4380,1,.53,.93);grain(1860,1,.16*slip,2.5);
            }
            else if(brush)
            {
                if(k==5){mode(386,.21,8);mode(753,-.19,6);mode(1310,.135,4);}
                else{mode(211,.085,9);mode(424,.080,6);}
                grain(k==5?1470:807,.97,.26,k==5?3.8:5.4);
                grain(k==5?3030:1680,1.25,.040+.064*slip,6.3+3.*slip,36);
            }
            else if(k==6)
            {
                mode(722,.23,8);mode(2149,.30,10);mode(3360,-.16,6);mode(4910,.088,4);
                grain(4100,1,.42,.94);
            }
            else if(k==7)
            {
                mode(248,.14,5.9);mode(591,.23,4);mode(1131,-.16,3.5);mode(2410,.13,2);
                grain(2900,.94,.19+.24*v,.96);grain(1270,.75,.078*slip,3.2,18);
            }
            else if(k==8)
            {
                mode(308,.32,6);mode(641,.33,5);mode(1580,-.23,4);grain(2400,.82,.37,1.3);
            }
            else if(apron||timber)
            {
                mode(294,.17,7.5);mode(548,.22,5.3);mode(1432,-.13,4.9);
                grain(timber?2110:2790,.76,.22,1.3);
            }
            else if(k==9)
            {
                mode(427,.25,6);mode(886,-.21,6.7);mode(1870,.32,7.4);mode(3240,.16,5);
                grain(3560,1,.40,1);
            }
            else
            {
                mode(185,.13,8);mode(573,.18,5);mode(941,-.10,3);
                grain(1680,.8,.27,1.6);grain(3230,.84,.14,1.4);
            }
            if(bat||k==2)
            {
                const auto& clip=bank.get(e.id,bat,e.take);
                const double step=.5*(tune+.028*(v-.42)+.017*rim);
                const double body=bat?1.315-.59*rim-.135*scrub-.076*v:1.53-.54*rim-.294*scrub-.30*corner;
                const double top=bat?.625+.415*v+.23*rim+.123*scrub:.417+.224*rim+.22*v+.30*scrub+.296*corner;
                // Recover recorded attack detail and ease back the bank's 15-45 ms taper.
                const double lift=sat(1.15-top);
                double previous=0.,low=0.;
                for(int i=0;i<length;++i)
                {
                    const double r=sample(clip,i*step);low+=.114*(r-low);
                    const double tone=low*body+(r-low+lift*(r-previous))*top;
                    previous=r;
                    data[i]=float(tone*(1.+2.7*sat((i-720)/1440.))+data[i]*(bat?.15+.18*rim:.30-.13*rim+.132*corner));
                }
                if(bat){grain(2450,.85,.253*slip,4.45,12);grain(3950,1.1,.246*rim,1.4,7);}
                else if(scrub>0.)grain(2770,.76,.167*scrub,2.5+1.8*scrub,24);
            }
            if(coupled>.01)
            {
                const auto& clip=bank.get(e.id,k==8);
                const double amount=coupled*(.48+.52*strength),cutoff=k==8?.21:apron?.24:.15;
                double low=0.;
                for(int i=0;i<length;++i)
                {
                    low+=cutoff*(sample(clip,i*.5*tune)-low);
                    data[i]=float(data[i]+low*amount*sat(i/158.));
                }
            }
            if(!brush)grain(10200,2.6,(bat?.257:.267)*hard,.57,7);
            double peak=.01,avg=0.;
            for(int i=0;i<length;++i)
            {
                avg+=.009*(data[i]-avg);
                data[i]=float((data[i]-avg)*std::min({1.,i/5.,(length-1-i)/144.}));
                peak=std::max(peak,std::abs(double(data[i])));
            }
            for(int i=0;i<length;++i)data[i]=float(data[i]/peak);
            // Match the browser's short slip bed after the first 24 samples.
            // Bounded residual keeps normalised peaks and attack timing intact.
            if((bat||k==2)&&e.tangent>0.)
            {
                const double speed=std::min(e.tangent,35.)/(.67*n+2.25);
                const double shear=speed*speed/(1.+speed*speed),load=n/(n+1.7);
                const int count=94+int(std::floor((bat?254.:286.)*shear));
                const double levelSlip=(bat?1.58:2.02)*load*shear;
                seed=std::uint32_t(e.id)*0x85ebca6bu ^ std::uint32_t(k)*0x9e3779b1u;
                double fast=0.,slow=0.,band=0.;
                for(int j=1;j<count;++j)
                {
                    const int i=j+23;
                    const double r=noise(),s=data[i],u=1.-double(j)/count;
                    fast+=(bat?.55:.492)*(r-fast);
                    slow+=(bat?.16:.11)*(r-slow);
                    band+=(bat?.65:.55)*(fast-slow-band);
                    const double d=levelSlip*band*u*u*std::min(1.,j/18.);
                    data[i]=float(s+(1.-s*s)*d/(1.+2.*std::abs(d)));
                }
            }
            // Match the browser's 0.1 mm grid below the folded net tape.
            // Only the cloth timbre changes. Do not synthesize a tape event.
            if(k==4 && end<.00125 && side<.87945)
            {
                const int h=int(std::lround(height*10000.));
                if(h>1335 && h<=1375)
                {
                    const double amount=.02*(h-1335);
                    double a=0.,b=0.,c=0.,trim=0.;
                    // Fix unit peaks, then solve sum((v-trim*u)^2)=sum(x^2).
                    for(int pass=0;pass<2;++pass)
                    {
                        double slow=0.,fast=0.;
                        for(int i=0;i<length-1;++i)
                        {
                            const double x=data[i],w=1.-x*x,u=w*x;
                            slow+=.16*(x-slow);fast+=.6*(x-fast);
                            const double shaped=x+w*std::clamp(amount*(fast-slow),-.45,.45);
                            if(pass)data[i]=float(shaped-trim*u);
                            else{a+=u*u;b+=shaped*u;c+=shaped*shaped-x*x;}
                        }
                        if(!pass)
                        {
                            const double d=b*b-a*c;
                            if(!(d>0. && b>c && c>0.))break;
                            trim=c/(b+std::sqrt(d));
                        }
                    }
                }
            }
            // Keep the same 20 ms estimate and single voice gain as the browser.
            if(bat||k==2)
            {
                double low=0.,energy=0.;
                for(int i=0;i<960;++i)
                {
                    const double x=data[i];low+=.2*(x-low);
                    const double high=x-low;energy+=x*x+1.5*high*high;
                }
                const double balance=std::cbrt((bat?42.24:38.4)/std::max(energy,1.e-12));
                amp*=std::min({1.09,1./std::max(.5,strength),std::max(.78,balance)});
            }
            const double pan=.79*(delta.y*std::cos(ear.yawRadians)-delta.x*std::sin(ear.yawRadians))/(.21+dist);
            const double cutoff=14500.*std::exp(-.043*dist);
            return {e.id,k,int(std::lround(Rate*dist/343.)),length,amp,pan,cutoff,
                    .255+(.12+.26*strength)*sat(1.-volume)};
        }
    };
}
