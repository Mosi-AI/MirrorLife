#pragma once
#include "QilanJetSkin.h"
#include "QilanMeniscus.h"
#include <array>
#include <algorithm>
#include <cmath>

// Bottle-local clipped frusta, centimetres. Side, bottom, rim and free
// surface share every clipped edge, even where one tilted plane meets
// the base, the shoulder and the opposite side of a narrow neck at once.
// The draw adapter alone owns UE resources, colour mixing and material.
namespace QBottleMesh
{
    using QJet::Point;
    constexpr int Steps=38;
    struct Shade
    {
        double Gain=1.,Coverage=1.,Optics=-.05;
    };
    struct Node
    {
        Point P,N;
        double D=0.;
        int I=-1;
    };
    struct Ring
    {
        double Z=0.,R=0.;
        std::array<Node,Steps> Wall,Edge;
    };
    inline const std::array<Point,Steps>& Circle()
    {
        static const auto Table=[](){
            std::array<Point,Steps> T;
            for(int I=0;I<Steps;++I){
                const double A=I*QJet::Circle/Steps;
                T[I]={std::cos(A),std::sin(A),0.};
            }
            return T;
        }();
        return Table;
    }

    template<class Vertex,class Triangle>
    void Build(const QPour::Form& F,Point Up,double H,double Volume,double Now,double Incoming,
               Vertex&& Add,Triangle&& Face)
    {
        if(F.N<2 || !(Volume>.00199) || !(F.Radius>0.))return;
        Up=Up.Normal({0.,0.,1.});
        const auto Side=Point{0.,0.,1.};
        const auto Basis=std::abs(Up.Z)<.84?Side:Point{1.,0.,0.};
        const auto X=Basis.Cross(Up).Normal({0.,1.,0.});
        const auto Y=Up.Cross(X);
        const double Feed=QJet::Unit(1.+(Incoming-Now)*3.2);
        const double Fade=QJet::Unit(Volume*.7);
        const double FloorGap=(std::min)(.004,.08*Volume/(QPour::Circle*F.P[0].R*F.P[0].R));
        // Match the actual 38-sided glass. The solver uses circular bores.
        // Preserve the visible heel of a tiny drop on a nearly horizontal
        // bottle by mapping the limiting hydrostatic planes into this inset
        // polygon. This correction is bounded by one glass chord and film.
        constexpr double Inset=.0061;
        double MinAxis=0.;
        for(const auto& Radial:Circle())MinAxis=(std::min)(MinAxis,Up.Dot(Radial));
        const double Span=QPour::RadiusFactor(Up.Z);
        double TrueMin=1.e8,MeshMin=1.e8,TrueMax=-1.e8,MeshMax=-1.e8;
        for(int K=0;K<F.N;++K){
            const auto& P=F.P[K];
            const double A=Up.Z*P.H,Fall=Span*P.R;
            const double B=Up.Z*(P.H+(K==0?FloorGap:K==F.N-1?-.0024:0.));
            const double Base=(P.R-Inset)*MinAxis;
            TrueMin=(std::min)(TrueMin,A-Fall);TrueMax=(std::max)(TrueMax,A+Fall);
            MeshMin=(std::min)(MeshMin,B+Base);MeshMax=(std::max)(MeshMax,B-Base);
        }
        const double Fraction=QJet::Unit(Volume/F.Capacity);
        H+=(MeshMin-TrueMin)*(1.-QJet::Smooth(.002,.49,Fraction))+
           (MeshMax-TrueMax)*QJet::Smooth(.51,.998,Fraction);
        if(H<=MeshMin)H=MeshMin+.00001;
        auto Skin=[&](Node& A){
            const double Width=std::sqrt(A.P.X*A.P.X+A.P.Y*A.P.Y);
            const double Path=QJet::Unit(Width/F.Radius);
            const double Depth=QJet::Unit(-A.D/(F.Radius*1.7));
            const Shade Tint{.992-.074*Depth-.013*Path,
                             .642+.195*Path+.132*Depth,-.13-.82*Path};
            A.I=Add(A.P,A.N,Tint);
        };
        auto Meet=[&](const Node& A,const Node& B)->Node{
            if((A.D<=0.)==(B.D<=0.))return {};
            if(A.D==0.)return A;
            if(B.D==0.)return B;
            const double T=A.D/(A.D-B.D);
            Node P;
            P.P=A.P+(B.P-A.P)*T;
            P.N=(A.N+(B.N-A.N)*T).Normal(A.N);
            Skin(P);return P;
        };
        auto BuildRing=[&](Ring& Row,int K){
            const auto P=F.P[K];
            const auto A=F.P[(std::max)(0,K-1)],B=F.P[(std::min)(F.N-1,K+1)];
            Row.R=P.R-Inset;
            Row.Z=P.H+(K==0?FloorGap:K==F.N-1?-.0024:0.);
            const double Slope=(A.R-B.R)/(B.H-A.H);
            for(int I=0;I<Steps;++I){
                auto& V=Row.Wall[I];
                const Point D=Circle()[I];
                V.P=D*Row.R+Side*Row.Z;
                V.N=(D+Side*Slope).Normal(D);
                V.D=Up.Dot(V.P)-H;
                if(std::abs(V.D)<1.e-10)V.D=0.;
                V.I=-1;
                if(V.D<=0.)Skin(V);
            }
            for(int I=0;I<Steps;++I)Row.Edge[I]=Meet(Row.Wall[I],Row.Wall[(I+1)%Steps]);
        };
        // A circular end cut by a half-plane remains convex. The straight
        // chord across the aperture coincides with the top waterline.
        auto End=[&](const Ring& Row,bool Bottom){
            Point P[Steps+3];int Count=0;
            auto Push=[&](const Node& V){
                if(V.I<0)return;
                if(Count){
                    const auto D=P[Count-1]-V.P;
                    if(D.Dot(D)<1.e-20)return;
                }
                P[Count++]=V.P;
            };
            for(int I=0;I<Steps;++I){Push(Row.Wall[I]);Push(Row.Edge[I]);}
            if(Count>1){
                const auto D=P[0]-P[Count-1];
                if(D.Dot(D)<1.e-20)--Count;
            }
            if(Count<3)return;
            Point Mid;
            for(int I=0;I<Count;++I)Mid=Mid+P[I];
            const auto N=Side*(Bottom?-1.:1.);
            const Shade Optics=Bottom?Shade{.93,.85,-.40}:Shade{1.006,.95,-.045};
            const int Core=Add(Mid*(1./Count),N,Optics);
            int Id[Steps+3];
            for(int I=0;I<Count;++I)Id[I]=Add(P[I],N,Optics);
            for(int I=0;I<Count;++I){
                const int A=Id[I],B=Id[(I+1)%Count];
                if(Bottom)Face(Core,B,A);else Face(Core,A,B);
            }
        };
        Ring Banks[2];
        BuildRing(Banks[0],0);End(Banks[0],true);
        for(int K=1;K<F.N;++K){
            const auto& Lo=Banks[(K-1)&1];
            auto& Hi=Banks[K&1];
            BuildRing(Hi,K);
            std::array<Node,Steps> Vertical;
            for(int I=0;I<Steps;++I)Vertical[I]=Meet(Lo.Wall[I],Hi.Wall[I]);
            // Clip each wall quad once. An intersection is shared with both
            // adjacent faces rather than found twice in opposite directions.
            for(int I=0;I<Steps;++I){
                const int J=(I+1)%Steps;
                int Count=0,Ids[8];
                auto Push=[&](const Node& V){
                    if(V.I>=0 && (!Count || Ids[Count-1]!=V.I))Ids[Count++]=V.I;
                };
                Push(Lo.Wall[I]);Push(Lo.Edge[I]);Push(Lo.Wall[J]);Push(Vertical[J]);
                Push(Hi.Wall[J]);Push(Hi.Edge[I]);Push(Hi.Wall[I]);Push(Vertical[I]);
                if(Count>1 && Ids[Count-1]==Ids[0])--Count;
                for(int L=2;L<Count;++L)Face(Ids[0],Ids[L-1],Ids[L]);
            }
            if(K==F.N-1)End(Hi,false);
            struct Sample{Point P;int Id;double Angle;};
            Sample Hull[Steps+7];int N=0;
            auto Collect=[&](const Node& V){
                if(V.I<0)return;
                for(int I=0;I<N;++I)if(Hull[I].Id==V.I)return;
                Hull[N++]={V.P,V.I,0.};
            };
            for(int I=0;I<Steps;++I){
                Collect(Lo.Edge[I]);Collect(Hi.Edge[I]);Collect(Vertical[I]);
            }
            if(N<3)continue;
            Point Centre;
            for(int I=0;I<N;++I)Centre=Centre+Hull[I].P;
            Centre=Centre*(1./N);
            for(int I=0;I<N;++I){
                const auto Delta=Hull[I].P-Centre;
                Hull[I].Angle=std::atan2(Delta.Dot(Y),Delta.Dot(X));
            }
            std::sort(Hull,Hull+N,[](const Sample& A,const Sample& B){return A.Angle<B.Angle;});
            // Each free patch is the intersection with just this convex
            // frustum. Connecting a global fan across the shoulder would put
            // triangles outside the glass at oblique and inverted angles.
            auto Water=[&](Point P){
                const double Width=std::sqrt(P.X*P.X+P.Y*P.Y);
                const double R=QJet::Mix(Lo.R,Hi.R,QJet::Unit((P.Z-Lo.Z)/(Hi.Z-Lo.Z)));
                const double Rim=1.-QJet::Smooth(.001,.052,R-Width);
                const auto Radial=Point{P.X,P.Y,0.}.Normal({});
                const auto D=(Radial-Up*Up.Dot(Radial)).Normal({});
                const double Ripple=Feed*.077*std::sin(Width*8.42+P.Z*2.73-Now*35.);
                const auto Normal=(Up+D*(Fade*(Ripple-.171*Rim))).Normal(Up);
                return Add(P,Normal,Shade{1.004+.048*Rim+.032*Feed,.973+.027*Rim,-.044});
            };
            const int CenterId=Water(Centre);
            int Rows[2][Steps+7];
            for(int L=0;L<3;++L){
                const double Scale=L==0?.67:L==1?.957:1.;
                auto& Id=Rows[L&1];
                for(int I=0;I<N;++I){
                    const auto P=Hull[I].P;
                    Id[I]=Water(L==2?P:Centre+(P-Centre)*Scale);
                }
                for(int I=0;I<N;++I){
                    const int J=(I+1)%N;
                    if(L==0)Face(CenterId,Id[I],Id[J]);
                    else{
                        const auto& Last=Rows[(L-1)&1];
                        Face(Last[I],Id[I],Id[J]);
                        Face(Last[I],Id[J],Last[J]);
                    }
                }
            }
        }
    }
}
