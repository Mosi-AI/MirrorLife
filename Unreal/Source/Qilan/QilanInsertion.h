#pragma once
#include "QilanSignalRack.h"

// One hand testing an individual connector in the port's local frame.
// Millimetres. Cross sections use the reference plug widths; clearance,
// strokes and the two contact thresholds are adjustable prototype values.
namespace QilanPlugs {
using QilanSignals::HDMI;
using QilanSignals::DisplayPort;
using QilanSignals::Ethernet;
struct Spec {
    double w,h,roomX,roomY,chamferL,chamferR,stroke,engage,breakAt;
    bool latch;
};
inline constexpr Spec Shapes[]={
    {13.90,4.45,.14,.12,1.95,1.95,9.8, .27,1.18,false},
    {15.78,4.50,.16,.13,0.0,2.46,10.5,.23,1.30,true},
    {11.68,6.60,.14,.16,0.0,0.0,12.8,.18,1.00,true}
};
// Point is measured at the leading face. Slopes are mm of sideways drift
// per mm of insertion. Rotation around the axis is represented by a unit pair.
struct Pose { double x,y,slopeX,slopeY,c,s; };
struct V { double x,y; };
enum Verdict { Moving=0,Seated,Free,Lock,Key,Sidewall,Bent,Slack,InvalidPose };
inline constexpr double smaller(double a,double b){return a<b?a:b;}
inline constexpr double larger(double a,double b){return a>b?a:b;}
inline constexpr double bound(double v,double a,double b){return smaller(b,larger(v,a));}
inline bool finite(double v){return v>=-100000.0&&v<=100000.0;}
inline int fit(int kind,const Pose& p,double depth) {
    if(!QilanSignals::inside(kind,3)||!finite(p.x)||!finite(p.y)||!finite(p.slopeX)||
       !finite(p.slopeY)||!finite(p.c)||!finite(p.s)||!finite(depth)||
       p.c*p.c+p.s*p.s<.99999||p.c*p.c+p.s*p.s>1.00001)return InvalidPose;
    const Spec& a=Shapes[kind];
    if(p.c<=0)return Key; // trapezoid, asymmetric bevel or latch groove
    const double w=a.w*.5,h=a.h*.5,L=a.chamferL,R=a.chamferR;
    const V profile[]={{-w,h},{w,h},{w,-h+R},{w-R,-h},{-w+L,-h},{-w,-h+L}};
    // The sleeve and throat are convex. Check both end planes including
    // the two corners where one plug family has a different key.
    for(int k=0;k<2;k++){
        const double d=k?depth:0;
        for(V pt:profile){
            const double x=p.x+p.slopeX*d+pt.x*p.c-pt.y*p.s;
            const double y=p.y+p.slopeY*d+pt.x*p.s+pt.y*p.c;
            if(x< -w-a.roomX||x>w+a.roomX||y< -h-a.roomY||y>h+a.roomY||
                x+y< -w-h+L-a.roomX-a.roomY||y-x< -w-h+R-a.roomX-a.roomY)
                return k?Bent:Sidewall;
        }
    }
    return Moving;
}
struct Coupler {
    int kind=0;
    double gap=0; // shoulder-to-face; negative never allowed
    bool contact=true,locked=false;
    unsigned changes=0;
    void start(int family,bool inserted){
        kind=family;gap=inserted?0.0:32.0;contact=inserted;
        locked=inserted&&QilanSignals::inside(kind,3)&&Shapes[kind].latch;
        changes=0;
    }
    int tick(const Pose& p,double demand,bool press,double dt,double spare){
        if(!QilanSignals::inside(kind,3)||!finite(dt)||dt<0||dt>.1||
            !finite(spare)||!finite(demand))return InvalidPose;
        const Spec& a=Shapes[kind];
        const double stroke=a.stroke;
        int result=fit(kind,p,0);
        if(result==InvalidPose)return result;
        if(locked&&!press&&demand>gap+1.e-6)return Lock;
        if(press)locked=false;
        // At 120 mm/s a controller cannot tunnel through the rim. Clamp the
        // destination to the last admissible position, even on a long input tick.
        double wanted=bound(demand,0.,32.);
        double next=bound(wanted,gap-120.*dt,gap+120.*dt);
        bool taut=next>gap && next>spare;
        if(taut)next=larger(gap,spare);
        if(next<stroke){
            if(next<gap){
                result=fit(kind,p,stroke-next);
                if(result==Key||result==Sidewall)next=larger(next,smaller(stroke,gap));
                if(result==Bent){
                    double lo=next,hi=smaller(gap,stroke);
                    for(int i=0;i<18;i++){
                        const double mid=(lo+hi)*.5;
                        if(fit(kind,p,stroke-mid)==Moving)hi=mid;else lo=mid;
                    }
                    next=hi;
                }
            }else if(gap<stroke&&fit(kind,p,stroke-gap)!=Moving){
                return Sidewall; // shell already in the socket, rotation constrained
            }
        }else result=Moving;
        // Release and make do not occur at the same depth. A partial insertion
        // approaching from outside does not energise a device.
        const bool previous=contact;
        if(contact && next>=a.breakAt)contact=false;
        if(!contact && next<=a.engage && result==Moving)contact=true;
        if(previous!=contact)++changes;
        gap=next;
        if(a.latch&&gap<=a.engage&&!press&&contact)locked=true;
        if(taut)return Slack;
        if(result!=Moving)return result;
        if(gap<=a.engage)return Seated;
        if(gap>=stroke)return Free;
        return Moving;
    }
};
} // namespace QilanPlugs
