#pragma once
// Standalone four-seat trainer. Distances in centimetres in the baize frame;
// Z=0 is the actual cloth. 136 permanent IDs, switchable honours tray, eight optional singles.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace QJade
{
constexpr int Total=136, Fixed=134, Faces=34;
constexpr int Seasons=8, Capacity=Total+Seasons, Subjects=Faces+Seasons;
constexpr double RiseCm=6.88, TravelCm=5.31, ShaftCm=9.102;
constexpr double Width=2.92, Height=4.12, Thin=2.16;
constexpr double PiValue=3.14159265358979323846264;
struct Input { int Face=0,Seat=0,Kind=0,Col=0; double X=0,Y=0,Z=0,Yaw=0,Roll=0; };
struct Point { double X=0,Y=0,Z=0,Yaw=0,Roll=0; };
struct Cell { int Kind=-1,Seat=0,Slot=0; Point P; };
using Initial=std::array<Input,Total>;
using Layout=std::array<Cell,Capacity>;
using Counts=std::array<int,Faces>;
using List=std::vector<int>;
enum class Phase : std::uint8_t
{
    Display, Gather, Align, Lower, Shut, Sort, Reveal, Rise, Wall,
    First, Second, Third, Single, Await, Draw, Choose, Pick, Throw, CloseGap,
    Win, Empty, Return, Unpack,
    Shake, Cut, Fan, Watch, React, Show, Supplement, Join, Bloom, Refill, Admire
};
inline double Smooth(double T) { T=std::clamp(T,0.,1.);return T*T*T*(10.+T*(6.*T-15.)); }
inline double Blend(double A,double B,double T){return A+(B-A)*T;}
inline double Arc(double A,double B){double D=B-A;while(D>180.)D-=360.;while(D< -180.)D+=360.;return D;}
inline Point Orient(Point P,int Side)
{
    for(int I=Side&3;I>0;--I){const double X=P.X;P.X=-P.Y;P.Y=X;}
    P.Yaw+=90.*Side;
    return P;
}
inline double WallX(int Col,int Columns)
{
    // 17 ordinary pairs, or 18 pairs at 29.8 mm centres on the same
    // 537.45 mm carrier. Even the outer pair clears the edge by 0.825 mm.
    return (Col-(Columns-1)*.5)*(Columns==18?2.98:3.03);
}
inline Cell Rail(int Side,int Slot,double Lift=0.,int Columns=17)
{
    return {2,Side,Slot,Orient({WallX(Slot/2,Columns),33.,1.08+(Slot&1)*Thin-RiseCm*Lift,0.,180.},Side)};
}
// The compact cartridge retains all 136 permanent physical identities.
// Only suits are drawn. Two rows of fourteen honours park face down inside
// the ebony apron (-20.3..-10.9 cm), away from shutters at +/-33 cm.
constexpr int SuitsOnly=108, Parked=Total-SuitsOnly;
inline int WallSpan(int Side,bool ShortPack,bool Garden)
{
    return ShortPack?14-(Side&1):Garden?18:17;
}
inline Cell StoreHonour(int Index)
{
    return {-1,0,Index,{WallX(Index%14,14),(Index<14?-2.36:2.36),-15.6,0.,180.}};
}
inline Cell Petals(int Side,int Slot)
{
    // A separate, face-up run to the left of the owner's concealed hand.
    return {4,Side,Slot,Orient({-22.36-3.0*Slot,46.8,1.08,0.,0.},Side)};
}
inline Cell Rank(int Side,int Slot,bool Chosen=false)
{
    return {0,Side,Slot,Orient({(Slot-6)*3.05+(Slot==13?1.8:0.),46.8+(Chosen?1.72:0.),2.06,0.,-90.},Side)};
}
inline Cell Pool(int Side,int Slot)
{
    return {1,Side,Slot,Orient({(Slot%6-2.5)*3.41,13.2+(Slot/6)*4.43,1.08,0.,0.},Side)};
}
inline Point Lerp(const Point& A,const Point& B,double T)
{
    return {Blend(A.X,B.X,T),Blend(A.Y,B.Y,T),Blend(A.Z,B.Z,T),
        A.Yaw+Arc(A.Yaw,B.Yaw)*T,A.Roll+Arc(A.Roll,B.Roll)*T};
}
inline int AtSlot(const Layout& L,int Kind,int Seat,int Slot)
{
    for(int I=0;I<Capacity;++I)if(L[I].Kind==Kind&&L[I].Seat==Seat&&L[I].Slot==Slot)return I;
    return -1;
}
inline List Ordered(const Layout& L,int Kind,int Seat)
{
    List A;A.reserve(Kind==0?14:34);
    for(int I=0;I<Capacity;++I)if(L[I].Kind==Kind&&L[I].Seat==Seat)A.push_back(I);
    std::sort(A.begin(),A.end(),[&](int X,int Y){return L[X].Slot<L[Y].Slot;});
    return A;
}
// Standard four groups + one pair, or seven distinct pairs. No calls, stakes,
// opponents' hands, hidden wall order or future draws enter the recommendation.
inline bool Groups(Counts& A)
{
    int F=0;
    while(F<Faces&&!A[F])++F;
    if(F==Faces)return true;
    if(A[F]>=3)
    {
        A[F]-=3;const bool Ok=Groups(A);A[F]+=3;
        if(Ok)return true;
    }
    if(F<27&&F%9<7&&A[F+1]&&A[F+2])
    {
        --A[F];--A[F+1];--A[F+2];const bool Ok=Groups(A);++A[F];++A[F+1];++A[F+2];return Ok;
    }
    return false;
}
inline bool Winning(Counts A)
{
    int N=0,Pairs=0;
    for(int V:A){if(V>4||V<0)return false;N+=V;Pairs+=V==2;}
    if(N!=14)return false;
    if(Pairs==7)return true;
    for(int F=0;F<Faces;++F)if(A[F]>=2)
    {
        A[F]-=2;const bool Ok=Groups(A);A[F]+=2;
        if(Ok)return true;
    }
    return false;
}
inline List Waiting(Counts A)
{
    List V;
    for(int F=0;F<Faces;++F)if(A[F]<4){++A[F];if(Winning(A))V.push_back(F);--A[F];}
    return V;
}
inline int Affinity(const Counts& A,int F)
{
    int Score=(A[F]-1)*7;
    if(F<27)
    {
        for(int D:{-2,-1,1,2})if(F+D>=0&&(F+D)/9==F/9)
            Score+=A[F+D]*(std::abs(D)==1?4:2);
        if(F%9>=2&&F%9<=6)++Score;
    }
    return Score;
}

struct Step { int Id; Cell From,To; };
struct Packet
{
    std::vector<Step> Steps;
    double X0=0.,Y0=0.,X1=0.,Y1=0.;
    double A0=0.,Turn=0.;
    void Calibrate()
    {
        const double N=double(Steps.size());
        X0=Y0=X1=Y1=0.;
        for(const Step& M:Steps)
        {
            X0+=M.From.P.X/N;Y0+=M.From.P.Y/N;
            X1+=M.To.P.X/N;Y1+=M.To.P.Y/N;
        }
        A0=90.*Steps[0].From.Seat;
        Turn=Arc(A0,90.*Steps[0].To.Seat);
    }
    // All cards in a packet turn as a rigid row about its centroid, never
    // lerping opposite endpoints through one another. Climb and set-down are
    // strictly vertical. During travel the lowest corner is above 5.6 cm.
    Point Fly(const Step& S,double U)const
    {
        const Point& P=S.From.P;
        const Point& Q=S.To.P;
        constexpr double High=8.18;
        if(U<=.235){Point V=P;V.Z=Blend(P.Z,High,Smooth(U/.235));return V;}
        if(U>=.765){Point V=Q;V.Z=Blend(High,Q.Z,Smooth((U-.765)/.235));return V;}
        const double T=Smooth((U-.235)/.53);
        const double AX=Turn*T*PiValue/180.,BX=Turn*(T-1.)*PiValue/180.;
        const double AC=std::cos(AX),AS=std::sin(AX),BC=std::cos(BX),BS=std::sin(BX);
        const double P0=P.X-X0,P1=P.Y-Y0,Q0=Q.X-X1,Q1=Q.Y-Y1;
        const double Yaw=P.Yaw+Turn*T+Arc(P.Yaw+Turn,Q.Yaw)*T;
        return {Blend(X0+AC*P0-AS*P1,X1+BC*Q0-BS*Q1,T),
                Blend(Y0+AS*P0+AC*P1,Y1+BS*Q0+BC*Q1,T),
                High+.42*std::sin(PiValue*T),Yaw,P.Roll+Arc(P.Roll,Q.Roll)*T};
    }
    double Duration()const
    {
        return .392+.00261*std::hypot(X1-X0,Y1-Y0)+.00041*std::abs(Turn);
    }
};
using Queue=std::vector<Packet>;

// Plan source runs in cloth order. Fill a continuous empty run on its own
// carriage first. Never place the upper tile until its supporting tile exists.
inline bool Plan(Layout& L,Queue& Out)
{
    Out.clear();
    const int Active=int(std::count_if(L.begin(),L.end(),[](const Cell& C){return C.Kind>=0;}));
    const bool Short=Active==SuitsOnly,Garden=L[Total].Kind>=0;
    if(Garden?Active!=Capacity:(!Short&&Active!=Total))return false;
    for(int Side=0;Side<4;++Side)for(int Kind:{0,1,3,4})
    {
        const List Source=Ordered(L,Kind,Side);
        int Start=0;
        while(Start<int(Source.size()))
        {
            int Count=1;
            while(Count<6&&Start+Count<int(Source.size()))
            {
                const Point P=Orient(L[Source[Start+Count-1]].P,-Side);
                const Point Q=Orient(L[Source[Start+Count]].P,-Side);
                if(Q.X-P.X<2.9||std::abs(Q.Y-P.Y)>.89)break;
                ++Count;
            }
            int N=0,Target=0,Base=0,Best=-1000;
            for(int Off:{0,1,3,2})for(int Z=0;Z<=1;++Z)
            {
                const int S=(Side+Off)%4;
                const int Slots=2*WallSpan(S,Short,Garden);
                for(int K=Z;K<Slots;K+=2)
                {
                    int Run=0;
                    while(K+2*Run<Slots&&Run<Count)
                    {
                        const int Slot=K+Run*2;
                        if(AtSlot(L,2,S,Slot)>=0||(Z&&AtSlot(L,2,S,Slot-1)<0))break;
                        ++Run;
                    }
                    const int Score=Run*14-(Off==0?0:(Off==2?21:11))-Z*5;
                    if(Run&&Score>Best){N=Run;Target=S;Base=K;Best=Score;}
                }
            }
            if(!N)return false;
            Packet P;
            for(int J=0;J<N;++J)
            {
                const int I=Source[Start+J];
                const Cell End=Rail(Target,Base+2*J,0.,WallSpan(Target,Short,Garden));
                P.Steps.push_back({I,L[I],End});L[I]=End;
            }
            P.Calibrate();Out.push_back(P);
            Start+=N;
        }
    }
    for(int S=0;S<4;++S)for(int K=0;K<2*WallSpan(S,Short,Garden);++K)
        if(AtSlot(L,2,S,K)<0)return false;
    return true;
}

struct Table
{
    Layout Board{},Home{},Stored{};
    std::array<Point,Capacity> At{};
    std::array<int,Capacity> Face{};
    Queue Collect,Replace;
    std::vector<Packet> Flights;
    std::vector<Step> Slide;
    List Wants;
    Phase Stage=Phase::Display;
    bool Ready=false,Line=true,On=false,Guided=true,Restoring=false;
    bool Confirmed=false,FreshKey=false,Full=false,NextGarden=false;
    // The chosen setting is latched at shuffle, with all four shutters
    // closed. The visible count stays on the old pack until that instant.
    bool NextShu=false,ShortPack=false;
    bool Wide()const{return Board[Total].Kind>=0;}
    bool Compact()const{return ShortPack;}
    int DeckCount()const{return Wide()?Capacity:Total;}
    int ActiveCount()const{return Compact()?SuitsOnly:DeckCount();}
    bool Storage(int Id)const{return Id<0||Id>=DeckCount()||Board[Id].Kind<0;}
    int Columns(int Side)const{return WallSpan(Side,Compact(),Wide());}
    int Columns()const{return Columns(0);}
    int BreakCol(int Side,int Pip)const
    {
        return Side>=0&&Side<4&&Pip>=2&&Pip<=12?Columns(Side)-1-Pip:-1;
    }
    List WallRoute(int Side,int First)const
    {
        // From the selected owner's right, pass each corner clockwise.
        // The four carriers may have different widths. A column contributes
        // its actual upper ID followed by its actual lower ID.
        if(Side<0||Side>=4||First<0||First>=Columns(Side)||Left()!=ActiveCount())return {};
        List Order;Order.reserve(ActiveCount());
        for(int Col=First;int(Order.size())<ActiveCount();)
        {
            const int Upper=AtSlot(Board,2,Side,2*Col+1);
            const int Lower=AtSlot(Board,2,Side,2*Col);
            if(Storage(Upper)||Storage(Lower))return {};
            Order.push_back(Upper);Order.push_back(Lower);
            if(--Col<0){Side=(Side+1)&3;Col=Columns(Side)-1;}
        }
        return Order;
    }
    int Block=0,Player=0,Turn=0,Selected=-1,Choice=-1,Advice=-1,Index=0;
    int Key=-1,Event=0,Sound=0,Fault=0,HandNo=0,Revision=0;
    double Lift=0.,Cover=0.,Elapsed=0.,Duration=0.,Arm=0.,Knock=0.,FaultTime=0.;
    std::uint32_t Stream=0x86c21afbu;
    static constexpr int DealOrder[13]={1,3,5,7,9,11,13,15,0,2,4,6,8};
    static constexpr int DrawOrder[21]={10,12,14,17,16,19,18,21,20,23,22,25,24,27,26,29,28,31,30,33,32};
    bool Motor()const{return Stage==Phase::Lower||Stage==Phase::Shut||Stage==Phase::Sort||Stage==Phase::Reveal||Stage==Phase::Rise;}
    bool Stable()const{return Stage==Phase::Display||Stage==Phase::Win||Stage==Phase::Empty||Stage==Phase::Await||Stage==Phase::Choose;}
    bool Terminal()const{return Stage==Phase::Win||Stage==Phase::Empty;}
    bool Secured()const{return Stage!=Phase::Display;}
    bool Fed()const{return Line&&On;}
    double Progress()const{return Duration>0.?std::clamp(Elapsed/Duration,0.,1.):0.;}
    int Left()const{int N=0;for(const Cell& C:Board)N+=C.Kind==2;return N;}
    void Signal(int Tone){++Event;Sound=Tone;}
    void Notice(int N){Fault=N;FaultTime=N?3.15:0.;}
    void CopyFrame(){for(int I=0;I<DeckCount();++I)At[I]=Board[I].P;++Revision;}
    void PhaseTo(Phase Next,double Time=0.){Stage=Next;Duration=Time;Elapsed=0.;}
    void HomeDeck()
    {
        Arm=Knock=Lift=Cover=0.;Key=Selected=Choice=Advice=-1;
        Confirmed=FreshKey=false;
        ShortPack=NextShu=NextGarden=Full=Restoring=false;Turn=Player=Index=0;Wants.clear();Notice(0);
        Collect.clear();Flights.clear();Slide.clear();
        Board=Home;PhaseTo(Phase::Display);CopyFrame();
    }
    void Reset()
    {
        HandNo=Block=0;Guided=true;On=false;Stream=0x86c21afbu;
        HomeDeck();Signal(0);
    }
    bool Valid()const
    {
        std::array<int,Subjects> N{};
        bool Used[4][5][36]={};
        bool Tray[Parked]={};
        int LiveCount=0;
        if(Compact()&&Wide())return false;
        const int CountNow=DeckCount();
        for(int I=CountNow;I<Capacity;++I)if(Board[I].Kind!=-1)return false;
        for(int I=0;I<CountNow;++I)
        {
            const Cell& C=Board[I];
            if(Compact()&&Face[I]>=27&&Face[I]<Faces)
            {
                if(C.Kind!=-1||C.Slot<0||C.Slot>=Parked||Tray[C.Slot])return false;
                Tray[C.Slot]=true;++N[Face[I]];continue;
            }
            ++LiveCount;
            const int Limit=C.Kind==0?14:C.Kind==1?34:C.Kind==2?2*Columns(C.Seat):C.Kind==3?16:8;
            if(Face[I]<0||Face[I]>=Subjects||C.Kind<0||C.Kind>4||C.Seat<0||C.Seat>=4||
                C.Slot<0||C.Slot>=Limit||Used[C.Seat][C.Kind][C.Slot])return false;
            if(I>=Total)
            {
                if(Face[I]!=Faces+I-Total||(C.Kind!=2&&C.Kind!=4))return false;
            }
            else if(Face[I]>=Faces||C.Kind==4)return false;
            Used[C.Seat][C.Kind][C.Slot]=true;
            ++N[Face[I]];
        }
        for(int F=0;F<Subjects;++F)if(N[F]!=(F<Faces?4:(Wide()?1:0)))return false;
        if(LiveCount!=ActiveCount())return false;
        for(int S=0;S<4;++S)for(int K=1;K<2*Columns(S);K+=2)
            if(Used[S][2][K]&&!Used[S][2][K-1])return false;
        return true;
    }
    bool Init(const Initial& Rows)
    {
        Ready=false;ShortPack=false;
        for(int I=0;I<Total;++I)
        {
            const auto& R=Rows[I];
            if(R.Kind<0||R.Kind>3||R.Seat<0||R.Seat>3||R.Col<0||R.Col>20||
                !std::isfinite(R.X+R.Y+R.Z+R.Yaw+R.Roll)||std::abs(R.X)>33.||
                R.Y<9.||R.Y>49.||R.Z<1.07||R.Z>3.26||std::abs(R.Yaw)>10.||std::abs(R.Roll)>180.)return false;
            Face[I]=R.Face;
            Home[I]={R.Kind<2?R.Kind:2,R.Seat,R.Kind<2?R.Col:2*R.Col+R.Kind-2,
                     Orient({R.X,R.Y,R.Z,R.Yaw,R.Roll},R.Seat)};
        }
        for(int I=Total;I<Capacity;++I){Face[I]=Faces+I-Total;Home[I]=Cell{};}
        Board=Home;
        if(!Valid()||Left()!=72||Face[Fixed]!=27||Face[Fixed+1]!=33)return false;
        Stored=Home;
        if(!Plan(Stored,Replace))return false;
        std::reverse(Replace.begin(),Replace.end());
        for(Packet& Q:Replace)
        {
            for(Step& M:Q.Steps)std::swap(M.From,M.To);
            Q.Calibrate();
        }
        Ready=true;Reset();return true;
    }
    List Hand()const{return Ordered(Board,0,Player);}
    Counts Count(const List& A)const
    {
        Counts N{};for(int Id:A)++N[Face[Id]];return N;
    }
    void Recommend()
    {
        Advice=-1;Wants.clear();
        const List Mine=Hand();
        Counts N=Count(Mine),Visible=N;
        for(int I=0;I<Total;++I)if(Board[I].Kind==1)++Visible[Face[I]];
        const auto Possible=[&]()
        {
            auto W=Waiting(N);
            W.erase(std::remove_if(W.begin(),W.end(),[&](int F){return Visible[F]>=4;}),W.end());
            return W;
        };
        if(Mine.size()==13){Wants=Possible();return;}
        if(Mine.size()!=14)return;
        int Best=-10000;
        for(int Col=13;Col>=0;--Col)
        {
            const int F=Face[Mine[Col]];
            const int Cost=Affinity(N,F);
            --N[F];const auto W=Possible();++N[F];
            int Weight=0;for(int V:W)Weight+=4-Visible[V];
            const int Score=(W.empty()?0:100+30*Weight)-Cost;
            if(Score>Best){Best=Score;Advice=Col;}
        }
        const int Chosen=Selected<0?Advice:Selected;
        if(Chosen>=0&&Chosen<14){--N[Face[Mine[Chosen]]];Wants=Possible();}
    }
    std::uint32_t Next()
    {
        Stream^=Stream<<13;Stream^=Stream>>17;Stream^=Stream<<5;return Stream;
    }
    void MakeWall()
    {
        if(Full)
        {
            // Select by face, never by physical index. A new cartridge only
            // becomes visible inside the closed pocket at the end of Sort.
            ShortPack=NextShu;
            if(ShortPack)NextGarden=false;
            const int Scan=NextGarden?Capacity:Total;
            for(int I=Scan;I<Capacity;++I)Board[I]=Cell{};
            List Order;Order.reserve(Scan);
            int Bin=0;
            for(int I=0;I<Scan;++I)
            {
                if(ShortPack&&Face[I]>=27)Board[I]=StoreHonour(Bin++);
                else Order.push_back(I);
            }
            const int Amount=int(Order.size());
            for(int I=Amount;I>1;--I)
            {
                const std::uint32_t N=std::uint32_t(I);
                std::uint32_t X;
                do{X=Next()-1u;}while(X>=0xffffffffu-0xffffffffu%N);
                std::swap(Order[I-1],Order[X%N]);
            }
            int Drawn=0;
            for(int Side=0;Side<4;++Side)
            {
                const int Span=WallSpan(Side,ShortPack,NextGarden);
                for(int Slot=0;Slot<2*Span;++Slot)Board[Order[Drawn++]]=Rail(Side,Slot,1.,Span);
            }
            ++HandNo;return;
        }
        ShortPack=false;
        for(int I=Total;I<Capacity;++I)Board[I]=Cell{};
        // Sorting takes place in an enclosed pocket. A training round reserves
        // a known two-draw exercise before distributing all other physical IDs.
        List PoolIds;PoolIds.reserve(Total);
        for(int I=0;I<Total;++I)PoolIds.push_back(I);
        for(int K=Total-1;K>0;--K)std::swap(PoolIds[K],PoolIds[Next()%(K+1)]);
        auto Take=[&](int F)
        {
            if(F>=0)
                for(int I=int(PoolIds.size())-1;I>=0;--I)if(Face[PoolIds[I]]==F){std::swap(PoolIds[I],PoolIds.back());break;}
            const int Id=PoolIds.back();PoolIds.pop_back();return Id;
        };
        std::array<List,4> Ranks;
        if(Guided)
        {
            for(int F:{0,1,2,3,4,10,11,12,23,24,27,27,33})Ranks[Player].push_back(Take(F));
            Board[Take(5)]=Rail(Player,DrawOrder[0],1.);
            Board[Take(25)]=Rail(Player,DrawOrder[1],1.);
        }
        for(int S=0;S<4;++S)
        {
            auto& A=Ranks[S];
            while(A.size()<13)A.push_back(Take(-1));
            SortRank(A);
            for(int I=0;I<13;++I)Board[A[I]]=Rail(S,DealOrder[I],1.);
            for(int K=Guided&&S==Player?2:0;K<21;++K)Board[Take(-1)]=Rail(S,DrawOrder[K],1.);
        }
        ++HandNo;
    }
    void SortRank(List& A)const
    {
        std::sort(A.begin(),A.end(),[&](int I,int J){return Face[I]!=Face[J]?Face[I]<Face[J]:I<J;});
    }
    void StartFlight(Phase NextPhase,double Seconds)
    {
        for(Packet& Q:Flights)Q.Calibrate();
        PhaseTo(NextPhase,Seconds);Signal(2);
    }
    void GatherNext()
    {
        const auto& Q=Restoring&&Stage==Phase::Unpack?Replace:Collect;
        if(Index<int(Q.size()))
        {
            Flights={Q[Index++]};
            StartFlight(&Q==&Replace?Phase::Unpack:Phase::Gather,Flights[0].Duration());
        }
        else if(&Q==&Replace)
        {
            HomeDeck();Signal(6);
        }
        else
        {
            Slide.clear();
            for(int I=0;I<DeckCount();++I)if(!Storage(I))
                Slide.push_back({I,Board[I],Rail(Board[I].Seat,Board[I].Slot,0.,Columns(Board[I].Seat))});
            PhaseTo(Phase::Align,.14);
        }
    }
    void Start(bool ToHome,int Seat)
    {
        Layout Tmp=Board;
        if(!Plan(Tmp,Collect)){Notice(7);return;}
        Selected=Choice=Advice=-1;Arm=0.;Wants.clear();
        Restoring=ToHome;Player=Seat&3;Index=0;Turn=Player;
        PhaseTo(Phase::Gather);GatherNext();
    }
    void Deal(int Round)
    {
        // Four tiles at a time for three passes, then a single. The entire
        // upper packet clears before the next row is touched.
        constexpr Phase Pass[4]={Phase::First,Phase::Second,Phase::Third,Phase::Single};
        Flights.clear();
        for(int S=0;S<4;++S)
        {
            Packet Q;
            for(int K=0;K<(Round==3?1:4);++K)
            {
                const int Col=Round*4+K;
                const int Id=AtSlot(Board,2,S,DealOrder[Col]);
                Q.Steps.push_back({Id,Board[Id],Rank(S,Col)});
            }
            Flights.push_back(Q);
        }
        StartFlight(Pass[Round],Round==2?.558:.461);
    }
    int NextSlot()const
    {
        const int Drawn=21-int(Ordered(Board,2,Turn).size());
        return Drawn>=0&&Drawn<21?DrawOrder[Drawn]:-1;
    }
    void Draw()
    {
        const int Slot=NextSlot();
        if(Slot<0||!Left()){PhaseTo(Phase::Empty);Wants.clear();Signal(6);return;}
        const int Id=AtSlot(Board,2,Turn,Slot);
        Packet Q;Q.Steps.push_back({Id,Board[Id],Rank(Turn,13)});
        Flights={Q};StartFlight(Phase::Draw,Turn==Player?.522:.362);
    }
    void Pick(int Col)
    {
        Confirmed=false;Choice=Selected==Col?-1:Col;Slide.clear();
        for(int Id:Hand())if(Board[Id].Slot==Choice||Board[Id].Slot==Selected)
            Slide.push_back({Id,Board[Id],Rank(Player,Board[Id].Slot,Board[Id].Slot==Choice)});
        PhaseTo(Phase::Pick,.154);Signal(3);
    }
    void Throw(int Col)
    {
        const int Id=AtSlot(Board,0,Turn,Col);
        const int K=int(Ordered(Board,1,Turn).size());
        Packet Q;Q.Steps.push_back({Id,Board[Id],Pool(Turn,K)});
        Selected=Choice=Advice=-1;Flights={Q};StartFlight(Phase::Throw,Turn==Player?.528:.388);
    }
    void Close()
    {
        Slide.clear();Flights.clear();
        List V=Ordered(Board,0,Turn);
        SortRank(V);
        for(int K=0;K<int(V.size());++K)
        {
            const int Id=V[K];const Cell& A=Board[Id];
            if(A.Slot==K)continue;
            const Step M{Id,A,Rank(Turn,K)};
            if(A.Slot==13){Packet Q;Q.Steps.push_back(M);Q.Calibrate();Flights.push_back(Q);}
            else Slide.push_back(M);
        }
        PhaseTo(Phase::CloseGap,Flights.empty()?.116:(Turn==Player?.434:.307));
    }
    void AfterDraw()
    {
        const auto A=Ordered(Board,0,Turn);
        if(Turn==Player)
        {
            if(Winning(Count(A))){PhaseTo(Phase::Win);Wants.clear();Signal(5);}
            else{PhaseTo(Phase::Choose);Recommend();}
        }
        else
        {
            // Practice seat: remove an isolated rank. No calls or hidden
            // optimisation against the player's hand, no simulated score.
            const Counts N=Count(A);
            int Best=13;
            for(int K=12;K>=0;--K)if(Affinity(N,Face[A[K]])<Affinity(N,Face[A[Best]]))Best=K;
            Throw(Best);
        }
    }
    void AfterClose()
    {
        Turn=(Turn+1)&3;
        if(Turn!=Player)Draw();
        else if(!Left()){PhaseTo(Phase::Empty);Wants.clear();Signal(6);}
        else{PhaseTo(Phase::Await);Recommend();Signal(1);}
    }

    void Frame()
    {
        const double T=Progress(),S=Smooth(T);
        if(Motor())
        {
            if(Stage==Phase::Lower)Lift=S;
            if(Stage==Phase::Rise)Lift=1.-S;
            if(Stage==Phase::Shut)Cover=S;
            if(Stage==Phase::Reveal)Cover=1.-S;
            if(Stage==Phase::Lower||Stage==Phase::Rise)
                for(int I=0;I<DeckCount();++I)if(!Storage(I))
                    At[I]=Rail(Board[I].Seat,Board[I].Slot,Lift,Columns(Board[I].Seat)).P;
        }
        else
        {
            for(const Packet& Q:Flights)for(const Step& M:Q.Steps)At[M.Id]=Q.Fly(M,T);
            const double W=Stage==Phase::CloseGap||Stage==Phase::Fan?Smooth((T-.265)/.465):S;
            for(const Step& M:Slide)At[M.Id]=Lerp(M.From.P,M.To.P,W);
        }
        ++Revision;
    }
    void Finish()
    {
        for(const Packet& Q:Flights)for(const Step& M:Q.Steps)Board[M.Id]=M.To;
        for(const Step& M:Slide)Board[M.Id]=M.To;
        Flights.clear();Slide.clear();
        if(!Motor())CopyFrame();
        switch(Stage)
        {
        case Phase::Gather:
        case Phase::Unpack:GatherNext();break;
        case Phase::Align:PhaseTo(Phase::Lower,.766);Signal(4);break;
        case Phase::Lower:PhaseTo(Phase::Shut,.475);break;
        case Phase::Shut:PhaseTo(Phase::Sort,1.368);Signal(4);break;
        case Phase::Sort:
            if(Restoring)
            {
                ShortPack=NextShu=NextGarden=false;
                for(int I=Total;I<Capacity;++I)Board[I]=Cell{};
                for(int I=0;I<Total;++I)Board[I]=Rail(Stored[I].Seat,Stored[I].Slot,1.);
            }
            else MakeWall();
            CopyFrame();PhaseTo(Phase::Reveal,.475);break;
        case Phase::Reveal:PhaseTo(Phase::Rise,.82);Signal(4);break;
        case Phase::Rise:
            for(int I=0;I<DeckCount();++I)Board[I].P=At[I];
            if(Restoring)
            {
                for(int I=0;I<Total;++I)Slide.push_back({I,Board[I],Stored[I]});
                PhaseTo(Phase::Return,.14);
            }
            else{PhaseTo(Phase::Wall,.934);Signal(6);}
            break;
        case Phase::Wall:Deal(0);break;
        case Phase::Return:Index=0;PhaseTo(Phase::Unpack);GatherNext();break;
        case Phase::First:Deal(1);break;
        case Phase::Second:Deal(2);break;
        case Phase::Third:Deal(3);break;
        case Phase::Single:PhaseTo(Phase::Await);Recommend();Signal(1);break;
        case Phase::Draw:AfterDraw();break;
        case Phase::Pick:
            Selected=Choice;
            if(Confirmed&&Fed()&&!Block&&Selected>=0)Throw(Selected);
            else{PhaseTo(Phase::Choose);Recommend();}
            Confirmed=false;break;
        case Phase::Throw:Close();break;
        case Phase::CloseGap:AfterClose();break;
        default:break;
        }
    }
    void Timers(double Dt)
    {
        if(!Fed()||Block)Confirmed=false;
        if(FreshKey)FreshKey=false;
        else if(Knock>0.){Knock=std::max(0.,Knock-Dt);if(!Knock)Key=-1;}
        if(Arm>0.)Arm=std::max(0.,Arm-Dt);
        if(FaultTime>0.){FaultTime=std::max(0.,FaultTime-Dt);if(!FaultTime)Fault=0;}
    }
    void Tick(double Dt)
    {
        if(!Ready||Dt<=0.||!std::isfinite(Dt))return;
        Timers(Dt);
        // A power interruption stops the drive at its exact stroke. A player
        // already carrying a packet finishes only that packet at its landing.
        // A physical obstruction always inhibits the next displacement.
        while(!Stable()&&Dt>1e-9&&Block==0)
        {
            if(!Fed()&&(Motor()||Elapsed<=0.))break;
            const double H=std::min(Dt,Duration-Elapsed);
            Dt-=H;Elapsed+=H;Frame();
            if(Elapsed+1e-9<Duration)break;
            Elapsed=Duration;Frame();Finish();
        }
    }
    // Commands 0 power, 1 collect/deal, 2 draw or play, 3 confirm, 4 home
    // (twice), 5 toggle tutor or choose suggestion, 6..19 select actual rank.
    // Local key caps and touch affordances call the very same gate.
    bool Press(int Op,int Seat)
    {
        if(!Ready||Op<0||Op>19)return false;
        Notice(0);
        if(Op!=4)Arm=0.;
        if(Op<=2){Key=(Seat&3)*3+Op;Knock=.154;FreshKey=true;}
        if(!Line){Notice(1);return false;}
        if(Op==0){Confirmed=false;On=!On;Signal(1);return true;}
        if(!On){Notice(2);return false;}
        // A deliberate double tap can arrive before the short selection slide
        // finishes. Duplicate packets in the same frame are never a discard.
        if(Stage==Phase::Pick&&!Block&&Elapsed>=.058&&Choice>=0&&(Op==Choice+6||Op==2||Op==3))
        {Confirmed=true;return true;}
        if(!Stable()){Notice(3);return false;}
        if(Block){Notice(Block==1?4:5);return false;}
        if(Op==1&&(Stage==Phase::Display||Terminal())){Start(false,Seat);return true;}
        if(Op==4&&Stage!=Phase::Display)
        {
            if(Arm<=0.){Arm=3.65;Signal(1);return true;}
            Start(true,Player);return true;
        }
        if(Op==5)
        {
            if(Stage==Phase::Display||Terminal()){Guided=!Guided;Signal(1);return true;}
            if(Stage==Phase::Choose&&Advice>=0){if(Advice!=Selected)Pick(Advice);return true;}
        }
        if(Op==2&&Stage==Phase::Await){Draw();return true;}
        if(Stage==Phase::Choose)
        {
            if((Op==2||Op==3||Op==Selected+6)&&Selected>=0){Throw(Selected);return true;}
            if(Op>=6){Pick(Op-6);return true;}
        }
        Notice(6);return false;
    }
};
} // namespace QJade

#include "QilanJadeIndicators.h"
