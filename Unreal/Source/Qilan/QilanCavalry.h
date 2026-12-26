#pragma once
// A two-sided Xiangqi position. No rendering or Unreal types here: the same
// legal move generator is exercised by the cabinet, opponent and bench tests.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <limits>

namespace QCavalry
{
    using Cell=int8_t;
    constexpr int Men=32, Files=9, Ranks=10, Count=90, Red=0, Black=1, Nil=-1;
    enum Role { Chariot, Horse, Elephant, Guard, General, Cannon, Soldier };
    constexpr int Type[16]={Chariot,Horse,Elephant,Guard,General,Guard,Elephant,Horse,Chariot,
                             Cannon,Cannon,Soldier,Soldier,Soldier,Soldier,Soldier};
    constexpr int Home[16]={0,1,2,3,4,5,6,7,8,19,25,27,29,31,33,35};
    constexpr int Rank(int Sq){return Sq/Files;}
    constexpr int File(int Sq){return Sq%Files;}
    constexpr int At(int X,int Y){return X+Files*Y;}
    constexpr int Side(int Id){return Id/16;}
    constexpr int Against(int Id){return 1-Side(Id);}
    constexpr int Kind(int Id){return Type[Id%16];}
    constexpr bool Valid(int Id){return Id>=0 && Id<Men;}
    constexpr bool In(int Sq){return Sq>=0 && Sq<Count;}
    constexpr bool On(int X,int Y){return X>=0 && X<Files && Y>=0 && Y<Ranks;}
    constexpr int Start(int Id){const int Sq=Home[Id%16];return Side(Id)?Sq:At(File(Sq),9-Rank(Sq));}
    constexpr int March(int Team,int Y){return Team?Y:9-Y;}
    constexpr bool Palace(int Team,int X,int Y){return X>=3 && X<=5 && March(Team,Y)<=2;}
    constexpr int King(int Team){return Team*16+4;}
    struct Step
    {
        int Id=Nil,Src=Nil,Dst=Nil,Take=Nil;
        bool Ok()const{return Valid(Id) && In(Src) && In(Dst);}
    };
    struct List
    {
        // The two chariots and cannons have at most 17 targets per man,
        // horses 8, generals/advisers/elephants 4, and soldiers 3.
        std::array<Step,128> Items{};
        int Used=0;
    };
    struct Position
    {
        std::array<Cell,Count> Grid{};
        std::array<Cell,Men> Loc{};
        int Turn=Red;
        static constexpr int Forward(int Team){return Team?1:-1;}
        void Empty()
        {
            Grid.fill(Cell(Nil));Loc.fill(Cell(Nil));Turn=Red;
        }
        void Set(int Id,int Sq)
        {
            if(In(Loc[Id]))Grid[Loc[Id]]=Cell(Nil);
            Loc[Id]=Cell(Sq);
            if(In(Sq))Grid[Sq]=Cell(Id);
        }
        void Begin()
        {
            Empty();for(int Id=0;Id<Men;++Id)Set(Id,Start(Id));
        }
        // Check for a direct capture of this general. The sliding scan uses
        // the first blocker for chariots/facing generals and the second for cannons.
        bool Threatened(int Team)const
        {
            const int Sq=Loc[King(Team)];
            if(!In(Sq))return true;
            const int X=File(Sq),Y=Rank(Sq);
            constexpr int Vec[4][2]={{-1,0},{1,0},{0,-1},{0,1}};
            for(const auto& V:Vec)
            {
                bool Screen=false;
                for(int J=1;J<=9;++J)
                {
                    const int A=X+J*V[0],B=Y+J*V[1];
                    if(!On(A,B))break;
                    const int Id=Grid[At(A,B)];
                    if(Id<0)continue;
                    if(Side(Id)!=Team)
                    {
                        const int K=Kind(Id);
                        if(Screen && K==Cannon)return true;
                        if(!Screen)
                        {
                            if(K==Chariot || (K==General && (V[0]==0 || J==1)))return true;
                            if(J==1 && K==Soldier &&
                               (V[1]==Forward(Team) || (V[1]==0 && March(1-Team,B)>=5)))return true;
                        }
                    }
                    if(Screen)break;
                    Screen=true;
                }
            }
            for(int H=0;H<2;++H)
            {
                const int Id=16*(1-Team)+(H?7:1),P=Loc[Id];
                if(!In(P))continue;
                const int A=File(P),B=Rank(P),DX=X-A,DY=Y-B;
                if(std::abs(DX*DY)==2 && std::abs(DX)+std::abs(DY)==3 && Grid[At(A+DX/2,B+DY/2)]<0)return true;
            }
            // Advisors and elephants cannot reach the opponent's palace.
            return false;
        }
        void Push(const Step& M)
        {
            if(Valid(M.Take))Loc[M.Take]=Cell(Nil);
            Grid[M.Src]=Cell(Nil);Grid[M.Dst]=Cell(M.Id);Loc[M.Id]=Cell(M.Dst);Turn=1-Turn;
        }
        void Pop(const Step& M)
        {
            Grid[M.Dst]=Cell(M.Take);Grid[M.Src]=Cell(M.Id);Loc[M.Id]=Cell(M.Src);
            if(Valid(M.Take))Loc[M.Take]=Cell(M.Dst);
            Turn=1-Turn;
        }
        void Moves(List& Out,int Only=Nil)
        {
            Out.Used=0;
            const int Team=Turn;
            const int First=Valid(Only)?Only:16*Team,End=Valid(Only)?Only+1:16*Team+16;
            constexpr int Vec[4][2]={{-1,0},{1,0},{0,-1},{0,1}};
            for(int Id=First;Id<End;++Id)
            {
                const int P=Loc[Id];
                if(!In(P) || Side(Id)!=Team)continue;
                const int X=File(P),Y=Rank(P),K=Kind(Id);
                auto Add=[&](int A,int B)
                {
                    if(!On(A,B))return;
                    const int To=At(A,B),Hit=Grid[To];
                    if(Valid(Hit) && (Side(Hit)==Team || Kind(Hit)==General))return;
                    Step S{Id,P,To,Hit};
                    Push(S);
                    if(!Threatened(Team) && Out.Used<int(Out.Items.size()))Out.Items[Out.Used++]=S;
                    Pop(S);
                };
                if(K==Cannon || K==Chariot)
                {
                    for(const auto& V:Vec)
                    {
                        bool Screen=false;
                        for(int A=X+V[0],B=Y+V[1];On(A,B);A+=V[0],B+=V[1])
                        {
                            if(Grid[At(A,B)]<0){if(!Screen)Add(A,B);continue;}
                            if(K==Chariot || Screen){Add(A,B);break;}
                            Screen=true;
                        }
                    }
                }
                else if(K==Horse)
                {
                    for(const auto& V:Vec)
                    {
                        const int A=X+V[0],B=Y+V[1];
                        if(!On(A,B) || Grid[At(A,B)]>=0)continue;
                        Add(A+V[0]+V[1],B+V[1]+V[0]);Add(A+V[0]-V[1],B+V[1]-V[0]);
                    }
                }
                else if(K==Elephant || K==Guard)
                {
                    for(int I=-1;I<=1;I+=2)for(int J=-1;J<=1;J+=2)
                    {
                        if(K==Guard){if(Palace(Team,X+I,Y+J))Add(X+I,Y+J);}
                        else if(On(X+2*I,Y+2*J) && March(Team,Y+2*J)<5 && Grid[At(X+I,Y+J)]<0)
                            Add(X+2*I,Y+2*J);
                    }
                }
                else if(K==General)
                {
                    for(const auto& V:Vec)
                    {
                        const int A=X+V[0],B=Y+V[1];if(Palace(Team,A,B))Add(A,B);
                    }
                }
                else
                {
                    Add(X,Y+Forward(Team));
                    if(March(Team,Y)>=5){Add(X-1,Y);Add(X+1,Y);}
                }
            }
        }
        Step Find(int Id,int Destination)
        {
            if(!Valid(Id) || !In(Destination))return {};
            List Options;Moves(Options,Id);
            for(int J=0;J<Options.Used;++J)if(Options.Items[J].Dst==Destination)return Options.Items[J];
            return {};
        }
        // Repetition compares role, colour and square, not individual carved
        // pieces of a type. No collisions between distinct board arrangements.
        std::array<Cell,91> Layout()const
        {
            std::array<Cell,91> Out{};
            for(int A=0;A<Count;++A)
            {
                const int Id=Grid[A];if(Valid(Id))Out[A]=Cell(1+Kind(Id)+Side(Id)*7);
            }
            Out[90]=Cell(Turn);return Out;
        }
    };

    struct Player
    {
        int Nodes=0,Limit=26000;
        static constexpr int Mate=50000,Cost[7]={934,421,216,219,12000,460,104};
        static int Worth(int Id){return Valid(Id)?Cost[Kind(Id)]:0;}
        static int Grade(const Position& Board)
        {
            int Value=0;
            for(int I=0;I<Men;++I)
            {
                const int Sq=Board.Loc[I];if(!In(Sq))continue;
                const int Row=March(Side(I),Rank(Sq)),Centre=4-std::abs(4-File(Sq)),RoleId=Kind(I);
                int Bonus=0;
                if(RoleId==Soldier)Bonus=Row>=5?72+7*Centre+3*Row-(Row==9?27:0):8*Row;
                if(RoleId==Chariot)Bonus=2*Centre+4*std::min(Row,6);
                if(RoleId==Cannon)Bonus=3*Centre+2*std::min(Row,3);
                if(RoleId==Horse)Bonus=6*Centre+4*std::min(Row,6);
                Value+=(Worth(I)+Bonus)*(Board.Turn==Side(I)?1:-1);
            }
            return Value;
        }
        static int Priority(const Step& A)
        {
            return Valid(A.Take)?Worth(A.Take)*16-Worth(A.Id):0;
        }
        static void Order(List& L)
        {
            // Stable equal scores keep identical openings reproducible.
            for(int I=1;I<L.Used;++I)
            {
                const Step M=L.Items[I];const int P=Priority(M);
                if(P==0)continue;
                int J=I;
                while(J>0 && Priority(L.Items[J-1])<P){L.Items[J]=L.Items[J-1];--J;}
                L.Items[J]=M;
            }
        }
        int Search(Position& B,int Depth,int Alpha,int Beta,int Ply)
        {
            ++Nodes;
            if(Nodes>=Limit)return Grade(B);
            const bool Check=B.Threatened(B.Turn);
            if(Depth<=0 && !Check)
            {
                const int Value=Grade(B);
                if(Value>=Beta || Depth<=-2)return Value;
                Alpha=std::max(Alpha,Value);
            }
            List L;B.Moves(L);
            if(!L.Used)return -Mate+Ply; // Xiangqi stalemate is a loss.
            if(Depth<=-2)return Grade(B);
            Order(L);
            for(int J=0;J<L.Used && Nodes<Limit;++J)
            {
                const auto& M=L.Items[J];
                if(Depth<=0 && !Check && !Valid(M.Take))continue;
                B.Push(M);const int Val=-Search(B,Depth-1,-Beta,-Alpha,Ply+1);B.Pop(M);
                if(Val>=Beta)return Val;
                Alpha=std::max(Alpha,Val);
            }
            return Alpha;
        }
        Step Choose(Position B,int Level=2,int Budget=26000)
        {
            List L;B.Moves(L);Nodes=0;Limit=Budget;
            if(!L.Used)return {};
            Order(L);
            Step Choice=L.Items[0];
            for(int Depth=1;Depth<=Level && Nodes<Limit;++Depth)
            {
                Step Best=Choice;
                int Alpha=-Mate-1;
                for(int J=0;J<L.Used;++J)
                {
                    auto M=L.Items[J];B.Push(M);
                    const int Value=-Search(B,Depth-1,-Mate-1,-Alpha,1);
                    B.Pop(M);if(Nodes>=Limit)break;
                    if(Value>Alpha){Alpha=Value;Best=M;}
                }
                if(Nodes<Limit)Choice=Best;
                if(Alpha>=Mate-1)break;
            }
            return Choice;
        }
    };

    enum Outcome { Play=0, Mate=1, Shut=2, Repeat=3, Quiet=4 };
    enum Event { Ready=0, Picked, Moved, Captured, Illegal, Opponent, TakeBack, Switch, Restarted, Unpick, Paused };
    // The same three positions are printed on the north-wall study panels.
    // A score is the 0-based square, with -1 for a captured piece in its tray.
    constexpr Cell Studies[3][Men]={
        {43,38,-1,-1,85,-1,-1,-1,-1,35,-1,36,-1,-1,-1,-1,
         -1,-1,-1,-1,3,23,-1,-1,-1,7,-1,-1,29,-1,33,-1},
        {10,12,-1,-1,86,-1,-1,-1,-1,56,-1,-1,-1,-1,-1,-1,
         -1,-1,-1,-1,4,23,-1,-1,-1,-1,-1,-1,38,-1,42,-1},
        {9,31,-1,-1,85,-1,-1,-1,-1,24,-1,-1,-1,-1,-1,-1,
         -1,-1,-1,-1,4,5,-1,-1,-1,26,-1,-1,29,-1,42,-1}
    };
    struct Match
    {
        Position B;
        // Up to 30 captures, with automatic adjudication at 120 quiet plies.
        // 31*120 + 30 fits 3840 even in a maximally long sequence.
        std::array<Step,3840> Log{};
        std::array<std::array<Cell,91>,121> Seen{};
        std::array<int,Men> Bin{};
        int Tray[2]={0,0};
        int Half=0,Selected=Nil,Last=Ready,Mode=1,Result=Play,Streak=0;
        int Revision=0,Study=0,Human=Red;
        bool Check=false;
        Match(){New(1);}
        void Layout()
        {
            Check=false;Tray[0]=Tray[1]=0;Bin.fill(Nil);
            if(!Study)B.Begin();
            else
            {
                B.Empty();
                for(int I=0;I<Men;++I)
                {
                    const int Sq=Studies[Study-1][I];
                    if(In(Sq))B.Set(I,Sq);
                    else Bin[I]=Tray[Side(I)]++;
                }
            }
            Seen[0]=B.Layout();
        }
        void New(int Variant,int StudyId=0)
        {
            Mode=std::clamp(Variant,0,2);Study=std::clamp(StudyId,0,3);
            Half=0;Streak=0;Selected=Nil;Last=Ready;Result=Play;
            Layout();++Revision;
        }
        // The red side always opens, even when the visitor sits on the north bank.
        // Changing seats never edits the position, captures, repetition clock or log.
        bool Occupy(int Seat)
        {
            if((Seat!=Red && Seat!=Black) || Human==Seat)return false;
            Human=Seat;Selected=Nil;Last=Switch;++Revision;return true;
        }
        bool Cpu()const{return Result==Play && Mode>0 && B.Turn!=Human;}
        bool CanUndo()const
        {
            return Selected>=0 || (Half>0 && (!Mode || Half>1 || Human==Red));
        }
        Step Previous()const{return Half>0?Log[Half-1]:Step{};}
        bool SetMode(int Option)
        {
            if(Option<0 || Option>2)return false;
            Mode=Option;Last=Switch;Selected=Nil;++Revision;return true;
        }
        void Adjudicate()
        {
            Check=B.Threatened(B.Turn);Result=Play;
            List Legal;B.Moves(Legal);
            if(Legal.Used==0){Result=Check?Mate:Shut;return;}
            int Same=1;
            for(int I=Streak-2;I>=0;I-=2)if(Seen[I]==Seen[Streak])++Same;
            if(Same>=3)Result=Repeat;
            else if(Streak>=120 || Half>=int(Log.size()))Result=Quiet;
        }
        bool Commit(int Id,int Destination,bool Auto=false)
        {
            if(Result!=Play || Cpu()!=Auto)return false;
            const Step S=B.Find(Id,Destination);
            if(!S.Ok()){Last=Illegal;return false;}
            Log[Half++]=S;
            if(Valid(S.Take))
            {
                Bin[S.Take]=Tray[Side(S.Take)]++;Streak=0;Last=Captured;
            }
            else{++Streak;Last=Moved;}
            B.Push(S);Seen[Streak]=B.Layout();
            Selected=Nil;++Revision;Adjudicate();return true;
        }
        bool Tap(int Destination)
        {
            if(Result!=Play || Cpu() || !In(Destination))return false;
            const int Id=B.Grid[Destination];
            if(Valid(Id) && Side(Id)==B.Turn)
            {
                if(Selected==Id){Selected=Nil;Last=Unpick;}
                else{Selected=Id;Last=Picked;}
                ++Revision;return true;
            }
            if(!Valid(Selected)){Last=Opponent;return false;}
            return Commit(Selected,Destination);
        }
        Step Lesson()
        {
            // Each first move is unique at the shortest solution depth. Require
            // the recorded prefix on longer lines, otherwise use normal search.
            if(Study==1 && !Half)return B.Find(0,39);
            if(Study==2 && !Half)return B.Find(1,23);
            if(Study==3 && !Half)return B.Find(9,6);
            if(Study==3 && Half==2 && Log[0].Id==9 && Log[0].Dst==6 &&
               Log[1].Id==21 && Log[1].Dst==13)return B.Find(1,24);
            return {};
        }
        bool Undo()
        {
            if(!CanUndo())return false;
            if(Half>0)
            {
                // In solitaire return to the user's preceding decision point,
                // including when a move is undone before the reply starts.
                // A single automatic red opening has no prior black decision.
                if(Mode>0 && Human==Black && Half==1)
                {Selected=Nil;Last=Unpick;++Revision;return true;}
                const int Back=Mode>0 && B.Turn==Human && Half>=2?2:1;
                Half-=Back;Streak=0;Layout();
                for(int I=0;I<Half;++I)
                {
                    const Step& M=Log[I];B.Push(M);
                    if(Valid(M.Take)){Bin[M.Take]=Tray[Side(M.Take)]++;Streak=0;}
                    else ++Streak;
                    Seen[Streak]=B.Layout();
                }
                Adjudicate();
            }
            Selected=Nil;Last=TakeBack;++Revision;return true;
        }
    };
}

