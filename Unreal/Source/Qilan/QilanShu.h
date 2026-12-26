#pragma once
#include "QilanJadeShape.h"

// Four-seat Sichuan blood battle. No wall, player history, input or UI state.
// Counts hold concealed tiles ONLY. Face=0..26. Missing=0 dots, 1 bamboo, 2 characters.
// All settlement calls take the active seats immediately BEFORE the event.
namespace QJade::Shu
{
inline constexpr int SuitFaces=27, FanCap=3, PigPay=1<<FanCap;
enum WinBits { SelfDraw=1, AfterKong=2, RobKong=4, LastTile=8 };

// Stable display bits. A dragon consumes the first undeclared root.
enum RoleBit : std::uint32_t
{
    RolePlain=1u<<0, RoleTriplets=1u<<1, RoleSingle=1u<<2, RolePure=1u<<3,
    RolePairs=1u<<4, RoleDragon=1u<<5, RoleRoot=1u<<6, RoleKong=1u<<7,
    RoleBloom=1u<<8, RoleCannon=1u<<9, RoleRob=1u<<10, RoleSea=1u<<11,
    RoleSelf=1u<<12
};
struct Result
{
    bool Valid=false;
    int Fan=0,RawFan=0,Base=0,Pay=0,Roots=0; // Roots includes all declared kongs
    std::uint32_t Roles=0;
    int Kongs=0,Flags=0;
};
struct ReadyInfo
{
    std::uint32_t Mask=0; // theoretical waits, ignoring other seats and the river
    int BestFace=-1;
    Result Best{};
    bool Pig=false,Valid=false;
};
using Delta=std::array<int,4>;

namespace Detail
{
inline bool FaceOK(int F){return F>=0&&F<SuitFaces;}
inline bool SuitOK(int S){return S>=0&&S<3;}
inline int Concealed(const Counts& A)
{
    int N=0;
    for(int F=0;F<Faces;++F)
    {
        if(A[F]<0||A[F]>(F<SuitFaces?4:0))return -1;
        N+=A[F];
    }
    return N;
}
struct Holding
{
    Counts All{};
    int Suits=0,Kongs=0;
};
// Validate the whole holding, including exposed copies. Count a kong as one set.
inline bool Inspect(const Counts& A,const SeatInfo& Open,int Missing,int Expected,Holding& H)
{
    if(!SuitOK(Missing)||Open.N<0||Open.N>4||Concealed(A)!=Expected-3*Open.N)return false;
    H.All=A;
    for(int I=0;I<Open.N;++I)
    {
        const auto& S=Open.Sets[I];
        if(!FaceOK(S.F)||S.Type<Three||S.Type>Added)return false;
        const bool IsKong=S.Type!=Three;
        if((H.All[S.F]+=IsKong?4:3)>4)return false;
        H.Kongs+=IsKong;
    }
    for(int F=0;F<SuitFaces;++F)if(H.All[F])H.Suits|=1<<(F/9);
    return true;
}
inline bool Normal(Counts& A)
{
    for(int F=0;F<SuitFaces;++F)if(A[F]>=2)
    {
        A[F]-=2;
        const bool Good=QJade::Groups(A);
        A[F]+=2;
        if(Good)return true;
    }
    return false;
}
inline Result Evaluate(Counts& A,int Sets,const Holding& H,int Flags)
{
    if((Flags&~(SelfDraw|AfterKong|RobKong|LastTile))||
       ((Flags&RobKong)&&(Flags&(SelfDraw|LastTile)))||
       ((Flags&SelfDraw)&&(Flags&AfterKong)&&!H.Kongs))return {};

    bool Pairs=!Sets,Triplets=true;
    int Eyes=0,Roots=0;
    for(int F=0;F<SuitFaces;++F)
    {
        Pairs&=!(A[F]&1); // an undeclared quad supplies two pairs
        Triplets&=!A[F]||A[F]==2||A[F]==3;
        Eyes+=A[F]==2;
        Roots+=H.All[F]==4;
    }
    Triplets&=Eyes==1;
    if(!Pairs&&!Triplets&&!Normal(A))return {};

    Result R;
    R.Valid=true;R.Roots=Roots;R.Kongs=H.Kongs;R.Flags=Flags;
    const auto Add=[&](RoleBit Role,int Value){R.Roles|=Role;R.RawFan+=Value;};
    if(Triplets)Add(RoleTriplets,1);
    if(Sets==4)Add(RoleSingle,1);
    if(!(H.Suits&(H.Suits-1)))Add(RolePure,2);
    const bool Dragon=Pairs&&Roots;
    if(Dragon)Add(RoleDragon,3);
    else if(Pairs)Add(RolePairs,2);
    const int Loose=Roots-H.Kongs-int(Dragon);
    if(Loose)Add(RoleRoot,Loose);
    if(H.Kongs)Add(RoleKong,H.Kongs);
    if(Flags&AfterKong)Add((Flags&SelfDraw)?RoleBloom:RoleCannon,1);
    if(Flags&RobKong)Add(RoleRob,1);
    if(Flags&LastTile)Add(RoleSea,1);
    if(!R.RawFan)Add(RolePlain,0);
    if(Flags&SelfDraw)Add(RoleSelf,0);
    R.Fan=std::min(R.RawFan,FanCap);
    R.Base=1<<R.Fan;
    R.Pay=R.Base+int((Flags&SelfDraw)!=0);
    return R;
}
// H and A are scratch copies of a validated pre-win hand. Restore both for Ready.
inline Result TryFace(Counts& A,int Sets,Holding& H,int F,int Flags)
{
    if(H.All[F]>=4||((Flags&RobKong)&&H.All[F]))return {};
    const int OldSuits=H.Suits;
    H.Suits|=1<<(F/9);
    ++A[F];++H.All[F];
    const Result R=Evaluate(A,Sets,H,Flags);
    --A[F];--H.All[F];
    H.Suits=OldSuits;
    return R;
}
inline bool HasSeat(int Mask,int Side)
{
    return Mask>=1&&Mask<=15&&Side>=0&&Side<4&&(Mask&(1<<Side));
}
inline void Send(Delta& D,int From,int To,int Amount)
{
    D[From]-=Amount;
    D[To]+=Amount;
}
// Accept exactly one settled kong. A zero or malformed record has no owner.
inline int KongOwner(const Delta& D)
{
    int Owner=-1,Sum=0,Rate=0;
    for(int I=0;I<4;++I)
    {
        if(D[I]<-2||D[I]>6)return -1;
        if(D[I]>0)
        {
            if(Owner>=0)return -1;
            Owner=I;
        }
        if(D[I]<0)
        {
            if(Rate&&Rate!=D[I])return -1;
            Rate=D[I];
        }
        Sum+=D[I];
    }
    return Sum==0?Owner:-1;
}
} // namespace Detail

inline bool CanExchange(const Counts& A,std::array<int,3> Pick)
{
    const int N=Detail::Concealed(A);
    if(N!=13&&N!=14)return false;
    Counts Left=A;
    for(int F:Pick)
    {
        if(!Detail::FaceOK(F)||F/9!=Pick[0]/9||--Left[F]<0)return false;
    }
    return true;
}
inline bool CanDiscard(const Counts& A,int Missing,int F)
{
    if(!Detail::SuitOK(Missing)||!Detail::FaceOK(F)||!A[F])return false;
    const int N=Detail::Concealed(A);
    if(N<2||N>14||N%3!=2)return false;
    if(F/9==Missing)return true;
    for(int I=9*Missing;I<9*Missing+9;++I)if(A[I])return false;
    return true;
}
// Three/Four claim another player's discard. Dark/Added require an own draw.
// The caller enforces turn order, claim priority and the draw after a kong.
inline bool CanMeld(const Counts& A,const SeatInfo& Open,int Missing,int F,int Type,bool CanSupplement=true)
{
    if(!Detail::FaceOK(F)||F/9==Missing||Type<Three||Type>Added||
       (Type!=Three&&!CanSupplement))return false;
    Detail::Holding H;
    if(!Detail::Inspect(A,Open,Missing,Type<=Four?13:14,H))return false;
    if(Type==Added)return A[F]==1&&H.All[F]==4; // precisely one existing triplet
    if(Open.N==4)return false;
    if(Type==Three)return A[F]>=2&&H.All[F]<4;
    if(Type==Four)return A[F]==3;
    return A[F]==4;
}

// Score includes the winning tile. Use Win for claims, especially a robbed add-on,
// where the face is needed to check that all four copies belonged to the declarer.
inline Result Score(Counts A,const SeatInfo& Open,int Missing,int Flags=0)
{
    Detail::Holding H;
    if(!Detail::Inspect(A,Open,Missing,14,H)||(H.Suits&(1<<Missing)))return {};
    return Detail::Evaluate(A,Open.N,H,Flags);
}
inline Result Win(Counts Before,const SeatInfo& Open,int Missing,int Face,int Flags=0)
{
    Detail::Holding H;
    if(!Detail::FaceOK(Face)||Face/9==Missing||
       !Detail::Inspect(Before,Open,Missing,13,H)||(H.Suits&(1<<Missing)))return {};
    return Detail::TryFace(Before,Open.N,H,Face,Flags);
}
// -1 means no restriction. Remember the highest capped Fan passed until own draw.
inline bool MayWin(const Result& R,int PassedFan=-1)
{
    return R.Valid&&((R.Flags&SelfDraw)||R.Fan>PassedFan);
}
inline ReadyInfo Ready(Counts A,const SeatInfo& Open,int Missing)
{
    Detail::Holding H;
    if(!Detail::Inspect(A,Open,Missing,13,H))return {};
    ReadyInfo Out;
    Out.Valid=true;
    Out.Pig=bool(H.Suits&(1<<Missing));
    if(Out.Pig)return Out;
    for(int F=0;F<SuitFaces;++F)if(F/9!=Missing)
    {
        const Result R=Detail::TryFace(A,Open.N,H,F,0);
        if(!R.Valid)continue;
        Out.Mask|=1u<<F;
        if(!Out.Best.Valid||R.RawFan>Out.Best.RawFan)
        {
            Out.Best=R;
            Out.BestFace=F;
        }
    }
    return Out;
}

// Positive entries receive, negative entries pay. All deltas sum to zero.
// For multiple winners use one Payout per winner with the SAME pre-event mask.
inline Delta Payout(int Side,int From,int ActiveMask,const Result& R)
{
    Delta D{};
    if(!R.Valid||!Detail::HasSeat(ActiveMask,Side)||!Detail::HasSeat(ActiveMask,From)||
       ((Side==From)!=bool(R.Flags&SelfDraw))||R.Pay<1||R.Pay>(1<<FanCap)+1)return D;
    if(Side!=From)Detail::Send(D,From,Side,R.Pay);
    else for(int I=0;I<4;++I)if(I!=Side&&(ActiveMask&(1<<I)))Detail::Send(D,I,Side,R.Pay);
    return D;
}
// Book only after a supplementary kong survives the rob window. From is only
// used for Four. A delayed add-on is legal but earns no immediate payment.
inline Delta Kong(int Type,int Side,int From,int ActiveMask,bool Timely=true)
{
    Delta D{};
    if(!Detail::HasSeat(ActiveMask,Side))return D;
    if(Type==Four)
    {
        if(Side!=From&&Detail::HasSeat(ActiveMask,From))Detail::Send(D,From,Side,2);
    }
    else if(Type==Dark||(Type==Added&&Timely))
    {
        for(int I=0;I<4;++I)if(I!=Side&&(ActiveMask&(1<<I)))Detail::Send(D,I,Side,Type==Dark?2:1);
    }
    return D;
}
// Only the most recent immediately preceding kong transfers, ONCE for the whole
// winners mask. Keep the original ledger entry and mark it consumed. Distribute
// integral remainders in the model's turn order, even when there are fewer points.
inline Delta Transfer(const Delta& Earned,int WinnersMask)
{
    Delta D{};
    const int Side=Detail::KongOwner(Earned);
    if(Side<0||WinnersMask<1||WinnersMask>15||(WinnersMask&(1<<Side)))return D;
    int N=0;
    for(int I=0;I<4;++I)N+=(WinnersMask>>I)&1;
    const int Share=Earned[Side]/N;
    int Extra=Earned[Side]%N;
    for(int Step=1;Step<4;++Step)
    {
        const int I=QJade::NextPlayer(Side,Step);
        if(WinnersMask&(1<<I))
        {
            Detail::Send(D,Side,I,Share+int(Extra>0));
            if(Extra>0)--Extra;
        }
    }
    return D;
}
// Wall exhaustion only. Refund each unconsumed record of a still-active
// non-ready owner to the ORIGINAL payers, even if some have already won.
inline bool NeedsRefund(const ReadyInfo& R){return R.Valid&&!R.Mask;}
inline Delta Refund(const Delta& Earned)
{
    Delta D{};
    if(Detail::KongOwner(Earned)<0)return D;
    for(int I=0;I<4;++I)D[I]=-Earned[I];
    return D;
}
// Wall exhaustion only. Pigs pay every active non-pig the cap once. Each
// non-pig without a wait pays each ready seat its best non-event discard value.
inline Delta Audit(const std::array<ReadyInfo,4>& Seats,int ActiveMask)
{
    Delta D{};
    if(ActiveMask<1||ActiveMask>15)return D;
    for(int I=0;I<4;++I)if(ActiveMask&(1<<I))
    {
        const auto& R=Seats[I];
        if(!R.Valid||(R.Mask&&(R.Pig||!R.Best.Valid||R.Best.Base<1||R.Best.Base>PigPay)))return {};
    }
    for(int I=0;I<4;++I)if((ActiveMask&(1<<I))&&!Seats[I].Mask)
    {
        for(int J=0;J<4;++J)if(I!=J&&(ActiveMask&(1<<J))&&!Seats[J].Pig)
        {
            if(Seats[I].Pig)Detail::Send(D,I,J,PigPay);
            else if(Seats[J].Mask)Detail::Send(D,I,J,Seats[J].Best.Base);
        }
    }
    return D;
}
} // namespace QJade::Shu
