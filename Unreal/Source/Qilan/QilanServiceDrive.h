#pragma once
#include <algorithm>
#include <cmath>

// The return path is the traversed polyline, including a partially traversed
// current leg. No shortcut across the peninsula or through the washer doors.
namespace QService
{
    struct FPoint { double X,Y; };
    struct Drive
    {
        static constexpr FPoint Stops[]={
            {2656.7,336.5},{2550.,336.5},{2550.,565.7},{2516.9,565.7},{2516.9,390.8},
            {2587.4,390.8},{2587.4,563.2},{2550.,563.2},{2550.,336.5},{2656.7,336.5}
        };
        static constexpr int Last=int(sizeof(Stops)/sizeof(Stops[0]))-1;
        // The two outside legs may exchange order and take a fresh strip on
        // each departure. The dock approach and the charger pins stay fixed.
        FPoint Route[Last+1]{};
        double X=Stops[0].X,Y=Stops[0].Y,Angle=90.,Velocity=0.,Travel=0.,Brush=0.,Held=0.;
        int Target=0;
        bool Running=false,Back=false,Sensor=false,Pause=false;
        Drive(){for(int I=0;I<=Last;++I)Route[I]=Stops[I];}
        void Plan(bool Reverse,double Lane,double Near,double Far)
        {
            if(Running)return;
            double Left=2516.9+13.*std::clamp(Lane,0.,1.);
            double Right=2587.4-13.*std::clamp(Lane,0.,1.);
            if(Reverse)std::swap(Left,Right);
            const double Start=390.8+31.*std::clamp(Near,0.,1.);
            const double End=563.2-31.*std::clamp(Far,0.,1.);
            Route[2]={2550.,End};Route[3]={Left,End};Route[4]={Left,Start};
            Route[5]={Right,Start};Route[6]={Right,End};Route[7]={2550.,End};
        }
        static double Align(double A){return std::remainder(A,360.);}
        static double Limit(double A,double B){return (std::max)(-B,(std::min)(B,A));}
        void Toggle()
        {
            if(!Running){Running=true;Back=false;Target=1;Travel=0.;Pause=false;}
            else if(!Back){
                Back=true;Target=(std::max)(0,Target-1);Velocity=0.;
            }else Pause=!Pause;
        }
        double Height()const{return .305*(std::max)(0.,(std::min)(1.,(X-2634.)/11.));}
        template<class SensorFn>void Advance(double Dt,SensorFn CanMove)
        {
            if(!Running)return;
            int N=1+int(100.*(std::min)(Dt,.2));
            const double Step=(std::min)(.2,Dt)/N;
            for(int I=0;Running && I<N;I++){
                double Dx=Route[Target].X-X,Dy=Route[Target].Y-Y;
                double Dist=std::sqrt(Dx*Dx+Dy*Dy);
                const bool Dock=Back?Target==0:Target==Last;
                if(Dist<.00001){
                    X=Route[Target].X;Y=Route[Target].Y;Velocity=0.;
                    if(Dock){*this=Drive{};return;}
                    Target+=Back?-1:1;
                    continue;
                }
                if(Pause){Velocity=0.;continue;}
                const double Heading=Dock?90.:std::atan2(Dy,Dx)*57.2957795131-90.;
                const double Error=Align(Heading-Angle);
                Angle=Align(Angle+Limit(Error,Step*107.));
                if(std::abs(Error)>.21){Velocity=0.;continue;}
                const double Peak=Dock?16.9:27.8;
                const double Goal=(std::min)(Peak,std::sqrt(Dist*129.));
                Velocity+=Limit(Goal-Velocity,Step*71.);
                const double Ds=(std::min)(Dist,Step*Velocity);
                const double Nx=X+Ds*Dx/Dist,Ny=Y+Ds*Dy/Dist;
                Sensor=!CanMove(Nx,Ny,Dx/Dist,Dy/Dist);
                if(Sensor){
                    Velocity=0.;Held+=Step;
                    if(!Back && Held>=3.2){Toggle();Held=0.;}
                    continue;
                }
                X=Nx;Y=Ny;Travel+=Ds;Held=0.;
                Brush=Align(Brush+Step*671.);
            }
        }
    };
    // Segments clockwise from the crown, followed by the crossbar.
    inline bool Segment(int Value,int Id)
    {
        constexpr int Glyph[]={63,6,91,79,102,109,125,7,127,111};
        return Id>=0 && Id<14 && (Glyph[(Id<7?Value/10:Value)%10]&(1<<(Id%7)))!=0;
    }
}

