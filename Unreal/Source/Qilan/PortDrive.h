#pragma once
#include "QilanInsertion.h"

// Independent of the renderer and the guest. Bit order follows the existing
// PC display mask and extends it with the separate Ethernet link.
namespace QPortDrive {
inline double Clip(double x){return QilanPlugs::bound(x,0.,1.);}
inline double Ramp(double a,double b,double x){return Clip((x-a)/(b-a));}
struct Jack {
    QilanPlugs::Coupler fit;
    double press=0.;
    bool goal=false;
    void Reset(int i,bool on){fit.start(i,on);goal=on;press=0.;}
    double Travel()const{return fit.gap/32.;}
    bool Busy()const{return (goal?fit.gap>0.:fit.gap<32.) || press>0. || goal!=fit.contact;}
    double Latch()const{
        if(!QilanPlugs::Shapes[fit.kind].latch)return 0.;
        const bool dp=fit.kind==QilanPlugs::DisplayPort;
        const double cut=dp?8.6:4.47;
        const double cam=Ramp(.04,dp?.54:.86,fit.gap)*Ramp(cut,cut-.68,fit.gap);
        return QilanPlugs::larger(cam,press);
    }
    void Step(double dt){
        if(!Busy())return;
        const auto& key=QilanPlugs::Shapes[fit.kind];
        // Press a latch before the first millimetre of withdrawal. On return
        // the sloped catch rides the socket, then drops into its notch.
        if(key.latch){
            const bool hold=!goal&&fit.gap<key.stroke;
            press=Clip(press+(hold?12.:-10.)*dt);
            if(hold&&press<1.)return;
        }
        const double left=goal?fit.gap:32.-fit.gap;
        const double speed=60.+60.*Ramp(0.,4.,left);
        const double step=QilanPlugs::smaller(left,speed*dt);
        const double target=goal?fit.gap-step:fit.gap+step;
        const QilanPlugs::Pose aligned={0.,0.,0.,0.,1.,0.};
        fit.tick(aligned,target,key.latch&&press>0.,dt,32.);
        // Catch up numerically after the last small step, without relaxing
        // the independent make / break thresholds in the connector model.
        if(goal&&fit.gap<1.e-8)fit.gap=0.;
        if(!goal&&fit.gap>32.-1.e-8)fit.gap=32.;
    }
};
struct Rack {
    Jack j[3];
    unsigned goal=0;
    void Reset(unsigned mask){
        goal=mask&7;
        for(int i=0;i<3;++i)j[i].Reset(i,(goal&(1u<<i))!=0);
    }
    void Request(unsigned mask){
        if(mask>7)return;
        goal=mask;
        for(int i=0;i<3;++i)j[i].goal=(mask&(1u<<i))!=0;
    }
    unsigned Contacts()const{
        unsigned bits=0;
        for(int i=0;i<3;++i)if(j[i].fit.contact)bits|=(1u<<i);
        return bits;
    }
    bool Busy()const{return j[0].Busy()||j[1].Busy()||j[2].Busy();}
    void Tick(double elapsed){
        if(!QilanPlugs::finite(elapsed)||elapsed<=0)return;
        double left=QilanPlugs::smaller(.10,elapsed);
        while(left>1.e-9 && Busy()){
            const double h=QilanPlugs::smaller(left,1./240.);
            for(auto& plug:j)plug.Step(h);
            left-=h;
        }
    }
};
}
