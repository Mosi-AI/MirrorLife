
#pragma once
#include "QilanRainModel.h"

// Thin cylindrical filaments, refracting beads, a metered floor film and a
// hanging hose. All positions use the same shower-local space as the solver.
namespace QShower
{
    struct Vertex
    {
        V3 P,N;
        double U,V;
    };
    struct Mesh
    {
        std::vector<Vertex> Points;
        std::vector<int> Indices;
        int Size()const{return int(Points.size());}
        void Clear(){Points.clear();Indices.clear();}
        void Add(V3 P,V3 N,double U,double V){Points.push_back({P,N,U,V});}
        void Face(int A,int B,int C)
        {
            // Reverse winding at the Unreal boundary only.
            Indices.push_back(A);Indices.push_back(C);Indices.push_back(B);
        }
        void Join(int I,int J,int N,bool Closed=true)
        {
            for(int A=0;A<(Closed?N:N-1);A++)
            {
                const int B=(A+1)%N;
                Face(I+A,I+B,J+B);Face(I+A,J+B,J+A);
            }
        }
        void Thread(V3 Start,V3 Stop,double R,double Alpha,double Detail,bool Bead)
        {
            const V3 Axis=Stop-Start;
            const double D=Axis.Length();
            if(D<.00017||!(R>0.&&Alpha>.0001))return;
            const V3 V=Axis/D;
            const V3 U=(std::fabs(V.X)<.91?V3{1.,0.,0.}:V3{0.,1.,0.}).Cross(V).Axis();
            const V3 W=V.Cross(U);
            // A constant projected diameter changes smoothly from an unbroken
            // thread to a shorter, tapered packet. No billboard faces the lens.
            constexpr double S=.86602540378443865;
            const V3 Axes[6]={U,U*.5+W*S,U*(-.5)+W*S,U*(-1.),U*(-.5)-W*S,U*.5-W*S};
            const int I=Size();
            const V3 A=Start+Axis*(Bead?.155:0.);
            const V3 B=Stop-Axis*(Bead?.245:0.);
            for(const auto& N:Axes)Add(A+N*(R*(Bead?.57:1.)),Bead?(N-V*.38).Axis():N,Alpha*(Bead?.73:1.),Detail);
            for(const auto& N:Axes)Add(B+N*R,Bead?(N+V*.16).Axis():N,Alpha,Detail);
            Join(I,I+6,6);
            if(!Bead)return;
            const int Back=Size();
            Add(Start,V*(-1.),Alpha*.35,Detail);
            Add(Stop,V,Alpha,Detail);
            for(int N=0;N<6;N++)
            {
                Face(I+N,Back,I+(N+1)%6);
                Face(I+6+N,I+6+(N+1)%6,Back+1);
            }
        }
        void Lens(V3 P,V3 Across,V3 Up,double A,double B,double H,double Alpha)
        {
            if(A<.00012||B<.00012||H<.00008)return;
            const V3 Front=Across.Cross(Up);
            const int K=Size();
            constexpr double S=.7071067811865475;
            constexpr double X[8]={1.,S,0.,-S,-1.,-S,0.,S};
            constexpr double Y[8]={0.,S,1.,S,0.,-S,-1.,-S};
            for(int R=0;R<2;R++)
            {
                const double Span=R?.665:1.;
                for(int J=0;J<8;J++)
                {
                    // The lower heel is fuller than the trailing neck.
                    const auto D=Across*(A*X[J]*(1.-Y[J]*.22))+Up*(B*Y[J]);
                    const auto N=Across*(H*X[J]/A)+Up*(H*Y[J]/B)+Front*(R?.75:.15);
                    Add(P+D*Span+Front*(R?H*.72:0.),N.Axis(),R?Alpha:Alpha*.48,.063);
                }
            }
            Add(P+Front*H,Front,Alpha,.049);
            Join(K,K+8,8);
            for(int J=0;J<8;J++)Face(K+8+J,K+8+(J+1)%8,K+16);
        }
    };
    struct Skin
    {
        Mesh Water,Film,Flex;
        void Air(const Stream& S,bool Far)
        {
            Water.Clear();
            std::array<V3,Ports> Last{};
            std::array<double,Ports> Stamp{};
            for(int I=0;I<Ports;I++)Last[I]=S.Origins[I].P;
            for(auto It=S.Live.rbegin();It!=S.Live.rend();++It)
            {
                const Drop& D=*It;
                const double Speed=D.Speed.Length();
                if(D.Hole<0)
                {
                    if(Far&&(D.Seed&1u))continue;
                    const double R=Bound(.00045+std::cbrt(D.Ml)*.0021,.00045,.0016);
                    const V3 T=D.Speed.Axis()*std::fmin(Speed*.005,D.Age*Speed*.75);
                    Water.Thread(D.P-T,D.P,R,.238,.267,true);
                    continue;
                }
                const int I=D.Hole;
                if(Far&&I<Top&&((I*61+3)%5)>1)continue;
                const auto& Port=S.Origins[I];
                const double Q=Unit(D.Ml/(I<Top?.018:.09));
                const double R=Bound(std::sqrt(D.Ml*1.e-6/(Stream::Period*std::fmax(.5,Speed)*Turn*.5)),
                        (I<Top?.00032:.00047)*(.52+.48*Q),.00134)*(Far?1.31:1.);
                const bool Tied=(Stamp[I]>.0||Port.Radius>.00003)&&D.Age-Stamp[I]<.051;
                const double Cut=I<Top?.115+.112*Hash(uint32_t(I+754)):.21+.079*Hash(uint32_t(I+1045));
                const bool Smooth=Tied&&D.Age<Cut;
                const double Pulse=.81+.19*Hash(D.Seed+28);
                const double Alpha=(.127+.078*Q)*(Far?.84:1.);
                V3 A=Last[I];
                if(!Smooth)
                {
                    const double Length=std::fmin(D.Age,.0138*Pulse)*Speed;
                    // Broken lengths decrease with flight age. Keep the tip
                    // at the integrated position so it cannot overshoot impact.
                    const double Reach=Length*(1.-.68*Ease((D.Age-Cut)*3.3));
                    A=D.P-D.Speed.Axis()*Reach;
                }
                if((D.P-A).Length()<.276)
                    Water.Thread(A,D.P,R*(Smooth?1.18:1.57),Alpha*Pulse,Smooth?.052:.123,!Smooth);
                Last[I]=D.P;Stamp[I]=D.Age;
            }
        }
        void Bed(const Stream& S)
        {
            constexpr int W=Runoff::W,H=Runoff::H;
            const auto& G=S.Floor;
            const Rack& Bay=S.Bay;
            if(G.Total<1.e-5)return;
            const double DX=(Bay.Right()-Bay.Left())/W,DY=(Bay.End()-Bay.Start())/H;
            const double Area=DX*DY;
            const auto Level=[&](int I,int J){
                return .25*(G.At(I,J)+G.At(I-1,J)+G.At(I,J-1)+G.At(I-1,J-1))/(1000.*Area);
            };
            for(int J=0;J<=H;J++)
                for(int I=0;I<=W;I++)
                {
                    const double X=Bay.Left()+I*DX,Y=Bay.Start()+J*DY;
                    const double LevelMM=Level(I,J);
                    const double Wet=Ease(LevelMM/.061);
                    const double Weight=Unit(LevelMM/.34);
                    const double Wave=.023*std::sin(119.*Y+10.*S.Now+2.*std::sin(57.*X))+.013*std::sin(121.*X+S.Now*3.);
                    const double Z=Bay.Surface(Y)+.00024+.001*std::fmin(2.8,LevelMM);
                    const double Sx=.0005*(Level(I+1,J)-Level(I-1,J))/DX;
                    const double Sy=.0005*(Level(I,J+1)-Level(I,J-1))/DY;
                    const V3 N=V3{-Sx+Wave*Weight,-Bay.Pitch()-Sy+.71*Wave*Weight,1.}.Axis();
                    Film.Add({X,Y,Z},N,Wet*(.072+.149*Weight),.206-.137*Weight);
                    if(I==0||J==0)continue;
                    const int A=Film.Size()-1-(W+1)-1;
                    if(Film.Points[A].U+Film.Points[A+1].U+Film.Points[A+W+1].U+Film.Points[A+W+2].U<.0002)continue;
                    Film.Face(A,A+1,A+W+2);Film.Face(A,A+W+2,A+W+1);
                }
            if(Film.Indices.empty())Film.Clear();
        }
        void Pane(const Stream& S,const Glass& G,bool Side)
        {
            if(G.Total<.00005)return;
            const Rack& Bay=S.Bay;
            const V3 Across=Side?V3{0.,1.,0.}:V3{1.,0.,0.};
            const V3 Up{0.,0.,1.};
            const V3 Normal=Across.Cross(Up);
            const V3 Anchor=Side?V3{.00057,Bay.SideStart()+.003,S.PaneLow()+.003}:
                                       V3{Bay.FrontStart()+.003,Bay.Depth-.00057,S.PaneLow()+.003};
            const double DX=(Side?Bay.SideWidth()-.006:Bay.FrontWidth()-.006)/Glass::W;
            const double DY=(S.PaneTop()-S.PaneLow()-.006)/Glass::H;
            for(int I=0;I<Glass::W;I++)
            {
                const uint32_t Seed=1121u+uint32_t(I)*1031u;
                const double Wick=.21+.58*Hash(Seed);
                for(int J=0;J<Glass::H;J++)
                {
                    const double Ml=G.At(I,J);
                    if(Ml<=.00026)continue;
                    const double Thick=Unit(Ml/(DX*DY*209.));
                    const double Fade=Ease(Ml/.011);
                    const uint32_t Slip=Seed+uint32_t(J)*127u;
                    const double CellX=DX*(I+Wick);
                    const double Slant=.00142*std::sin(1.42*J+I*1.173);
                    const double CellY=DY*(J+.40+.23*Hash(Slip+103));
                    V3 P=Anchor+Across*(CellX+Slant)+Up*CellY;
                    const double Radius=.00068+.00136*Thick;
                    Film.Lens(P,Across,Up,Radius,Radius*(1.32+2.3*Thick),Radius*.78,.225*Fade);
                    const double Y=DY*J;
                    if(Ml>.032)
                    {
                        // A narrow moving runnel and a feathered fringe. All
                        // blades sit on the inner face, never on the clamps.
                        const double Half=.00037+.00147*Thick,Power=.037+.081*Thick;
                        const int K=Film.Size();
                        const double Waterline=G.At(I,J-1);
                        for(int R=0;R<=3;R++)
                        {
                            const double U=R/3.;
                            const double CurveX=.00142*std::sin(1.42*(J+U-.5)+I*1.173);
                            const V3 Q=Anchor+Across*(CellX+CurveX)+Up*(Y+DY*U)+Normal*.00008;
                            const double Gain=(R==0&&Waterline<=.032)||(R==3&&G.At(I,J+1)<=.032)?.12:1.;
                            Film.Add(Q-Across*Half,(Normal-Across*.57).Axis(),Power*Gain,.067);
                            Film.Add(Q+Normal*(Half*.36),Normal,Power*.78*Gain,.051);
                            Film.Add(Q+Across*Half,(Normal+Across*.57).Axis(),Power*Gain,.067);
                        }
                        for(int R=0;R<3;R++)Film.Join(K+3*R,K+3*(R+1),3,false);
                    }
                    for(uint32_t L=0;L<3;L++)
                    {
                        const uint32_t U=Slip+L*137u;
                        const double X=I+.12+.76*Hash(U+1),H=J+.09+.81*Hash(U+2);
                        const double R=.00032+.00077*Hash(U+3);
                        const V3 Q=Anchor+Across*(X*DX)+Up*(H*DY);
                        if(std::fabs(X*DX-CellX)<.0049)continue;
                        Film.Lens(Q,Across,Up,R,R*(1.14+.67*Hash(U+7)),R*.73,.176*Fade);
                    }
                }
            }
        }
        void Draw(const Stream& S,bool Far)
        {
            Air(S,Far);
            Film.Clear();
            Bed(S);
            Pane(S,S.Front,false);
            if(S.Bay.Deep())Pane(S,S.Side,true);
        }
        void Hose(const Rack& Bay,const Pose& P)
        {
            Flex.Clear();
            const Curve Arc=Tube(P);
            V3 U{1.,0.,0.};
            V3 Previous=Arc.A;
            double Distance=0.;
            for(int J=0;J<=51;J++)
            {
                const V3 V=Arc.Eval(J/51.);
                const V3 T=(Arc.Eval(std::fmin(1.,(J+1)/51.))-Arc.Eval(std::fmax(0.,(J-1)/51.))).Axis();
                U=(U-T*T.Dot(U)).Axis();
                const V3 L=T.Cross(U);
                Distance+=(V-Previous).Length();Previous=V;
                const int K=Flex.Size();
                for(int I=0;I<=12;I++)
                {
                    const double A=I*Turn/12.;
                    const V3 N=U*std::cos(A)+L*std::sin(A);
                    Flex.Add(Bay.Clip+Bay.Frame(V+N*.0091),Bay.Frame(N),I/12.,Distance/.05718);
                }
                if(J)Flex.Join(K-13,K,13,false);
            }
        }
    };
}
