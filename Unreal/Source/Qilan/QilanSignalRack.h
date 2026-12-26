#pragma once
// Engine-independent patch panel. No UE, JS, network, OS input or video ownership.
// Coordinates are millimetres on this lab rack, not measured coordinates in the villa.
namespace QilanSignals {
enum Device { Television=0, Box, Console, Computer, Display, Router, Upstream, DeviceCount };
enum Media { HDMI=0, DisplayPort, Ethernet };
enum JackType { Receiver=0, Transmitter, Client, LAN, WAN, Service };
enum PortId { TV1=0,TV2,TV3,TVNet,BoxOut,BoxNet,ConsoleOut,ConsoleNet,PCVideo,PCDP,PCNet,
              MonitorHDMI,MonitorDP,LAN1,LAN2,LAN3,LAN4,RouterWAN,Wall,PortCount };
enum Status { Ok=0, Invalid, TypeMismatch, Occupied, TooShort, Locked, Stale, NotHeld };
enum Network { NoPower=0, Disconnected, Negotiating, Addressing, PeerOnly, LocalOnly, Online, NoAdapter };
enum Video { ScreenOff=0, Home, NoCable, OpenEnd, WrongDirection, SourceOff, Detect, Capabilities, Synchronizing, Ready };
enum VolumeOp { MuteToggle=0, Quieter=1, Louder=2 };
struct Jack { int device, media, type, x, y; };
struct Lead { int media, a, b, length; };
inline constexpr Jack Ports[] = {
 {Television,HDMI,Receiver,65,86},{Television,HDMI,Receiver,149,86},{Television,HDMI,Receiver,233,86},
 {Television,Ethernet,Client,317,86},
 {Box,HDMI,Transmitter,78,329},{Box,Ethernet,Client,168,329},
 {Console,HDMI,Transmitter,266,329},{Console,Ethernet,Client,364,329},
 {Computer,HDMI,Transmitter,473,329},{Computer,DisplayPort,Transmitter,573,329},{Computer,Ethernet,Client,673,329},
 {Display,HDMI,Receiver,425,86},{Display,DisplayPort,Receiver,524,86},
 {Router,Ethernet,LAN,624,86},{Router,Ethernet,LAN,680,86},{Router,Ethernet,LAN,736,86},
 {Router,Ethernet,LAN,792,86},{Router,Ethernet,WAN,862,86},{Upstream,Ethernet,Service,840,329}
};
inline constexpr Lead Leads[] = {
 {HDMI,BoxOut,TV1,560},{HDMI,ConsoleOut,TV2,520},{HDMI,PCVideo,TV3,640},
 {DisplayPort,PCDP,MonitorDP,460},
 {Ethernet,TVNet,LAN1,720},{Ethernet,BoxNet,LAN2,840},{Ethernet,ConsoleNet,LAN3,710},
 {Ethernet,PCNet,LAN4,590},{Ethernet,Wall,RouterWAN,490}
};
inline constexpr int LeadCount=sizeof(Leads)/sizeof(Lead);
inline constexpr int Ends=2*LeadCount;
static_assert(sizeof(Ports)/sizeof(Jack)==PortCount);
inline constexpr bool inside(int n,int count){return n>=0 && n<count;}
// C++ class is per room/session. The optional browser adapter instantiates one per WASM instance.
struct Rack {
    int sockets[Ends]{},occupant[PortCount]{},age[PortCount]{};
    int power[DeviceCount]{},selected[2]{},gain[2]{},silent[2]{};
    unsigned epoch[DeviceCount]{};
    int grip=-1;
    unsigned lease=1;
    static constexpr int netPort(int device) {
        return device==Television?TVNet:device==Box?BoxNet:device==Console?ConsoleNet:
               device==Computer?PCNet:device==Router?RouterWAN:device==Upstream?Wall:-1;
    }
    void reset(bool settled=true) {
        grip=-1;++lease;
        for(int p=0;p<PortCount;++p){occupant[p]=-1;age[p]=0;}
        for(int d=0;d<DeviceCount;++d){power[d]=1;++epoch[d];}
        selected[0]=-1;selected[1]=MonitorDP;gain[0]=38;gain[1]=24;silent[0]=silent[1]=0;
        for(int k=0;k<Ends;++k){
            const int p=(k&1)?Leads[k/2].b:Leads[k/2].a;
            sockets[k]=p;occupant[p]=k;age[p]=settled?3000:0;
        }
    }
    int peer(int p) const {
        if(!inside(p,PortCount)||occupant[p]<0)return -1;
        return sockets[occupant[p]^1];
    }
    void invalidate(int p) {
        if(!inside(p,PortCount))return;
        age[p]=0;++epoch[Ports[p].device];
    }
    void touch(int p){invalidate(p);invalidate(peer(p));}
    static bool validEnd(int e){return inside(e,Ends);}
    static bool fits(int e,int p){return validEnd(e)&&inside(p,PortCount)&&Leads[e/2].media==Ports[p].media;}
    int canInsert(int end,int port,int routedMM=-1) const {
        if(!validEnd(end)||!inside(port,PortCount)||routedMM< -1)return Invalid;
        if(!fits(end,port))return TypeMismatch;
        if(occupant[port]!=-1 && occupant[port]!=end)return Occupied;
        const int mateSlot=sockets[end^1];
        const int len=Leads[end/2].length;
        if(routedMM>len)return TooShort;
        if(mateSlot>=0){
            const int dx=Ports[mateSlot].x-Ports[port].x,dy=Ports[mateSlot].y-Ports[port].y;
            if(dx*dx+dy*dy>len*len)return TooShort;
        }
        return Ok;
    }
    // The caller confirms mechanical release. RJ45 and the latching DP variant modelled here require it.
    int take(int end,bool released,unsigned ticket){
        if(ticket!=lease)return Stale;
        if(!validEnd(end))return Invalid;
        if(grip>=0&&grip!=end)return Occupied;
        const int port=sockets[end];
        if(port>=0){
            if(!released && Leads[end/2].media!=HDMI)return Locked;
            touch(port);occupant[port]=-1;sockets[end]=-1;
        }
        grip=end;
        return Ok;
    }
    int put(int port,unsigned ticket,int routedMM=-1){
        if(ticket!=lease)return Stale;
        if(grip<0)return NotHeld;
        const int status=canInsert(grip,port,routedMM);
        if(status!=Ok)return status;
        occupant[port]=grip;sockets[grip]=port;grip=-1;
        touch(port);++lease;
        return Ok;
    }
    void release(){grip=-1;++lease;} // Leave the loose end loose; never silently reconnect.
    int setPower(int d,int on){
        if(!inside(d,DeviceCount)||!inside(on,2))return Invalid;
        if(power[d]==on)return Ok;
        power[d]=on;++epoch[d];
        for(int j=0;j<PortCount;++j)if(Ports[j].device==d)touch(j);
        return Ok;
    }
    int choose(int panel,int p){
        if(!inside(panel,2))return Invalid;
        if(panel==0 ? (p!=-1 && (p<TV1 || p>TV3)) : (p!=MonitorHDMI && p!=MonitorDP))return Invalid;
        if(selected[panel]!=p){selected[panel]=p;++epoch[panel?Display:Television];}
        return Ok;
    }
    int audio(int panel,int op){
        if(!inside(panel,2)||!inside(op,3))return Invalid;
        if(op==MuteToggle)silent[panel]=!silent[panel];
        else{
            int next=gain[panel]+(op==Quieter?-4:4);
            gain[panel]=next<0?0:next>100?100:next;silent[panel]=0;
        }
        return Ok;
    }
    bool physical(int p) const {
        const int q=peer(p);
        return q>=0 && power[Ports[p].device] && power[Ports[q].device];
    }
    void step(int ms) {
        if(ms<=0)return;
        if(ms>3000)ms=3000;
        for(int p=0;p<PortCount;++p){
            if(!physical(p))age[p]=0;
            else if(age[p]<3000){age[p]+=ms;if(age[p]>3000)age[p]=3000;}
        }
    }
    // Durations are perceptible demo timings, not protocol specifications.
    bool uplink() const {return peer(RouterWAN)==Wall && physical(RouterWAN) && age[RouterWAN]>=1260;}
    int network(int d) const {
        const int p=netPort(d);
        if(p<0)return NoAdapter;
        if(!power[d])return NoPower;
        if(!physical(p))return Disconnected;
        if(age[p]<420)return Negotiating;
        if(age[p]<1260)return Addressing;
        if(d==Upstream||d==Router)return uplink()?Online:PeerOnly;
        if(Ports[peer(p)].type!=LAN)return PeerOnly;
        return uplink()?Online:LocalOnly;
    }
    int video(int panel) const {
        if(!inside(panel,2)||!power[panel?Display:Television])return ScreenOff;
        const int p=selected[panel];
        if(p<0)return Home;
        if(occupant[p]<0)return NoCable;
        const int q=peer(p);
        if(q<0)return OpenEnd;
        if(Ports[q].type!=Transmitter)return WrongDirection;
        if(!power[Ports[q].device])return SourceOff;
        if(age[p]<150)return Detect;
        if(age[p]<380)return Capabilities;
        if(age[p]<(Ports[p].media==DisplayPort?940:720))return Synchronizing;
        return Ready;
    }
    int source(int panel) const {
        const int state=video(panel);
        if(state==Home)return Television;
        if(state!=Ready)return -1;
        return Ports[peer(selected[panel])].device;
    }
    int audible(int panel) const {
        if(!inside(panel,2)||source(panel)<0||silent[panel])return 0;
        return gain[panel];
    }
    bool invariant() const {
        for(int p=0;p<PortCount;++p){
            const int e=occupant[p];
            if(e!=-1&&(!fits(e,p)||sockets[e]!=p))return false;
            if(age[p]<0||age[p]>3000)return false;
        }
        for(int e=0;e<Ends;++e){
            const int p=sockets[e];
            if(p!=-1&&(!inside(p,PortCount)||occupant[p]!=e||canInsert(e,p)!=Ok))return false;
        }
        return grip==-1||(validEnd(grip)&&sockets[grip]<0);
    }
};
} // namespace QilanSignals
