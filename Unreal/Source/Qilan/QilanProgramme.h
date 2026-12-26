#pragma once

// One silent programme transport per physical panel. No wall-clock reads,
// media players, network sources, or shared state across unrelated rooms.
#include <cmath>
#include <string_view>

namespace QProgramme
{
    enum class Op : unsigned char
    {
        None, Power, Toggle, Play, Pause, Stop, Prev, Next, Cycle, Back, Ahead,
        Left, Right, Up, Down, Brighter, Dimmer, Lake, Orbit, Fish
    };
    inline constexpr const char* Commands[]={
        "", "power", "toggle", "play", "pause", "stop", "prev", "next",
        "cycle", "back", "ahead", "left", "right", "up", "down", "brighter",
        "dimmer", "lake", "orbit", "fish"
    };
    inline Op Parse(std::string_view S)
    {
        for(unsigned I=1;I<=static_cast<unsigned>(Op::Fish);++I)
            if(S==Commands[I])return static_cast<Op>(I);
        return Op::None;
    }
    inline bool Direction(Op Key){return Key>=Op::Left && Key<=Op::Down;}
    inline double Limit(double V,double A,double B){return V<A?A:V>B?B:V;}
    constexpr double Period=96.;
    inline double Wrap(double V)
    {
        V=std::fmod(V,Period);
        return V<0.?V+Period:V;
    }
    struct Track
    {
        int Source=0,Resume=1,Exposure=0;
        double Position=0.;
        double X=.50,Y=.50,Vx=0.,Vy=0.,AimX=.50,AimY=.50,Age=3.;
        bool Run=false;
        bool Playing(bool Lit)const{return Source!=0 && Run && Lit;}
        double Gain()const{return std::exp2(.2*Exposure);}
        void Load(int Index)
        {
            Source=Index;Run=Index!=0;
            if(Index>0)Resume=Index;
            Position=0.;X=Y=AimX=AimY=.50;Vx=Vy=0.;Age=3.;
        }
        // Power is managed by the home's breaker and the original media mask.
        // Transport keys cannot change a switched-off deck.
        bool Apply(Op Cmd,bool Powered)
        {
            if(!Powered || Cmd==Op::None || Cmd==Op::Power)return false;
            if(Direction(Cmd))
            {
                if(Source!=3)Load(3);
                Run=true;
                AimX=Limit(AimX+.076*((Cmd==Op::Right)-(Cmd==Op::Left)),.276,.724);
                AimY=Limit(AimY+.056*((Cmd==Op::Down)-(Cmd==Op::Up)),.32,.68);
                Age=0.;
                return true;
            }
            switch(Cmd)
            {
                case Op::Toggle:
                    if(!Source)Load(Resume);
                    else Run=!Run;
                    break;
                case Op::Play: if(!Source)Load(Resume);Run=true;break;
                case Op::Pause: Run=false;break;
                case Op::Stop: Load(0);break;
                case Op::Prev: Load(Source<=1?3:Source-1);break;
                case Op::Next: Load(Source>=3?1:Source+1);break;
                case Op::Cycle: Load((Source+1)%4);break;
                case Op::Back:
                case Op::Ahead:
                    if(!Source)return false;
                    Position=Wrap(Position+(Cmd==Op::Ahead?8.:-8.));
                    break;
                case Op::Brighter: if(Exposure<2)++Exposure;break;
                case Op::Dimmer: if(Exposure>-6)--Exposure;break;
                case Op::Lake: Load(1);break;
                case Op::Orbit: Load(2);break;
                case Op::Fish: Load(3);break;
                default:return false;
            }
            return true;
        }
        static void Pursue(double& P,double& V,double Target,double Dt)
        {
            // Exact critical damping for a held waypoint. Stable even when a
            // high-resolution stream stalls and then supplies a long frame.
            constexpr double Omega=4.4;
            const double D=P-Target,E=std::exp(-Omega*Dt);
            const double Step=(V+Omega*D)*Dt;
            P=Target+(D+Step)*E;
            V=(V-Omega*Step)*E;
        }
        void Advance(double Dt,bool Visible)
        {
            if(!(Dt>0.) || !std::isfinite(Dt) || !Playing(Visible))return;
            Position=Wrap(Position+Dt);
            if(Source!=3)return;
            if(Dt>8.){X=AimX;Y=AimY;Vx=Vy=0.;Age=3.;return;}
            Pursue(X,Vx,AimX,Dt);Pursue(Y,Vy,AimY,Dt);
            Age=Limit(Age+Dt,0.,3.);
        }
    };
    inline double Eased(double V)
    {
        double X=Limit(V,0.,1.);return X*X*(3.-2.*X);
    }
    inline double Press(double Age)
    {
        if(!(Age>=0.) || Age>=.219)return 0.;
        return Eased(Age/.051)*(1.-Eased((Age-.105)/.114));
    }
    inline double Acknowledge(double Age)
    {
        if(!(Age>=0.) || Age>=.47)return 0.;
        return 1.-Eased((Age-.071)/.399);
    }
}
