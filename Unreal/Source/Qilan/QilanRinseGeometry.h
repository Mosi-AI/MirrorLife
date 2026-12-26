#pragma once

#include "QilanRinseProgram.h"
#include "QilanClearance.h"

// Pure centimetre geometry, matching Studio/rinsehouse.py. Shared by the
// world components, hand interaction, player clearance and regression tests.
namespace QRinse
{
    using QClear::V;
    using QClear::OBB;
    constexpr int PlateCount=11;
    constexpr int BowlCount=7;
    constexpr int DoorParts=PlateCount+BowlCount+3;
    struct Piece
    {
        V Centre;
        V Half;
    };
    inline double Side(bool bDry){return bDry?-1.:1.;}
    inline V PivotFromCentre(bool bDry){return {-Side(bDry)*24.3,3.4,0.};}
    inline Piece Band(int Index,int Count,double Radius,double MidX,double MidY,double Depth)
    {
        const double H=Radius/Count;
        const double Z=(2*Index+1-Count)*H;
        const double Edge=std::fmax(0.,std::abs(Z)-H);
        const double HalfX=std::sqrt(std::fmax(0.,Radius*Radius-Edge*Edge));
        return {{MidX,MidY,Z},{HalfX,Depth,H+.008}};
    }
    inline Piece Cut(bool bDry,int Index)
    {
        const double S=Side(bDry),X=S*24.3;
        if(Index<PlateCount)return Band(Index,PlateCount,bDry?23.94:23.82,X,-1.04,2.06);
        if(Index<PlateCount+BowlCount)return Band(Index-PlateCount,BowlCount,16.48,X,-5.52,2.815);
        if(Index==PlateCount+BowlCount)return {{S*45.394,2.264,0.},{1.099,1.562,5.635}}; // bow
        if(Index==PlateCount+BowlCount+1)return {{S*48.188,-2.039,0.},{1.19,1.295,.66}}; // catch
        return {{0.,0.,0.},{.898,.898,3.231}}; // pivot pin
    }
    inline OBB At(const V& Pivot,double Yaw,const Piece& Part)
    {
        const double C=std::cos(Yaw),S=std::sin(Yaw);
        const V X{C,S,0.},Y{-S,C,0.},Z{0.,0.,1.};
        const auto P=Part.Centre;
        return {Pivot+X*P.x+Y*P.y+Z*P.z,Part.Half,{X,Y,Z}};
    }
    inline OBB Switch(const V& Hub,int ActionIndex)
    {
        constexpr double Offsets[5]={0.,-4.4,18.,22.6,27.1};
        const bool bDial=ActionIndex==1;
        const V Offset{Offsets[ActionIndex],bDial?1.96:2.25,35.1};
        return {Hub+Offset,bDial?V{4.344,1.45,4.344}:V{1.924,.718,2.026}};
    }
    inline double Target(const OBB& B,const V& Eye,const V& Direction)
    {
        const V D=Eye-B.c;
        const double H[3]={B.half.x,B.half.y,B.half.z};
        double Low=0.,High=280.;
        for(int J=0;J<3;++J)
        {
            const double P=D.dot(B.a[J]);
            const double R=Direction.dot(B.a[J]);
            if(std::abs(R)<1.e-8)
            {
                if(std::abs(P)>H[J])return 1.e6;
                continue;
            }
            const double A=(-H[J]-P)/R,C=(H[J]-P)/R;
            Low=std::fmax(Low,std::fmin(A,C));
            High=std::fmin(High,std::fmax(A,C));
            if(High<Low)return 1.e6;
        }
        return Low>1.?Low:1.e6;
    }
    inline int Select(const V& Hub,const V& Pivot,const Unit& Device,const V& Eye,const V& Direction,double& Distance)
    {
        if(Eye.y<Hub.y-.25||(Eye-Hub).sq()>335.*335.)return -1;
        int Choice=-1;
        auto Offer=[&](int Index,const OBB& Box)
        {
            const double D=Target(Box,Eye,Direction);
            if(D<Distance&&D<=280.){Distance=D;Choice=Index;}
        };
        for(int K=0;K<DoorParts;++K)Offer(0,At(Pivot,Device.DoorAngle(),Cut(Device.bDry,K)));
        for(int K=1;K<ControlCount;++K)Offer(K,Switch(Hub,K));
        return Choice;
    }
    inline double BodyGap(const OBB& Box,const V& P,double Foot)
    {
        if(Box.c.z+Box.half.z<Foot+3.||Box.c.z-Box.half.z>Foot+174.)return 1.e12;
        const V D=P-Box.c;
        const double X=std::fmax(0.,std::abs(D.dot(Box.a[0]))-Box.half.x);
        const double Y=std::fmax(0.,std::abs(D.dot(Box.a[1]))-Box.half.y);
        return X*X+Y*Y;
    }
    inline bool InvadesBody(const OBB& A,const OBB& B,const V& P,const V& Q,double Foot)
    {
        constexpr double Radius=17.2;
        const double Gap=BodyGap(B,Q,Foot);
        return Gap<Radius*Radius&&Gap+1.e-7<BodyGap(A,P,Foot);
    }
    inline bool InvadesItem(const OBB& A,const OBB& B,const OBB& Item)
    {
        QClear::Hit Hit;
        QClear::sweep(A,B.c-A.c,Item,.025,Hit);
        if(Hit.blocked&&Hit.t<.999999)return true;
        return QClear::clearance(B,Item)<std::fmin(.025,QClear::clearance(A,Item))-.0008;
    }
    inline bool Foreign(const V& Hub,const OBB& Item)
    {
        const OBB Pocket{Hub+V{0.,-20.9,0.},{23.8,21.1,23.8}};
        return QClear::clearance(Pocket,Item)<.003;
    }
}
