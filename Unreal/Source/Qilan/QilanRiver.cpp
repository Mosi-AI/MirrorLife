#include "QilanRiver.h"
#include "QilanRiverPick.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"

namespace QRiverPlace
{
    const FVector Table(2100.,2159.,-625.6);
    FVector Knot(int32 Square)
    {
        return Table+FVector((QCavalry::File(Square)-4)*Spacing,(QCavalry::Rank(Square)-4.5)*Spacing,0.);
    }
    double Slope(double A)
    {
        const double Y=FMath::Clamp(A,0.,1.);
        return Y*Y*(3.-2.*Y);
    }
    double Cylinder(const FVector& P,const FVector& D,const FVector& Foot,double Radius,double Height)
    {
        // Axial caps and curved side use the same dimensions as the turned wood.
        const FVector O=P-Foot;
        const double A=D.X*D.X+D.Y*D.Y;
        const double B=O.X*D.X+O.Y*D.Y;
        const double C=O.X*O.X+O.Y*O.Y-Radius*Radius;
        const double Delta=B*B-A*C;
        if(Delta<0.)return 1.e6;
        double Lo=0.,Hi=260.;
        if(A>1.e-10)
        {
            Lo=FMath::Max(0.,(-B-FMath::Sqrt(Delta))/A);Hi=(-B+FMath::Sqrt(Delta))/A;
        }
        else if(C>0.)return 1.e6;
        if(FMath::Abs(D.Z)>1.e-8)
        {
            const double Z1=-O.Z/D.Z,Z2=(Height-O.Z)/D.Z;
            Lo=FMath::Max(Lo,FMath::Min(Z1,Z2));
            Hi=FMath::Min(Hi,FMath::Max(Z1,Z2));
        }
        else if(O.Z<0.||O.Z>Height)return 1.e6;
        return Lo<=Hi?Lo:1.e6;
    }
}

bool FQilanRiver::Attach(const FString& Tag,UStaticMeshComponent* Component)
{
    if(!Component)return false;
    if(Tag==TEXT("Option")||Tag==TEXT("Threat"))
    {
        const int32 K=Tag==TEXT("Threat")?1:0;
        if(Marker[K].IsValid())return false;
        Marker[K]=Cast<UInstancedStaticMeshComponent>(Component);
        if(!Marker[K].IsValid() || Marker[K]->GetInstanceCount()!=19)return false;
        Marker[K]->SetVisibility(false);Marker[K]->SetCastShadow(false);
        return true;
    }
    for(int32 I=0;I<35;++I)
    {
        const FString Name=I<32?FString::Printf(TEXT("M%02d"),I):FString::Printf(TEXT("B%d"),I-32);
        if(Tag!=Name)continue;
        auto& C=Part[I];if(C.Model.IsValid())return false;
        C.Model=Component;C.Home=Component->GetComponentTransform();
        C.Display=C.End=C.Start=C.Home.GetLocation();return true;
    }
    return false;
}

bool FQilanRiver::Setup()
{
    if(!Marker[0].IsValid() || !Marker[1].IsValid() || !Owner.Hands)return false;
    for(int32 I=0;I<35;++I)
    {
        auto& C=Part[I];
        if(!C.Model.IsValid())return false;
        const bool Man=I<32;
        if(Man && !C.Display.Equals(Place(I),.013))return false;
        // A bevelled 24-sided hull. The top, felt bottom and rounded flank
        // all stop carried bodies while the piece is being lifted or captured.
        const double R=Man?2.539:2.254,Z=Man?.984:.361;
        TArray<TArray<FVector>> Cells;
        auto& Cell=Cells.AddDefaulted_GetRef();
        for(int32 K=0;K<24;++K)
        {
            const double Phi=K*6.283185307179586/24.;
            for(int32 J=0;J<4;++J)
            {
                const double Rad=R*((J==0||J==3)?.891:1.);
                const double Height=Z*(J==0?-1.:J==1?-.69:J==2?.68:1.);
                Cell.Add(FVector(Rad*FMath::Cos(Phi),Rad*FMath::Sin(Phi),Height));
            }
        }
        C.Body=Owner.Hands->Box(FVector(R,R,Z),FTransform(FVector(0.,0.,Z))*C.Home,true,false,&Cells);
        if(!C.Body.IsValid())return false;
    }
    Ready=true;Reset();return true;
}
bool FQilanRiver::NearBoard()const
{
    const FVector Delta=Owner.GetActorLocation()-QRiverPlace::Table;
    return Ready && Delta.Z>3. && Delta.Z<176. && Delta.SizeSquared2D()<FMath::Square(156.) &&
           FVector::DotProduct(Owner.GetActorForwardVector(),(-Delta).GetSafeNormal())>.155;
}
bool FQilanRiver::NearStudies()const
{
    const FVector Eye=Owner.GetActorLocation();
    return Ready && Eye.Y>1822. && Eye.Y<2052. && FMath::Abs(Eye.X-2100.)<198. &&
        Eye.Z>-648. && Eye.Z<-443. && Owner.GetActorForwardVector().Y<-.321;
}
bool FQilanRiver::CanPlay()const
{
    const auto& H=*Owner.Hands;
    return H.Mode && !H.TestingDrops && H.Holding<0 && !H.FetchNext && !H.Lower.Run && (NearBoard()||NearStudies());
}
FVector FQilanRiver::Place(int32 I)const
{
    const int32 Where=Game.B.Loc[I];
    if(QCavalry::In(Where))return QRiverPlace::Knot(Where);
    const int32 Bin=FMath::Max(0,Game.Bin[I]);
    return QRiverPlace::Table+FVector((I<16?42.1:-42.1)+(Bin%2?3.2:-3.2),(Bin/2-3.5)*5.8,-2.22);
}
void FQilanRiver::Move(int32 I,const FVector& X)
{
    auto& C=Part[I];
    if(C.Display.Equals(X,.0001))return;
    FTransform T=C.Home;T.SetLocation(X);
    C.Model->SetWorldTransform(T,false,nullptr,ETeleportType::TeleportPhysics);
    C.Body->SetWorldTransform(FTransform(FVector(0.,0.,I<32?.984:.361))*T,false,nullptr,ETeleportType::TeleportPhysics);
    C.Display=X;
}
void FQilanRiver::Begin(bool Returning)
{
    Aim=-1;Advice=-1;Delay=0.;Duration=Age=0.;Changed=-1;
    ResetPath.Duration=0.;
    for(int32 I=0;I<32;++I)
    {
        auto& C=Part[I];
        C.Start=C.Display;C.End=Place(I);
        if(Returning)
        {
            auto& Route=ResetPath.Paths[I];
            const FVector A=C.Start-QRiverPlace::Table,B=C.End-QRiverPlace::Table;
            Route.Start={A.X,A.Y,A.Z};Route.End={B.X,B.Y,B.Z};
            C.Span=0.;continue;
        }
        if(C.Start.Equals(C.End,.002)){C.Span=0.;continue;}
        const bool Tray=Game.Bin[I]>=0;
        // Clear a captured piece vertically before its attacker arrives. Use
        // different lift heights for the felt-lined tray and a normal move.
        C.Rise=Tray?8.34:4.52;
        C.Span=Tray?.486:.346;
        C.Lead=Tray?0.:Game.Last==QCavalry::Captured?.182:0.;
        Duration=FMath::Max(Duration,C.Lead+C.Span);
    }
    if(Returning)Duration=ResetPath.Build();
    if(Game.Cpu())Delay=.552;
    Owner.NextSignal=0.f;Illuminate();
}
void FQilanRiver::Reset()
{
    SavedGame.Reset();Candidate=0;Game.Occupy(QCavalry::Red);Game.New(1);Advice=Aim=Pressing=Changed=-1;Duration=Age=Delay=Armed=Pulse=0.;
    Show=true;Hints=Watching=false;
    if(!Ready)return;
    for(int32 I=0;I<35;++I)
    {
        auto& C=Part[I];C.Span=0.;C.Start=C.End=C.Home.GetLocation();Move(I,C.End);
    }
    Illuminate();
}
void FQilanRiver::Illuminate()
{
    const bool Enable=Watching && NearBoard() && Duration<=0. && !Game.Cpu() && !Game.Result && QCavalry::Valid(Game.Selected) && (Show||Advice>=0);
    for(int32 K=0;K<2;++K)Marker[K]->SetVisibility(Enable);
    Changed=Game.Revision;Hints=Enable;
    if(!Enable)return;
    QCavalry::List L;Game.B.Moves(L,Game.Selected);
    int32 Used[2]={0,0};
    for(int32 I=0;I<L.Used;++I)
    {
        const auto& M=L.Items[I];
        if(Advice>=0 && Advice!=M.Dst)continue;
        const int32 K=M.Take>=0;
        const FVector P=QRiverPlace::Knot(M.Dst)+FVector(0.,0.,.057);
        Marker[K]->UpdateInstanceTransform(Used[K]++,FTransform(P),true,false,true);
    }
    for(int32 K=0;K<2;++K)
    {
        // Keep inactive marker meshes inside the apron, not at the origin.
        const int32 Visible=Used[K];
        for(int32 J=Visible;J<19;++J)
            Marker[K]->UpdateInstanceTransform(J,FTransform(QRiverPlace::Table-FVector(0.,0.,5.1)),true,false,true);
        Marker[K]->SetVisibility(Visible>0);Marker[K]->MarkRenderStateDirty();
    }
}
void FQilanRiver::KeyDown(int32 I)
{
    if(Pressing>=0)Move(Pressing,Part[Pressing].Home.GetLocation());
    Pressing=32+I;Pulse=.183;
}
void FQilanRiver::Tick(double Seconds)
{
    if(!Ready)return;
    const double Delta=FMath::Clamp(Seconds,0.,.125);
    // Respond to both a walk-up Y seat and a visit from the gallery. A
    // switch to overhead keeps that side, including while an AI move is due.
    if(Owner.bSeated && Owner.Stations.IsValidIndex(Owner.Station))
    {
        const FString& Name=Owner.Stations[Owner.Station].Name;
        const int32 Bank=Name==TEXT("BlackBank")?QCavalry::Black:
                         Name==TEXT("RedBank")?QCavalry::Red:QCavalry::Nil;
        if(Game.Occupy(Bank))
        {
            Aim=Advice=Changed=-1;Delay=.805;Armed=0.;Candidate=0;
            Owner.NextSignal=0.f;
        }
    }
    const bool Was=Watching;Watching=CanPlay() && NearBoard();
    if(!Watching){if(!NearStudies() || !CanPlay())Armed=0.;Aim=-1;}
    if(Armed>0.)Armed=FMath::Max(0.,Armed-Delta);
    if(Armed<=0.)Candidate=0;
    if(Pressing>=0)
    {
        Pulse=FMath::Max(0.,Pulse-Delta);
        const double D=.177*FMath::Sin(3.14159265358979*Pulse/.183);
        Move(Pressing,Part[Pressing].Home.GetLocation()-FVector(0.,0.,D));
        if(Pulse<=0.)Pressing=-1;
    }
    if(Duration>0.)
    {
        Age+=Delta;
        for(int32 I=0;I<32;++I)
        {
            if(ResetPath.Duration>0.)
            {
                const auto P=ResetPath.At(I,Age);
                Move(I,QRiverPlace::Table+FVector(P.X,P.Y,P.Z));
                continue;
            }
            auto& C=Part[I];if(C.Span<=0.)continue;
            const double T=FMath::Clamp((Age-C.Lead)/C.Span,0.,1.);
            const double L=QRiverPlace::Slope((T-.228)/.544);
            const double Z=QRiverPlace::Slope(T/.238)*QRiverPlace::Slope((1.-T)/.238);
            Move(I,FMath::Lerp(C.Start,C.End,L)+FVector(0.,0.,C.Rise*Z));
            if(T>=1.)C.Span=0.;
        }
        if(Age>=Duration){Duration=0.;Owner.NextSignal=0.f;Changed=-1;}
    }
    else if(Watching && Game.Cpu())
    {
        Delay-=Delta;
        if(Delay<=0.)
        {
            QCavalry::Player Agent;
            auto M=Agent.Choose(Game.B,Game.Mode==2?3:2);
            if(M.Ok() && Game.Commit(M.Id,M.Dst,true))Begin();
            else{Delay=.54;Game.Adjudicate();}
        }
    }
    if(Changed!=Game.Revision || Was!=Watching)Illuminate();
    if(Duration<=0. && (Watching || Was))
    {
        for(int32 I=0;I<32;++I)
        {
            const FVector End=Place(I)+FVector(0.,0.,Watching && I==Game.Selected?.471:0.);
            const double T=FMath::Min(1.,Delta*19.);
            const auto& Current=Part[I].Display;
            Move(I,Was!=Watching||Current.Equals(End,.003)?End:FMath::Lerp(Current,End,T));
        }
    }
}

int32 FQilanRiver::Select(const FVector& Eye,const FVector& Direction,double& Best)
{
    Aim=-1;
    if(!CanPlay())return -1;
    if(NearStudies())
    {
        if(Direction.Y>=-.063)return -1;
        const double T=(1823.2-Eye.Y)/Direction.Y;
        if(T<=0. || T>=Best || T>278.)return -1;
        const FVector Hit=Eye+Direction*T;
        for(int32 I=0;I<3;++I)
        {
            if(FMath::Abs(Hit.X-2100.-(I-1)*92.)>39. || FMath::Abs(Hit.Z+543.)>54.)continue;
            Aim=I;Best=T;return 1260+I;
        }
        return -1;
    }
    double Dist=Best;
    int32 Code=-1;
    for(int32 I=0;I<35;++I)
    {
        if(I<32 && !QCavalry::In(Game.B.Loc[I]))continue;
        const auto& C=Part[I];
        const double Ray=QRiverPlace::Cylinder(Eye,Direction,C.Display,I<32?2.55:2.41,I<32?2.:.78);
        if(Ray<Dist)
        {
            Dist=Ray;Code=I<32?1220+I:1253+I-32;
            Aim=I<32?int32(Game.B.Loc[I]):-1;
        }
    }
    // Resolve a masked legal marker within the board, while retaining the
    // caller's occlusion distance and the separate three console buttons.
    if(Direction.Z<-.01)
    {
        const double T=(QRiverPlace::Table.Z-Eye.Z)/Direction.Z;
        const FVector A=Eye+Direction*T-QRiverPlace::Table;
        constexpr double Unit=QRiverPlace::Spacing;
        if(T>0. && T<Best && FMath::Abs(A.X)<4.496*Unit && FMath::Abs(A.Y)<4.997*Unit)
        {
            const int32 X=FMath::RoundToInt(A.X/Unit+4.),Y=FMath::RoundToInt(A.Y/Unit+4.5);
            if(QCavalry::On(X,Y))
            {
                const int32 Knot=QCavalry::At(X,Y);
                const FVector P=Eye-QRiverPlace::Table;
                if(T<Dist || (Duration<=0. && QRiverPlace::PreferKnot(Game,Code-1220,Knot,P.X,P.Y,P.Z,A.X,A.Y)))
                {
                    Dist=T;Aim=Knot;
                    const int32 Id=Game.B.Grid[Aim];Code=Id>=0?1220+Id:1252;
                }
            }
        }
    }
    if(Code>=0)Best=Dist;
    return Code;
}
FString FQilanRiver::Label(int32 Code)const
{
    if(!Key(Code))return FString();
    if(Code>=1260)return FString::Printf(TEXT("study%d"),Code-1259);
    if(Code<1252)return FString::Printf(TEXT("river%d"),Code-1220);
    if(Code==1252)return FString::Printf(TEXT("knot%d"),Aim);
    return FString::Printf(TEXT("xiang_%d"),Code-1253);
}
FString FQilanRiver::Hint(int32 Code)const
{
    if(Duration>0.)return TEXT("Piece in motion");
    if(Code>=1260)return Candidate==Code-1259?TEXT("Confirm study at board"):TEXT("Choose a composed position");
    if(Code==1253)return TEXT("Take back the last turn");
    if(Code==1254)return TEXT("Change opponent");
    if(Code==1255)return Armed>0.?TEXT("Confirm new game"):TEXT("New game");
    if(Game.Result)return TEXT("Game over");
    if(Game.Cpu())return Game.B.Turn==QCavalry::Black?TEXT("Black to move"):TEXT("Red to move");
    return Game.Selected>=0?TEXT("Choose an intersection"):TEXT("Choose your piece");
}
bool FQilanRiver::Action(const FString& Op)
{
    // The stream can only operate the same board controls as a visitor
    // present at the table. A move always requires a ray on the real board.
    if(!CanPlay())return false;
    if(NearStudies())
    {
        for(int32 I=1;I<=3;++I)
            if(Op==FString::Printf(TEXT("xiang_%d"),I+6))return Press(1259+I);
        return false;
    }
    for(int32 I=0;I<=6;++I)if(Op==FString::Printf(TEXT("xiang_%d"),I))return Press(1253+I);
    return false;
}
bool FQilanRiver::Press(int32 Code)
{
    if(!Key(Code)||!CanPlay()||Duration>0.)return false;
    if(Code>=1260)
    {
        if(!NearStudies())return false;
        const int32 Study=Code-1259;
        if(Armed>0. && Candidate==Study)
        {
            if(!SavedGame)SavedGame=MakeUnique<QCavalry::Match>(Game);
            Game.Occupy(QCavalry::Red);Game.New(Game.Mode,Study);
            Armed=0.;Candidate=0;Begin(true);
        }
        else{Candidate=Study;Armed=5.5;}
        Owner.NextSignal=0.f;return true;
    }
    if(!NearBoard())return false;
    if(Candidate!=0){Candidate=0;Armed=0.;}
    if(Code!=1255)Armed=0.;
    if(Code==1253)
    {
        KeyDown(0);if(Game.Undo())Begin(true);
    }
    else if(Code==1254)
    {
        KeyDown(1);Game.SetMode((Game.Mode+1)%3);Delay=.707;Advice=-1;
    }
    else if(Code==1255)
    {
        KeyDown(2);
        if(Armed>0.)
        {
            Armed=0.;
            if(SavedGame){Game=*SavedGame;SavedGame.Reset();++Game.Revision;}
            else{Game.New(Game.Mode);Game.Last=QCavalry::Restarted;}
            Begin(true);
        }
        else Armed=3.87;
    }
    else if(Code==1256)
    {
        Game.Selected=Advice=-1;Game.Last=QCavalry::Unpick;++Game.Revision;
    }
    else if(Code==1257)
    {
        if(!Game.Cpu()&&!Game.Result)
        {
            QCavalry::Player Adviser;auto M=Game.Lesson();
            if(!M.Ok())M=Adviser.Choose(Game.B,3);
            if(M.Ok()){Game.Selected=M.Id;Advice=M.Dst;Game.Last=QCavalry::Picked;++Game.Revision;}
        }
    }
    else if(Code==1258){Show=!Show;Advice=-1;++Game.Revision;}
    else if(Code==1259){if(Game.Mode>0){Game.SetMode(0);Advice=-1;}}
    else
    {
        const int32 Before=Game.Half;
        if(Code<1252)Aim=Game.B.Loc[Code-1220];
        if(Game.Cpu() || !QCavalry::In(Aim))return false;
        Advice=-1;Game.Tap(Aim);Changed=-1;
        if(Before!=Game.Half)Begin();
    }
    Owner.NextSignal=0.f;return true;
}
FString FQilanRiver::Status()const
{
    if(!NearBoard() && !NearStudies())return TEXT("null");
    FString Loc;
    for(int32 I=0;I<32;++I)
    {
        if(I)Loc+=TEXT(",");
        Loc+=FString::FromInt(Game.B.Loc[I]);
    }
    const auto Prev=Game.Previous();
    return FString::Printf(TEXT("{\"wall\":%d,\"study\":%d,\"pending\":%d,\"m\":%d,\"human\":%d,\"cpu\":%d,\"undo\":%d,\"n\":%d,\"turn\":%d,\"pick\":%d,\"check\":%d,\"result\":%d,\"note\":%d,\"arm\":%d,\"busy\":%d,\"rack\":%d,\"hint\":%d,\"aid\":%d,\"aim\":%d,\"move\":[%d,%d,%d,%d],\"board\":[%s]}"),
        int32(NearStudies()),Game.Study,Candidate,Game.Mode,Game.Human,int32(Game.Cpu()),int32(Game.CanUndo()),Game.Half,Game.B.Turn,Game.Selected,int32(Game.Check),Game.Result,Game.Last,
        int32(Armed>0.),int32(Duration>0.),
        Duration>0. && ResetPath.Duration>0. ? (Age<ResetPath.Split?1:2) : 0,
        Advice,int32(Show),Aim,Prev.Id,Prev.Src,Prev.Dst,Prev.Take,*Loc);
}

