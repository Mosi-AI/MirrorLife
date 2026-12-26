#pragma once

// Single-thread game-loop gate. A single hold may log once. No output
// during intentional pouring or fast motion, even when it brushes a shelf.
namespace QMilkProbe
{
    inline bool Trigger(int Level,bool Blocked,double ErrorRad,double LimitedRad)
    {
        return (Level>0 && Blocked) || (Level>=2 && (ErrorRad>.02617993878 || LimitedRad>.00436332313));
    }
    struct FGate
    {
        const void* LastBody=nullptr;
        unsigned long long Frame=0;
        int Steady=0,Count=0;
        bool Sent=false;
        bool Sample(const void* Key,unsigned long long Tick,bool Blocked,double Speed,double Spin)
        {
            if(LastBody!=Key || Tick>Frame+1 || Tick<Frame){
                LastBody=Key;Steady=0;Count=0;Sent=false;
            }
            if(Tick==Frame && Steady>0)return false;
            Frame=Tick;
            if(!Blocked || Speed>2. || Spin>6.){
                Steady=0;
                if(!Blocked || Speed>8. || Spin>20.)Sent=false;
                return false;
            }
            if(++Steady<3 || Sent || Count>=4)return false;
            Sent=true;++Count;
            return true;
        }
    };
}
