#pragma once
#include "QilanJadeClub.h"
#include <string>

// Numeric, closed-schema player projection. The renderer owns the deck. Do not
// serialize its IDs, dice seed, covered indicators, or unseen opponents' tiles.
namespace QJade
{
inline std::string LeagueJson(const ClubTable& T)
{
    const auto& R=T.Reg;
    if(!R.Family)return {};
    const int Me=T.Player;
    std::string J=",\"league\":{";
    J.reserve(1716);
    const auto Number=[&](const char* K,int Value)
    {
        if(J.back()!='{')J+=',';
        J+='"';J+=K;J+="\":";J+=std::to_string(Value);
    };
    const auto Seq=[&](const char* K,const auto& V)
    {
        J+=",\"";J+=K;J+="\":[";
        for(const auto& X:V){if(J.back()!='[')J+=',';J+=std::to_string(X);}
        J+=']';
    };
    const bool Ready=T.Playing()&&!T.Motor()&&T.Stage!=Phase::Gather&&T.Stage!=Phase::Align;
    const bool Active=Ready&&T.Stage==Phase::Choose&&T.Turn==Me;
    const bool Terminal=T.Terminal();
    const bool Busy=T.Indicators.Busy()||T.Restart>=0;
    Number("family",R.Family);Number("busy",int(Busy));Number("dialog",R.Dialog);
    Number("tempo",R.Tempo);Number("dealer",T.Dealer);Number("index",R.HandIndex);Number("round",R.Round);
    Number("honba",R.Honba);Number("sticks",R.Sticks);Number("done",int(R.Done));
    Number("ready",int(Ready));Number("live",Ready?T.Remaining():0);Number("active",R.Active);
    Number("won",R.Won);Number("last",R.LastWon);Number("open",R.Shown);
    Number("tenpai",Terminal?R.Tenpai:0);Number("unclean",Terminal?R.Unclean:0);
    Number("pitches",Active?T.AllowedPitches():0);
    Number("riichi",Active?T.RiichiChoices():0);Number("armed",int(R.Armed&&Me==T.Turn));
    Number("furiten",Ready&&T.Japanese()&&!Terminal&&T.Furiten(Me)?(R.PassedRon[Me]?R.Declared[Me]?3:2:1):0);
    Number("rob",int(R.Robbing));Number("kong",R.KongN);
    Seq("points",R.Score);Seq("start",R.Before);Seq("order",R.WonOrder);
    Seq("from",R.PayFrom);Seq("face",R.WinningFace);
    if(T.ShuGame())
    {
        Seq("void",R.Missing);Seq("tax",R.FinalTax);Seq("returns",R.Returned);Seq("transfer",R.Transferred);
        Number("exchange",R.ExchangeWay);Number("passed",R.Passed[Me]);
        // The current player's choices only, in club.kongs order. Nothing is booked before a rob window closes.
        List Pay;
        if(Active)for(int F:T.OwnKongs())
        {
            const bool Add=T.AddedTo(Me,F)>=0;
            const bool Fresh=!Add||(T.LastDraw>=0&&T.Face[T.LastDraw]==F&&!(R.Late[Me]&ClubTable::Bit(F)));
            Pay.push_back(Shu::Kong(Add?Added:Dark,Me,Me,R.Active,Fresh)[Me]);
        }
        if(Ready&&T.Stage==Phase::React&&R.Dialog==ClubTable::Reply&&(T.Pending&Quad))
            Pay.push_back(Shu::Kong(Four,Me,T.From,R.Active)[Me]);
        if(!Pay.empty())Seq("kongPay",Pay);
        int Chosen=0,Allowed=0;
        if(R.Dialog==ClubTable::PickSwap)
        {
            const auto& Bundle=R.Bundle[Me];
            for(int I:Bundle)Chosen|=1<<T.Board[I].Slot;
            Allowed=Chosen;
            for(int I:T.Hand())if(Bundle.empty()||(Bundle.size()<3&&T.Face[I]/9==T.Face[Bundle[0]]/9))
                Allowed|=1<<T.Board[I].Slot;
        }
        Number("chosen",Chosen);Number("select",Allowed);
        if(R.Exchanged){Seq("sent",R.Gave);Seq("received",R.Received);}
        J+=",\"shu\":[";
        for(int S=0;S<4;++S)
        {
            if(S)J+=',';
            const auto& A=R.ShuWins[S];
            J+="{";
            Number("fan",A.Fan);Number("raw",A.RawFan);Number("base",A.Base);Number("pay",A.Pay);
            Number("roots",A.Roots);Number("roles",int(A.Roles));Number("flags",A.Flags);
            Number("best",Terminal?R.Audit[S].Best.Pay:0);J+='}';
        }
        J+=']';
    }
    else
    {
        Seq("declared",R.Declared);Seq("ippatsu",R.Ippatsu);
        List Dora,Ura;
        if(Ready&&T.Restart<0)
            for(int K=0;K<R.IndicatorsN;++K)
            {
                if(T.Indicators.Ink(DoraId(T.Route,K)))Dora.push_back(T.IndicatorFace(K));
                if(Terminal&&T.Winner>=0&&R.Declared[T.Winner])Ura.push_back(T.IndicatorFace(K,true));
            }
        Seq("dora",Dora);Seq("ura",Ura);
        if(Terminal&&R.Paid.Valid)
        {
            const auto& A=R.Paid;
            Number("han",A.Han);Number("fu",A.Fu);Number("limit",A.Limit);Number("multiple",A.Yakuman);
            Number("base",A.Points);Number("pao",A.Pao);Number("bonus",A.Dora+A.Ura);
            Seq("delta",A.Delta);
            J+=",\"roles\":[";
            for(int I=0;I<A.N;++I)
            {
                if(I)J+=',';
                const auto& P=A.Items[I];
                J+='[';J+=std::to_string(P.Id)+","+std::to_string(P.Han)+","+std::to_string(P.Yakuman)+","+std::to_string(P.Pao);J+=']';
            }
            J+=']';
        }
    }
    // Only hands which have actually been laid down can be read.
    J+=",\"shown\":[";
    for(int S=0;S<4;++S)
    {
        if(S)J+=',';
        J+='[';
        if(Ready && (R.Shown&(1<<S)))for(int Id:Ordered(T.Board,0,S))
        {
            if(J.back()!='[')J+=',';
            J+=std::to_string(T.Face[Id]);
        }
        J+=']';
    }
    J+="]}";return J;
}
}
