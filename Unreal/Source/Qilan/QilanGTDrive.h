#pragma once
// Stationary, left-hand drive coupe. Centimetres in the fitted vehicle frame.
// Only the door, hardware and accessory electrics move. No drivetrain or engine.
#include "QilanPortalMotion.h"

namespace QGT
{
    using QClear::V;
    using QClear::OBB;
    using QPortal::Clamp;
    using QPortal::Ease;
    using QPortal::Ray;
    constexpr double Rad=QPortal::Rad;
    constexpr int Outer=940,Inner=941,Seat=942,Start=943,Lamps=944,Tone=945,Hazard=946;
    constexpr int Last=Hazard;
    constexpr double Limit=34.25,Index=.187;
    constexpr V Home{677.6,694.4,-337.975};
    constexpr V Hinge{96.7,82.8,0.};
    constexpr V Drop{1.014,.645,-1.95};
    constexpr V Entry{135.8,-90.3,151.8};
    constexpr V Driver{36.7,-20.3,109.9};
    constexpr V Sight{24.,51.2,87.};
    constexpr V FixedBrace{84.76,71.46,0.};
    constexpr V InnerBrace{83.5,60.,0.};
    constexpr V Puddle{84.9,-11.1,30.06};
    constexpr int BodyCount=7;
    enum Slot{DoorPart,PanePart,OutsidePart,InsidePart,StartPart,LampPart,TonePart,FlashPart,BracePart,Parts};
    enum Cause{Free,Person,Property,Hand};
    enum Denial{OK,Approach,OpenFirst,TakeSeat,ShutFirst,WakeFirst,Unhand,Blocked,StandClear,Transition,LeaveSeat};
    inline bool Key(int k){return k>=Outer&&k<=Last;}
    inline V Around(V p,V axis,double theta)
    {
        const double c=std::cos(theta),s=std::sin(theta);
        const auto d=p-axis;
        return axis+V{c*d.x-s*d.y,s*d.x+c*d.y,d.z};
    }
    struct Rigid
    {
        V Origin{};
        double Yaw=0.,Scale=1.;
        V at(V point)const
        {
            point.y*=Scale;
            return Origin+Around(point,{},Yaw);
        }
        OBB box(V center,V half)const
        {
            return {at(center),half,{Around({1,0,0},{},Yaw),Around({0,1,0},{},Yaw),{0,0,1}}};
        }
    };
    struct Pose
    {
        double Progress,Theta,Pane;
        Rigid Body;
        OBB Blade[BodyCount];
        explicit Pose(double progress)
        :Progress(progress),Theta(Limit*Rad*Ease((progress-Index)/(1.-Index))),Pane(Ease(progress/Index))
        {
            Body={Home+Around({},Hinge,Theta),Theta};
            // Preserve the waist step, armrest, mirror and sloping frameless
            // pane. Two glass sections allow a finite drop before swing.
            Blade[0]=Body.box({83.5,-1.25,63.95},{13.35,55.18,37.45});
            Blade[1]=Body.box({66.65,2.35,68.25},{4.95,50.84,27.52});
            Blade[2]=Body.box({89.38,68.1,62.91},{7.45,16.9,36.86});
            Blade[3]=Body.box({97.43,42.42,101.6},{12.08,14.84,10.51});
            Blade[4]=Body.box({95.55,-35.65,80.43},{3.68,12.44,2.99});
            Blade[5]=Body.box(V{80.,-5.8,105.52}+Drop*Pane,{4.66,52.37,8.46});
            Blade[6]=Body.box(V{71.68,-13.16,121.43}+Drop*Pane,{5.11,49.61,8.17});
        }
        Rigid part(int slot,double pull,double stroke)const
        {
            if(slot==PanePart)return {Body.at(Drop*Pane),Theta};
            if(slot==OutsidePart || slot==InsidePart)
            {
                const V pin=slot==OutsidePart?V{94.54,-24.31,80.47}:V{67.94,16.18,84.};
                const double angle=(slot==OutsidePart?3.54:-8.64)*Rad*pull;
                return {Body.at(Around({},pin,angle)),Theta+angle};
            }
            if(slot==BracePart)
            {
                const auto v=Body.at(InnerBrace)-Home-FixedBrace;
                return {Home+FixedBrace,std::atan2(-v.x,v.y),std::sqrt(v.sq())/11.53};
            }
            if(slot>=StartPart&&slot<=FlashPart)return {Home+V{0.,.0053,-.13}*stroke};
            return Body;
        }
        static OBB key(int id,const Rigid& pivot)
        {
            switch(id)
            {
                case Outer:return pivot.box({97.1,-36.4,80.3},{1.32,10.98,2.65});
                case Inner:return pivot.box({66.88,9.8,84.8},{1.51,8.18,2.43});
                case Seat:return {Home+V{42.,-10.,46.},{14.,15.,6.3}};
                case Start:return {Home+V{0.,-4.7,62.9},{2.18,2.08,.51}};
                case Lamps:return {Home+V{5.1,-9.3,61.24},{2.32,1.59,.47}};
                case Tone:return {Home+V{-5.1,-9.3,61.24},{2.32,1.59,.47}};
                default:return {Home+V{0.,-9.3,61.4},{2.31,1.35,.54}};
            }
        }
        double nearest(V eye,V direction)const
        {
            double best=QPortal::Far;
            for(const auto& b:Blade)best=std::fmin(best,Ray(b,eye,direction));
            return best;
        }
        bool pass(V from,V to,double base)const
        {
            if(base<Home.z-24. || base>Home.z+150. || (to-Home).sq()>380.*380.)return true;
            const OBB body{{from.x,from.y,base+94.},{17.2,17.2,73.}};
            const V shift{to.x-from.x,to.y-from.y,0.};
            for(const auto& q:Blade)
            {
                QClear::Hit t;
                QClear::sweep(body,shift,q,.04,t);
                if(t.blocked || (shift.sq()<.00001 && QClear::clearance(body,q)<.04))return false;
            }
            return true;
        }
        int pick(V eye,V direction,bool pilot,bool entry,bool outside,double& reach)const
        {
            // Restrict the outer pull to its exposed face. The inside
            // latch can be reached from the open frame or the driver seat.
            const auto p=QPortal::Unplace(Body.box({},{}),eye);
            int found=-1;
            double near=reach;
            auto hit=[&](int k)
            {
                const OBB b=key(k,Body);
                const double d=Ray(b,eye,direction);
                if(d<near && d<204.){found=k;near=d;}
            };
            if(pilot)
            {
                hit(Inner);hit(Start);hit(Lamps);hit(Tone);hit(Hazard);
            }
            else if(outside)
            {
                if(p.x>96.1)hit(Outer);
                if(Progress>=.9 && p.x<69.1)hit(Inner);
                if(Progress>.9999 && entry)
                {
                    hit(Seat);
                    if(found==Seat && nearest(eye,direction)<near-.1)found=-1;
                }
            }
            if(found>=0)reach=near;
            return found;
        }
    };
    inline bool edge(const OBB& a,const OBB& b,const OBB& span,const OBB& target,
                     double margin,double angle)
    {
        if(angle>1.e-8)return QPortal::EnterArc(a,b,span,target,margin,Home+Hinge,angle);
        QClear::Hit h;
        QClear::sweep(a,b.c-a.c,target,margin,h);
        return h.blocked;
    }
    template<typename Obstacles>
    int guard(const Pose& a,const Pose& b,V eye,bool pilot,bool flying,bool holding,V finger,const Obstacles& items)
    {
        const auto angle=std::abs(b.Theta-a.Theta);
        const OBB body{eye-V{0.,0.,flying?0.:66.},flying?V{4.,4.,4.}:V{17.2,17.2,75.}};
        for(int k=0;k<BodyCount;k++)
        {
            const auto& u=a.Blade[k];
            const auto& v=b.Blade[k];
            if((v.c-u.c).sq()<1.e-13)continue;
            const auto span=QPortal::ArcBox(u,v,Home+Hinge,angle);
            if(!pilot&&edge(u,v,span,body,.12,angle))return Person;
            if(holding)
            {
                const V arm=finger-eye;
                if(angle>1.e-8)
                {
                    if(QPortal::ArmArc(u,v,span,eye,arm,Home+Hinge,angle))return Hand;
                }
                else if(Ray(span,eye,arm,{1.9,1.9,1.9})<=1. && Ray(u,eye,arm,{1.9,1.9,1.9})>1.)return Hand;
            }
            for(const auto& q:items)if(edge(u,v,span,q,.044,angle))return Property;
        }
        return Free;
    }

    inline bool stillInside(const Pose& from,bool opening,V eye,bool seated,bool flying)
    {
        if(seated)return false;
        const Pose end(opening?1.:0.);
        auto occupied=[&](const Pose& a,const Pose& b)
        {
            return guard(a,b,eye,false,flying,false,V{},std::array<OBB,0>{})==Person;
        };
        if((from.Progress-Index)*(end.Progress-Index)>=0.)return occupied(from,end);
        const Pose indexed(Index);
        return occupied(from,indexed)||occupied(indexed,end);
    }

    struct Drive
    {
        double Travel=0.,Follow=0.,Ignition=0.,Courtesy=0.,Blink=0.,RejectTime=0.,Unattended=0.;
        double Stroke[Last-Outer+1]={};
        bool Want=false,Power=false,Flash=false;
        int FollowMode=0,Light=0,Trim=1,Halt=Free,Denied=OK;
        static constexpr double Idle=.000001;
        bool moving()const{return std::abs(Travel-(Want?1.:0.))>Idle;}
        bool ajar()const{return Travel>Idle || Want;}
        bool open()const{return Travel>1.-Idle && Want;}
        bool ready()const{return Power&&Ignition>=.42;}
        bool pulse()const{return Flash&&Blink<.374;}
        bool active()const
        {
            if(moving() || Follow>0. || Flash || RejectTime>0. || (Power&&Ignition<.60) || Courtesy>0.)return true;
            for(double v:Stroke)if(v>0.)return true;
            return false;
        }
        double pull(int key)const
        {
            const auto rem=Stroke[key-Outer];
            return Ease(std::fmin((.35-rem)/.069,rem/.167));
        }
        int reject(int why)
        {
            Denied=why;RejectTime=why==OK?0.:2.4;
            return why;
        }
        void off(){Power=false;Ignition=0.;Light=0;Follow=0.;FollowMode=0;}
        void depart()
        {
            // Dipped or marker lights illuminate the way out for 25 seconds.
            // This never leaves the accessory bus or the display powered.
            if(ready() && Light>0){Follow=25.;FollowMode=Light;}
            Power=false;Ignition=0.;Light=0;
        }
        int lamps()const{return ready()?Light:Follow>0.?FollowMode:0;}
        double beam()const{return ready()?1.:Ease(Follow/1.55);}
        int action(int key,bool pilot,bool outside,bool loaded)
        {
            if(!Key(key))return reject(Approach);
            if(loaded)return reject(Unhand);
            if(!pilot&&!outside)return reject(Approach);
            if(key==Seat)return reject(!open()?OpenFirst:pilot?LeaveSeat:OK);
            if(key==Outer||key==Inner)
            {
                Stroke[key-Outer]=.35;
                Want=!Want;Halt=Free;Courtesy=6.8;
                if(Want)depart();
                return reject(OK);
            }
            if(!pilot)return reject(TakeSeat);
            Stroke[key-Outer]=.35;
            if(key==Hazard)
            {
                Flash=!Flash;Blink=0.;Unattended=0.;
                return reject(OK);
            }
            if(ajar())return reject(ShutFirst);
            if(key==Start)
            {
                if(Power)off();
                else{off();Power=true;Trim=1;}
                return reject(OK);
            }
            if(!ready())return reject(WakeFirst);
            if(key==Lamps)Light=(Light+1)%3;
            if(key==Tone)Trim=(Trim+1)%4;
            return reject(OK);
        }
        void clear()
        {
            off();Flash=false;Blink=0.;Unattended=0.;
            Want=false;Halt=Free;Trim=1;reject(OK);
        }
        double plan(double dt)const
        {
            const double to=Clamp(Travel+(Want?dt/1.296:-dt/1.163),0.,1.);
            // Split at the window micro-drop. Hinge sweep is always rigid.
            return (Travel-Index)*(to-Index)<0.?Index:to;
        }
        bool advance(double dt,bool pilot)
        {
            const bool old=active();
            if(!pilot&&Power)depart();
            Follow=std::fmax(0.,Follow-dt);
            if(Flash)
            {
                Blink=std::fmod(Blink+dt,.744);
                Unattended=pilot?0.:Unattended+dt;
                if(Unattended>180.){Flash=false;Blink=0.;}
            }
            if(Power)Ignition=std::fmin(.60,Ignition+dt);
            Courtesy=std::fmax(0.,Courtesy-dt);
            RejectTime=std::fmax(0.,RejectTime-dt);
            if(RejectTime<=0.)Denied=OK;
            for(auto& t:Stroke)t=std::fmax(0.,t-dt);
            return old||active();
        }
        double welcome()const{return ajar()?1.:Ease(Courtesy/2.1);}
        bool mapSupply(V position,bool pilot)const
        {
            // Cabin 12 V courtesy bus. An observer physically inside the
            // closed shell can read without energising the instrument panel.
            const V p=position-Home;
            const bool inside=std::abs(p.x)<63. && p.y> -75. && p.y<39. && p.z>63. && p.z<133.;
            return inside || pilot || Power || ajar() || Follow>0. || Courtesy>0.;
        }
        double footwell(double reading)const
        {
            // In accessory mode the selected cabin scene owns these lamps,
            // including its explicit off position. Otherwise share the
            // courtesy timer and a quieter level from the overhead switch.
            if(ready())return Trim>0?1.:0.;
            return std::fmax(.88*welcome(),.58*Clamp(reading,0.,1.));
        }
        double level(int slot)const
        {
            // House circuits and the 12 V cabin supply remain independent.
            if(slot==0)return lamps()==2?beam():0.;
            if(slot==1)return lamps()>0?.49*beam():0.;
            // At travel .4 the moving aperture first clears the outer sill.
            if(slot==2)return Ease((Travel-.42)/.304);
            return 0.;
        }
    };
}
