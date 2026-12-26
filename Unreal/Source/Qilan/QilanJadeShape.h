#pragma once
#include "QilanJadeModel.h"
#include "QilanJadeDice.h"

// Four-seat house rules. Optional flowers, no payments, single winner nearest
// to the discarder in turn order. The dealer is always the visitor.
// Numerical side order on this particular model is south, west, north,
// east, hence a turn subtracts one, a walk around the wall adds one.
namespace QJade
{
inline int NextPlayer(int Side,int Count=1){return (Side+4-Count)&3;}
inline bool Orphan(int F){return F>=27||F%9==0||F%9==8;}
inline bool Complete(Counts A,int Exposed)
{
    if(Exposed<0||Exposed>4)return false;
    int Tiles=0,Pairs=0,Ends=0,DoubleEnd=0;
    for(int F=0;F<Faces;++F)
    {
        const int V=A[F];if(V<0||V>4)return false;
        Tiles+=V;Pairs+=(V==2);
        if(V&&Orphan(F)){++Ends;DoubleEnd+=V==2;}
    }
    if(Tiles!=14-3*Exposed)return false;
    if(!Exposed&&(Pairs==7||(Ends==13&&DoubleEnd==1)))return true;
    for(int F=0;F<Faces;++F)if(A[F]>=2)
    {
        A[F]-=2;
        if(Groups(A))return true;
        A[F]+=2;
    }
    return false;
}

// Exact minimum number of improvements to ready. Used by each bot and
// by optional human hints. Neither takes the future wall as an argument.
inline void ShapeDepth(Counts& A,int F,int Sets,int Partials,int Eyes,int& Best)
{
    if(Best==0)return;
    while(F<Faces&&!A[F])++F;
    if(F==Faces)
    {
        Best=std::min(Best,8-2*Sets-std::min(Partials,4-Sets)-Eyes);
        return;
    }
    --A[F];
    if(Sets<4)
    {
        if(A[F]>=2){A[F]-=2;ShapeDepth(A,F,Sets+1,Partials,Eyes,Best);A[F]+=2;}
        if(F<27&&F%9<7&&A[F+1]&&A[F+2])
        {
            --A[F+1];--A[F+2];ShapeDepth(A,F,Sets+1,Partials,Eyes,Best);++A[F+1];++A[F+2];
        }
    }
    if(!Eyes&&A[F]){--A[F];ShapeDepth(A,F,Sets,Partials,1,Best);++A[F];}
    if(Sets+Partials<4)
    {
        if(A[F]){--A[F];ShapeDepth(A,F,Sets,Partials+1,Eyes,Best);++A[F];}
        if(F<27)for(int K=1;K<=2&&F%9+K<9;++K)if(A[F+K])
        {
            --A[F+K];ShapeDepth(A,F,Sets,Partials+1,Eyes,Best);++A[F+K];
        }
    }
    ShapeDepth(A,F+1,Sets,Partials,Eyes,Best);++A[F];
}
inline int DistanceToReady(Counts A,int Open)
{
    int Best=8;
    if(!Open)
    {
        int Unique=0,Pairs=0,Ends=0,DuplicateEnd=0;
        for(int F=0;F<Faces;++F)if(A[F])
        {
            ++Unique;Pairs+=A[F]>=2;
            if(Orphan(F)){++Ends;DuplicateEnd|=int(A[F]>=2);}
        }
        Best=std::min(6-Pairs+std::max(0,7-Unique),13-Ends-DuplicateEnd);
    }
    ShapeDepth(A,0,Open,0,0,Best);
    return Best;
}

enum MoveBits { Ron=1, Triplet=2, Quad=4, Low=8, Middle=16, High=32 };
enum OpenSet { Sequence=1, Three=2, Four=3, Dark=4, Added=5 };
enum class Resume : std::uint8_t { Contract, Spill, Meld, AfterKong, Tidy, AfterRob };
struct SetInfo { int Type=0,F=-1,Origin=-1; };
struct SeatInfo { SetInfo Sets[4]{};int N=0; };
inline Cell Blossoms(int Side,int Slot,bool Back)
{
    // Four places are reserved for every group so an added kong need not
    // lift or slide a neighbouring group. All sixteen positions are supported.
    const double X=34.85-12.963*(Slot/4)-3.082*(3-Slot%4);
    return {3,Side,Slot,Orient({X,41.16,1.08,0.,Back?180.:0.},Side)};
}
inline Cell RiverSeat(int Side,int Slot)
{
    if(Slot<24)return Pool(Side,Slot);
    // A sequence of calls can give one seat more than four discard rows.
    // Tuck extra tiles into the stepped gaps between two adjacent rivers.
    const int K=(Slot-24)/2;
    const double X=(Slot%2?1.:-1.)*(K<3?11.935:15.345);
    return {1,Side,Slot,Orient({X,13.2+4.43*(K<3?K+1:K-1),1.08,0.,0.},Side)};
}

}
