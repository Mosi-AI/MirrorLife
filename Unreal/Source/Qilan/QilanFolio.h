#pragma once
#include "QilanQuire.h"
#include <initializer_list>

// Sheet geometry is expressed in the binding frame. X is from sewing line to
// fore-edge, Y follows the spine from head to tail, Z faces the reader.
namespace QQuire
{
struct Frame{int X,Y,R,B;double AnchorX[2],AnchorY[2];};
#include "QilanPlate.inl"
enum Stock:int {Ink,Photo01,Photo02,Photo03,Photo04,Photo05,Photo06,Board,Jacket,BackStrip,Edge,Guard,Ribbon,Binding,StockCount};
struct Vertex
{
    Mark P,N;
    double S,T;
    double Shade;
};
struct CrossSection
{
    Mark P,N;
    double Shade;
};
inline Mark Tangent(double Angle){return {std::cos(Angle),0.,std::sin(Angle)};}
inline Mark Normal(double Angle){return {-std::sin(Angle),0.,std::cos(Angle)};}
inline Mark Along(double Y){return {0.,Y,0.};}
inline Mark Cross(Mark A,Mark B){return {A.Y*B.Z-A.Z*B.Y,A.Z*B.X-A.X*B.Z,A.X*B.Y-A.Y*B.X};}
inline double Sinc(double X){return std::abs(X)<1.e-6?1.-X*X/6.:std::sin(X)/X;}
struct Grid
{
    int Count=0;
    double A[43]={};
    void Add(double X)
    {
        if(X<0. || X>1. || Count>=43)return;
        int I=0;
        while(I<Count && A[I]<X-.00005)++I;
        if(I<Count && std::abs(A[I]-X)<.00005)return;
        for(int J=Count;J>I;--J)A[J]=A[J-1];
        ++Count;A[I]=X;
    }
};
struct Leaf
{
    double Angle,Height,Curl;
    // Exact integral of a linear tangent-angle field. Bending therefore retains
    // the length of every longitudinal fibre, even at the turning corner.
    CrossSection At(const Size& Book,double U,double V)const
    {
        const double X0=.31,Length=Book.W-.60;
        const double Twist=.104*Curl*(V-.40);
        const double Start=Angle-Twist;
        const double Amp=Curl*(.54+.21*(1.-V));
        const double Theta=Start+Amp*(1.-U);
        const double S=U*Length*Sinc(Amp*U);
        const double Here=Start+Amp*(1.-2.*U);
        const Mark P=Along((V-.5)*(Book.H-.61))+Tangent(Start)*X0+Tangent(Theta)*S+Normal(Start)*Height;
        const Mark N=Normal(Here);
        const double Inner=.74+.26*Smooth(U*6.2);
        return {P,N,Inner};
    }
};
template<class Emitter>
class Folio
{
    Emitter& To;
    Size Book;
    const Motion& M;
    const double Right,Left;
    static constexpr double BoardOuter=1.198;
    static constexpr double BoardInner=.972;
    static constexpr double Rebate=.290;
    static constexpr double SheetInset=.305;

    Vertex V(Mark Point,Mark N,double S,double T,double Shade=1.)const
    {
        return {Book.Local(Point),Book.Oriented(Unit(N)),S,T,Shade};
    }
    void Cell(int Material,Vertex A,Vertex B,Vertex C,Vertex D)
    {
        To.Quad(Material,A,B,C,D);
    }
    template<class Map>
    void Patch(int Material,int Across,int Down,const Map& At)
    {
        for(int J=0;J<Down;++J)
        {
            const double Y=J/double(Down),Next=(J+1)/double(Down);
            Vertex A=At(0.,Y),D=At(0.,Next);
            for(int I=1;I<=Across;++I)
            {
                const double X=I/double(Across);
                Vertex B=At(X,Y),C=At(X,Next);
                Cell(Material,A,B,C,D);
                A=B;D=C;
            }
        }
    }
    // Atrium and mountain photographs remain unmodified, in separate samplers.
    // Insert the precise four window edges in the sheet grid before triangulation.
    void Printed(const Leaf& Page,int Number)
    {
        const int Spread=Number/2;
        const bool Verso=!(Number%2);
        const auto& Rect=Plates[Spread];
        const double Width=Rect.R-Rect.X,Height=Rect.B-Rect.Y;
        const double Aspect=(Width*(Book.W-.60)/1000.)/(Height*(Book.H-.61)/1344.);
        const double Uspan=Bound(Aspect*9./16.,0.,1.);
        const double Vspan=Bound(16./(9.*Aspect),0.,1.);
        const double Xoffset=Bound(Rect.AnchorX[Book.Book]-.5*Uspan,0.,1.-Uspan);
        const double Yoffset=Bound(Rect.AnchorY[Book.Book]-.5*Vspan,0.,1.-Vspan);
        const double A=12+1024*(Number%4),B=10+1365*(Number/4);
        auto FaceX=[&](double X){return Verso?(1.-X/1000.):(X/1000.-1.);};
        Grid U,Vgrid;
        const int Rows=Page.Curl>0.?7:3,Steps=Page.Curl>0.?26:10;
        for(int I=0;I<=Steps;++I)U.Add(I/double(Steps));
        U.Add(.028);U.Add(.062);
        for(int J=0;J<=Rows;++J)Vgrid.Add(J/double(Rows));
        U.Add(FaceX(Rect.X));U.Add(FaceX(Rect.R));Vgrid.Add(Rect.Y/1344.);Vgrid.Add(Rect.B/1344.);
        auto SheetPoint=[&](double X,double Y,bool Photo)
        {
            auto P=Page.At(Book,X,Y);
            const double IX=1000.*(Verso?1.-X:X),IY=1344.*Y;
            const double S=Photo?Xoffset+Bound((IX+(Verso?0.:1000.)-Rect.X)/Width,0.,1.)*Uspan:(A+IX)/4096.;
            const double T=Photo?Yoffset+Bound((IY-Rect.Y)/Height,0.,1.)*Vspan:(B+IY)/4096.;
            // The outermost half texel is clamped to avoid a wrapped edge at
            // the portrait crop. Neither the printed image nor the type floats.
            return V(P.P,P.N*(Verso?-1.:1.),Bound(S,.0006,.9994),Bound(T,.0008,.9992),P.Shade);
        };
        for(int J=1;J<Vgrid.Count;++J)for(int I=1;I<U.Count;++I)
        {
            const double L=U.A[I-1],R=U.A[I],Top=Vgrid.A[J-1],Bottom=Vgrid.A[J];
            const double X=1000.*(1.+(Verso?-1.:1.)*.5*(L+R)),Y=672.*(Top+Bottom);
            const bool Photo=X>Rect.X && X<Rect.R && Y>Rect.Y && Y<Rect.B;
            Cell(Photo?int(Photo01)+Spread:int(Ink),
                 SheetPoint(L,Top,Photo),SheetPoint(R,Top,Photo),SheetPoint(R,Bottom,Photo),SheetPoint(L,Bottom,Photo));
        }
    }
    void Case(double A,bool Lid)
    {
        const double Z=Lid?1.:-1.;
        const Mark X=Tangent(A),Y=Along(1.),N=Normal(A)*Z;
        const double Span=Book.W-.20;
        auto Point=[&](double S,double T,double D){return X*(.2+Span*S)+Y*((T-.5)*Book.H)+N*D;};
        // Front and rear case boards have a folded lip, bevels at the head and
        // tail, and a compression line 5 mm from the spine.
        const double Grooves[]={0.,.004,.011,.021,.033,.043,.052,.061,.074,.093,.143,.35,.75,.965,.991,.996,1.};
        const double Rim[]={0.,.004,.015,.05,.21,.52,.79,.95,.985,.996,1.};
        auto Depth=[&](double U,double T)
        {
            const double R=.5-std::abs(U-.5),L=.5-std::abs(T-.5);
            return BoardOuter-.043*std::exp(-R*295.)-.043*std::exp(-L*310.)
                 -.058*std::exp(-std::pow((U-.045)/.016,2.));
        };
        auto CoverPoint=[&](double U,double T)
        {
            const double DU=(Depth(U+.0001,T)-Depth(U-.0001,T))/.0002;
            const double DT=(Depth(U,T+.0001)-Depth(U,T-.0001))/.0002;
            const double S=Book.Book?.25*(2.+.009+.982*U):.002+.996*T;
            const double R=Book.Book?.25*(3.+.009+.982*T):.0018+.7456*(1.-U);
            return V(Point(U,T,Depth(U,T)),N-X*(DU/Span)-Y*(DT/Book.H),Lid?S:U,Lid?R:T);
        };
        for(int I=1;I<17;++I)for(int J=1;J<11;++J)
            Cell(Lid?Jacket:Board,CoverPoint(Grooves[I-1],Rim[J-1]),CoverPoint(Grooves[I],Rim[J-1]),
                CoverPoint(Grooves[I],Rim[J]),CoverPoint(Grooves[I-1],Rim[J]));
        Patch(Board,1,1,[&](double U,double T){return V(Point(U,T,BoardInner),N*(-1.),U,T,.84);});
        for(int Side=0;Side<4;++Side)
        {
            const bool Vertical=Side<2;
            const Mark Out=(Vertical?X:Y)*((Side&1)?1.:-1.);
            const int Count=Vertical?10:16;
            auto EdgePoint=[&](int J,int K)
            {
                const double S=Vertical?double(Side&1):Grooves[J],T=Vertical?Rim[J]:double(Side&1);
                const double D=K==0?BoardInner:K==1?BoardInner+.035:K==2?BoardOuter-.103:Depth(S,T);
                const double Roll=K==0?-.7:K==3?.7:0.;
                return V(Point(S,T,D)+Out*((K==1 || K==2)?.018:0.),Out+N*Roll,Vertical?T:S,K/3.);
            };
            for(int I=0;I<Count;++I)for(int J=0;J<3;++J)
                Cell(Board,EdgePoint(I,J),EdgePoint(I+1,J),EdgePoint(I+1,J+1),EdgePoint(I,J+1));
        }
    }
    void Block(double A,bool Lid,int Number,double Surface)
    {
        const double Z=Lid?1.:-1.;
        const Mark X=Tangent(A),Y=Along(1.),N=Normal(A);
        const int Layers=17;
        const double HalfH=Book.H*.5-SheetInset;
        auto Point=[&](double U,double T,double Depth)
        {
            const double Wave=std::sin(Pi*Depth);
            const double Recess=.017*std::cos(Depth*73.1)*Wave-.039*Wave*Wave;
            const double EdgeW=Book.W-Rebate+Recess;
            return X*(.31+U*(EdgeW-.31))+Y*((2.*T-1.)*(HalfH+.24*Recess))
                  +N*(Surface+(Z*BoardInner-Surface)*Depth);
        };
        for(int EdgeIndex=0;EdgeIndex<4;++EdgeIndex)
        {
            const bool Side=EdgeIndex<2;
            const Mark Out=(Side?X:Y)*((EdgeIndex&1)?1.:-1.);
            const int Across=EdgeIndex==0?1:3;
            for(int I=0;I<Layers;++I)
                Patch(I==Layers-1?Binding:(I%4==1?Guard:Edge),Across,1,[&](double S,double T)
                {
                    const double D=(I+T)/Layers;
                    const Mark P=Point(Side?double(EdgeIndex&1):S,Side?S:double(EdgeIndex&1),D);
                    const double Vein=.92+.078*std::sin(11.*I+.139*Number);
                    return V(P,Out,S,D,Vein);
                });
        }
        Printed({A,Surface,0.},Number);
    }
    void Edges(const Leaf& Front,const Leaf& Back)
    {
        // Radius-dependent normals for the cut edge of the turning sheet.
        for(int Side=0;Side<4;++Side)
        {
            const bool Vertical=Side<2;
            Patch(Edge,Vertical?7:26,1,[&](double S,double T)
            {
                const double U=Vertical?double(Side&1):S,Vaxis=Vertical?S:double(Side&1);
                const auto A=Front.At(Book,U,Vaxis);
                const auto B=Back.At(Book,U,Vaxis);
                const auto N=Vertical?Cross(Along(1.),A.N):Along(1.);
                return V(A.P+(B.P-A.P)*T,N*((Side&1)?1.:-1.),S,T,.91);
            });
        }
    }
    void Sew(const Leaf& Lower,const Leaf& Upper)
    {
        // The shirting folds with the signed pages. During a turn, one piece
        // runs from each fixed stack to its own side of the moving signature.
        // The motion and stitches therefore use the very same corner points,
        // including the change of tangent from head to foot.
        Patch(Guard,10,Lower.Curl>0. || Upper.Curl>0.?7:1,[&](double S,double T)
        {
            const auto A=Lower.At(Book,0.,T),B=Upper.At(Book,0.,T);
            const auto P=Cross(Along(1.),A.N),Q=Cross(Along(1.),B.N);
            const double Drop=.143*std::sqrt(Bound(.5-.5*Dot(P,Q),0.,1.));
            const auto Pin=Unit(P+Q)*(-Drop),Line=B.P-A.P;
            const auto D=Line+Pin*(4.-8.*S);
            return V(A.P+Line*S+Pin*(4.*S*(1.-S)),Cross(Along(1.),D),
                     S*.177,T,.91-.19*std::sin(Pi*S));
        });
    }
    void Spine()
    {
        const Mark Root=Tangent(Right)*.20-Normal(Right)*1.16;
        const Mark Tip=Tangent(Left)*.20+Normal(Left)*1.16;
        const Mark Away=Unit(Tangent(Right)+Tangent(Left))*(-1.);
        const Mark Chord=Tip-Root;
        auto Arch=[&](double T){return Root+Chord*T+Away*(.47*(1.-std::pow(2.*T-1.,4.)));};
        const double HalfH=Book.H*.5-.013;
        auto Lining=[&](double T){return Root+Chord*T+Away*(.114*(1.-std::pow(2.*T-1.,4.))-.013);};
        Patch(Binding,1,18,[&](double S,double T)
        {
            const Mark P=Lining(T)+Along((S*2.-1.)*HalfH);
            const Mark D=Chord+Away*(-.912*std::pow(2.*T-1.,3.));
            return V(P,Cross(Along(1.),D),S,T,.76);
        });
        Patch(BackStrip,1,18,[&](double S,double T)
        {
            const Mark P=Arch(T)+Along((S*2.-1.)*HalfH);
            const Mark D=Chord+Away*(-3.76*std::pow(2.*T-1.,3.));
            const double U=Book.Book?(14.+.067+.861*T)/16.:.002+.996*S;
            const double J=Book.Book?.001+.996*S:(1883.+159.*(1.-T))/2048.;
            return V(P,Cross(D,Along(1.)),U,J);
        });
        for(double Side:{-1.,1.})
        {
            // Flush woven endband between the rounded back and the gathered sections.
            const Mark N=Along(Side);
            for(int I=0;I<18;++I)
                Patch(I%3==2?Guard:Binding,1,1,[&](double S,double T)
                {
                    const double K=(I+S)/18.;
                    const Mark B=Arch(K),C=Lining(K);
                    return V(B+(C-B)*T+N*HalfH,N,K,T);
                });
        }
        if(!Book.Book)
        {
            Patch(Ribbon,4,16,[&](double S,double T)
            {
                const double Y=Book.H*.5-.405+1.703*T;
                const double X=.43*Book.W+.82*T+.125*std::sin(5.*T)+.62*(S-.5);
                const double Z=-.505-.58*std::pow(Bound(T-.31,0.,1.),1.65)+.035*std::sin(Pi*S);
                return V(Tangent(Right)*X+Along(Y)+Normal(Right)*Z,Normal(Right),S,T);
            });
        }
    }
public:
    Folio(Emitter& Sink,const Motion& MotionState):
        To(Sink),Book(MotionState.Volume),M(MotionState),
        Right(MotionState.Angle()*Cant),Left(MotionState.Angle()*(Pi-Cant)){}
    void Emit()
    {
        const int K=M.Base();
        const bool Flip=M.State==Turning;
        Case(Right,false);Case(Left,true);Spine();
        const Leaf FacingLeft{Left,Cut(K)+PaperGap,0.};
        const Leaf FacingRight{Right,Cut(K+(Flip?1:0))-PaperGap,0.};
        Block(Left,true,2*K,FacingLeft.Height);
        Block(Right,false,2*(K+(Flip?1:0))+1,FacingRight.Height);
        if(Flip)
        {
            const double Q=M.Progress(),A=Right+(Left-Right)*Q;
            const double Curl=std::sin(Pi*Q);
            const Leaf Recto{A,Cut(K)-PaperGap,Curl};
            const Leaf Verso{A,Cut(K+1)+PaperGap,Curl};
            Printed(Recto,2*K+1);
            Printed(Verso,2*K+2);
            Edges(Recto,Verso);
            Sew(FacingRight,Verso);
            Sew(Recto,FacingLeft);
        }
        else Sew(FacingRight,FacingLeft);
    }
};
}
