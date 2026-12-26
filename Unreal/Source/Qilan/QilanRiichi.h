#pragma once

// Four-player WRC 2025. Pure hand scoring in the Jade table's tile / seat order.
// The caller owns the river, furiten, priority of calls, the wall and hand history.
#include "QilanJadeShape.h"
#include <cstdint>
#include <limits>

namespace QJade::Riichi
{
struct Context
{
    // From = -1 on tsumo, otherwise discarder / attempted added-kan player.
    // Win is the winning face, already included in the concealed counts.
    int Winner=0, Dealer=0, From=-1, RoundWind=27, Win=-1;
    int Riichi=0, Honba=0, Sticks=0; // 0/1/2, counters, sticks on table (already debited)
    int DoraN=0, Dora[5]{-1,-1,-1,-1,-1}, Ura[5]{-1,-1,-1,-1,-1}; // indicator faces
    // Source of daiminkan #4. Set -1 if the fourth kan was added/concealed.
    // -2 infers from Sets when no earlier pon could have been upgraded later.
    int FourthKanFrom=-2;
    // First: uninterrupted initial deal / first draw / ron before one's first draw.
    // Last: live wall empty. Chankan: interrupted added kan only.
    bool Ippatsu=false, Rinshan=false, Chankan=false, Last=false, First=false;
};

// Stable indices in riichi.json. Seat and round winds score separately.
enum class Yaku : std::uint8_t
{
    Riichi=1, Ippatsu=2, MenzenTsumo=3, Pinfu=4, Iipeikou=5, Tanyao=6,
    SeatWind=7, RoundWind=8, RedDragon=9, GreenDragon=10, WhiteDragon=11,
    Chankan=12, Rinshan=13, Haitei=14, Houtei=15,
    DoubleRiichi=16, Chiitoitsu=17, Ittsu=18, SanshokuDoujun=19, SanshokuDoukou=20,
    Toitoi=21, Sanankou=22, Sankantsu=23, Chanta=24, Honroutou=25, Shousangen=26,
    Ryanpeikou=27, Honitsu=28, Junchan=29, Renhou=30, Chinitsu=31,
    Tenhou=32, Chiihou=33, Kokushi=34, Chuuren=35, Ryuuiisou=36, Suuankou=37,
    Suukantsu=38, Chinroutou=39, Tsuuiisou=40, Daisangen=41, Shousuushii=42,
    Daisuushii=43, Dora=44, UraDora=45
};
struct Item { int Id=0, Han=0, Yakuman=0, Pao=-1; };
struct Result
{
    // Complete includes yakuless wins. Only Valid results may be paid.
    bool Complete=false, Valid=false, Closed=false;
    int Han=0, Fu=0, Dora=0, Ura=0, Yakuman=0;
    // 0 normal, 1 mangan, 2 haneman, 3 baiman, 4 sanbaiman, 5 yonbaiman, 6 yakuman
    int Limit=0, Base=0, Points=0, Pao=-1, N=0;
    int Delta[4]{}; // winner receives Points (incl. honba) plus all riichi sticks
    Item Items[24]{}; // Pao on each yakuman is authoritative if more than one is fed
};

inline constexpr int DoraNext(int F)
{
    if(F<0||F>=Faces)return -1;
    if(F<27)return F%9==8?F-8:F+1;
    if(F<31)return F==30?27:F+1;
    return F==31?33:F-1; // Green -> Red -> White -> Green
}

inline bool Closed(const SeatInfo& H)
{
    if(H.N<0||H.N>4)return false;
    for(int I=0;I<H.N;++I)if(H.Sets[I].Type!=Dark)return false;
    return true;
}

namespace Detail
{
inline bool Face(int F){return F>=0&&F<Faces;}
inline bool Seat(int S){return S>=0&&S<4;}
inline bool IsKan(int Type){return Type==Four||Type==Added||Type==Dark;}

// Declared sets consume three slots each even for quads. All four physical
// copies of a quad count towards dora and the four-copy cap.
inline bool Inventory(const Counts& A,const SeatInfo& H,int Slots,Counts& All)
{
    if(H.N<0||H.N>4)return false;
    int Tiles=0;
    for(int V:A){if(V<0||V>4)return false;Tiles+=V;}
    if(Tiles!=Slots-3*H.N)return false;
    All=A;
    for(int I=0;I<H.N;++I)
    {
        const SetInfo& G=H.Sets[I];
        if(!Face(G.F)||G.Origin < -1||G.Origin>3)return false;
        if(G.Type==Sequence)
        {
            if(G.F>=27||G.F%9>6)return false;
            for(int J=G.F;J<G.F+3;++J)if(++All[J]>4)return false;
        }
        else
        {
            if(G.Type!=Three&&!IsKan(G.Type))return false;
            All[G.F]+=G.Type==Three?3:4;
            if(All[G.F]>4)return false;
        }
    }
    return true;
}

// Used only for alternate interpretations under WRC 8.9.1. A hypothetical
// fifth copy MUST participate in this check, unlike a real winning wait.
inline bool PairAndGroups(Counts A)
{
    for(int F=0;F<Faces;++F)if(A[F]>=2)
    {
        A[F]-=2;
        if(QJade::Groups(A))return true;
        A[F]+=2;
    }
    return false;
}

inline bool Alternative(const Counts& Before,int F)
{
    if(F>=27)return false;
    // Three identical tiles not grouped into a triplet necessarily contribute
    // to at least one sequence. Remove that sequence, then test the residual
    // hand using the one hypothetical winning tile, wherever it can be used.
    for(int L=F-2;L<=F;++L)
    {
        if(L<0||L%9>6)continue;
        Counts A=Before;
        int Missing=0;
        for(int I=L;I<L+3;++I){if(A[I])--A[I];else ++Missing;}
        if(Missing==1&&PairAndGroups(A))return true;
        if(Missing!=0)continue;
        for(int W=0;W<Faces;++W)
        {
            ++A[W];
            if(PairAndGroups(A))return true;
            --A[W];
        }
    }
    return false;
}
} // namespace Detail

// Structural tenpai: neither yaku nor opponents' tiles, discards or unseen
// copies affect this mask. The fourth copy in one's own sets does matter.
inline std::uint64_t Waits(Counts A,const SeatInfo& H)
{
    Counts All;
    if(!Detail::Inventory(A,H,13,All))return 0;
    std::uint64_t Mask=0;
    for(int F=0;F<Faces;++F)if(All[F]<4)
    {
        ++A[F];
        if(QJade::Complete(A,H.N))Mask|=std::uint64_t(1)<<F;
        --A[F];
    }
    return Mask;
}

inline bool Tenpai(const Counts& A,const SeatInfo& H){return Waits(A,H)!=0;}

// Post-riichi ankan only. A includes the current draw; the caller verifies
// that this is the actual draw and that a replacement tile is available.
inline bool CanAnkan(Counts A,const SeatInfo& H,int DrawnFace)
{
    if(H.N>=4||!Closed(H)||!Detail::Face(DrawnFace)||A[DrawnFace]!=4)return false;
    --A[DrawnFace];
    const std::uint64_t Before=Waits(A,H);
    if(!Before||Detail::Alternative(A,DrawnFace))return false;
    A[DrawnFace]=0;
    SeatInfo After=H;
    After.Sets[After.N++]={Dark,DrawnFace,-1};
    return Waits(A,After)==Before;
}

namespace Detail
{
inline bool ContextOK(const Context& C,const Counts& A,const SeatInfo& H,bool Menzen)
{
    if(!Seat(C.Winner)||!Seat(C.Dealer)||(C.From!=-1&&!Seat(C.From))||C.From==C.Winner||
       !Face(C.Win)||!A[C.Win]||C.RoundWind<27||C.RoundWind>30||
       C.Riichi<0||C.Riichi>2||(C.Riichi&&!Menzen)||C.FourthKanFrom < -2||C.FourthKanFrom>3||
       C.Honba<0||C.Sticks<0||C.DoraN<0||C.DoraN>5)return false;
    if(300LL*C.Honba+1000LL*C.Sticks+12*48000>(std::numeric_limits<int>::max)())return false;
    for(int I=0;I<C.DoraN;++I)
        if(!Face(C.Dora[I])||(C.Riichi&&C.Ura[I]!=-1&&!Face(C.Ura[I])))return false;
    if(C.Chankan&&C.From<0)return false;
    if(C.Rinshan)
    {
        if(C.From>=0)return false;
        for(int I=0;I<H.N;++I)if(IsKan(H.Sets[I].Type))return true;
        return false;
    }
    return true;
}

inline void Add(Result& R,Yaku Id,int Han)
{
    if(R.Yakuman||Han<=0)return;
    R.Items[R.N++]={int(Id),Han,0,-1};
    R.Han+=Han;
}

inline void Award(Result& R,Yaku Id,int Source=-1)
{
    if(!R.Yakuman)
    {
        // A genuine yakuman displaces all ordinary yaku, including yonbaiman.
        R.N=0;R.Han=0;
    }
    if(R.Pao<0)R.Pao=Source;
    R.Items[R.N++]={int(Id),0,1,Source};
    ++R.Yakuman;
}

// Big dragons/winds: all sets must already be visible. A concealed kan
// counts towards visibility, but cannot itself be fed. For a promoted pon
// the original call's chronological slot and source are retained by Jade.
inline int FedGroup(const SeatInfo& H,int Winner,int Start,int Count)
{
    for(int I=0;I<H.N;++I)
    {
        const SetInfo& G=H.Sets[I];
        if(G.F<Start||G.F>=Start+(Start==27?4:3))continue;
        if(--Count==0)return G.Type==Dark||G.Origin==Winner?-1:G.Origin;
    }
    return -1;
}

inline int FedFourth(const SeatInfo& H,const Context& C)
{
    const SetInfo& G=H.Sets[3];
    if(G.Type!=Four||G.Origin==C.Winner)return -1;
    if(C.FourthKanFrom!=-2)
        return C.FourthKanFrom==C.Winner||(G.Origin>=0&&C.FourthKanFrom!=G.Origin)?-1:C.FourthKanFrom;
    // A previous pon can be promoted after the apparent last daiminkan.
    // Without a recorded timeline there is no way to assign that debt safely.
    for(int I=0;I<4;++I)if(H.Sets[I].Type==Added)return -1;
    return G.Origin;
}

inline int BasicPoints(int Han,int Fu,int Yakuman,int& Limit)
{
    if(Yakuman){Limit=6;return 8000*Yakuman;}
    if(Han>=13){Limit=5;return 8000;}
    if(Han>=11){Limit=4;return 6000;}
    if(Han>=8){Limit=3;return 4000;}
    if(Han>=6){Limit=2;return 3000;}
    if(Han>=5){Limit=1;return 2000;}
    const int B=Fu<<(Han+2);
    if(B>=1920){Limit=1;return 2000;} // kiriage, including 3/60 and 4/30
    Limit=0;return B;
}

inline int Round100(int V){return ((V+99)/100)*100;}

// WRC 11.2.1. Settle the liable yakuman one at a time. The dealer multiplier
// and ron rounding apply to the whole hand, not to three hypothetical bills.
inline void Settle(Result& R,const Context& C)
{
    R.Base=BasicPoints(R.Han,R.Fu,R.Yakuman,R.Limit);
    const bool East=C.Winner==C.Dealer;
    const int Scale=East?6:4;
    int Remaining=R.Base;
    for(int I=0;I<R.N;++I)
    {
        const int Payer=R.Items[I].Pao;
        if(Payer<0)continue;
        Remaining-=8000;
        if(C.From<0)R.Delta[Payer]-=8000*Scale;
        else
        {
            R.Delta[Payer]-=4000*Scale;
            R.Delta[C.From]-=4000*Scale;
        }
    }
    if(C.From>=0)R.Delta[C.From]-=Round100(Remaining*Scale)+300*C.Honba;
    else if(R.Yakuman==1&&R.Pao>=0)R.Delta[R.Pao]-=300*C.Honba;
    else for(int S=0;S<4;++S)if(S!=C.Winner)
        R.Delta[S]-=Round100(Remaining*((East||S==C.Dealer)?2:1))+100*C.Honba;
    for(int V:R.Delta)R.Points-=V;
    R.Delta[C.Winner]=R.Points+1000*C.Sticks;
}

inline bool Green(int F)
{
    return F==10||F==11||F==12||F==14||F==16||F==32; // 23468 bamboo, green dragon
}

inline bool NineGates(const Counts& A)
{
    for(int L=0;L<27;L+=9)if(A[L]>=3&&A[L+8]>=3)
    {
        bool Full=true;
        for(int F=L+1;F<L+8;++F)if(!A[F])Full=false;
        if(Full)return true;
    }
    return false;
}

struct Evaluator
{
    const SeatInfo& H;
    const Context& C;
    SetInfo Blocks[4]{};
    Result Common{},Best{};
    int Wind=27,Dora=0,Ura=0;
    bool Self=false,First=false,Honours=false;

    Evaluator(const SeatInfo& Hand,const Context& Info,const Counts& All,bool Menzen)
        : H(Hand),C(Info)
    {
        for(int I=0;I<H.N;++I)Blocks[I]=H.Sets[I];
        Wind=27+((C.Dealer+4-C.Winner)&3);
        Self=C.From<0;
        First=C.First&&!H.N&&!C.Riichi&&!C.Last&&!C.Rinshan&&!C.Chankan;
        Common.Closed=Best.Closed=Menzen;
        int Suits=0;
        bool Ends=true,Inside=true,AllGreen=true;
        for(int F=0;F<Faces;++F)if(All[F])
        {
            if(F>=27)Honours=true;
            else Suits|=1<<(F/9);
            if(Orphan(F))Inside=false;else Ends=false;
            if(!Green(F))AllGreen=false;
        }
        if(First&&Self)Award(Common,C.Winner==C.Dealer?Yaku::Tenhou:Yaku::Chiihou);
        if(AllGreen)Award(Common,Yaku::Ryuuiisou);
        if(!Suits)Award(Common,Yaku::Tsuuiisou);
        if(Ends&&!Honours)Award(Common,Yaku::Chinroutou);
        if(!H.N&&NineGates(All))Award(Common,Yaku::Chuuren);
        if(C.Riichi)
        {
            Add(Common,C.Riichi==2?Yaku::DoubleRiichi:Yaku::Riichi,C.Riichi);
            if(C.Ippatsu&&!C.Rinshan)Add(Common,Yaku::Ippatsu,1);
        }
        if(Self&&Menzen)Add(Common,Yaku::MenzenTsumo,1);
        if(C.Chankan)Add(Common,Yaku::Chankan,1);
        else if(C.Rinshan)Add(Common,Yaku::Rinshan,1);
        else if(C.Last)Add(Common,Self?Yaku::Haitei:Yaku::Houtei,1);
        if(Inside)Add(Common,Yaku::Tanyao,1);
        if(Ends&&Honours&&Suits)Add(Common,Yaku::Honroutou,2);
        if(Suits&&(Suits&(Suits-1))==0)
        {
            if(Honours)Add(Common,Yaku::Honitsu,Menzen?3:2);
            else Add(Common,Yaku::Chinitsu,Menzen?6:5);
        }
        for(int I=0;I<C.DoraN;++I)
        {
            Dora+=All[DoraNext(C.Dora[I])];
            if(C.Riichi&&C.Ura[I]>=0)Ura+=All[DoraNext(C.Ura[I])];
        }
    }

    void Consider(Result& R,int Fu,bool AllowDora=true)
    {
        Best.Complete=true;
        if(!R.N)return; // dora never creates a yaku
        R.Valid=R.Complete=true;
        if(!R.Yakuman)
        {
            R.Fu=Fu;
            if(AllowDora)
            {
                R.Dora=Dora;R.Ura=Ura;
                Add(R,Yaku::Dora,Dora);Add(R,Yaku::UraDora,Ura);
            }
        }
        Settle(R,C);
        // Highest actual receipt. Break ties deterministically for stable UI.
        if(R.Points!=Best.Points?R.Points>Best.Points:
           R.Yakuman!=Best.Yakuman?R.Yakuman>Best.Yakuman:
           R.Han!=Best.Han?R.Han>Best.Han:R.Fu>Best.Fu)Best=R;
    }

    // Hit==4 means the winning tile completed the head. A ron completing
    // a triplet opens that group for fu / sanankou only, never the hand.
    void Standard(int Pair,int Hit)
    {
        Result R=Common;
        int Sequences=0,Concealed=0,Quads=0,Dragons=0,Winds=0;
        int Seq[3]{},Trip[3]{},Repetitions[27]{},Twins=0;
        bool Outside=Orphan(Pair);
        const bool Valuable=Pair>=31||Pair==Wind||Pair==C.RoundWind;
        int Fu=20+(!Self&&R.Closed?10:0)+(Valuable?2:0);
        bool WaitFu=Hit==4;
        for(int I=0;I<4;++I)
        {
            const SetInfo& G=Blocks[I];
            const int F=G.F;
            if(G.Type==Sequence)
            {
                ++Sequences;
                Seq[F/9]|=1<<(F%9);
                if((++Repetitions[F]&1)==0)++Twins;
                if(F%9!=0&&F%9!=6)Outside=false;
                if(I==Hit)WaitFu=C.Win==F+1||(F%9==0&&C.Win==F+2)||(F%9==6&&C.Win==F);
                continue;
            }
            const bool Hidden=G.Type==Dark||(I>=H.N&&(I!=Hit||Self));
            const bool Quad=IsKan(G.Type);
            Concealed+=Hidden;Quads+=Quad;
            Fu+=(Hidden?4:2)*(Quad?4:1)*(Orphan(F)?2:1);
            if(!Orphan(F))Outside=false;
            if(F>=31)
            {
                ++Dragons;
                Add(R,F==31?Yaku::RedDragon:F==32?Yaku::GreenDragon:Yaku::WhiteDragon,1);
            }
            else if(F>=27)
            {
                ++Winds;
                if(F==Wind)Add(R,Yaku::SeatWind,1);
                if(F==C.RoundWind)Add(R,Yaku::RoundWind,1);
            }
            else Trip[F/9]|=1<<(F%9);
        }
        if(Concealed==4)Award(R,Yaku::Suuankou);
        if(Quads==4)Award(R,Yaku::Suukantsu,FedFourth(H,C));
        if(Dragons==3)Award(R,Yaku::Daisangen,FedGroup(H,C.Winner,31,3));
        if(Winds==4)Award(R,Yaku::Daisuushii,FedGroup(H,C.Winner,27,4));
        if(Winds==3&&Pair>=27&&Pair<31)Award(R,Yaku::Shousuushii);
        if(R.Yakuman){Consider(R,0);return;}

        const bool Flat=R.Closed&&Sequences==4&&!Valuable&&!WaitFu;
        if(Flat)Add(R,Yaku::Pinfu,1);
        if(R.Closed&&Twins==1)Add(R,Yaku::Iipeikou,1);
        if(R.Closed&&Twins==2)Add(R,Yaku::Ryanpeikou,3);
        for(int Bits:Seq)if((Bits&73)==73)Add(R,Yaku::Ittsu,R.Closed?2:1); // 123,456,789
        if(Seq[0]&Seq[1]&Seq[2])Add(R,Yaku::SanshokuDoujun,R.Closed?2:1);
        if(Trip[0]&Trip[1]&Trip[2])Add(R,Yaku::SanshokuDoukou,2);
        if(!Sequences)Add(R,Yaku::Toitoi,2);
        if(Concealed==3)Add(R,Yaku::Sanankou,2);
        if(Quads==3)Add(R,Yaku::Sankantsu,2);
        if(Outside&&Sequences)
        {
            if(Honours)Add(R,Yaku::Chanta,R.Closed?2:1);
            else Add(R,Yaku::Junchan,R.Closed?3:2);
        }
        if(Dragons==2&&Pair>=31)Add(R,Yaku::Shousangen,2);

        if(WaitFu)Fu+=2;
        if(Self&&!Flat)Fu+=2;
        if(!R.Closed&&Fu==20)Fu=30;
        Consider(R,((Fu+9)/10)*10);
    }

    // Fix the head first, then remove a triplet or sequence at the lowest
    // remaining face. Only uncalled groups may receive the winning tile.
    void Divide(Counts& A,int Pair,int At,int Low)
    {
        if(At==4)
        {
            if(Pair==C.Win)Standard(Pair,4);
            for(int I=H.N;I<4;++I)
            {
                const SetInfo& G=Blocks[I];
                if(C.Win==G.F||(G.Type==Sequence&&C.Win>G.F&&C.Win<=G.F+2))
                    Standard(Pair,I);
            }
            return;
        }
        while(Low<Faces&&!A[Low])++Low;
        if(Low==Faces)return;
        if(A[Low]>=3)
        {
            Blocks[At]={Three,Low,-1};
            A[Low]-=3;Divide(A,Pair,At+1,Low);A[Low]+=3;
        }
        if(Low<27&&Low%9<=6&&A[Low+1]&&A[Low+2])
        {
            Blocks[At]={Sequence,Low,-1};
            --A[Low];--A[Low+1];--A[Low+2];
            Divide(A,Pair,At+1,Low);
            ++A[Low];++A[Low+1];++A[Low+2];
        }
    }

    Result Run(Counts A)
    {
        int Pairs=0,Ends=0;
        for(int F=0;F<Faces;++F)
        {
            if(A[F]&&Orphan(F))++Ends;
            if(A[F]==2)++Pairs;
            if(A[F]<2)continue;
            A[F]-=2;Divide(A,F,H.N,0);A[F]+=2;
        }
        if(!H.N&&Pairs==7)
        {
            Result R=Common;
            Add(R,Yaku::Chiitoitsu,2);Consider(R,25);
        }
        if(!H.N&&Ends==13&&Pairs==1)
        {
            Result R=Common;
            Award(R,Yaku::Kokushi);Consider(R,0);
        }
        // Renhou competes as a separate mangan with no other yaku or dora.
        if(Best.Complete&&First&&!Self&&C.Winner!=C.Dealer&&Best.Base<2000)
        {
            Result R{};
            R.Closed=true;
            Add(R,Yaku::Renhou,5);Consider(R,0,false);
        }
        return Best;
    }
};
} // namespace Detail

inline Result Score(const Counts& A,const SeatInfo& H,const Context& C)
{
    Counts All;
    const bool Menzen=Closed(H);
    if(!Detail::Inventory(A,H,14,All)||!Detail::ContextOK(C,A,H,Menzen))return {};
    // The other three copies of a robbed added kan are already in the pon.
    if(C.Chankan&&All[C.Win]!=1)return {};
    return Detail::Evaluator(H,C,All,Menzen).Run(A);
}

} // namespace QJade::Riichi
