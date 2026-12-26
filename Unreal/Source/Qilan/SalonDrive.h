#pragma once
#include "PortDrive.h"

// Television cabinet. Each end has a physical coupler. The box feeds HDMI 1,
// HDMI 2 is reserved for a console, and the PC terminates on HDMI 3.
namespace QSalonDrive {
constexpr unsigned TvBox=1u, Reserved=2u, TvPc=4u, TvNet=8u, BoxOut=16u, BoxNet=32u;
constexpr unsigned Android=TvBox|TvNet|BoxOut|BoxNet;
constexpr unsigned Affected=TvPc|Android;
constexpr unsigned Full=63u;
struct Rack {
    QPortDrive::Jack j[6];
    unsigned goal=0;
    bool open=false;
    double phase=0.;
    void Reset(unsigned bits){
        goal=bits&Full;
        phase=0.;open=false;
        for(int i=0;i<6;++i)j[i].Reset(QilanSignals::Ports[i].media,(goal&(1u<<i))!=0);
    }
    unsigned Contacts()const{
        unsigned result=0;
        for(int i=0;i<6;++i)if(j[i].fit.contact)result|=1u<<i;
        return result;
    }
    double Door()const{return phase*phase*(3.-2.*phase);}
    bool PlugsMoving()const{for(const auto& c:j)if(c.Busy())return true;return false;}
    bool Busy()const{return PlugsMoving() || phase!=(open?1.:0.);}
    bool Accessible()const{return open && phase==1.;}
    bool Cover(bool on){
        if(!on&&PlugsMoving())return false;
        open=on;
        return true;
    }
    bool Command(unsigned bit,bool on,unsigned installed,bool inside){
        if(!bit || (bit&(bit-1)) || !(bit&Affected&installed) || (inside&&!Accessible()))return false;
        goal=on?goal|bit:goal&~bit;
        for(int i=0;i<6;++i)if(bit==(1u<<i))j[i].goal=on;
        return true;
    }
    // A generic box on/off command can re-seat both ends. Removing just
    // the display end keeps the other end connected to the live box.
    bool Cable(unsigned action,bool on,unsigned installed){
        if(action<1 || action>3)return false;
        if(action==3 && on && !Command(BoxOut,true,installed,false))return false;
        return Command(action==1?TvNet:action==2?BoxNet:TvBox,on,installed,false);
    }
    unsigned PC(unsigned pcBits)const{
        return pcBits & ((Contacts()&TvPc)?7u:6u);
    }
    // Same action order as RoomWire. Never infer LAN from a video lead.
    unsigned Outputs()const{
        const unsigned bits=Contacts();
        return ((bits&TvNet)?1u:0u)|((bits&BoxNet)?2u:0u)|
               (((bits&(TvBox|BoxOut))==(TvBox|BoxOut))?4u:0u);
    }
    void Tick(double dt){
        if(!QilanPlugs::finite(dt)||dt<=0.)return;
        double left=QilanPlugs::smaller(.10,dt);
        phase=QPortDrive::Clip(phase+(open?left:-left)/.68);
        while(left>1.e-9 && PlugsMoving()){
            double h=QilanPlugs::smaller(1./240.,left);
            for(auto& c:j)c.Step(h);
            left-=h;
        }
    }
};
}
