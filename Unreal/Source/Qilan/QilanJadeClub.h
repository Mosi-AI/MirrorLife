#pragma once
#include "QilanJadeShape.h"
#include "QilanShu.h"
#include "QilanRiichi.h"

namespace QJade
{
struct ClubTable : Table
{
    Dome Cup;
    std::uint32_t Entropy=0x63d6da17u;
    SeatInfo Hands[4]{};
    List Route=List(Total,-1);
    int FlowerSide=-1,FlowerFace=-1,WaitingSlot=-1;
    bool OpeningFlower=false;
    Queue DealQueue;
    std::vector<Step> Expose;
    int Dealer=-1,BreakSide=-1,BreakAt=-1,DealAt=0;
    int River=-1,From=-1,Pending=0,LastDraw=-1,Opening=-1;
    int Winner=-1,WonBy=0,WonFace=-1,LastKind=0,LastSide=-1,LastFace=-1;
    int Dial=-1;
    bool AfterQuad=false,FromClaim=false;
    Resume Continue=Resume::Contract;

#include "QilanLeagues.inl"

    void Forget()
    {
        for(auto& Seat:Hands)Seat=SeatInfo{};
        Route.assign(Total,-1);DealQueue.clear();Expose.clear();Dial=-1;
        FlowerSide=FlowerFace=WaitingSlot=-1;OpeningFlower=false;
        Dealer=BreakSide=BreakAt=River=From=LastDraw=Opening=-1;
        Winner=WonFace=LastSide=LastFace=-1;
        WonBy=Pending=LastKind=DealAt=0;
        AfterQuad=FromClaim=false;Continue=Resume::Contract;
    }
    void Reset(){Table::Reset();Forget();Cup=Dome{};ClearRules();}
    void Seed(std::uint32_t Value){Entropy=Value?Value:0x208d5c29u;}
    std::uint32_t Scramble()
    {
        // Advance the wall and shaker on separate mixed seeds. Repeated
        // rerolls do not advance the wall permutation or any dealt hand.
        Entropy+=0x9e3779b9u;
        std::uint32_t X=Entropy;
        X=(X^(X>>16))*0x85ebca6bu;
        X=(X^(X>>13))*0xc2b2ae35u;
        X^=X>>16;
        return X?X:0x27d4eb2fu;
    }
    bool Stable()const{return Table::Stable()||Stage==Phase::React||Stage==Phase::Cut;}
    bool Playing()const{return Full&&!Restoring;}
    bool NeedsResponse()const{return Playing()&&Stage==Phase::React;}
    int Sets(int Side)const{return Hands[Side].N;}
    Counts InHand(int Side)const{return Count(Ordered(Board,0,Side));}
    Counts Seen(int Side)const
    {
        Counts N{};
        for(int Id=0;Id<Total;++Id)
        {
            const auto& Q=Board[Id];
            if(Q.Kind==3&&Q.Seat!=Side&&!Reg.Family&&Hands[Q.Seat].Sets[Q.Slot/4].Type==Dark)continue;
            if(Reg.Family&&Q.Kind==0&&Q.Seat!=Side&&(Reg.Shown&(1<<Q.Seat)))++N[Face[Id]];
            if(Q.Kind==1||Q.Kind==3||(Q.Kind==0&&Q.Seat==Side))++N[Face[Id]];
        }
        return N;
    }
    List WaitsFor(int Side,Counts N)const
    {
        const Counts Known=Seen(Side);
        List Result;
        for(int F=0;F<Faces;++F)if(Known[F]<4)
        {
            ++N[F];if(Complete(N,Sets(Side)))Result.push_back(F);--N[F];
        }
        return Result;
    }
    int BetterDrop(int Side,const List& RankIds)const
    {
        auto A=Count(RankIds);
        const Counts Public=Seen(Side);
        int Best=-100000,SelectedSlot=-1;
        bool BestHasOut=false;
        Counts Tried{};
        for(int I=int(RankIds.size())-1;I>=0;--I)
        {
            const int F=Face[RankIds[I]];
            if(Reg.Family&&!LegalPitch(Side,RankIds[I]))continue;
            if(Tried[F]++)continue;
            const int Lone=Affinity(A,F);
            --A[F];
            const int D=DistanceToReady(A,Sets(Side));
            int Score=-D*1024-Lone*2+(Public[F]-A[F])*3;
            int Copies=0;
            if(!D)
            {
                for(int K=0;K<Faces;++K)if(Public[K]<4)
                {
                    ++A[K];
                    if(ShuGame()?Shu::Score(A,Hands[Side],Reg.Missing[Side]).Valid:Complete(A,Sets(Side)))Copies+=4-Public[K];
                    --A[K];
                }
                Score+=Copies*9;
            }
            // A shape may wait on a fifth copy or on four visible tiles.
            // Prefer a real out whenever available, without inspecting the wall.
            const bool HasOut=Copies>0;
            if(HasOut!=BestHasOut?HasOut:Score>Best)
            {
                Best=Score;SelectedSlot=I;BestHasOut=HasOut;
            }
            ++A[F];
        }
        return SelectedSlot;
    }
    void RecommendOwn()
    {
        Wants.clear();Advice=-1;
        const List Mine=Hand();
        Counts A=Count(Mine);
        if(int(Mine.size())==14-Sets(Player)*3)
        {
            Advice=BetterDrop(Player,Mine);
            const int K=Selected>=0?Selected:Advice;
            if(K<0||K>=int(Mine.size()))return;
            --A[Face[Mine[K]]];
        }
        Wants=Reg.Family?LegalWaits(Player,A):WaitsFor(Player,A);
    }
    int Live(bool Back=false)const
    {
        if(Japanese())return JapanDraw(Back);
        if(!Back)
        {
            for(int I:Route)if(I>=0&&Board[I].Kind==2)return I;
        }
        else for(int K=int(Route.size())-1;K>=0;--K)
        {
            const int I=Route[K];
            if(I<0||Board[I].Kind!=2)continue;
            // Last stack still stands. Always remove its upper member first.
            if((K&1)&&Board[Route[K-1]].Kind==2)return Route[K-1];
            return I;
        }
        return -1;
    }
    int TopSide()const
    {
        if(!Playing())return Turn;
        if(Stage==Phase::Cut)return BreakSide;
        if(Stage==Phase::Admire||Stage==Phase::Refill)
        {
            const int J=Live(true);
            return J<0?-1:Board[J].Seat;
        }
        const int I=Live();
        return I<0?-1:Board[I].Seat;
    }
    int NextSlot()const
    {
        if(!Playing())return Table::NextSlot();
        if(Stage==Phase::Cut)return BreakAt<0?-1:2*BreakAt+1;
        if(Stage==Phase::Admire||Stage==Phase::Refill)
        {
            const int J=Live(true);
            return J<0?-1:Board[J].Slot;
        }
        const int I=Live();
        return I<0?-1:Board[I].Slot;
    }
    bool Visible(int Id)const
    {
        if(Storage(Id))return false;
        if(Indicators.Ink(Id))return true;
        if(Reg.Family && Board[Id].Kind==0 && Stage!=Phase::Gather)
        {
            if(Reg.Dialog==Transit && MovingSwap(Id))return false;
            if(Reg.Shown&(1<<Board[Id].Seat))return true;
        }
        // Privacy is enforced on the physical face artwork, including
        // the east wind and blank formerly handled as loose objects.
        if(!Secured()||Stage==Phase::Unpack||Stage==Phase::Return)return true;
        // Reading becomes legal the instant a tile is drawn into our
        // rack or committed as a public discard or call. Show the ink during
        // the flip so it cannot pop into place at the end of travel.
        if(!Restoring&&(Stage==Phase::First||Stage==Phase::Second||Stage==Phase::Third||
           Stage==Phase::Single||Stage==Phase::Draw||Stage==Phase::Supplement||
           Stage==Phase::Throw||Stage==Phase::Show||Stage==Phase::Bloom||Stage==Phase::Refill||
            (Stage==Phase::Join&&Reg.Robbing)))
        {
            for(const auto& Q:Flights)for(const auto& S:Q.Steps)if(S.Id==Id)
                return S.To.Kind==4||S.To.Kind==1||(S.To.Kind==0&&S.To.Seat==Player)||
                    (S.To.Kind==3&&std::abs(S.To.P.Roll)<90.);
        }
        const auto& StartCell=Board[Id];
        // Player already denotes the new dealer during rematch collection.
        // Never turn a former opponent's concealed rank into public artwork.
        if(Stage==Phase::Gather&&!Restoring&&HandNo>0&&StartCell.Kind==0)return false;
        if(StartCell.Kind==2||(StartCell.Kind==0&&StartCell.Seat!=Player))return false;
        if(StartCell.Kind==3&&std::abs(StartCell.P.Roll)>90.)return false;
        return true;
    }
    void StartRound(int Side)
    {
        Forget();Full=true;Dealer=Side&3;
        Stream=Scramble();
        Start(false,Dealer);
        if(Fault)Full=false;
    }
    void Shake()
    {
        BreakAt=BreakSide=-1;Cup.Start(Scramble());PhaseTo(Phase::Shake);Signal(7);
    }
    void CountThrow()
    {
        const int Pip=Cup.TotalPips();
        BreakSide=NextPlayer(Dealer,(Pip-1)%4);
        BreakAt=BreakCol(BreakSide,Pip);
        PhaseTo(Phase::Cut);Signal(8);
    }
    void PlanDeal()
    {
        // Count from the chosen wall owner's right. Ordinary draws travel
        // clockwise, upper tile before lower. Supplement draws use the tail.
        Route=WallRoute(BreakSide,BreakAt);
        if(int(Route.size())!=ActiveCount()){Notice(7);return;}
        if(Japanese()&&!Indicators.Reveal(*this,Route,1)){Notice(7);return;}
        Opening=Route[0];
        auto One=[&](int Id,int Side,int Col)
        {
            Packet Q;Q.Steps.push_back({Id,Board[Id],Rank(Side,Col)});DealQueue.push_back(Q);
        };
        for(int I=0;I<12;++I)
        {
            const int Side=NextPlayer(Dealer,I&3),Base=(I/4)*4;
            for(int Z=0;Z<2;++Z)
            {
                const int L=Route[I*4+2+Z],R=Route[I*4+Z],Col=Base+2*Z;
                // Carry the two upper tiles as a row, then their matching
                // lower row. Split a packet at a corner rather than folding it.
                if(Board[L].Seat!=Board[R].Seat||L>=Total||R>=Total)
                {One(L,Side,Col);One(R,Side,Col+1);}
                else
                {
                    Packet Q;
                    Q.Steps.push_back({L,Board[L],Rank(Side,Col)});
                    Q.Steps.push_back({R,Board[R],Rank(Side,Col+1)});
                    DealQueue.push_back(Q);
                }
            }
        }
        for(int I=0;I<4;++I)One(Route[48+I],NextPlayer(Dealer,I),12);
        DealAt=0;
        if(Japanese()){Reg.IndicatorsN=1;return;}
        NextPass();
    }
    int Bouquet(int Seat)const
    {
        int Mask=0;
        for(int I=Total;I<DeckCount();++I)
            if(Board[I].Kind==4&&Board[I].Seat==Seat)Mask|=1<<(I-Total);
        return Mask;
    }
    int FlowersOut()const
    {
        int Sum=0;
        for(int I=Total;I<DeckCount();++I)Sum+=Board[I].Kind==4;
        return Sum;
    }
    bool ShowingFlower()const
    {
        return Stage==Phase::Bloom||Stage==Phase::Admire||Stage==Phase::Refill;
    }
    // Initial deals and live hands use precisely the same tail rule. A flower
    // never occupies a concealed slot, even in the middle of a two-tile batch.
    void OpenFlower(int Id,int Slot,bool OnDeal)
    {
        FlowerSide=Turn;FlowerFace=Face[Id];WaitingSlot=Slot;OpeningFlower=OnDeal;
        Dial=-1;Pending=0;LastDraw=-1;Selected=Choice=Advice=-1;Wants.clear();
        const int Col=int(Ordered(Board,4,Turn).size());
        Packet Q;Q.Steps.push_back({Id,Board[Id],Petals(Turn,Col)});
        Flights={Q};StartFlight(Phase::Bloom,Turn==Player?.674:.527);
    }
    void ReplaceFlower()
    {
        const int Id=Live(true);
        if(Id<0)
        {
            WaitingSlot=-1;OpeningFlower=false;LastDraw=-1;
            PhaseTo(Phase::Empty);Signal(6);return;
        }
        if(Id>=Total){OpenFlower(Id,WaitingSlot,OpeningFlower);return;}
        if(!OpeningFlower)LastDraw=Id;
        Packet Q;Q.Steps.push_back({Id,Board[Id],Rank(Turn,WaitingSlot)});
        Flights={Q};StartFlight(Phase::Refill,Turn==Player?.535:.406);
    }
    void NextPass()
    {
        if(DealAt>=int(DealQueue.size()))
        {
            DealQueue.clear();Turn=Dealer;Pack(Resume::Contract);return;
        }
        const int Done=ActiveCount()-Left()-FlowersOut();
        const Phase P=Done<16?Phase::First:Done<32?Phase::Second:Done<48?Phase::Third:Phase::Single;
        Flights={DealQueue[DealAt++]};Turn=Flights[0].Steps[0].To.Seat;
        if(Flights[0].Steps[0].Id>=Total)
        {
            const Step M=Flights[0].Steps[0];
            OpenFlower(M.Id,M.To.Slot,true);return;
        }
        StartFlight(P,Done<48?.323:.277);
    }
    bool OrderSeat(int Side)
    {
        const List Current=Ordered(Board,0,Side);
        if(Current.empty())return false;
        List Final=Current;SortRank(Final);
        // One insertion per rack. Lift the selected tile before its
        // neighbours close the gap. Never interpolate through a neighbour.
        int Extra=-1;
        for(int I=0;I<int(Final.size());++I)if(Final[I]!=Current[I])
        {
            Extra=Final[I];Final=Current;
            const auto It=std::find(Final.begin()+I,Final.end(),Extra);
            Final.erase(It);Final.insert(Final.begin()+I,Extra);break;
        }
        for(int K=0;K<int(Final.size());++K)
        {
            const int Id=Final[K];
            const Cell& C=Board[Id];
            const Cell To=Rank(Side,K);
            const Step M{Id,C,To};
            if(Id==Extra){Packet Q;Q.Steps.push_back(M);Q.Calibrate();Flights.push_back(Q);}
            else if(C.Slot!=K||C.P.X!=To.P.X||C.P.Y!=To.P.Y)Slide.push_back(M);
        }
        return true;
    }
    void Pack(Resume Next)
    {
        Continue=Next;
        Selected=Choice=Advice=-1;Confirmed=false;Wants.clear();
        if(Next==Resume::Contract)for(int Side=0;Side<4;++Side)OrderSeat(Side);
        else OrderSeat(Turn);
        if(!Flights.empty()||!Slide.empty())
        {
            PhaseTo(Phase::Fan,Flights.empty()?.138:Next==Resume::Contract?.215:Turn==Player?.369:.249);
            return;
        }
        switch(Continue)
        {
        case Resume::Contract:PromptDraw();break;
        case Resume::Spill:PhaseTo(Phase::Watch,.411);Signal(2);break;
        case Resume::AfterKong:Take(true);break;
        case Resume::AfterRob:CompleteWin();break;
        case Resume::Meld:
        case Resume::Tidy:PromptAct();break;
        }
    }
    void PromptDraw()
    {
        if(ShuGame() && Reg.Exchanged && Reg.Missing[Player]<0){AskMissing();return;}
        if(Reg.Family && Live()<0){LastDraw=-1;EndWall();return;}
        Dial=-1;
        Selected=Choice=Advice=-1;Confirmed=false;
        Wants.clear();LastDraw=-1;AfterQuad=FromClaim=false;
        if(Live()<0){PhaseTo(Phase::Empty);Signal(6);return;}
        if(Turn==Player){PhaseTo(Phase::Await);RecommendOwn();Signal(1);}
        else Take(false);
    }
    void Take(bool Tail)
    {
        if(Reg.Family)BeforeDraw(Tail);
        const int Id=Live(Tail);
        if(Id<0){PhaseTo(Phase::Empty);Wants.clear();Signal(6);return;}
        const int CountNow=int(Ordered(Board,0,Turn).size());
        LastDraw=Id;AfterQuad=Tail;FromClaim=false;Pending=0;
        if(Id>=Total){OpenFlower(Id,CountNow,false);return;}
        const Step M{Id,Board[Id],Rank(Turn,CountNow)};
        Packet Fly;Fly.Steps.push_back(M);Flights={Fly};
        StartFlight(Tail?Phase::Supplement:Phase::Draw,Turn==Player?.489:.354);
    }
    bool SelfWin()const
    {
        if(Reg.Family)return SelfResult();
        return Playing()&&!FromClaim&&LastDraw>=0&&Complete(InHand(Turn),Sets(Turn));
    }
    int AddedTo(int Side,int F)const
    {
        const auto& H=Hands[Side];
        for(int N=0;N<H.N;++N)if(H.Sets[N].Type==Three&&H.Sets[N].F==F)return N;
        return -1;
    }
    List OwnKongs()const
    {
        if(Reg.Family)return LeagueKongs();
        List A;
        if(!Playing()||FromClaim||LastDraw<0||Live()<0)return A;
        const Counts N=InHand(Turn);
        for(int I=0;I<Faces;++I)
            if((N[I]==4&&Sets(Turn)<4)||(N[I]==1&&AddedTo(Turn,I)>=0))A.push_back(I);
        return A;
    }
    void PromptAct()
    {
        if(ShuGame()&&!Reg.Exchanged){AskSwap();return;}
        if(Reg.Family)AfterDraw();
        Dial=-1;Pending=0;
        if(Turn==Player)
        {
            PhaseTo(Phase::Choose);RecommendOwn();Signal(1);
        }
        else PhaseTo(Phase::Watch,.342);
    }
    void Victory(int Side,int Form,int F)
    {
        if(Reg.Family){SettleSelf(Side,F);return;}
        Winner=Side;WonBy=Form;WonFace=F;
        Selected=Choice=Advice=-1;Wants.clear();Pending=0;
        PhaseTo(Phase::Win);Signal(5);
    }
    void Drop(int Col)
    {
        const int Id=AtSlot(Board,0,Turn,Col);
        if(Id<0 || (Reg.Family&&!LeagueDiscard(Id)))
        {
            Notice(6);Confirmed=false;
            if(Stage==Phase::Pick){PhaseTo(Phase::Choose);RecommendOwn();}
            return;
        }
        const int Slot=int(Ordered(Board,1,Turn).size());
        River=Id;From=Turn;LastDraw=-1;FromClaim=AfterQuad=false;
        Dial=-1;LastKind=0;LastSide=From;LastFace=Face[Id];Pending=0;
        const Step M{Id,Board[Id],RiverTarget(Turn,Slot,Id)};
        Packet Fly;Fly.Steps.push_back(M);Flights={Fly};
        Selected=Choice=Advice=-1;Wants.clear();
        StartFlight(Phase::Throw,Turn==Player?.452:.346);
    }
    int Options(int Side)const
    {
        if(Reg.Family)return LeagueOptions(Side);
        if(Side==From||River<0||Board[River].Kind!=1)return 0;
        auto N=InHand(Side);
        const int F=Face[River];
        ++N[F];const bool Win=Complete(N,Sets(Side));--N[F];
        int Mask=Win?Ron:0;
        if(Sets(Side)==4)return Mask;
        if(N[F]>=2)Mask|=Triplet;
        if(N[F]>=3&&Live()>=0)Mask|=Quad;
        if(F<27&&Side==NextPlayer(From))for(int I=0;I<3;++I)
        {
            if(F%9<I||F%9>I+6)continue;
            const int Start=F-I;
            if(N[Start+(I+1)%3]&&N[Start+(I+2)%3])Mask|=Low<<I;
        }
        return Mask;
    }
    static int BeginAt(int F,int Mask)
    {
        return F-(Mask==Middle?1:Mask==High?2:0);
    }
    int Response(int Side,int Choices)const
    {
        if(Choices&Ron)return Ron;
        if(!Choices)return 0;
        const Counts N=InHand(Side);
        const int F=Face[River];
        int Result=0,Best=10000;
        const int Prior=DistanceToReady(N,Sets(Side));
        for(int Option:{Quad,Triplet,Low,Middle,High})
        {
            if(!(Choices&Option))continue;
            Counts C=N;
            if(Option==Quad)C[F]-=3;
            else if(Option==Triplet)C[F]-=2;
            else
            {
                const int B=BeginAt(F,Option);
                for(int K=0;K<3;++K)if(B+K!=F)--C[B+K];
            }
            int D=9;
            if(Option==Quad)D=DistanceToReady(C,Sets(Side)+1);
            else for(int K=0;K<Faces;++K)if(C[K])
            {
                --C[K];D=std::min(D,DistanceToReady(C,Sets(Side)+1));++C[K];
                if(!D)break;
            }
            const int Score=4*D+int(Option!=Quad)+int(Option>=Low);
            if(Score<Best&&(D<Prior||(Option==Quad&&D==Prior)||
                (Option==Triplet&&F>=27&&Prior>=2&&D==Prior))){Result=Option;Best=Score;}
        }
        return Result;
    }
    void Reveal(int Side,int Action,int SelfFace=-1)
    {
        if(Reg.Family&&!BeforeCall(Side,Action,SelfFace))return;
        auto& H=Hands[Side];
        const bool Self=SelfFace>=0;
        const int F=Self?SelfFace:Face[River];
        const int OldGroup=Self?AddedTo(Side,F):-1;
        const int Group=OldGroup>=0?OldGroup:H.N++;
        const int Base=BeginAt(F,Action);
        const int Type=Self?(OldGroup>=0?Added:Dark):Action==Quad?Four:Action==Triplet?Three:Sequence;
        if(OldGroup>=0)H.Sets[Group].Type=Added;
        else H.Sets[Group]={Type,Base,Self?Side:From};
        Dial=-1;LastKind=Type;LastSide=Side;LastFace=Type==Dark&&Side!=Player&&!Reg.Family?-1:Base;
        auto Available=Ordered(Board,0,Side);
        const int Length=Action==Quad?4:3;
        Expose.clear();
        bool NeedRiver=!Self;
        for(int I=OldGroup>=0?3:0;I<Length;++I)
        {
            const int Value=Type==Sequence?Base+I:F;
            int Id=-1;
            if(Value==F&&NeedRiver){Id=River;NeedRiver=false;}
            else
            {
                const auto It=std::find_if(Available.begin(),Available.end(),[&](int K){return Face[K]==Value;});
                if(It==Available.end()){Notice(7);return;}
                Id=*It;Available.erase(It);
            }
            const bool Closed=Type==Dark&&((Side!=Player&&!Reg.Family)||I==0||I==3);
            Expose.push_back({Id,Board[Id],Blossoms(Side,Group*4+I,Closed)});
        }
        Turn=Side;Pending=0;AfterQuad=false;LastDraw=-1;FromClaim=Length==3;
        Selected=Choice=Advice=-1;Wants.clear();
        Signal(9);ShowNext();
    }
    void ShowNext()
    {
        if(Expose.empty())
        {
            if(Reg.Family&&!FromClaim){BeforeExtra();if(Japanese())return;}
            Pack(FromClaim?Resume::Meld:Resume::AfterKong);return;
        }
        Packet M;M.Steps.push_back(Expose.front());Expose.erase(Expose.begin());
        Flights={M};StartFlight(Phase::Show,M.Steps[0].From.Kind==1?.407:.272);
    }
    void Resolve(int Human)
    {
        if(Reg.Family){ResolveCalls(Human);return;}
        Dial=-1;Pending=0;
        int Best=0,Action=0,Claimant=-1;
        // Nearest seat in turn order wins a priority tie. A player's choice
        // is requested before evaluating the bots' private hands.
        for(int I=1;I<4;++I)
        {
            const int S=NextPlayer(From,I);
            const int ChoiceNow=S==Player?Human:Response(S,Options(S));
            const int Weight=ChoiceNow==Ron?3:ChoiceNow==Triplet||ChoiceNow==Quad?2:ChoiceNow?1:0;
            if(Weight>Best){Best=Weight;Action=ChoiceNow;Claimant=S;}
            if(Weight==3)break;
        }
        if(Claimant<0){Turn=NextPlayer(From);PromptDraw();return;}
        if(Action==Ron)
        {
            Turn=Claimant;
            const int K=int(Ordered(Board,0,Turn).size());
            Packet Q;Q.Steps.push_back({River,Board[River],Rank(Turn,K)});
            Flights={Q};StartFlight(Phase::Join,.429);
            return;
        }
        Reveal(Claimant,Action);
    }
    void Decide()
    {
        if(Reg.Family){LeagueDecide();return;}
        if(LastDraw<0&&!FromClaim)
        {
            Pending=Options(Player);
            if(Pending){Dial=-1;Turn=Player;PhaseTo(Phase::React);RecommendOwn();Signal(1);}
            else Resolve(0);
            return;
        }
        if(SelfWin()){Victory(Turn,AfterQuad?3:1,Face[LastDraw]);return;}
        const auto OptionsNow=OwnKongs();
        if(!OptionsNow.empty()){Reveal(Turn,Quad,OptionsNow[0]);return;}
        Drop(BetterDrop(Turn,Ordered(Board,0,Turn)));
    }
    void Land()
    {
        if(Restoring||Stage==Phase::Gather||Stage==Phase::Align||Motor())
        {
            Table::Finish();
            if(!Full){Forget();Cup=Dome{};ClearRules();}
            return;
        }
        for(const auto& Q:Flights)for(const auto& S:Q.Steps)Board[S.Id]=S.To;
        for(const auto& S:Slide)Board[S.Id]=S.To;
        Flights.clear();Slide.clear();CopyFrame();
        switch(Stage)
        {
        case Phase::Wall:Shake();break;
        case Phase::First:
        case Phase::Second:
        case Phase::Third:
        case Phase::Single:NextPass();break;
        case Phase::Fan:Pack(Continue);break;
        case Phase::Bloom:
            PhaseTo(Phase::Admire,Turn==Player?.54:.411);Signal(9);break;
        case Phase::Admire:ReplaceFlower();break;
        case Phase::Refill:
            WaitingSlot=-1;
            if(OpeningFlower){OpeningFlower=false;NextPass();}
            else PromptAct();
            break;
        case Phase::Draw:
        case Phase::Supplement:PromptAct();break;
        case Phase::Pick:
            Selected=Choice;
            if(Confirmed&&Fed()&&!Block&&Selected>=0)Drop(Selected);
            else{PhaseTo(Phase::Choose);RecommendOwn();}
            Confirmed=false;break;
        case Phase::Throw:Pack(Resume::Spill);break;
        case Phase::Watch:Decide();break;
        case Phase::Show:ShowNext();break;
        case Phase::Join:if(Reg.Family){Turn=From;Pack(Resume::AfterRob);}else Victory(Turn,2,Face[River]);break;
        default:Notice(7);break;
        }
    }
    void Tick(double Dt)
    {
        if(Full && Dt>0. && std::isfinite(Dt) && (Indicators.Busy()||Restart>=0))
        {
            Indicators.Tick(*this,Dt);
            if(Restart>=0)
            {
                if(Indicators.Closed() && Fed()&&!Block)Launch(Restart,RestartSeat);
                return;
            }
            Timers(Dt);
            if(!Indicators.Busy())
            {
                if(Stage==Phase::Cut)NextPass();
                else if(Stage==Phase::Show)Pack(Resume::AfterKong);
            }
            return;
        }
        if(!Full){Table::Tick(Dt);return;}
        if(!Ready||Dt<=0.||!std::isfinite(Dt))return;
        Timers(Dt);
        Unveil(Dt);
        if(Reg.Family&&!Motor()&&Stage!=Phase::Shake&&Stage!=Phase::Gather&&Stage!=Phase::Unpack
           &&Stage!=Phase::Pick&&Stage!=Phase::Return)Dt*=Reg.Tempo;
        while(Full&&!Stable()&&Dt>1.e-9&&Fed()&&Block==0)
        {
            if(Stage==Phase::Shake)
            {
                Cup.Advance(Dt);
                if(!Cup.Shaking)CountThrow();
                return;
            }
            const double WidthNow=std::min(Dt,Duration-Elapsed);
            Dt-=WidthNow;Elapsed+=WidthNow;LeagueFrame();
            if(Elapsed+1.e-9<Duration)break;
            Elapsed=Duration;LeagueFrame();Land();
            if(Indicators.Busy())break;
        }
    }
    bool Panel(int Op,int Side)
    {
        if(Restart>=0 || Indicators.Busy())return false;
        if(Op>=17 || (Reg.Family&&Terminal()&&(Op==0||Op==16)) ||
           (Reg.Family&&Stage==Phase::React&&Reg.Dialog!=Reply))
            return LeaguePanel(Op,Side);
        if(!Ready||Op<0||Op>16||Op==15)return false;
        Notice(0);Arm=0.;
        if(!Line){Notice(1);return false;}
        if(!On){Notice(2);return false;}
        if(Block){Notice(Block==1?4:5);return false;}
        if(!Stable()){Notice(3);return false;}
        if(Op==16&&(Stage==Phase::Display||Terminal()))
        {
            Key=(Side&3)*3+2;Knock=.154;FreshKey=true;
            NextGarden=!NextGarden;Signal(1);return true;
        }
        if(Op==0&&(Stage==Phase::Display||Terminal()))
        {
            Key=(Side&3)*3+1;Knock=.154;FreshKey=true;
            StartRound(Side);return !Fault;
        }
        if(!Playing()){Notice(6);return false;}
        if(Stage==Phase::Cut)
        {
            if(Op==1){Shake();return true;}
            if(Op==2){PlanDeal();return true;}
        }
        if(Stage==Phase::React&&Op>=3&&Op<=9)
        {
            constexpr int Bits[7]={0,Ron,Triplet,Quad,Low,Middle,High};
            const int SelectedAction=Bits[Op-3];
            if(!SelectedAction||(SelectedAction&Pending)){Resolve(SelectedAction);return true;}
        }
        if(Stage==Phase::Choose&&Turn==Player)
        {
            if(Op==4&&SelfWin()){Victory(Turn,AfterQuad?3:1,Face[LastDraw]);return true;}
            if(Op>=10&&Op<=13)
            {
                const List Q=OwnKongs();
                if(Op-10<int(Q.size())){Reveal(Turn,Quad,Q[Op-10]);return true;}
            }
            if(Op==14)
            {
                if(Japanese()&&Reg.Declared[Turn]){Notice(6);return false;}
                Reg.Armed=false;Pack(Resume::Tidy);return true;
            }
        }
        Notice(6);return false;
    }
    // The same three brass keys are sufficient in a desktop executable,
    // without the browser. During a decision, the middle key advances the
    // menu, the right key accepts it. Slot 15 is internal (suggest/throw).
    List Controls()const
    {
        if(Reg.Family&&Stage==Phase::React&&Reg.Dialog!=Reply)return Prompts();
        List Ops;
        if(!Playing())return Ops;
        if(Stage==Phase::React)
        {
            Ops.push_back(3);
            for(int I=0;I<6;++I)if(Pending&(1<<I))Ops.push_back(I+4);
        }
        if(Stage==Phase::Choose)
        {
            Ops.push_back(15);
            if(SelfWin())Ops.push_back(4);
            const auto Self=OwnKongs();
            for(int I=0;I<int(Self.size());++I)Ops.push_back(I+10);
            if(RiichiChoices())Ops.push_back(20);
            if(!Japanese()||!Reg.Declared[Player])Ops.push_back(14);
        }
        return Ops;
    }
    int Highlight(bool NextAction=false)const
    {
        if(!Playing()||(Stage!=Phase::React&&Stage!=Phase::Choose))return -1;
        const int Default=Reg.Family&&Stage==Phase::React&&Reg.Dialog!=Reply?Prompts()[0]:Stage==Phase::React?(Pending&Ron?4:3):Selected<0&&SelfWin()?4:15;
        const int Action=Dial>=0?Dial:Default;
        if(!NextAction)return Action;
        const auto Ops=Controls();
        const auto It=std::find(Ops.begin(),Ops.end(),Action);
        return It==Ops.end()||It+1==Ops.end()?Ops.front():*(It+1);
    }
    bool Brass(int Op,int Side)
    {
        if(Stage==Phase::Display&&Op==2)return Panel(16,Side);
        if(!Ready||!Playing()||!Fed()||Block)return Press(Op,Side);
        if(Terminal()&&Op==2)
        {
            Key=(Side&3)*3+2;Knock=.154;FreshKey=true;
            return Press(4,Side);
        }
        if((Stage==Phase::React||Stage==Phase::Choose)&&(Op==1||Op==2))
        {
            Key=(Side&3)*3+Op;Knock=.154;FreshKey=true;Arm=0.;
            if(Op==1){Dial=Highlight(true);Notice(0);Signal(1);return true;}
            const int Command=Highlight();
            Dial=-1;
            if(Command==15)return Press(Selected>=0?2:5,Side);
            return Panel(Command,Side);
        }
        return Press(Op,Side);
    }
    bool Press(int Op,int Side)
    {
        if(Op!=0 && (Restart>=0 || Indicators.Busy()))return false;
        if(!Full)return Table::Press(Op,Side);
        if(!Ready||Op<0||Op>19)return false;
        if(Op==0)return Table::Press(Op,Side);
        if(Op>=5)Dial=-1;
        Notice(0);if(Op!=4)Arm=0.;
        if(!Line){Notice(1);return false;}
        if(!On){Notice(2);return false;}
        if(Block){Notice(Block==1?4:5);return false;}
        if(Op<=2){Key=(Side&3)*3+Op;Knock=.154;FreshKey=true;}
        if(Stage==Phase::Pick&&Elapsed>=.058&&Choice>=0&&(Op==Choice+6||Op==2||Op==3))
        {Confirmed=true;return true;}
        if(!Stable()){Notice(3);return false;}
        if(Op==4&&Stage!=Phase::Display)
        {
            if(Arm<=0.){Arm=3.65;Signal(1);return true;}
            Pending=0;
            if(Reg.Family)return QueueRestart(30,Player);
            Start(true,Player);return !Fault;
        }
        if(Op==1&&Terminal())return Panel(Reg.Family?19:0,Side);
        if(Stage==Phase::Cut)
        {
            if(Op==1||Op==2)return Panel(Op,Side);
        }
        if(ShuGame()&&Stage==Phase::React&&Reg.Dialog==PickSwap)
        {
            if(Op>=6&&Op<=19)return MarkSwap(Op-6);
            if(Op==5)return LeaguePanel(25,Side);
            if(Op==2||Op==3)return LeaguePanel(24,Side);
        }
        if(Op==2&&Stage==Phase::Await){Take(false);return true;}
        if(Stage==Phase::Choose&&Turn==Player)
        {
            if((Op==2||Op==3||Op==Selected+6)&&Selected>=0){Drop(Selected);return true;}
            if(Op==5&&Advice>=0){if(Advice!=Selected)Pick(Advice);return true;}
            if(Op>=6&&Op-6<int(Hand().size()))
            {
                if(Reg.Family&&!LegalPitch(Player,Hand()[Op-6])){Notice(6);return false;}
                Pick(Op-6);return true;
            }
        }
        Notice(6);return false;
    }
};
}
