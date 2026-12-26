// Included inside ClubTable. The mechanical table still owns every tile and
// move. Only legal choices, rounds and scores differ between these rule sets.
    enum Window { Reply,PickSwap,Transit,ChooseSuit,Blood,TenpaiOffer };
    struct Levy
    {
        Shu::Delta Cash{};
        int Seat=-1;
        bool Sent=false;
    };
    struct League
    {
        int Family=0; // 0 classic, 1 Sichuan blood battle, 2 WRC four-player
        int Score[4]{},Before[4]{},OpeningDealer=0,HandIndex=0,Honba=0,Sticks=0,Round=0;
        int NextDealer=-1;
        bool Done=false;
        // Per deal. All masks refer to physical seats. NextPlayer defines order.
        Window Dialog=Reply;
        int Shown=0,Active=15,Won=0,LastWon=0,Tenpai=0,Unclean=0;
        int Draws[4]{},Discards[4]{},WinningFace[4]{-1,-1,-1,-1},PayFrom[4]{-1,-1,-1,-1};
        int WonOrder[4]{-1,-1,-1,-1},WonN=0,FirstPayer=-1;
        int KongN=0,LastKong=-1,FourthSource=-2;
        int Robber=-1,RobFace=-1,RobId=-1;
        bool Robbing=false,ApproveAdd=false,Called=false,QuadSpill=false;
        int VoidA=-1,VoidB=-1;
        // Sichuan
        std::array<List,4> Bundle{};
        std::array<Shu::Result,4> ShuWins{};
        std::array<Shu::ReadyInfo,4> Audit{};
        std::vector<Levy> Levies;
        int Missing[4]{-1,-1,-1,-1},Passed[4]{-1,-1,-1,-1};
        int ExchangeWay=0,DealExtra=-1;
        bool Exchanged=false;
        std::array<int,3> Received{-1,-1,-1},Gave{-1,-1,-1};
        Shu::Delta FinalTax{},Transferred{},Returned{};
        // Riichi. Temporary furiten clears on a new draw or on a call.
        Riichi::Result Paid{};
        std::uint64_t History[4]{},Late[4]{};
        int Declared[4]{},DepositId[4]{-1,-1,-1,-1},DeclareSeat=-1;
        bool Ippatsu[4]{},PassedRon[4]{},Armed=false;
        int IndicatorsN=0,Tempo=1;
        double Tilt[4]{};
        int Elected=-1;
    } Reg;
    IndicatorRack Indicators;
    int Restart=-1,RestartSeat=-1;
    bool Japanese()const{return Reg.Family==2;}
    bool ShuGame()const{return Reg.Family==1;}
    static int Pop(int Mask)
    {
        int N=0;for(int I=0;I<4;++I)N+=(Mask>>I)&1;return N;
    }
    static std::uint64_t Bit(int F){return F>=0&&F<34?std::uint64_t(1)<<F:0;}
    int Follow(int Side)const
    {
        for(int I=1;I<=4;++I)if(Reg.Active&(1<<NextPlayer(Side,I)))return NextPlayer(Side,I);
        return Side;
    }
    void ClearRules()
    {
        Reg=League{};Indicators=IndicatorRack{};Restart=RestartSeat=-1;
    }
    void Post(const std::array<int,4>& Paid)
    {
        for(int I=0;I<4;++I)Reg.Score[I]+=Paid[I];
    }
    int Remaining()const{return Japanese()?std::max(0,Left()-ReserveTiles):Left();}
    int JapanDraw(bool Tail)const
    {
        if(Route.size()!=Total || Route[0]<0 || !Remaining())return -1;
        if(Tail)
        {
            const int Tile=RinshanId(Route,Reg.KongN-1);
            return Tile>=0 && Board[Tile].Kind==2?Tile:-1;
        }
        for(int K=0;K<Total-ReserveTiles-Reg.KongN;++K)
        {
            const int Tile=Route[K];
            if(Tile>=0&&Board[Tile].Kind==2)return Tile;
        }
        return -1;
    }
    void BeginDeal(int Family,int Seat,bool Carry)
    {
        int Button=Seat&3;
        League New;
        New.Family=Family;
        if(Carry)
        {
            Seat=Player;
            Button=Reg.NextDealer;
            New.OpeningDealer=Reg.OpeningDealer;New.Sticks=Reg.Sticks;New.Tempo=Reg.Tempo;
            New.HandIndex=Reg.HandIndex+(Japanese()&&Button==Dealer?0:1);
            New.Honba=Japanese()&&(Button==Dealer||Stage==Phase::Empty)?Reg.Honba+1:0;
            New.Round=Reg.Round+1;
            for(int I=0;I<4;++I)New.Score[I]=Reg.Score[I];
        }
        else
        {
            New.OpeningDealer=Button;
            for(auto& Points:New.Score)Points=Family==2?30000:0;
        }
        for(int I=0;I<4;++I)New.Before[I]=New.Score[I];
        Reg=New;Forget();Full=true;Dealer=Button;Stream=Scramble();
        NextGarden=false;NextShu=ShuGame();
        Start(false,Seat);
        if(Fault){Full=false;ClearRules();}
    }
    void Launch(int Action,int Seat)
    {
        Restart=RestartSeat=-1;Indicators=IndicatorRack{};
        if(Action==30){ClearRules();Start(true,Player);return;}
        if(Action==0||Action==16)
        {
            ClearRules();NextShu=false;
            if(Action==16){NextGarden=!NextGarden;Signal(1);}
            else StartRound(Seat);
            return;
        }
        const bool Carry=Action==19&&!Reg.Done;
        BeginDeal(Action==19?Reg.Family:Action-16,Seat,Carry);
    }
    bool QueueRestart(int Action,int Seat)
    {
        if(Restart>=0)return false;
        if(Indicators.Closed())Launch(Action,Seat);
        else{Restart=Action;RestartSeat=Seat;Indicators.Fold();}
        return !Fault;
    }
    // Exchange as four concealed packets, three tiles each. The physical wall
    // under them remains untouched. Each packet travels in its own quadrant
    // before all four rotate by the same angle around the centre of the table.
    List BestThree(int Seat)const
    {
        const List Cards=Ordered(Board,0,Seat);
        const Counts A=Count(Cards);
        List Best;
        int Cost=100000;
        for(int S=0;S<3;++S)
        {
            List Suited;
            for(int Id:Cards)if(Face[Id]/9==S)Suited.push_back(Id);
            if(Suited.size()<3)continue;
            std::sort(Suited.begin(),Suited.end(),[&](int I,int J)
            {
                const int L=Affinity(A,Face[I]),R=Affinity(A,Face[J]);
                return L!=R?L<R:Board[I].Slot<Board[J].Slot;
            });
            int Value=int(Suited.size())*7;
            for(int I=0;I<3;++I)Value+=Affinity(A,Face[Suited[I]]);
            if(Value<Cost){Cost=Value;Best.assign(Suited.begin(),Suited.begin()+3);}
        }
        return Best;
    }
    void AskSwap()
    {
        Reg.DealExtra=LastDraw;
        Turn=Player;Reg.Dialog=PickSwap;Pending=0;Dial=-1;
        for(int I=0;I<4;++I)if(I!=Player)Reg.Bundle[I]=BestThree(I);
        PhaseTo(Phase::React);Signal(1);
    }
    bool MarkSwap(int Slot)
    {
        const int Id=AtSlot(Board,0,Player,Slot);
        if(Id<0)return false;
        auto& Sel=Reg.Bundle[Player];
        const auto It=std::find(Sel.begin(),Sel.end(),Id);
        if(It!=Sel.end())Sel.erase(It);
        else if(Sel.size()<3&&(Sel.empty()||Face[Sel[0]]/9==Face[Id]/9))Sel.push_back(Id);
        else{Notice(6);return false;}
        Dial=-1;++Revision;Signal(3);return true;
    }
    bool MovingSwap(int Id)const
    {
        if(Id<0||Id>=Total||Board[Id].Kind!=0)return false;
        const auto& V=Reg.Bundle[Board[Id].Seat];
        return std::find(V.begin(),V.end(),Id)!=V.end();
    }
    int SuitChoice(int Seat)const
    {
        const Counts A=InHand(Seat);
        int Best=10000,IndexNow=0;
        for(int S=0;S<3;++S)
        {
            int Cost=0;
            for(int F=S*9;F<S*9+9;++F)if(A[F])Cost+=A[F]*(12+Affinity(A,F));
            if(Cost<Best){Best=Cost;IndexNow=S;}
        }
        return IndexNow;
    }
    bool Exchange()
    {
        for(int S=0;S<4;++S)
        {
            auto& Ids=Reg.Bundle[S];
            if(Ids.size()!=3||!Shu::CanExchange(InHand(S),{Face[Ids[0]],Face[Ids[1]],Face[Ids[2]]}))
            {Notice(6);return false;}
            std::sort(Ids.begin(),Ids.end(),[&](int I,int J){return Board[I].Slot<Board[J].Slot;});
        }
        Reg.ExchangeWay=1+int(Scramble()%3u);
        for(int I=0;I<3;++I)
        {
            Reg.Gave[I]=Face[Reg.Bundle[Player][I]];
            Reg.Received[I]=Face[Reg.Bundle[NextPlayer(Player,4-Reg.ExchangeWay)][I]];
        }
        Reg.Dialog=Transit;Dial=-1;PhaseTo(Phase::Watch,1.48);Signal(9);return true;
    }
    void LeagueFrame()
    {
        if(Reg.Dialog!=Transit||Stage!=Phase::Watch){Frame();return;}
        const double V=Progress(),Raise=Smooth(V/.143)*Smooth((1.-V)/.143);
        const double Angle=Smooth((V-.32)/.36)*(Reg.ExchangeWay==3?90.:-90.*Reg.ExchangeWay);
        const double Centre=Smooth((V-.143)/.177)*Smooth((.857-V)/.177);
        for(int S=0;S<4;++S)for(int I=0;I<3;++I)
        {
            const int Id=Reg.Bundle[S][I],End=NextPlayer(S,Reg.ExchangeWay);
            const int Slot=V<.5?Board[Id].Slot:Board[Reg.Bundle[End][I]].Slot;
            Point P=Rank(0,Slot).P;
            P.Z=Blend(P.Z,8.3,Raise);P.Roll=Blend(-90.,-180.,Centre);
            P.X=Blend(P.X,(I-1)*3.16,Centre);P.Y=Blend(P.Y,31.4,Centre);
            const double A=Angle*PiValue/180.,X=P.X*std::cos(A)-P.Y*std::sin(A);
            P.Y=P.X*std::sin(A)+P.Y*std::cos(A);P.X=X;P.Yaw=Angle;
            At[Id]=Orient(P,S);
        }
        ++Revision;
    }
    void Swapped()
    {
        const Layout Old=Board;
        for(int S=0;S<4;++S)for(int I=0;I<3;++I)
        {
            const int Id=Reg.Bundle[S][I],End=NextPlayer(S,Reg.ExchangeWay);
            Board[Id]=Rank(End,Old[Reg.Bundle[End][I]].Slot);
        }
        Reg.Exchanged=true;Reg.Dialog=Reply;Turn=Dealer;
        CopyFrame();Pack(Resume::Contract);
    }
    void AskMissing()
    {
        Dial=-1;Reg.Dialog=ChooseSuit;Turn=Player;Pending=0;
        PhaseTo(Phase::React);Signal(1);
    }
    void ChooseMissing(int Suit)
    {
        for(int S=0;S<4;++S)Reg.Missing[S]=S==Player?Suit:SuitChoice(S);
        Reg.Dialog=Reply;Turn=Dealer;
        LastDraw=Board[Reg.DealExtra].Seat==Dealer?Reg.DealExtra:AtSlot(Board,0,Dealer,13);
        PromptAct();
    }
    // Build the claim from legal concealed counts and an explicit winning tile.
    // No scores, opponent hands or ura indicators are sent until adjudication.
    int IndicatorFace(int K,bool Under=false)const
    {
        const int Id=DoraId(Route,K,Under);
        return Id<0?-1:Face[Id];
    }
    Riichi::Result JapanResult(int Seat,int F,bool Self)const
    {
        Riichi::Context C{};
        C.Winner=Seat;C.Dealer=Dealer;C.From=Self?-1:From;
        C.RoundWind=27+Reg.HandIndex/4;C.Win=F;C.Honba=Reg.Honba;C.Sticks=Reg.Sticks;
        C.Riichi=Reg.Declared[Seat];C.Ippatsu=Reg.Ippatsu[Seat];
        C.Rinshan=Self&&AfterQuad;C.Chankan=!Self&&Reg.Robbing;
        C.First=!Reg.Called && Reg.Discards[Seat]==0 && Reg.Draws[Seat]==int(Self);
        C.Last=!Remaining()&&!C.Rinshan&&!C.Chankan;C.FourthKanFrom=Reg.FourthSource;
        C.DoraN=Reg.IndicatorsN;
        for(int K=0;K<C.DoraN;++K)
        {
            C.Dora[K]=IndicatorFace(K);
            if(C.Riichi)C.Ura[K]=IndicatorFace(K,true);
        }
        Counts A=InHand(Seat);
        if(!Self)++A[F];
        return Riichi::Score(A,Hands[Seat],C);
    }
    Shu::Result ShuResult(int Seat,int F,bool Self)const
    {
        const int Flags=(Self?Shu::SelfDraw:0)|((Self?AfterQuad:Reg.QuadSpill)?Shu::AfterKong:0)|
            (Reg.Robbing?Shu::RobKong:0)|(!Remaining()?Shu::LastTile:0);
        return Self?Shu::Score(InHand(Seat),Hands[Seat],Reg.Missing[Seat],Flags):
            Shu::Win(InHand(Seat),Hands[Seat],Reg.Missing[Seat],F,Flags);
    }
    bool SelfResult()const
    {
        if(!Playing()||FromClaim||LastDraw<0||!((1<<Turn)&Reg.Active) ||
            (ShuGame()&&Reg.Missing[Turn]<0))return false;
        return Japanese()?JapanResult(Turn,Face[LastDraw],true).Valid:
                          ShuResult(Turn,Face[LastDraw],true).Valid;
    }
    List LegalWaits(int Seat,const Counts& A)const
    {
        List Out;
        const auto Shape=Japanese()?Riichi::Waits(A,Hands[Seat]):std::uint64_t(Shu::Ready(A,Hands[Seat],Reg.Missing[Seat]).Mask);
        for(int F=0;F<Faces;++F)if(Shape&Bit(F))Out.push_back(F);
        return Out;
    }
    bool Furiten(int Seat)const
    {
        if(!Japanese())return false;
        if(Reg.PassedRon[Seat])return true;
        Counts A=InHand(Seat);
        if(Turn==Seat && LastDraw>=0 && Board[LastDraw].Seat==Seat && Board[LastDraw].Kind==0)
            --A[Face[LastDraw]];
        return bool(Riichi::Waits(A,Hands[Seat])&Reg.History[Seat]);
    }
    bool MayDeclare(int Seat)const
    {
        return Japanese() && LastDraw>=0 && !FromClaim && !Reg.Declared[Seat] &&
            // WRC 2025 06-29 clarification 1 permits last-tile riichi.
            Riichi::Closed(Hands[Seat]);
    }
    int RiichiChoices()const
    {
        if(!Japanese() || Stage!=Phase::Choose || Turn!=Player || !MayDeclare(Player))return 0;
        const auto V=Hand();
        int Slots=0;
        std::uint64_t Yes=0,Tried=0;
        Counts A=Count(V);
        for(int K=0;K<int(V.size());++K)
        {
            const int F=Face[V[K]];
            if(!(Tried&Bit(F)))
            {
                Tried|=Bit(F);--A[F];
                if(Riichi::Tenpai(A,Hands[Player]))Yes|=Bit(F);
                ++A[F];
            }
            if(Yes&Bit(F))Slots|=1<<K;
        }
        return Slots;
    }
    bool LegalPitch(int Seat,int Id)const
    {
        if(Id<0||Id>=Total||Board[Id].Kind!=0||Board[Id].Seat!=Seat)return false;
        const int F=Face[Id];
        if(ShuGame())return Shu::CanDiscard(InHand(Seat),Reg.Missing[Seat],F);
        if(!Japanese())return true;
        if(Reg.Declared[Seat])return Id==LastDraw;
        if(FromClaim&&(F==Reg.VoidA||F==Reg.VoidB))return false;
        if(Reg.Armed&&Seat==Player)
        {
            auto A=InHand(Seat);--A[F];return MayDeclare(Seat)&&Riichi::Tenpai(A,Hands[Seat]);
        }
        return true;
    }
    int AllowedPitches()const
    {
        if(Stage!=Phase::Choose||Turn!=Player)return 0;
        int Mask=0;
        for(int Id:Hand())if(LegalPitch(Player,Id))Mask|=1<<Board[Id].Slot;
        return Mask;
    }
    void BeforeDraw(bool Tail)
    {
        ++Reg.Draws[Turn];Reg.Passed[Turn]=-1;Reg.VoidA=Reg.VoidB=-1;
        Reg.QuadSpill=false;Reg.Armed=false;
        if(!Tail)Reg.LastKong=-1;
        if(!Reg.Declared[Turn])Reg.PassedRon[Turn]=false;
    }
    void AfterDraw()
    {
        Reg.Dialog=Reply;
        // Drawing a replacement is a fresh turn for temporary furiten. A
        // declared hand cannot be rearranged to swap the drawn tile's ID.
        if(!Reg.Declared[Turn])Reg.PassedRon[Turn]=false;
    }
    bool LeagueDiscard(int Id)
    {
        if(!LegalPitch(Turn,Id))return false;
        const int F=Face[Id];
        if(Japanese())
        {
            if(Reg.Armed)
            {
                Counts A=InHand(Turn);--A[F];
                if(!MayDeclare(Turn)||!Riichi::Tenpai(A,Hands[Turn]))return false;
                // Pay only once the declaration discard survives ron.
                Reg.DeclareSeat=Turn;Reg.DepositId[Turn]=Id;
            }
            else
            {
                Reg.Ippatsu[Turn]=false;
                // A called-away declaration is replaced by the next sideways discard.
                const int Prior=Reg.DepositId[Turn];
                if(Reg.Declared[Turn]&&Prior>=0&&Board[Prior].Kind!=1)Reg.DepositId[Turn]=Id;
            }
        }
        else
        {
            // Compare capped fan, never the self-draw payment. A nonwinning pong resets the pass.
            const auto Held=ShuResult(Turn,F,true);
            if(Held.Valid)Reg.Passed[Turn]=std::max(Reg.Passed[Turn],Held.Fan);
            else if(FromClaim)Reg.Passed[Turn]=-1;
            for(int I:Ordered(Board,0,Turn))if(I!=Id&&AddedTo(Turn,Face[I])>=0)
                Reg.Late[Turn]|=Bit(Face[I]);
        }
        ++Reg.Discards[Turn];Reg.History[Turn]|=Bit(F);
        Reg.Armed=false;Reg.QuadSpill=AfterQuad;Reg.VoidA=Reg.VoidB=-1;
        return true;
    }
    void Deposit(bool Survived)
    {
        const int S=Reg.DeclareSeat;
        if(S<0)return;
        Reg.DeclareSeat=-1;
        if(!Survived){Reg.DepositId[S]=-1;return;}
        Reg.Score[S]-=1000;++Reg.Sticks;
        Reg.Declared[S]=!Reg.Called&&Reg.Discards[S]==1?2:1;Reg.Ippatsu[S]=true;
    }
    List LeagueKongs()const
    {
        List Out;
        if(!Playing()||FromClaim||LastDraw<0||Remaining()<=0||Reg.Dialog!=Reply)return Out;
        const Counts A=InHand(Turn);
        if(Japanese()&&Reg.KongN>=4)return Out;
        if(Japanese()&&Reg.Declared[Turn])
        {
            if(Riichi::CanAnkan(A,Hands[Turn],Face[LastDraw]))Out.push_back(Face[LastDraw]);
            return Out;
        }
        for(int F=0;F<Faces;++F)
        {
            const int Type=A[F]==4&&Sets(Turn)<4?Dark:A[F]==1&&AddedTo(Turn,F)>=0?Added:0;
            if(Type && (!ShuGame()||Shu::CanMeld(A,Hands[Turn],Reg.Missing[Turn],F,Type)))Out.push_back(F);
        }
        return Out;
    }
    bool PostCallDiscard(Counts A,int F,int Option)const
    {
        const int B=BeginAt(F,Option);
        for(int I=0;I<3;++I)if(B+I!=F)--A[B+I];
        const int Swap=F==B?F+3:F==B+2?F-3:-1;
        for(int J=0;J<Faces;++J)
            if(A[J]&&J!=F&&!(J==Swap&&J/9==F/9))return true;
        return false;
    }
    int LeagueOptions(int Seat)const
    {
        if(Seat==From||!(Reg.Active&(1<<Seat))||River<0||(!Reg.Robbing&&Board[River].Kind!=1))return 0;
        const Counts A=InHand(Seat);
        const int F=Face[River];int Mask=0;
        if(ShuGame())
        {
            if(Shu::MayWin(ShuResult(Seat,F,false),Reg.Passed[Seat]))Mask|=Ron;
            if(Reg.Robbing)return Mask;
            if(Shu::CanMeld(A,Hands[Seat],Reg.Missing[Seat],F,Three))Mask|=Triplet;
            if(Remaining()&&Shu::CanMeld(A,Hands[Seat],Reg.Missing[Seat],F,Four))Mask|=Quad;
            return Mask;
        }
        const std::uint64_t Shape=Riichi::Waits(A,Hands[Seat]);
        if((Shape&Bit(F)) && !(Shape&Reg.History[Seat]) && !Reg.PassedRon[Seat]
            && JapanResult(Seat,F,false).Valid)Mask|=Ron;
        if(Reg.Robbing||Reg.Declared[Seat]||!Remaining()||Sets(Seat)>=4)return Mask;
        if(A[F]>=2)
        {
            if(int(Ordered(Board,0,Seat).size())>A[F])Mask|=Triplet;
            if(A[F]>=3&&Reg.KongN<4)Mask|=Quad;
        }
        if(Seat==NextPlayer(From)&&F<27)for(int I=0;I<3;++I)
        {
            if(F%9<I||F%9>I+6)continue;
            const int L=F-I;
            if(A[L+(I+1)%3]&&A[L+(I+2)%3]&&PostCallDiscard(A,F,Low<<I))Mask|=Low<<I;
        }
        return Mask;
    }
    void OfferReply()
    {
        Reg.Dialog=Reply;Pending=Options(Player);Dial=-1;
        if(Pending)
        {
            Turn=Player;PhaseTo(Phase::React);Wants.clear();Advice=-1;
            if(Reg.Active&(1<<Player))Wants=LegalWaits(Player,InHand(Player));
            Signal(1);
        }
        else ResolveCalls(0);
    }
    bool BeforeCall(int Seat,int Action,int SelfFace)
    {
        const int F=SelfFace>=0?SelfFace:Face[River];
        const int Type=SelfFace>=0?(AddedTo(Seat,F)>=0?Added:Dark):
                         Action==Triplet?Three:Action==Quad?Four:Sequence;
        if(Type==Added && !Reg.ApproveAdd)
        {
            // The fourth tile stays in hand during chankan. No change in
            // the triplet, money, indicator count or tail draw until accepted.
            int Id=-1;
            for(int Q:Ordered(Board,0,Seat))if(Face[Q]==F)Id=Q;
            if(Id<0){Notice(7);return false;}
            From=Reg.Robber=Seat;River=Reg.RobId=Id;Reg.RobFace=F;Reg.Robbing=true;
            // A robbed second kong cancels only the proposed add, not the previous kong.
            Reg.QuadSpill=ShuGame()&&AfterQuad;LastKind=Added;LastSide=Seat;LastFace=F;
            Selected=Advice=Choice=-1;Reg.Armed=false;Wants.clear();
            OfferReply();return false;
        }
        Reg.ApproveAdd=false;Reg.Armed=false;Reg.Robbing=false;Reg.Called=true;
        Reg.VoidA=Reg.VoidB=-1;
        if(!Reg.Declared[Seat])Reg.PassedRon[Seat]=false;
        for(auto& Open:Reg.Ippatsu)Open=false;
        Reg.LastKong=-1;
        if(Type==Sequence||Type==Three)
        {
            Reg.VoidA=F;
            if(Type==Sequence)
            {
                const int B=BeginAt(F,Action),Swap=F==B?F+3:F==B+2?F-3:-1;
                if(Swap>=0&&Swap/9==F/9)Reg.VoidB=Swap;
            }
            return true;
        }
        ++Reg.KongN;
        if(Reg.KongN==4)Reg.FourthSource=Type==Four?From:-1;
        if(ShuGame())
        {
            // Another kong may have drawn a replacement without an intervening discard.
            const bool Fresh=Type!=Added||(LastDraw>=0&&LastDraw==Reg.RobId&&!(Reg.Late[Seat]&Bit(F)));
            const auto Due=Shu::Kong(Type,Seat,From,Reg.Active,Fresh);
            Reg.LastKong=int(Reg.Levies.size());Reg.Levies.push_back({Due,Seat,false});Post(Due);
        }
        return true;
    }
    void BeforeExtra()
    {
        if(Japanese())
        {
            Reg.IndicatorsN=Reg.KongN+1;
            if(!Indicators.Reveal(*this,Route,Reg.IndicatorsN))Notice(7);
        }
    }
    void ResolveCalls(int Human)
    {
        Dial=-1;Pending=0;Selected=Choice=Advice=-1;Wants.clear();
        const int F=Face[River];
        int Best=0,Action=0,Caller=-1,Winners=0;
        for(int I=1;I<4;++I)
        {
            const int S=NextPlayer(From,I);
            if(!(Reg.Active&(1<<S)))continue;
            const int Mask=Options(S);
            int Act=S==Player?(Mask&Human):Response(S,Mask);
            if(Act==Ron)
            {
                Winners|=1<<S;
                if(Japanese())break;
                continue;
            }
            if(Japanese())
            {
                // Even passing a complete form without yaku creates furiten.
                // A draw or call clears this only before riichi.
                if(Riichi::Waits(InHand(S),Hands[S])&Bit(F))Reg.PassedRon[S]=true;
            }
            else if(Mask&Ron)
                Reg.Passed[S]=std::max(Reg.Passed[S],ShuResult(S,F,false).Fan);
            const int Priority=(Act==Triplet||Act==Quad)?2:Act?1:0;
            if(Priority>Best){Best=Priority;Caller=S;Action=Act;}
        }
        Deposit(!Winners);
        if(Winners)
        {
            SettleClaims(Winners,F);
            return;
        }
        if(Reg.Robbing)
        {
            Turn=Reg.Robber;Reg.ApproveAdd=true;
            Reveal(Turn,Quad,Reg.RobFace);return;
        }
        if(Caller<0){Turn=Follow(From);PromptDraw();return;}
        Reveal(Caller,Action);
    }
    void LeagueDecide()
    {
        if(Reg.Dialog==Transit){Swapped();return;}
        if(Reg.Dialog==Blood){ResumeBlood();return;}
        if(LastDraw<0&&!FromClaim){OfferReply();return;}
        if(SelfResult()){SettleSelf(Turn,Face[LastDraw]);return;}
        const auto Q=LeagueKongs();
        if(!Q.empty()){Reveal(Turn,Quad,Q[0]);return;}
        const auto V=Ordered(Board,0,Turn);
        int Pitch=BetterDrop(Turn,V);
        if(Pitch<0||Pitch>=int(V.size())){Notice(7);PhaseTo(Phase::Empty);return;}
        if(MayDeclare(Turn))
        {
            Counts A=Count(V);--A[Face[V[Pitch]]];
            if(Riichi::Tenpai(A,Hands[Turn])&&!(Riichi::Waits(A,Hands[Turn])&(Reg.History[Turn]|Bit(Face[V[Pitch]]))))
                Reg.Armed=true;
        }
        Drop(Pitch);
    }
    void AddWinner(int S,int Payer,int F)
    {
        if(!Reg.WonN){Winner=S;Reg.FirstPayer=Payer;}
        Reg.WonOrder[Reg.WonN++]=S;
        Reg.WinningFace[S]=F;Reg.PayFrom[S]=Payer;
        Reg.Won|=1<<S;Reg.Shown|=1<<S;
    }
    void PayJapan(int S,int F,bool Self)
    {
        Reg.Paid=JapanResult(S,F,Self);
        for(int I=0;I<4;++I)Reg.Score[I]+=Reg.Paid.Delta[I];
        Reg.Sticks=0;
    }
    void SettleSelf(int S,int F)
    {
        WonBy=AfterQuad?3:1;WonFace=F;Reg.LastWon=1<<S;
        if(Japanese())PayJapan(S,F,true);
        else
        {
            auto& Win=Reg.ShuWins[S];Win=ShuResult(S,F,true);
            Post(Shu::Payout(S,S,Reg.Active,Win));
        }
        AddWinner(S,S,F);From=S;CompleteWin();
    }
    void SettleClaims(int Mask,int F)
    {
        WonBy=Reg.Robbing?4:2;WonFace=F;Reg.LastWon=Mask;
        const bool FirstMulti=!Reg.WonN&&Pop(Mask)>1;
        for(int I=1;I<4;++I)
        {
            const int Seat=NextPlayer(From,I);
            if(!(Mask&(1<<Seat)))continue;
            if(Japanese())PayJapan(Seat,F,false);
            else
            {
                auto& Win=Reg.ShuWins[Seat];Win=ShuResult(Seat,F,false);
                Post(Shu::Payout(Seat,From,Reg.Active,Win));
            }
            AddWinner(Seat,From,F);
        }
        Reg.Active&=~Mask;
        if(FirstMulti)Reg.Elected=From;
        if(ShuGame()&&Reg.QuadSpill&&Reg.LastKong>=0)
        {
            auto& L=Reg.Levies[Reg.LastKong];
            const auto Pass=Shu::Transfer(L.Cash,Mask);
            Post(Pass);L.Sent=true;
            for(int I=0;I<4;++I)Reg.Transferred[I]+=Pass[I];
        }
        if(Reg.Robbing)
        {
            // A shared winning tile is unique. Display it by the supplier,
            // never inject duplicate copies into multiple winning hands.
            Packet Q;
            Q.Steps.push_back({River,Board[River],RiverSeat(From,int(Ordered(Board,1,From).size()))});
            Flights={Q};StartFlight(Phase::Join,.387);return;
        }
        CompleteWin();
    }
    void CompleteWin()
    {
        Reg.Active&=~Reg.LastWon;Reg.Robbing=Reg.QuadSpill=Reg.Armed=false;
        Dial=Selected=Choice=Advice=LastDraw=-1;Pending=0;Wants.clear();
        Reg.Dialog=Reply;Signal(5);++Revision;
        if(Japanese())
        {
            Reg.NextDealer=Winner==Dealer?Dealer:NextPlayer(Dealer);
            Reg.Done=Reg.HandIndex==7&&Winner!=Dealer;Turn=Winner;
            PhaseTo(Phase::Win);return;
        }
        if(Pop(Reg.Active)<=1)
        {
            Reg.NextDealer=Reg.Elected<0?Winner:Reg.Elected;Turn=Winner;
            PhaseTo(Phase::Win);return;
        }
        if(!Remaining()){EndWall();return;}
        Reg.Dialog=Blood;Turn=Player;
        // Preserve the short reveal without forcing an eliminated visitor to
        // click through every subsequent hand. Pause for their own first win.
        if(Reg.LastWon&(1<<Player))PhaseTo(Phase::React);
        else PhaseTo(Phase::Watch,1.72);
    }
    void ResumeBlood()
    {
        const int Last=Reg.WonN?Reg.WonOrder[Reg.WonN-1]:From;
        Reg.Dialog=Reply;Turn=Follow(Last);Reg.LastWon=0;Reg.LastKong=-1;
        Reg.QuadSpill=AfterQuad=FromClaim=false;PromptDraw();
    }
    void EndWall()
    {
        Pending=0;Selected=Choice=Advice=LastDraw=Dial=-1;Wants.clear();
        Reg.Dialog=Reply;Reg.Tenpai=0;
        if(Japanese())
        {
            for(int S=0;S<4;++S)if(Riichi::Tenpai(InHand(S),Hands[S]))Reg.Tenpai|=1<<S;
            if((Reg.Tenpai&(1<<Player))&&!Reg.Declared[Player])
            {
                // Declarations run dealer first. Keep later seats concealed until the visitor answers.
                for(int S=Dealer;S!=Player;S=NextPlayer(S))Reg.Shown|=Reg.Tenpai&(1<<S);
                Reg.Dialog=TenpaiOffer;Turn=Player;PhaseTo(Phase::React);Signal(1);return;
            }
            DrawnJapan(true);return;
        }
        for(int S=0;S<4;++S)if(Reg.Active&(1<<S))
        {
            auto& R=Reg.Audit[S];R=Shu::Ready(InHand(S),Hands[S],Reg.Missing[S]);
            if(R.Pig)Reg.Unclean|=1<<S;
            if(R.Mask)Reg.Tenpai|=1<<S;
        }
        Reg.FinalTax=Shu::Audit(Reg.Audit,Reg.Active);
        Post(Reg.FinalTax);
        for(const auto& L:Reg.Levies)if(!L.Sent&&(Reg.Active&(1<<L.Seat))&&Shu::NeedsRefund(Reg.Audit[L.Seat]))
        {
            const auto Back=Shu::Refund(L.Cash);Post(Back);
            for(int I=0;I<4;++I)Reg.Returned[I]+=Back[I];
        }
        Reg.NextDealer=Reg.Elected>=0?Reg.Elected:Winner>=0?Winner:Dealer;
        Reg.Shown=15;PhaseTo(Phase::Empty);Signal(6);++Revision;
    }
    void DrawnJapan(bool Open)
    {
        if(!Open)Reg.Tenpai&=~(1<<Player);
        int N=Pop(Reg.Tenpai);
        if(N>0&&N<4)
            for(int S=0;S<4;++S)Reg.Score[S]+=(Reg.Tenpai&(1<<S))?3000/N:-3000/(4-N);
        const bool Stay=bool(Reg.Tenpai&(1<<Dealer));
        Reg.NextDealer=Stay?Dealer:NextPlayer(Dealer);
        Reg.Done=Reg.HandIndex==7&&!Stay;
        Reg.Dialog=Reply;Reg.Shown=Reg.Tenpai;PhaseTo(Phase::Empty);Signal(6);++Revision;
    }
    List Prompts()const
    {
        if(Reg.Dialog==PickSwap)return Reg.Bundle[Player].size()==3?List{24,25}:List{25};
        if(Reg.Dialog==ChooseSuit)return {21,22,23};
        if(Reg.Dialog==TenpaiOffer)return {27,28};
        return {26};
    }
    bool LeaguePanel(int Op,int Side)
    {
        if(!Ready||Restart>=0||Indicators.Busy())return false;
        Notice(0);Arm=0.;
        if(!Fed()){Notice(Line?2:1);return false;}
        if(Block){Notice(Block==1?4:5);return false;}
        if(Op==29&&Playing()&&Reg.Family&&!Terminal())
        {Reg.Tempo=Reg.Tempo==1?2:Reg.Tempo==2?4:1;++Revision;return true;}
        if(!Stable()){Notice(3);return false;}
        if(Terminal()||Stage==Phase::Display)
        {
            if(Op==17||Op==18||(Op==19&&Reg.Family&&Terminal())||
               (Reg.Family&&(Op==0||Op==16)))
                return QueueRestart(Op,Side);
        }
        if(!Reg.Family||!Playing()){Notice(6);return false;}
        Dial=-1;
        if(Stage==Phase::React)
        {
            if(Reg.Dialog==PickSwap)
            {
                if(Op==25){Reg.Bundle[Player]=BestThree(Player);Signal(3);++Revision;return true;}
                if(Op==24)return Exchange();
            }
            if(Reg.Dialog==ChooseSuit&&Op>=21&&Op<=23){ChooseMissing(Op-21);return true;}
            if(Reg.Dialog==Blood&&Op==26){ResumeBlood();return true;}
            if(Reg.Dialog==TenpaiOffer&&(Op==27||Op==28)){DrawnJapan(Op==27);return true;}
        }
        if(Op==20&&Stage==Phase::Choose&&Turn==Player&&RiichiChoices())
        {
            Reg.Armed=!Reg.Armed;
            if(Selected>=0)
            {
                int Id=AtSlot(Board,0,Player,Selected);
                if(Id>=0)Board[Id]=Rank(Player,Selected);
                Selected=Choice=-1;CopyFrame();
            }
            RecommendOwn();Signal(1);return true;
        }
        Notice(6);return false;
    }
    Cell RiverTarget(int Seat,int Slot,int Id)const
    {
        Cell C=RiverSeat(Seat,Slot);
        if(Japanese() && Slot<24)
        {
            const int Placed=Reg.DepositId[Seat];
            const bool Sideways=Placed==Id;
            const bool After=Placed>=0&&Board[Placed].Kind==1&&Board[Placed].Slot/6==Slot/6;
            // Reserve an extra 11.6 mm for the sideways tile. No other
            // discard needs to move as this one is placed on the felt.
            const double X=(Slot%6-2.5)*3.18+(Sideways?0.:After?.58:-.58);
            C.P=Orient({X,13.2+(Slot/6)*4.43,1.08,Sideways?90.:0.,0.},Seat);
        }
        return C;
    }
    Point LeaguePose(int Id)const
    {
        if(Reg.Dialog==PickSwap&&Board[Id].Seat==Player&&MovingSwap(Id))
            return Rank(Player,Board[Id].Slot,true).P;
        return Indicators.Pose(*this,Id);
    }
    void Unveil(double Dt)
    {
        if(!Reg.Shown || Restoring || !Fed() || Block || Stage==Phase::Gather || Stage==Phase::Align || Motor())return;
        for(int S=0;S<4;++S)if((Reg.Shown&(1<<S))&&Reg.Tilt[S]<1.)
        {
            Reg.Tilt[S]=std::min(1.,Reg.Tilt[S]+Dt/.487);
            const double T=Smooth(Reg.Tilt[S]);
            for(int Id:Ordered(Board,0,S))
            {
                const double A=(1.-T)*PiValue*.5;
                auto P=Rank(0,Board[Id].Slot).P;
                P.Z=2.06*std::sin(A)+1.08*std::cos(A);P.Roll=-90.*(1.-T);
                Board[Id].P=At[Id]=Orient(P,S);
            }
            ++Revision;
        }
    }
