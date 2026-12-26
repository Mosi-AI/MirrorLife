#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// World X/Y in metres. A 64 m registered weather domain, not a camera stamp.
// One 3648² BGRA8 texture. Slot zero holds a 64² direct lookup. The other
// pages store signed depth, filtered world gradients and compacted snow.
namespace QSnow
{
    constexpr int Density=224,Gutter=2,Pitch=Density+2*Gutter;
    constexpr int Columns=16,Capacity=Columns*Columns,MapSize=64;
    constexpr int W=Columns*Pitch,H=W;
    constexpr double U0=-8.,V0=-10.;
    static_assert(Density*Density<=65535 && Capacity<=256 && MapSize<=Pitch);
    inline double Unit(double x){return std::clamp(x,0.,1.);}
    inline double Ramp(double x){x=Unit(x);return x*x*(3.-2.*x);}
    inline double Sqr(double x){return x*x;}
    enum class Bed:std::uint8_t {None,Powder,Flagstone,Loam,Boards};

    // Match QStorm::Surface values. Reject non-walkable receiving planes,
    // covered walks, upper slabs over interiors, pools, ponds and submerged feet.
    inline Bed Receiver(double X,double Y,double SoleZ,double SkyZ,int Material)
    {
        if(!(X>.31 && X<43.65 && Y>-2.41 && Y<39.73))return Bed::None;
        if(Material!=1 && Material!=2 && Material!=3 && Material!=6)return Bed::None;
        const bool Roof=std::abs(SkyZ-7.42)<.024 && X>=12.19 && X<=27.92 && Y>=2.92 && Y<=13.46;
        if(Roof)
        {
            if((X>16.93 && X<21.64 && Y<8.76) || Material!=1 || std::abs(SoleZ-SkyZ)>.026)return Bed::None;
            return Bed::Flagstone;
        }
        // The garden fallback walk plane differs from the planted substrate
        // by 51 mm in places. Do not apply that tolerance between storeys.
        if(!(SkyZ>=-.174 && SkyZ<=.108 && std::abs(SoleZ-SkyZ)<=.0635))return Bed::None;
        if(X>11.03 && X<34.975 && Y>2.91 && Y<13.062)return Bed::None;
        if(Material==2 && std::abs(SkyZ+.075)<.012 && X>13.33 && X<27.36 && Y>17.12 && Y<34.8)return Bed::Powder;
        if(Material==6)return Bed::Boards;
        return Material==1?Bed::Flagstone:Bed::Loam;
    }

    // Distances along a 289 x 111 mm winter last. Positive cross
    // distances run along the outside of each foot. The instep and toe box
    // are mirrored, but the loading and broken edges vary at each step.
    inline double Sole(double F,double C,int Sequence,double Load)
    {
        if(F<-.165 || F>.167 || std::abs(C)>.086)return 0.;
        const double Arch=std::exp(-Sqr((F+.029)/.033));
        const double Ball=std::exp(-Sqr((F-.056)/.059));
        const double Toe=Ramp((F-.075)/.077);
        const double Offset=.0107*Arch-.0106*Toe-.0032*Ball;
        const double Half=.043+.0127*Ball-.0118*Arch-.0045*Toe;
        const double Side=C-Offset;
        const double End=F<-.095?(F+.095)/.048:F>.085?(F-.085)/.061:0.;
        const double Body=std::sqrt(Sqr(Side/Half)+Sqr(End));
        if(Body>1.47)return 0.;
        const double Wave=.49*std::sin(F*169.+C*57.+2.79*Sequence)
                         +.33*std::sin(F*307.-C*373.+1.87*Sequence)+.18*std::cos(C*251.+F*588.);
        const double Edge=Body+.034*Wave;
        const double In=Ramp((1.055-Edge)/.252);
        const double Crest=std::exp(-Sqr((Edge-1.088)*6.93))*(1.+.174*Wave);
        const double Heel=1.-Ramp((F+.072)/.046);
        const double Front=Ramp((F+.031)/.063);
        const double Transfer=(1.-Heel)*(1.-Front);
        const double Bridge=Ramp((Side+.012)/.033);
        const double Pressure=Heel*1.033+Front*(1.-.145*Toe)+Transfer*(.26+.29*Bridge);
        // Interrupted transverse lugs, outside shoulder blocks, a split heel
        // and two forefoot channels. Rubber blocks compact the bed more than
        // the grooves. Rounded flanks soften small tread at stream resolution.
        const double Row=F+(F<-.042?.31:-.49)*std::abs(Side)+.0031*std::sin(C*75.+F*38.);
        const double Groove=1.-Ramp((std::abs(std::remainder(Row+.008,.029))-.0029)/.0057);
        const double Medial=1.-Ramp((std::abs(Side+.0065+.0042*std::sin(F*62.))-.0022)/.0041);
        const double Strap=1.-Ramp((std::abs(std::abs(Side)-.0325)-.0012)/.0042);
        const double Vee=std::max(Medial*(.75+.25*Heel),std::max(Groove,Strap*.78));
        const double Tread=1.-(.384+.061*Heel)*Vee*(1.-.58*Ramp((Body-.74)/.14));
        const double Weight=1.+.074*std::sin(Sequence*1.763)+.041*Wave;
        const double Depth=.0181*Load*Weight;
        return Depth*(.134*Crest*(.52+.48*Pressure)-In*Tread*Pressure);
    }

    struct Rect
    {
        int L=Pitch,T=Pitch,R=0,B=0;
        bool Empty()const{return L>=R || T>=B;}
        void Add(int x,int y,int r,int b)
        {
            L=std::min(L,std::max(0,x));T=std::min(T,std::max(0,y));
            R=std::max(R,std::min(Pitch,r));B=std::max(B,std::min(Pitch,b));
        }
    };
    struct Page
    {
        // Depth in 10 micrometre units. Never paint outside the receiving
        // surface. Adjacent page texels are sampled from their original page.
        int U=-1,V=-1;
        std::uint64_t Used=0;
        double Filled=0.;
        Rect Change;
        std::vector<std::int16_t> Z;
        std::vector<std::uint16_t> Live;
        void Start(int x,int y,double cover)
        {
            U=x;V=y;Filled=cover;
            Z.assign(Density*Density,0);Live.clear();
            Change={0,0,Pitch,Pitch};
        }
    };
    struct Encoded
    {
        std::uint8_t R,G,B,A;
        static std::uint8_t Pack(double X){return std::uint8_t(255.*Unit(X)+.5);}
    };
    // A contact only exists on the tick that raises its edge. X/Y are the
    // stamped sole centre and A/B are its actual, slightly splayed heading.
    struct Strike
    {
        double X,Y,A,B,Side,FreshMl,Fraction;
        int Step;
        bool Impact;
    };
    struct Field
    {
        std::array<Strike,3> Strikes{};
        int Struck=0;
        std::array<Page,Capacity> Pages;
        std::array<std::uint8_t,MapSize*MapSize> Table{};
        int Steps=0,Occupied=0,NextPage=1;
        bool Tracking=false,Right=false,Air=false,Dirty=true,MapDirty=true;
        double X=0.,Y=0.,Carry=0.,Powder=0.;
        std::uint64_t Serial=0;
        Bed Last=Bed::None;
        // x,y in world space, pressure in millimetres. Session diagnostics.
        double PrintX=0.,PrintY=0.,PrintZ=0.;
        int Live=0;
        static bool Inside(int U,int V){return U>=0 && U<MapSize && V>=0 && V<MapSize;}
        int Slot(int U,int V)const{return Inside(U,V)?Table[U+V*MapSize]:0;}
        int Units(int I,int J)const
        {
            if(I<0 || J<0 || I>=MapSize*Density || J>=MapSize*Density)return 0;
            const int K=Slot(I/Density,J/Density);
            return K?Pages[K].Z[(J%Density)*Density+I%Density]:0;
        }
        double Height(int I,int J)const{return Units(I,J)*.00001;}
        void Changed(int L,int T,int R,int B)
        {
            if(L>=R || T>=B)return;
            // The Sobel kernel needs one pixel on either side. Include the
            // bilinear halo even if a neighbouring page has not been stamped.
            --L;--T;++R;++B;
            for(int v=(T-Gutter)/Density;v<=(B+Gutter-1)/Density;v++)
            for(int u=(L-Gutter)/Density;u<=(R+Gutter-1)/Density;u++)
            {
                const int i=Slot(u,v);
                if(!i)continue;
                const int x=u*Density-Gutter,y=v*Density-Gutter;
                Pages[i].Change.Add(L-x,T-y,R-x,B-y);
                Dirty=true;
            }
        }
        void Release()
        {
            Tracking=Air=false;Carry=0.;Struck=0;
        }
        void Clear()
        {
            Release();Right=false;Powder=0.;Steps=0;Last=Bed::None;
            PrintX=PrintY=PrintZ=0.;Live=Occupied=0;
            for(auto& P:Pages){P.U=P.V=-1;P.Used=0;P.Change={};P.Live.clear();}
            Table.fill(0);Dirty=MapDirty=true;NextPage=1;
        }
        void Retire(Page& P)
        {
            if(P.U<0)return;
            Table[P.U+P.V*MapSize]=0;
            Live-=int(P.Live.size());--Occupied;
            Changed(P.U*Density,P.V*Density,(P.U+1)*Density,(P.V+1)*Density);
            P.U=P.V=-1;P.Live.clear();P.Change={};
            Dirty=MapDirty=true;
        }
        void Fill(Page& P)
        {
            if(P.U<0 || P.Live.empty())return;
            const int Q=int(std::floor(std::min(55.,Powder-P.Filled)*10.+1.e-7));
            if(Q<1)return;
            P.Filled+=.1*Q;
            std::size_t n=0;
            Rect hot;
            for(const auto pixel:P.Live)
            {
                auto& h=P.Z[pixel];
                // New dry powder fills a trough directly. The loose berm
                // settles more slowly. No camera or clock scrub erases a print.
                h=std::int16_t(h<0?std::min(0,int(h)+Q*10):std::max(0,int(h)-Q*2));
                if(h)P.Live[n++]=pixel;
                const int x=pixel%Density,y=pixel/Density;
                hot.Add(x,y,x+1,y+1);
            }
            Live-=int(P.Live.size()-n);
            P.Live.resize(n);
            if(!n){Retire(P);return;}
            Changed(P.U*Density+hot.L,P.V*Density+hot.T,P.U*Density+hot.R,P.V*Density+hot.B);
        }
        void Bury(double TotalMM,double Dt)
        {
            if(!std::isfinite(TotalMM) || !std::isfinite(Dt))return;
            if(TotalMM<Powder)
                for(auto& P:Pages)if(P.U>=0)P.Filled=TotalMM;
            Powder=TotalMM;
            if(!Live)return;
            // At most eight touched square metres per tick during fast-forward.
            // Pages are caught up before writing a new impression into them.
            int Budget=8;
            for(int t=1;t<Capacity && Budget>0;t++)
            {
                auto& P=Pages[NextPage];
                if(++NextPage==Capacity)NextPage=1;
                if(P.U>=0 && Powder+.0000001>=P.Filled+.1){Fill(P);--Budget;}
            }
        }
        Page& Reserve(int u,int v)
        {
            int slot=Slot(u,v);
            if(!slot)
            {
                slot=1;
                for(int i=1;i<Capacity;++i)
                {
                    if(Pages[i].U<0){slot=i;break;}
                    if(Pages[i].Used<Pages[slot].Used)slot=i;
                }
                auto& P=Pages[slot];
                if(P.U>=0)Retire(P);
                P.Start(u,v,Powder);Table[u+v*MapSize]=std::uint8_t(slot);
                Dirty=MapDirty=true;++Occupied;
            }
            auto& Target=Pages[slot];Target.Used=++Serial;return Target;
        }
        Encoded Sample(int I,int J)const
        {
            // Stored slopes are dZ/dX and dZ/dY in world space. The relief
            // channel is a low-pass displacement for the 31 mm lawn triangles.
            const double C=Units(I,J),L=Units(I-1,J),R=Units(I+1,J),U=Units(I,J-1),D=Units(I,J+1);
            const double LU=Units(I-1,J-1),LD=Units(I-1,J+1),RU=Units(I+1,J-1),RD=Units(I+1,J+1);
            const double Dx=(2.*(R-L)+RU+RD-LU-LD)*(.00001*Density/8.);
            const double Dy=(2.*(D-U)+LD+RD-LU-RU)*(.00001*Density/8.);
            const double Relief=(4.*C+2.*(L+R+U+D)+LU+LD+RU+RD)*(.00001/16.);
            const auto Code=[](double v){return Encoded::Pack(128./255.+v);};
            return {Code(Dx*.255),Code(Dy*.255),Code(Relief/.062),Encoded::Pack(-C/1810.)};
        }
        template<class Emit>void Flush(Emit Write)
        {
            if(!Dirty)return;
            for(int i=1;i<Capacity;++i)
            {
                auto& P=Pages[i];
                if(P.U<0 || P.Change.Empty())continue;
                const Rect Q=P.Change;
                const int ox=P.U*Density-Gutter+Q.L,oy=P.V*Density-Gutter+Q.T;
                Write((i%Columns)*Pitch+Q.L,(i/Columns)*Pitch+Q.T,Q.R-Q.L,Q.B-Q.T,
                      [&](int a,int b){return Sample(ox+a,oy+b);});
                P.Change={};
            }
            // Transfer page addresses after the corresponding texels are valid.
            if(MapDirty)Write(0,0,MapSize,MapSize,[&](int a,int b){return Encoded{Table[a+b*MapSize],0,0,0};});
            Dirty=MapDirty=false;
        }
        template<class Lookup> bool Print(double U,double V,double D,double E,bool Lateral,double Load,Lookup At,double Fraction=0.,double CoverM=1.)
        {
            if(!(U>U0+.25 && V>V0+.25 && U<U0+MapSize-.25 && V<V0+MapSize-.25))return false;
            const Bed Support=At(U,V);
            if(Support==Bed::None || CoverM<=0.)return false;
            // One unit of load compresses up to ~13 mm on stone. Scale the whole
            // tread before clamping so thin new snow retains its heel and grooves.
            const double Press=std::min(Load,CoverM/.0135);
            const double Threshold=std::min(.001,CoverM*.4);
            const int I=int((U-U0)*Density),J=int((V-V0)*Density);
            constexpr int radius=int(.194*Density)+1;
            for(int v=(J-radius)/Density;v<=(J+radius)/Density;++v)
            for(int u=(I-radius)/Density;u<=(I+radius)/Density;++u)
            {
                const int slot=Slot(u,v);if(slot)Fill(Pages[slot]);
            }
            const double Side=Lateral?1.:-1.;
            const double Toe=.089*Side+.041*std::sin(Steps*2.973);
            const double A=D*std::cos(Toe)-E*std::sin(Toe),B=D*std::sin(Toe)+E*std::cos(Toe);
            Rect hot;
            double deep=0.,fresh=0.;
            int Count=0;
            for(int y=J-radius;y<=J+radius;++y)for(int x=I-radius;x<=I+radius;++x)
            {
                const double px=U0+(x+.5)/Density,py=V0+(y+.5)/Density;
                const double a=px-U,b=py-V,fore=a*A+b*B,cross=(-a*B+b*A)*Side;
                if(std::abs(fore)>.168 || std::abs(cross)>.087)continue;
                const double Z=Sole(fore,cross,Steps,Press);
                if(std::abs(Z)<.000045)continue;
                const Bed Ground=At(px,py);
                if(Ground==Bed::None)continue;
                const double Soft=Ground==Bed::Powder?1.:Ground==Bed::Loam?.79:Ground==Bed::Boards?.53:.625;
                const double depth=std::max(-CoverM,Z*Soft);
                if(depth< -Threshold){++Count;deep=std::max(deep,-depth);}
                const int h=int(std::round(100000.*depth));
                const int old=Units(x,y);
                const int dest=h<0?std::min(old,h):old<0?old:std::max(old,h);
                if(dest==old)continue;
                // Volume newly compacted by this sole, excluding the old berm.
                // Retracing a packed path must not kick up fresh powder again.
                if(Ground==Bed::Powder && h<0)fresh+=std::min(0,old)-dest;
                auto& P=Reserve(x/Density,y/Density);
                const auto Pixel=std::uint16_t((y%Density)*Density+x%Density);
                if(!old){P.Live.push_back(Pixel);++Live;}
                P.Z[Pixel]=std::int16_t(dest);
                hot.Add(x-I+radius,y-J+radius,x-I+radius+1,y-J+radius+1);
            }
            if(!hot.Empty())Changed(I+hot.L-radius,J+hot.T-radius,I+hot.R-radius,J+hot.B-radius);
            if(!Count)return false;
            if(Support==Bed::Powder && fresh>0. && Struck<int(Strikes.size()))
                Strikes[Struck++]={U,V,A,B,Side,fresh*(10./(Density*Density)),Fraction,Steps,Load>1.1};
            ++Steps;Last=Support;PrintX=U;PrintY=V;PrintZ=deep*1000.;
            return true;
        }
        template<class Lookup> void Follow(double U,double V,bool Grounded,bool Walking,double Facing,Lookup At,double CoverM=1.)
        {
            Struck=0;
            const double DX=U-X,DY=V-Y,Length=std::sqrt(DX*DX+DY*DY);
            X=U;Y=V;
            if(!Walking || !Tracking || Length>1.17)
            {
                Tracking=Walking;Carry=Walking?.318:0.;Air=Walking && !Grounded;
                return;
            }
            if(!Grounded){Air=true;return;}
            // Side steps and walking backwards keep the toes towards the body
            // heading. The placement threshold is independent of render rate.
            const double fx=std::cos(Facing),fy=std::sin(Facing);
            const double dx=Length>.00001?DX/Length:fx,dy=Length>.00001?DY/Length:fy;
            const double dot=fx*dx+fy*dy;
            const double weight=dot>=0.?.32+.36*dot:.32*dot;
            const double ax=fx*(1.-std::abs(weight))+dx*weight;
            const double ay=fy*(1.-std::abs(weight))+dy*weight;
            const double len=std::sqrt(ax*ax+ay*ay);
            const double D=ax/len,E=ay/len;
            if(Air)
            {
                for(int S:{-1,1})Print(U-E*.112*S,V+D*.112*S,D,E,S>0,1.24,At,0.,CoverM);
                Carry=0.;Air=false;
            }
            else if(Length>.00001)
            {
                Carry+=Length;
                const double Pace=.454+.117*std::abs(dot);
                double Stride=Pace+.013*std::sin(2.367*Steps);
                while(Carry>=Stride)
                {
                    Carry-=Stride;
                    const double Offset=(Right?1.:-1.)*(.084+.007*std::cos(Steps*.85));
                    Print(U-dx*Carry-E*Offset,V-dy*Carry+D*Offset,D,E,Right,1.,At,Unit(Carry/Length),CoverM);
                    Right=!Right;
                    Stride=Pace+.013*std::sin(2.367*Steps);
                }
            }
        }
    };
}
