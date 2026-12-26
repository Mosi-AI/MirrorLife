#pragma once
#include "QilanJetSkin.h"

// Captive bottle closures, cm in the vessel coordinate system. The screw,
// keeper and water gate are deterministic functions of a single progress.
// Forward, reverse and interrupted movements travel the same path.
namespace QClosure
{
    using QJet::Point;
    constexpr double Rad=QJet::Circle/360.;

    struct State
    {
        double Thread=0.,Fold=0.;
        double Ca=1.,Sa=0.,Cb=1.,Sb=0.;
        Point Offset;
        Point Link[3];

        Point Turn(Point P)const{return {Cb*P.X-Sb*P.Z,P.Y,Sb*P.X+Cb*P.Z};}
        Point Map(Point P,bool Inverse=false)const
        {
            if(!Inverse)return Turn({Ca*P.X-Sa*P.Y,Sa*P.X+Ca*P.Y,P.Z})+Offset;
            const auto T=P-Offset;
            const auto X=Cb*T.X+Sb*T.Z;
            return {Ca*X+Sa*T.Y,-Sa*X+Ca*T.Y,Cb*T.Z-Sb*T.X};
        }
        Point AxisY()const
        {
            const auto D=Link[2]-Link[0];
            return Point{-D.Z,0.,D.X}.Normal({-1.,0.,0.});
        }
        Point AxisZ(int I)const{return (Link[I+1]-Link[I]).Normal({0.,1.,0.});}
        Point Strap(int I,Point P,const State& Rest)const
        {
            const auto A=Rest.AxisY(),B=Rest.AxisZ(I);
            const auto Y=AxisY(),Z=AxisZ(I),D=P-Rest.Link[I];
            return Link[I]+Y.Cross(Z)*D.Dot(A.Cross(B))+Y*D.Dot(A)+Z*D.Dot(B);
        }
    };

    struct Collar
    {
        double Radius=0.,Height=0.;
        bool Present()const{return Radius>0.;}
        State At(double U)const
        {
            State P;
            const double Twist=QJet::S(U/.37),Swing=90.*QJet::S((U-.50)/.34);
            P.Thread=460.*Rad*Twist;P.Fold=Rad*Swing;
            P.Ca=std::cos(P.Thread);P.Sa=std::sin(P.Thread);
            P.Cb=std::cos(P.Fold);P.Sb=std::sin(P.Fold);
            // A 3.2 mm lead, full thread release, then lift over the bead.
            // Fold toward -X before lowering against the side of the neck.
            constexpr double Rise=.32*(460./360.);
            const double Lift=Rise*Twist+(1.255-Rise)*QJet::S((U-.37)/.13);
            const double Dx=.625*QJet::S(Swing/44.)*(1.-QJet::S((Swing-48.)/42.))
                           +.321*QJet::S((U-.717)/.113);
            const double Dz=1.572*QJet::S(Swing/78.)-.242*QJet::S((Swing-68.)/22.)
                           +2.888*QJet::S((U-.821)/.179);
            const Point Pin{-Radius-.07,0.,Height-1.372};
            const auto Hinge=Pin+Point{-Dx,0.,Lift-Dz};
            P.Offset=Hinge-P.Turn(Pin);
            // A loose captive ring decouples azimuth from the two 14.23 mm
            // folding straps. No accumulated twist or free-floating cap.
            P.Link[0]={-Radius-.064,0.,Height-1.516};
            P.Link[2]=Hinge+P.Turn({.052,0.,-.036});
            const auto D=P.Link[2]-P.Link[0];
            const auto Reach=std::sqrt(QJet::Max(0.,1.423*1.423-.25*D.Dot(D)));
            P.Link[1]=(P.Link[0]+P.Link[2])*.5+Point{0.,-Reach,0.};
            return P;
        }

        // The cylindrical cap's footprint is invariant under axial spin.
        // Excluding that spin keeps the swept envelope tight near a shelf.
        // Check the midpoint as well as both endpoints for a curved path.
        template<class Spheres,class Query>
        bool Blocked(double U,double V,const Spheres& Tests,Query&& Touch)const
        {
            const auto A=At(U),B=At(V),M=At(.5*(U+V));
            const auto Test=[&](Point X,Point Y,Point Z,double R)
            {
                const auto D=Z-(X+Y)*.5;
                return Touch(X,Y,R+std::sqrt(D.Dot(D))+.0006);
            };
            for(const auto& G:Tests)
                if(Test(A.Turn(G.Centre)+A.Offset,B.Turn(G.Centre)+B.Offset,
                        M.Turn(G.Centre)+M.Offset,G.Radius))return true;
            for(int I=1;I<3;++I)
                if(Test(A.Link[I],B.Link[I],M.Link[I],.072))return true;
            return false;
        }
    };
}
