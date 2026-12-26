// Distance between the two imported convex contact cells. One witness on
// the plate is enough for the residue. Never use the overhanging skewer's
// enclosing box, or its bare supporting rod, as edible contact.
#pragma once
#include "QilanTablecare.h"
#include <vector>

namespace QDishContact
{
using QCare::Point;
inline Point Add(Point A,Point B){return {A.X+B.X,A.Y+B.Y,A.Z+B.Z};}
inline Point Sub(Point A,Point B){return {A.X-B.X,A.Y-B.Y,A.Z-B.Z};}
inline Point Times(Point A,double S){return {S*A.X,S*A.Y,S*A.Z};}
inline double Dot(Point A,Point B){return A.X*B.X+A.Y*B.Y+A.Z*B.Z;}
inline Point Cross(Point A,Point B){return {A.Y*B.Z-B.Y*A.Z,A.Z*B.X-B.Z*A.X,A.X*B.Y-B.X*A.Y};}
struct Cloud
{
    std::vector<Point> P;
    Point Low{1.e9,1.e9,1.e9},High{-1.e9,-1.e9,-1.e9};
    void Reset(){
        P.clear();Low={1.e9,1.e9,1.e9};High={-1.e9,-1.e9,-1.e9};
    }
    void Append(Point Q){
        P.push_back(Q);
        Low={QCare::Lo(Low.X,Q.X),QCare::Lo(Low.Y,Q.Y),QCare::Lo(Low.Z,Q.Z)};
        High={QCare::Hi(High.X,Q.X),QCare::Hi(High.Y,Q.Y),QCare::Hi(High.Z,Q.Z)};
    }
    bool Near(const Cloud& B,double E)const{
        return Low.Z<=B.High.Z+E && High.Z+E>=B.Low.Z &&
               Low.Y<=B.High.Y+E && High.Y+E>=B.Low.Y &&
               Low.X<=B.High.X+E && High.X+E>=B.Low.X;
    }
    Point Extreme(Point D)const{
        double Best=-1.e60;
        Point Q{};
        for(auto V:P){
            const double X=Dot(V,D);
            if(X>Best){Best=X;Q=V;}
        }
        return Q;
    }
};

struct Vertex{Point Delta,Plate;};
struct Simplex
{
    Vertex V[4]{};
    int N=0;
    Point Delta{0.,0.,-1.},Seat{};
    // Closest barycentric projection over the vertices, segments, triangles
    // and possible tetrahedron. Degenerate features reduce to their edges.
    void Project(){
        double Score=1.e100,Weights[4]={};
        auto Test=[&](int I,int J,int K,double A,double B,double C){
            const auto Q=Add(Times(V[I].Delta,A),Add(Times(V[J].Delta,B),Times(V[K].Delta,C)));
            const double D=Dot(Q,Q);
            if(D>=Score)return;
            Score=D;
            for(double& W:Weights)W=0.;
            Weights[I]+=A;Weights[J]+=B;Weights[K]+=C;
        };
        for(int I=0;I<N;++I){
            Test(I,I,I,1.,0.,0.);
            const auto Zero=Times(V[I].Delta,-1.);
            for(int J=I+1;J<N;++J){
                const auto A=Sub(V[J].Delta,V[I].Delta);
                const double A2=Dot(A,A),UA=Dot(Zero,A);
                if(A2<1.e-16)continue;
                const double U=UA/A2;
                if(U>0. && U<1.)Test(I,J,J,1.-U,U,0.);
                for(int K=J+1;K<N;++K){
                    const auto B=Sub(V[K].Delta,V[I].Delta);
                    const double B2=Dot(B,B),AB=Dot(A,B),UB=Dot(Zero,B);
                    const double Den=A2*B2-AB*AB;
                    if(Den<1.e-13)continue;
                    const double P=(UA*B2-UB*AB)/Den,Q=(UB*A2-UA*AB)/Den;
                    if(P>0. && Q>0. && P+Q<1.)Test(I,J,K,1.-P-Q,P,Q);
                }
            }
        }
        if(N==4){
            const auto A=Sub(V[1].Delta,V[0].Delta),B=Sub(V[2].Delta,V[0].Delta);
            const auto C=Sub(V[3].Delta,V[0].Delta),P=Times(V[0].Delta,-1.);
            const double Det=Dot(A,Cross(B,C));
            if(std::abs(Det)>1.e-12){
                const double X=Dot(P,Cross(B,C))/Det,Y=Dot(A,Cross(P,C))/Det,Z=Dot(A,Cross(B,P))/Det;
                if(X>=0. && Y>=0. && Z>=0. && X+Y+Z<=1.){
                    Weights[0]=1.-X-Y-Z;Weights[1]=X;Weights[2]=Y;Weights[3]=Z;
                }
            }
        }
        Delta={};Seat={};
        int Out=0;
        for(int I=0;I<N;++I)if(Weights[I]>1.e-12){
            Delta=Add(Delta,Times(V[I].Delta,Weights[I]));
            Seat=Add(Seat,Times(V[I].Plate,Weights[I]));
            V[Out++]=V[I];
        }
        N=Out;
    }
};
inline bool Probe(const Cloud& Dish,const Cloud& Food,double& Gap,Point& Bearing)
{
    if(!Dish.Near(Food,Gap) || Dish.P.empty() || Food.P.empty())return false;
    Simplex S;
    for(int K=0;K<28 && S.N<4;++K){
        const double Q=Dot(S.Delta,S.Delta);
        if(S.N && Q<1.e-11)break;
        const auto A=Dish.Extreme(Times(S.Delta,-1.));
        const auto E=Sub(A,Food.Extreme(S.Delta));
        const double Lower=Dot(E,S.Delta);
        if(Lower>0. && Lower*Lower>Gap*Gap*Q)return false;
        if(S.N && Q-Lower<1.e-10)break;
        S.V[S.N++]={E,A};
        S.Project();
    }
    const double D=Dot(S.Delta,S.Delta);
    if(!S.N || D>=Gap*Gap || S.Seat.Z<-.26)return false;
    // A skewer tip can skim the vertical side of a plate without bearing
    // on its top. Exclude those sideways air gaps even at the lip.
    const double Distance=std::sqrt(D);
    if(Distance>.006 && S.Delta.Z>-.47*Distance)return false;
    Gap=Distance;Bearing=S.Seat;return true;
}
}
