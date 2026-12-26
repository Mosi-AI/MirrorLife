#pragma once
// Internal companion, included at the end of QilanJadeModel.h. The model
// owns the wall. This optional presentation rack does not mutate the deal.
namespace QJade
{
constexpr int ReserveTiles=14;
inline int DoraId(const List& Route,int K,bool Under=false)
{
    // In draw order the upper tile in the third pair counted backwards
    // starts the visible indicators. Its lower mate is never flipped.
    if(Route.size()!=Total||K<0||K>=5)return -1;
    const int Id=Route[Total-6-2*K+int(Under)];
    return Id>=0&&Id<Total?Id:-1;
}
inline int RinshanId(const List& Route,int K)
{
    // The final pair, upper then lower; then the preceding pair.
    if(Route.size()!=Total||K<0||K>=4)return -1;
    const int Id=Route[Total-2-2*(K/2)+(K&1)];
    return Id>=0&&Id<Total?Id:-1;
}
inline Point IndicatorPose(const Cell& Wall,double T)
{
    Point P=Wall.P;
    if(Wall.Kind!=2||!(Wall.Slot&1)||!std::isfinite(T)||T<=0.)return P;
    if(T>=1.){P.Roll=0.;return P;}
    // Roll about local X, so the width across adjacent columns never grows.
    // Lift far enough for the diagonal of the 41.2 x 21.6 mm section to
    // clear the supporting tile, plus 0.86 mm. Settle flush after the flip.
    const double HeightGain=.5*(std::hypot(Height,Thin)-Thin)+.086;
    P.Z+=HeightGain*Smooth(std::min(T,1.-T)/.212);
    P.Roll=180.*(1.-Smooth((T-.212)/.576));
    return P;
}

struct IndicatorRack
{
    // Advance only between physical flights. Fold before either a shuffle
    // or a return; the owner may begin collecting as soon as Closed() is true.
    static constexpr double Seconds=.428;
    std::array<int,5> Ids{{-1,-1,-1,-1,-1}};
    std::array<double,5> Open{};
    int Target=0,Round=-1;
    void Reset(){*this=IndicatorRack{};}
    void Fold(){Target=0;}
    bool Busy()const
    {
        for(int K=0;K<5;++K)if(Open[K]!=(K<Target?1.:0.))return true;
        return false;
    }
    bool Closed()const{return !Target&&!Busy();}
    bool Ink(int Id)const
    {
        for(int K=0;K<5;++K)if(Ids[K]==Id&&Open[K]>0.)return true;
        return false;
    }
    bool Reveal(const Table& T,const List& Route,int Count)
    {
        if(!T.Ready||!T.Full||T.ActiveCount()!=Total||T.Restoring||T.Motor()||
           Count<1||Count>5||Count<Target||(!Closed()&&Round!=T.HandNo))return false;
        // Commit atomically. A wrong route or a missing lower support must
        // not disturb a previously shown indicator.
        if(Route.size()!=Total)return false;
        std::array<bool,Total> Seen{};
        for(int I:Route)
        {
            if(I<0||I>=Total||Seen[I])return false;
            Seen[I]=true;
        }
        std::array<int,5> Next=Ids;
        for(int K=0;K<Count;++K)
        {
            const int Up=DoraId(Route,K),Down=DoraId(Route,K,true);
            if(T.Storage(Up)||T.Storage(Down))return false;
            const Cell& U=T.Board[Up];const Cell& D=T.Board[Down];
            if(U.Kind!=2||D.Kind!=2||!(U.Slot&1)||U.Seat!=D.Seat||U.Slot!=D.Slot+1)return false;
            if(Open[K]>0.&&Ids[K]!=Up)return false;
            Next[K]=Up;
        }
        Ids=Next;Target=Count;Round=T.HandNo;
        return true;
    }
    bool Tick(Table& T,double Dt)
    {
        if(!Busy()||Dt<=0.||!std::isfinite(Dt)||!T.Ready||!T.Fed()||T.Block||
           T.Motor()||!T.Flights.empty()||!T.Slide.empty()||T.HandNo!=Round)return false;
        for(int K=0;K<5;++K)
        {
            const double D=K<Target?1.:-1.;
            Open[K]=std::clamp(Open[K]+D*(Dt/Seconds),0.,1.);
        }
        ++T.Revision;
        return true;
    }
    Point Pose(const Table& T,int Id)const
    {
        if(Id<0||Id>=Capacity)return {};
        if(Round==T.HandNo&&T.Full&&T.ActiveCount()==Total)
            for(int K=0;K<5;++K)if(Ids[K]==Id&&Open[K]>0.)
                return IndicatorPose(T.Board[Id],Open[K]);
        return T.At[Id];
    }
};
}
