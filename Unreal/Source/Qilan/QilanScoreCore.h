#pragma once
// Cooperative chamber performance, independent of Unreal and the audio device.
// A note and a contact are distinct: for example a damper pedal can be held
// after the pianist has left a key. Only note messages address the sampler.
#include <cmath>
namespace QScore
{
inline constexpr int Piano=0, Kit=1, Guitar=2, Violin=3, Bars=4, Zither=5, Bass=6, Desks=7;
inline constexpr int Soft=88, Sostenuto=89, Sustain=90, Hat=5, Clutch=6;
inline constexpr int Keys[]={91,12,6,4,44,21,4};
inline constexpr int GM[]={36,38,50,47,43,42,44,49,57,51,53,37};
inline constexpr int Strings6[]={40,45,50,55,59,64};
inline constexpr int Strings4[]={28,33,38,43};
inline constexpr int Bowed4[]={55,62,69,76};
inline constexpr int DScale[]={0,2,4,7,9};
constexpr bool Valid(int id,int s){return id>=0&&id<Desks&&s>=0&&s<Keys[id];}
constexpr int OpenNote(int id,int s)
{
    if(!Valid(id,s))return -2;
    if(id==Piano)return s<88?21+s:-1;
    if(id==Kit)return GM[s];
    if(id==Guitar)return Strings6[s];
    if(id==Violin)return Bowed4[s];
    if(id==Bars)return 65+s;
    if(id==Zither)return 38+12*(s/5)+DScale[s%5];
    return Strings4[s];
}
inline double Hertz(double midi){return 440.*std::exp2((midi-69.)/12.);}
inline bool Amplified(int id){return id==Guitar||id==Bass;}
inline int ClampI(int n,int a,int b){return n<a?a:(n>b?b:n);}
inline int RangeCents(int id){return id==Violin?2400:id==Guitar?2200:id==Bass?2000:id==Zither?200:0;}
// Effective speaking length is L*(1-f). For a fretted neck, stop at the
// first wire at or beyond the hand. A bowed string does not have fret wires.
inline int Fingering(int id,double fraction,bool snap=false)
{
    if((id!=Violin&&!Amplified(id))||!std::isfinite(fraction)||fraction<=.007)return 0;
    const int last=RangeCents(id);
    if(fraction>=.75)return last;
    const double p=-12.*std::log2(1.-fraction);
    if(id==Violin)return ClampI(int(std::lround(p*(snap?1.:100.)))*(snap?100:1),0,last);
    return ClampI(int(std::ceil(p-1.e-4))*100,0,last);
}
enum class ETouch : unsigned char {Strike,Lift,Bend,Note,Pitch,Off,Clear};
struct FMessage
{
    ETouch Op{};
    int Id{},Slot{},Cents{},Force{},Tint{},TailMs{};
};
struct FNote
{
    int Offset{};
    bool Held{},Ringing{},Caught{};
};
struct FConcert
{
    FNote Nodes[Desks][91]{};
    bool Line=true;
    bool Amp[2]={true,true};
    int Current=-1,Last=-1,Cents=-1,Level=0;
    unsigned int Count=0;
    // The last stroke still held owns the single bow. Never retrigger its note.
    int BowOrder[4]{0,1,2,3},BowForce[4]{};
    int ActiveBow()const
    {
        for(int k:BowOrder)if(Held(Violin,k))return k;
        return -1;
    }
    bool IsOn(int id)const{return !Amplified(id)||(Line&&Amp[id==Bass?1:0]);}
    bool Held(int id,int slot)const{return Valid(id,slot)&&Nodes[id][slot].Held;}
    int Pedals()const{return int(Held(Piano,Soft))+2*int(Held(Piano,Sostenuto))+4*int(Held(Piano,Sustain))+8*int(Held(Kit,Clutch));}
    int PitchCents(int id,int slot)const
    {
        if(!Valid(id,slot))return -200;
        const int midi=(id==Kit&&slot==Hat&&!Held(Kit,Clutch))?46:OpenNote(id,slot);
        return 100*midi+Nodes[id][slot].Offset;
    }
    template<class Sink>void Quiet(int id,int s,int ms,Sink&& write)
    {
        FNote& p=Nodes[id][s];
        if(p.Ringing)write(FMessage{ETouch::Off,id,s,0,0,0,ms});
        p.Ringing=false;
    }
    // Pedals 64 and 66 work independently. Caught records the keys down at
    // the instant of capture; later hammer strokes are not captured by 66.
    template<class Sink>void Damp(int s,Sink&& write)
    {
        const FNote& p=Nodes[Piano][s];
        // The model's highest eighteen strings have no individual dampers.
        if(s<70&&!p.Held&&!p.Caught&&!Held(Piano,Sustain))Quiet(Piano,s,0,write);
    }
    template<class Sink>void SoundNote(int id,int s,int velocity,int tint,Sink&& write)
    {
        Current=id;Last=s;Level=velocity;Cents=PitchCents(id,s);
        if(IsOn(id))
        {
            Nodes[id][s].Ringing=true;
            ++Count;
            write(FMessage{ETouch::Note,id,s,Cents,velocity,tint});
        }
    }
    // GM44 and its explicit channel mute can arrive while CC4 or a closed
    // stick stroke owns the clutch. Keep both its position and the stick tail.
    template<class Sink>bool PedalTone(int velocity,Sink&& write)
    {
        if(!Held(Kit,Clutch)||velocity<0||velocity>127)return false;
        if(velocity==0)Quiet(Kit,Clutch,66,write);
        else SoundNote(Kit,Clutch,velocity,0,write);
        return true;
    }
    template<class Sink>bool Down(int id,int s,int velocity,int fingering,int tint,Sink&& write,bool positionOnly=false)
    {
        if(!Valid(id,s)||velocity<1||velocity>127||fingering<0||fingering>RangeCents(id)||tint< -100||tint>100)return false;
        if(Amplified(id)&&fingering%100)return false;
        FNote& p=Nodes[id][s];
        if(p.Held&&((id==Piano&&s>=Soft)||(id==Kit&&s==Clutch)))return true;
        p.Held=true;
        if(id!=Zither)p.Offset=fingering;
        if(id==Violin)
        {
            int j=3;
            while(j>0&&BowOrder[j]!=s)--j;
            while(j>0){BowOrder[j]=BowOrder[j-1];--j;}
            BowOrder[0]=s;BowForce[s]=velocity;
        }
        write(FMessage{ETouch::Strike,id,s,0,velocity});
        if(id==Piano&&s>=Soft)
        {
            if(s==Sostenuto)for(int k=0;k<88;++k)Nodes[Piano][k].Caught=Held(Piano,k);
            return true;
        }
        if(id==Piano&&Held(Piano,Soft))
        {
            velocity=ClampI((velocity*72+50)/100,1,127);
            tint=ClampI(tint-39,-100,100);
        }
        if(id==Kit&&s==Clutch)
        {
            Quiet(Kit,Hat,55,write);
            // GM 42 closes before the stick hits. The pedal chick has its
            // own GM 44 command and should not be doubled on a closed hat.
            if(positionOnly)return true;
        }
        if(id==Kit&&s==Hat&&Held(Kit,Clutch))Quiet(Kit,Hat,46,write);
        if(id==Violin||Amplified(id))Quiet(id,s,27,write);
        SoundNote(id,s,velocity,tint,write);
        return true;
    }
    template<class Sink>bool Up(int id,int s,Sink&& write)
    {
        if(!Valid(id,s))return false;
        FNote& p=Nodes[id][s];
        if(!p.Held)return true;
        p.Held=false;
        if(id==Violin&&Current==id&&Last==s)
        {
            const int k=ActiveBow();
            if(k>=0){Last=k;Level=BowForce[k];Cents=PitchCents(id,k);}
        }
        write(FMessage{ETouch::Lift,id,s});
        if(id==Piano)
        {
            if(s==Sustain||s==Sostenuto)
            {
                for(int k=0;k<88;++k)
                {
                    if(s==Sostenuto)Nodes[Piano][k].Caught=false;
                    Damp(k,write);
                }
            }
            else if(s<88)Damp(s,write);
        }
        else if(id==Violin)Quiet(id,s,0,write);
        // Releasing the pick or mallet doesn't stop a freely vibrating string
        // or bar. A second hand can explicitly damp that one physical voice.
        return true;
    }
    template<class Sink>bool Stop(int id,int s,Sink&& write)
    {
        if(!Up(id,s,write))return false;
        Quiet(id,s,id==Kit?66:93,write);
        return true;
    }
    template<class Sink>bool Press(int id,int s,int cents,Sink&& write)
    {
        if(!Valid(id,s)||!RangeCents(id)||cents<0||cents>RangeCents(id)||(Amplified(id)&&cents%100))return false;
        FNote& p=Nodes[id][s];
        if(p.Offset==cents)return true;
        p.Offset=cents;
        if(id==Zither)write(FMessage{ETouch::Bend,id,s,cents});
        if(p.Ringing)
        {
            const int target=PitchCents(id,s);
            if(Current==id&&Last==s)Cents=target;
            write(FMessage{ETouch::Pitch,id,s,target});
        }
        return true;
    }
    template<class Sink>void Power(bool line,bool guitar,bool bass,Sink&& write)
    {
        Line=line;Amp[0]=guitar;Amp[1]=bass;
        for(int id=Guitar;id<=Bass;id+=Bass-Guitar)
            if(!IsOn(id))for(int s=0;s<Keys[id];++s)Quiet(id,s,34,write);
    }
    template<class Sink>void Reset(Sink&& write)
    {
        for(int id=0;id<Desks;++id)for(int s=0;s<Keys[id];++s)Nodes[id][s]=FNote{};
        Current=-1;Last=-1;Cents=-1;Level=0;
        write(FMessage{ETouch::Clear});
    }
};
}
