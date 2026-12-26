#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

// Falling drops in metres, fixed 60 Hz. Each visible streak represents many
// real drops. The independent mass balance integrates mm/h per square metre.
namespace QStorm
{
    constexpr int Size=2048,MaxDrops=11264,MaxSplashes=1536;
    constexpr int Bytes=Size*Size*4;
    constexpr double Step=1./60.;
    enum class Surface:std::uint8_t {Empty,Stone,Turf,Soil,Pool,Pond,Timber,Metal,Glass};
    struct Point {float X=0.f,Y=0.f,Z=0.f;};
    struct Ground {float Z=-.16f; Surface Type=Surface::Empty;};
    struct Field
    {
        const std::uint8_t* Data=nullptr;
        bool Load(const std::uint8_t* Source,int Length)
        {
            Data=Length==Bytes?Source:nullptr;
            return Data!=nullptr;
        }
        Ground Read(float X,float Y)const
        {
            if(!Data || !(X>=-8.f && Y>=-10.f && X<56.f && Y<54.f))return {};
            const int I=int((X+8.f)*32.f),J=int((Y+10.f)*32.f);
            if(I>=Size || J>=Size)return {};
            const auto* B=Data+4*(I+Size*J);
            return {float(int(B[0])+int(B[1])*256-16384)*.001f,Surface(B[2])};
        }
        // March every crossed cell. A roof edge seen obliquely must not
        // allow a particle to move under its far lip in a single time step.
        bool Move(Point A,Point& B,Ground& Hit)const
        {
            const float DX=B.X-A.X,DY=B.Y-A.Y,DZ=B.Z-A.Z;
            const int N=1+int(std::max(std::abs(DX),std::abs(DY))*72.f);
            float Last=0.f;
            for(int I=1;I<=N;++I)
            {
                const float U=float(I)/float(N);
                const Point Q{A.X+DX*U,A.Y+DY*U,A.Z+DZ*U};
                const Ground Floor=Read(Q.X,Q.Y);
                if(Q.Z<=Floor.Z+.0025f)
                {
                    if(A.Z<Floor.Z-.002f)
                    {
                        // First contact with the vertical envelope. Do not
                        // project a spurious splash on an upper roof.
                        B={A.X+DX*Last,A.Y+DY*Last,A.Z+DZ*Last};
                        Hit={B.Z,Surface::Empty};
                        return true;
                    }
                    const float V=DZ<-.00001f?std::clamp((Floor.Z+.0025f-A.Z)/DZ,Last,U):Last;
                    B={A.X+DX*V,A.Y+DY*V,Floor.Z+.0025f};
                    Hit=Floor;
                    return true;
                }
                Last=U;
            }
            return false;
        }
    };
    struct Drop
    {
        Point Position;
        float Down=0.f,SizeMM=0.f,Wave=0.f,Alpha=0.f;
        float DriftX=0.f,DriftY=0.f;
        float Seed=0.f;
        bool Live=false;
    };
    struct Splash
    {
        Point Position;
        Surface Type=Surface::Empty;
        float Age=1.f,Duration=0.f,SizeMM=0.f,Spin=0.f;
        bool Live()const{return Age<Duration;}
    };
    struct Film
    {
        double RainMM=0.,FlakesMM=0.,WetMM=0.,SunkMM=0.,DriedMM=0.,SleetMM=0.;
        void Tick(double Amount,bool Winter,double Breeze,double Daylight,double Seconds=Step)
        {
            // The day clock can advance by tens of simulated seconds per
            // fixed meteorological tick. Bound wetting and drying substeps.
            if(Seconds>1.000001)
            {
                const int Count=int(std::ceil(Seconds));
                for(int I=0;I<Count;++I)Tick(Amount,Winter,Breeze,Daylight,Seconds/Count);
                return;
            }
            const double Depth=Amount*Seconds/3600.;
            if(Winter)
            {
                FlakesMM+=Depth;
                const double Freeze=std::min(WetMM,.001*Seconds);
                SleetMM+=Freeze;WetMM-=Freeze;
                return;
            }
            RainMM+=Depth;
            const double Melt=std::min(SleetMM,.001*Seconds*(1.+Daylight));
            SleetMM-=Melt;WetMM+=Melt;
            const double Wet=WetMM+Depth;
            const double Loss=std::min(Wet,(.000142+.000258*Daylight+.000104*Breeze)*Seconds*
                std::min(1.,Wet/.012)*std::clamp(1.-Amount*.071,0.,1.));
            DriedMM+=Loss;
            // A thin film remains after a shower. Excess volume drains.
            WetMM=std::min(.16,Wet-Loss);
            SunkMM+=Wet-Loss-WetMM;
        }
        double Error()const{return std::abs(RainMM-(WetMM+SunkMM+DriedMM+SleetMM));}
        float Weight()const{return float(std::clamp(std::sqrt(WetMM/.109),0.,1.));}
    };
    struct Model
    {
        Field Shield;
        Film Pavement;
        std::array<Drop,MaxDrops> Drops{};
        std::array<Splash,MaxSplashes> Splashes{};
        std::uint32_t Bits=0x2C731A41u;
        int Setting=0,Last=0,Cursor=0,Visible=0,Impacts=0,Steps=0;
        bool Snow=false,Valid=false;
        double Remainder=0.,Clock=0.;
        float Strength=0.f,Drift=0.f,MassRate=0.f,Air=1.f;
        Point Origin;
        float Rand()
        {
            Bits^=Bits<<13;Bits^=Bits>>17;Bits^=Bits<<5;
            return float(Bits>>8)*(1.f/16777216.f);
        }
        void Request(int Mode){Setting=std::clamp(Mode,0,2);}
        float CurrentRate()const{return Strength*(Snow?4.5f:16.8f);}
        void Clear()
        {
            for(auto& D:Drops)D.Live=false;
            for(auto& S:Splashes)S.Age=1.f;
            Last=0;Visible=0;Impacts=0;
        }
        float Roof(float X,float Y)const{return Shield.Read(X,Y).Z;}
        void Birth(Drop& D,bool Throughout)
        {
            const float Azimuth=6.283185f*Rand();
            // More samples near the lens. Density falls smoothly through
            // the outer band, including when seen from an upstairs room.
            const float Radius=1.1f+28.f*std::pow(Rand(),.778f);
            D.Position.X=Origin.X+std::cos(Azimuth)*Radius;
            D.Position.Y=Origin.Y+std::sin(Azimuth)*Radius;
            // At high crosswinds an emitter only above the lens empties the
            // near field, especially with slow flakes. Replenish through the
            // windward side as well, sampled uniformly in projected width.
            // Use the same roof height and segment checks as for vertical fall.
            const float Speed=Air*Drift;
            if(!Throughout && Air>1.01f && Speed>1.7f &&
                Rand()<(Speed-1.7f)/(Speed+(Snow?.05f:6.1f)))
            {
                auto Flow=Advection(float(std::fmod(Clock,21600.)),1.f);
                const float N=std::sqrt(Flow.X*Flow.X+Flow.Y*Flow.Y);
                const float Cross=(2.f*Rand()-1.f)*27.f;
                const float Fetch=std::sqrt(28.f*28.f-Cross*Cross);
                D.Position.X=Origin.X-(Fetch*Flow.X-Cross*Flow.Y)/N;
                D.Position.Y=Origin.Y-(Fetch*Flow.Y+Cross*Flow.X)/N;
                Throughout=true;
            }
            const float Top=std::max(13.7f,Origin.Z+8.5f);
            const float SurfaceZ=std::max(Roof(D.Position.X,D.Position.Y),-4.25f);
            const float Depth=std::max(1.f,Top-SurfaceZ);
            D.Position.Z=Throughout?SurfaceZ+.005f+(Depth-.005f)*Rand():Top+Rand()*.39f;
            D.Seed=Rand();
            D.Wave=Rand()*6.283185f;
            D.SizeMM=Snow?.89f+2.59f*D.Seed:.73f+1.65f*D.Seed;
            D.Down=Snow?.48f+.83f*Rand():4.21f+3.77f*D.Seed;
            D.DriftX=D.DriftY=D.Alpha=0.f;D.Live=true;
        }
        void Contact(const Drop& D,const Ground& Hit)
        {
            if(Hit.Type==Surface::Empty || !D.Live)return;
            const bool Water=Hit.Type==Surface::Pond||Hit.Type==Surface::Pool;
            if(!Water && (Snow || Hit.Type==Surface::Turf||Hit.Type==Surface::Soil||D.Seed<.22f))return;
            auto& S=Splashes[Cursor];
            Cursor=(Cursor+1)%MaxSplashes;
            S.Position=D.Position;
            S.Position.Z=Hit.Z+.0031f;
            S.Type=Hit.Type;
            S.Age=0.f;S.Spin=D.Wave;
            S.Duration=Water?.37f+.24f*Rand():.104f+.094f*Rand();
            S.SizeMM=D.SizeMM;
        }
        // Same horizontal field for rain, snow and the local window pressure.
        // Drag changes the speed of a flake, never the wind outside the sash.
        Point Advection(float Wave,float Drag)const
        {
            const float Push=Drift*Drag*Air*(.85f+.15f*std::sin(Wave*.81f));
            const float North=Push*(-.56f+.28f*std::sin(Wave*.424f));
            const float East=Push*(.77f+.18f*std::cos(Wave*.31f));
            return {East,North,0.f};
        }
        void Tick(float Breeze,float Sun,double WeatherRate=1.)
        {
            ++Steps;Clock+=Step;
            const float Goal=Setting==0?0.f:(Setting==1?.36f:1.f);
            Strength+=std::clamp(Goal-Strength,-.0073f,.0051f);
            Drift+=std::clamp(Breeze-Drift,-.067f,.067f);
            MassRate=CurrentRate();
            Pavement.Tick(MassRate,Snow,Drift,Sun,Step*WeatherRate);
            if(Strength<.001f)
            {
                if(Last)Clear();
                return;
            }
            const int Budget=std::clamp(int(MaxDrops*std::sqrt(Strength)*(Snow?.86f:1.f)),1,MaxDrops);
            const float Wave=float(std::fmod(Clock,21600.));
            const auto Mean=Advection(Wave,Snow?.57f:1.43f);
            const float North=Mean.Y,East=Mean.X;
            Visible=Impacts=0;
            for(int I=Budget;I<Last;++I)Drops[I].Live=false;
            for(int I=0;I<Budget;++I)
            {
                Drop& D=Drops[I];
                const float X=D.Position.X-Origin.X,Y=D.Position.Y-Origin.Y;
                if(!D.Live || X*X+Y*Y>31.f*31.f){Birth(D,true);continue;}
                const float Gust=Snow?.31f:.198f;
                D.DriftX=East*(.72f+.42f*D.Seed)+Gust*std::sin(D.Wave+Wave*1.83f);
                D.DriftY=North+Gust*std::cos(D.Wave*1.05f+Wave*1.32f);
                Point Next{D.Position.X+float(Step)*D.DriftX,D.Position.Y+float(Step)*D.DriftY,
                           D.Position.Z-float(Step)*D.Down};
                Ground Hit;
                if(Shield.Move(D.Position,Next,Hit))
                {
                    D.Position=Next;
                    Contact(D,Hit);Birth(D,false);continue;
                }
                D.Position=Next;
                D.Alpha=std::min(1.f,D.Alpha+.14f);
                ++Visible;
            }
            Last=Budget;
            for(auto& S:Splashes)if(S.Live()){S.Age+=float(Step);++Impacts;}
        }
        void Advance(double Dt,Point Eye,bool Winter,float Breeze,float Sun,double Scale=1.)
        {
            const Point Q{Eye.X-Origin.X,Eye.Y-Origin.Y,Eye.Z-Origin.Z};
            if(!Valid || Snow!=Winter || Q.X*Q.X+Q.Y*Q.Y+Q.Z*Q.Z>16.f)
            {
                Clear();Valid=true;Snow=Winter;Origin=Eye;
                // Report the new phase even if the next 60 Hz mass step is still pending.
                MassRate=CurrentRate();
            }
            // Stable world positions on short walks. Only update the source,
            // never translate visible drops with the observer.
            Origin=Eye;
            Remainder+=std::clamp(Dt,0.,.251);
            while(Remainder+1.e-10>=Step)
            {
                Tick(std::clamp(Breeze,0.f,3.f),std::clamp(Sun,0.f,1.f),std::clamp(Scale,1.,2160.));
                Remainder-=Step;
            }
        }
    };
}
