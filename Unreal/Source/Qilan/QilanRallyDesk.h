#pragma once
#include "QilanRallyMatch.h"

namespace QRally
{
    constexpr V Desk{-.976,1.153,.043};
    constexpr double Sine=-.4694715627858908,Cosine=.882947592858927;
    constexpr V PanelBack{0.,Cosine,Sine},PanelOut{0.,-Sine,Cosine};
    constexpr int Pads=6;
    constexpr int Labels[Pads]={Join,Hold,Depart,Lights,Practice,Reset};
    constexpr double SegmentMove=.00320;
    inline V centre(int i)
    {
        return Desk+V{.074*((i%3)-1),0.,0.}+PanelBack*((i<3?1.:-1.)*.0316)+PanelOut*.00352;
    }
    inline int physical(int button)
    {
        if(button==Strike || button==Port || button==Centre || button==Starboard)return 0;
        for(int i=0;i<Pads;++i)if(Labels[i]==button)return i;
        return -1;
    }
    inline int digit(int number,int index)
    {
        // Bit order follows the six static sockets, from the hundreds drum
        // to the ones. Keep two places visible before the first deuce.
        constexpr int code[]={0x5f,0x0c,0x79,0x7c,0x2e,0x76,0x77,0x4c,0x7f,0x7e};
        if(index%3==0 && number<100)return 0;
        return code[(number/(index%3==0?100:index%3==1?10:1))%10];
    }
    inline bool lit(const Score& s,int offset,bool stems)
    {
        const int per=stems?4:3,d=offset/per;
        const int bit=offset%per+(stems?0:4);
        return !!(digit(d<3?s.us:s.them,d)&(1<<bit));
    }
    inline bool area(V eye)
    {
        return eye.z>.31 && eye.z<1.21 && eye.x>-1.945 && eye.x<.993 &&
               eye.y>.77 && eye.y<3.476;
    }
    inline int pick(V eye,V ray,double& limit,bool present,const Pose& bat)
    {
        int key=-1;
        auto strike=[&](int id,V p,V up,V u,double w,double h,bool round)
        {
            const double den=ray.dot(up);
            if(round?std::abs(den)<.08:den>-.1)return;
            const double d=(p-eye).dot(up)/den;
            if(d<.035 || d>2.135 || d>=limit)return;
            const V b=ray*d+eye-p;
            const double dx=b.dot(u)/w,dy=b.dot(up.cross(u))/h;
            if(round ? dx*dx+dy*dy>1. : (std::abs(dx)>1. ||std::abs(dy)>1.))return;
            limit=d;key=id;
        };
        for(int i=0;i<Pads;++i)
        {
            const int label=i==0 && present?Strike:Labels[i];
            strike(label,centre(i),PanelOut,{1.,0.,0.},.032,.025,false);
        }
        if(present)strike(Strike,bat.p,bat.normal,bat.handle,.088,.085,true);
        return key;
    }
    inline QClear::OBB reach(int place)
    {
        if(place==0)return {{0.,2.598,.206},{.183,.183,.963}};
        return {{std::abs(Aisle.x)*place,Aisle.y,.194},{.186,.183,.953}};
    }
    inline bool occupied(int place,const QClear::OBB& object)
    {
        if(QClear::clearance(reach(place),object)<.001)return true;
        if(!place)return false;
        const V dir=reach(0).c-reach(place).c;
        QClear::Hit touch;
        QClear::sweep(reach(place),dir,object,.001,touch);
        return touch.blocked;
    }
    inline bool tableBusy(const QClear::OBB& body)
    {
        return QClear::clearance({{0.,0.,.38},{.757,1.366,.378}},body)<.003 ||
               QClear::clearance({{0.,-2.057,.011},{1.226,.563,.59}},body)<.001;
    }
    template <typename Char>
    inline bool parseShot(const Char* input,Aimpoint& target)
    {
        constexpr char prefix[]="rally_s_";
        const Char* q=input;
        for(const char c:prefix)
        {
            if(c==0)break;
            if(*q!=c)return false;
            ++q;
        }
        int v[2]={};
        for(int i=0;i<2;++i)
        {
            const Char* first=q;
            while(*q>='0' && *q<='9')
            {
                if(q-first>=4)return false;
                v[i]=10*v[i]+int(*q-'0');++q;
            }
            if(q==first || v[i]>1000)return false;
            if(!i && *q!='_')return false;
            if(!i)++q;
        }
        if(*q)return false;
        target={v[0]*.002-1.,v[1]*.001};
        return true;
    }
    // The preference travels with one return. Do not keep an action queued:
    // a late command must never change an opponent stroke or a new service.
    template <typename Char>
    inline int parseStroke(const Char* input,Aimpoint& target)
    {
        constexpr char lead[]="rally_";
        const Char* q=input;
        for(char c:lead)
        {
            if(!c)break;
            if(*q!=c)return 0;
            ++q;
        }
        const int kind=(*q=='t')?1:(*q=='c')?2:0;
        if(!kind || q[1]!='_')return 0;
        q+=2;
        const auto same=[q](const char* name)
        {
            const Char* p=q;
            while(*name)if(*p++!=*name++)return false;
            return !*p;
        };
        if(same("hit"))target={0.,.471};
        else if(same("left"))target={-.826,.673};
        else if(same("right"))target={.826,.673};
        else
        {
            // Reuse parseShot's exact four-digit 0..1000 limit for taps.
            // 8 prefix, 4 lane, underscore, 4 depth, NUL.
            Char canonical[18]{};
            int i=0;
            for(;i<17 && input[i];++i)canonical[i]=input[i];
            if(input[i])return 0;
            canonical[6]=Char('s');
            if(!parseShot(canonical,target))return 0;
        }
        return kind;
    }
}
