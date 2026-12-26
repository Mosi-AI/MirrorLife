#pragma once
#include "QilanEngagement.h"
// World centimetres. Preserve the moulded exits while the service loop
// supplies the extra length. This solver also runs in the offline replay.
namespace QPin
{
template<class V> static void BendLead(const V* A,const V* B,V* C,int N,
    const V& Seat,const V& Axis,double Radius,double Travel,double LiftCm,
    bool Mirror,double Slack)
{
    const V Lift=Axis*LiftCm;
    const V Guide=(B[0]-A[0]).GetSafeNormal();
    const V Tangent=(A[1]-A[0]).GetSafeNormal();
    const double Throw=V::DotProduct(A[N-1]-A[0],Guide);
    const double Plane=V::DotProduct(Seat-A[0],Axis);
    double Length=0.,Floor=0.;
    double Rest[256],MinFront[256];
    for(int I=0;I<N;++I)
    {
        const V P=A[I]-A[0],Q=B[I]-A[0];
        if(I)
        {
            const double U=V::Dist(A[I],A[I-1]),W=V::Dist(B[I],B[I-1]);
            Rest[I]=U+(W-U)*Travel;
            Length+=Rest[I];
        }
        if(P.Z<Floor)Floor=P.Z;
        if(Q.Z<Floor)Floor=Q.Z;
        const double F0=V::DotProduct(P,Axis),F1=V::DotProduct(Q,Axis);
        // The far fixture may turn around the end of a panel or an island.
        // Do not force a valid authored route onto an infinite wall plane.
        const double Low=F0<F1?F0:F1;
        MinFront[I]=Low<Plane+Radius+.04?Low:Plane+Radius+.04;
        C[I]=P+(Q-P)*Travel;
        if(Mirror)
        {
            const double U=double(I)/(N-1);
            // The desk loop rests on a horizontal plate while wall
            // outlets have room to swing vertically under gravity.
            const bool Deck=Axis.Z>.9;
            const double Bow=Deck?std::sin(3.141592653589793*Clip((U-.05)/.59,0.,1.)):0.;
            const double Drift=1.-Lead::Smooth((U-.17)/.64)-.48*Bow*Bow;
            const double Reach=V::DotProduct(P,Guide)-Throw*Lead::Smooth((U-.4)/.65);
            C[I]+=Lift*Drift+Tangent*((Deck?1.4:3.)*Reach*4.*Travel*(1.-Travel));
        }
        else C[I]+=Lift*Lead::Smooth(1.-Length/Slack);
    }
    C[0]=(B[0]-A[0])*Travel+Lift;
    C[1]=(A[1]-A[0])+(B[1]-A[1])*Travel+Lift;
    C[N-2]=(A[N-2]-A[0])+(B[N-2]-A[N-2])*Travel;
    C[N-1]=A[N-1]-A[0];
    auto Project=[&](int I)
    {
        if(C[I].Z<Floor)C[I].Z=Floor;
        const double Depth=V::DotProduct(C[I],Axis);
        if(Depth<MinFront[I])C[I]+=Axis*(MinFront[I]-Depth);
    };
    // Resolve slack on a broad portion of the service loop. Penalising
    // only individual segments can turn a compressed loop into a hairpin.
    V Gradient[256];
    double Goal=0.;
    for(int I=1;I<N;++I)Goal+=Rest[I];
    const int Passes=Mirror?72:32;
    for(int Pass=0;Pass<Passes;++Pass)
    {
        if((Pass&3)==0)
        {
            double Current=0.,Slope=0.;
            for(int I=1;I<N;++I)Current+=V::Dist(C[I],C[I-1]);
            for(int I=2;I<N-2;++I)
            {
                const int L=I<6?0:I-6,R=I+6>N-1?N-1:I+6;
                Gradient[I]=(C[I]-C[L]).GetSafeNormal()-(C[R]-C[I]).GetSafeNormal();
                const V G=(C[I]-C[I-1]).GetSafeNormal()-(C[I+1]-C[I]).GetSafeNormal();
                Slope+=V::DotProduct(G,Gradient[I]);
            }
            const double Factor=Slope>.001?Clip((Goal-Current)/Slope,-.33,.33):0.;
            for(int I=2;I<N-2;++I){C[I]+=Gradient[I]*Factor;Project(I);}
        }
        // Keep the exit bends tangent without moving either ferrule.
        auto Exit=[&](int I,int J,int K)
        {
            const V P=C[J]+(C[J]-C[I]);
            C[K]+=(P-C[K])*.18;
        };
        Exit(0,1,2);Exit(N-1,N-2,N-3);
        for(int I=2;I<N-2;++I)
        {
            const V Bend=C[I]-(C[I+1]+C[I-1])*.5;
            const double Local=V::Dist(C[I],(C[I+1]+C[I-1])*.5);
            const double Limit=(Rest[I]+Rest[I+1])*.093;
            if(Local<=Limit)continue;
            const V Adjust=Bend*(.57*(1.-Limit/Local));
            C[I]-=Adjust;
            if(I>2)C[I-1]+=Adjust*.5;
            if(I<N-3)C[I+1]+=Adjust*.5;
        }
        for(int J=2;J<=N-2;++J)
        {
            const int I=(Pass&1)?N-J:J;
            const V Span=C[I]-C[I-1];
            const V Correct=Span-Span.GetSafeNormal()*Rest[I];
            if(I>2){C[I-1]+=Correct*(I==N-2?1.:.5);Project(I-1);}
            if(I<N-2){C[I]-=Correct*(I==2?1.:.5);Project(I);}
        }
    }
    // Redistribute strain along the free arc while keeping both terminal
    // tangents. A fixed sample index must not carry all the axial stretch.
    double Arc[256];
    Arc[1]=0.;
    for(int I=1;I<=N-2;++I)
    {
        Gradient[I]=C[I];
        if(I>1)Arc[I]=Arc[I-1]+V::Dist(C[I],C[I-1]);
    }
    int J=2;
    double S=0.;
    const double Ratio=Arc[N-2]/(Goal-Rest[1]-Rest[N-1]);
    for(int I=2;I<N-2;++I)
    {
        S+=Rest[I]*Ratio;
        while(J<N-2&&Arc[J]<S)++J;
        const double Span=Arc[J]-Arc[J-1];
        const double T=Span>.00001?Clip((S-Arc[J-1])/Span,0.,1.):0.;
        C[I]=Gradient[J-1]+(Gradient[J]-Gradient[J-1])*T;
        Project(I);
    }
    // Hand off to the baked curve continuously at either zero-lift stop.
    if(LiftCm<.24&&(Travel==0.||Travel==1.))
    {
        const double W=Lead::Smooth(LiftCm/.24);
        const V* RestShape=Travel==0.?A:B;
        double ArcLength=0.;
        for(int I=1;I<N-1;++I)
        {
            ArcLength+=Rest[I];
            const V Base=RestShape[I]-A[0]+Lift*Lead::Smooth(1.-ArcLength/Slack);
            C[I]=Base+(C[I]-Base)*W;
            Project(I);
        }
    }
}
}
