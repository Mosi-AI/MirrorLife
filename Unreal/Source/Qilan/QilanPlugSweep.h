#pragma once
#include "QilanEngagement.h"

// A sweep in world millimetres for the constrained plug. All sockets here
// are cardinal. The authored moves are translational, including the two
// diagonal countertop clips. The cable itself is not a rigid collision hull.
namespace QPin
{
struct XYZ
{
    double X=0.,Y=0.,Z=0.;
    double operator[](int I)const{return I==0?X:I==1?Y:Z;}
    XYZ operator+(XYZ B)const{return {X+B.X,Y+B.Y,Z+B.Z};}
    XYZ operator-(XYZ B)const{return {X-B.X,Y-B.Y,Z-B.Z};}
    XYZ operator*(double S)const{return {X*S,Y*S,Z*S};}
    double Dot(XYZ B)const{return X*B.X+Y*B.Y+Z*B.Z;}
    XYZ Magnitudes()const{return {Abs(X),Abs(Y),Abs(Z)};}
};
struct Hull
{
    XYZ At,Half;
    bool Touches(XYZ P,XYZ H)const
    {
        const XYZ D=(At-P).Magnitudes(),R=Half+H;
        return D.X<R.X&&D.Y<R.Y&&D.Z<R.Z;
    }
    bool Denies(const Hull& Part,XYZ Start,XYZ End)const
    {
        // Slab intersection over the complete substep, not an endpoint
        // test. A pre-existing overlap may separate but cannot grow deeper.
        const XYZ A=Part.At+Start-At,Delta=End-Start;
        const XYZ H=Part.Half+Half-XYZ{.015,.015,.015};
        bool Inside=true,Escaping=false;
        double NearT=0.,FarT=1.;
        for(int I=0;I<3;++I)
        {
            const double X=A[I],V=Delta[I],R=H[I];
            if(Abs(X)>=R)Inside=false;
            if(Abs(V)<1.e-9){if(Abs(X)>=R)return false;continue;}
            if(X*V>0.)Escaping=true;
            const double T0=(-Sign(V)*R-X)/V,T1=(Sign(V)*R-X)/V;
            NearT=NearT<T0?T0:NearT;FarT=FarT>T1?T1:FarT;
            if(NearT>=FarT)return false;
        }
        return !(Inside&&Escaping&&Delta.Dot(A)>0.);
    }
};

struct Envelope
{
    XYZ Seat,Axis,Offset;
    Hull Parts[3],Bounds;
    // Own fixed construction: the pin channels are inside the panel and
    // the insulating clip, so a coarse backing box is not a solid barrier.
    enum class Mount { Ordinary, Counter, Track, Lamp };
    Mount Type=Mount::Ordinary;
    void Configure(const Lead& L,XYZ Origin,XYZ N,XYZ Move,Hull Shell,XYZ Boot,Mount Kind)
    {
        Seat=Origin;Axis=N;Offset=Move;Type=Kind;
        Parts[0]=Shell;
        const XYZ Sleeve=Seat+Axis*12.;
        Parts[1]={(Sleeve+Boot)*.5,(Sleeve-Boot).Magnitudes()*.5+XYZ{5.25,5.25,5.25}};
        const double HalfLength=(L.Poles==3?L.EarthMM:L.PinMM)*.5;
        const double Width=L.Poles==3?14.:10.;
        Parts[2]={Seat-Axis*HalfLength,XYZ{Width,Width,Width}+Axis.Magnitudes()*(HalfLength-Width)};
        Bounds={Seat+Move*.5,Move.Magnitudes()*.5+XYZ{69.,69.,69.}};
    }
    bool MountingVoid(const Hull& B)const
    {
        const XYZ D=B.At-Seat;
        const double Front=D.Dot(Axis)+B.Half.Dot(Axis.Magnitudes());
        if(Front<=.05)return true;
        // Recognize the original coarse, fixed proxies by local shape.
        // Do not exempt arbitrary moving objects near these stations.
        const XYZ H=B.Half;
        if(Type==Mount::Counter)
        {
            const bool Lid=Abs(D.X+17.)<.2&&Abs(D.Y)<.2&&Abs(H.X-45.5)<.2&&Abs(H.Y-37.)<.2&&Abs(H.Z-29.)<.2;
            const bool ClipBase=Abs(D.X-Offset.X)<.2&&Abs(D.Y-Offset.Y)<.2&&Front<2.&&H.Z<4.1;
            return Lid||ClipBase;
        }
        if(Type==Mount::Track)return Abs(H.X-213.)<.2&&Abs(H.Y-1372.)<.2&&Abs(H.Z-95.5)<.2&&Abs(D.X-181.)<.2;
        if(Type==Mount::Lamp)return Abs(H.X-172.5)<.2&&Abs(H.Y-172.5)<.2&&Abs(H.Z-784.)<.2&&Abs(D.Y-180.)<.2;
        return false;
    }
    XYZ Translation(const Lead& L,double D)const{return Axis*L.Rise(D)+Offset*L.Travel(D);}
    bool Free(const Lead& L,const Hull* Blocks,int Count,double A,double B)const
    {
        const XYZ P=Translation(L,A),Q=Translation(L,B);
        for(int I=0;I<Count;++I)
            for(const auto& Part:Parts)if(Blocks[I].Denies(Part,P,Q))return false;
        return true;
    }
};
}
