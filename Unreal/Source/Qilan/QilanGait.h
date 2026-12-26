#pragma once
#include <cmath>
#include <algorithm>

// Floor contact events are integrated on the server, independent of the web
// report interval or the number of video frames a slow client actually decodes.
namespace QFoot
{
    struct Count
    {
        int Serial=0;
        double U=0.,V=0.,DX=1.,DY=0.,Travel=0.,Pause=0.,Velocity=0.;
        bool Following=false,Air=false,Impact=false;
        void Release(){Following=Air=false;Travel=Pause=Velocity=0.;}
        bool Advance(double Dt,double X,double Y,bool Enabled,bool Down,bool Swimming,bool Lawn,int Marks)
        {
            const double A=X-U,B=Y-V,D=std::sqrt(A*A+B*B);
            U=X;V=Y;
            if(!Enabled || !Following || D>115.)
            {
                Release();Following=Enabled;
                return false;
            }
            if(!Down && !Swimming){Air=true;Travel=0.;return false;}
            bool Step=false;
            Impact=Air && !Swimming;
            Air=false;
            if(D>.016)
            {
                DX=A/D;DY=B/D;
                Pause=0.;
                Velocity=std::min(680.,D/std::max(.002,Dt));
            }
            else
            {
                Pause+=Dt;
                if(Pause>.41)Travel=Velocity=0.;
            }
            if(Lawn){Travel=0.;Step=Marks>0 || Impact;}
            else if(Impact){Step=true;Travel=0.;}
            else if(D>.016)
            {
                Travel+=D;
                const double Stride=(Swimming?102.:(Velocity>322.?76.:61.))+.831*std::sin(Serial*2.33);
                Step=Travel>=Stride;
                if(Step)Travel=std::fmod(Travel,Stride);
            }
            if(Step)Serial=(Serial+1)%10000000;
            return Step;
        }
    };
}

