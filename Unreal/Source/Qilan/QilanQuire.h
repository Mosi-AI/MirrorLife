#pragma once
// Normalised motion for a hand-held album. Phase and page state are independent of
// the rendering backend and of the frame rate. All dimensions in this file are cm.
#include <cmath>

namespace QQuire
{
constexpr int SpreadCount=6;
constexpr double Pi=3.14159265358979323846;
constexpr double Cant=Pi/45.;    // 4 degrees per board, 172 degrees fully open
constexpr double Caliper=.082;   // 820 micron duplex mount
constexpr double PaperGap=.007;  // calendered edges do not share the same plane
inline double Bound(double A,double L,double H){return A<L?L:A>H?H:A;}
inline double Smooth(double U){U=Bound(U,0.,1.);return U*U*(3.-2.*U);}
inline double Cut(int Spread){return Caliper*(.5*(SpreadCount-1)-Spread);}
enum Phase:int{Shut,Aligning,Opening,Reading,Turning,Closing,Lowering};
enum Event:int{None,LetGo,Stow,Gently,Throw};
enum Notice:int{NoNotice,Tight,First,Last,ApproachBlocked,Absent,Behind,Reposition};
struct Motion
{
    int Volume=-1,Index[2]={0,0},Delta=0,Sequence=0;
    Phase State=Shut;
    Event WhenClosed=None;
    Notice Message=NoNotice;
    double Lift=0.,Fold=0.,Turn=0.,Timer=0.;
    bool CloseSoon=false,Unlatched=false;
    bool InUse()const{return State!=Shut;}
    bool Extended()const{return State>=Opening && State<=Closing;}
    int Spread()const{return Volume<0?0:Index[Volume];}
    int Base()const{return Spread()+(Delta<0?-1:0);}
    double Progress()const{return Delta<0?1.-Smooth(Turn):Smooth(Turn);}
    double Angle()const{return Smooth(Fold);}
    double Setback()const
    {
        if(State!=Turning && State!=Opening && State!=Closing)return 0.;
        // Start easing the binding away before the leading edge reaches the
        // eye. This moves the real hand, preserving the camera and focal length.
        const double U=State==Turning?Turn:Fold;
        return (State==Turning?.73:1.)*Smooth(U/.417)*Smooth((1.-U)/.417);
    }
    void Set(Phase S){State=S;Timer=0.;++Sequence;}
    void Reject(Notice Why){Message=Why;++Sequence;}
    void ShutNow()
    {
        Volume=-1;Delta=0;Lift=Fold=Turn=0.;
        CloseSoon=Unlatched=false;WhenClosed=None;Message=NoNotice;
        Set(Shut);
    }
    void Start(int Book)
    {
        if(Book<0 || Book>1 || InUse())return;
        Volume=Book;Message=NoNotice;Set(Aligning);
    }
    void Change(int Direction)
    {
        if(State!=Reading || (Direction!=-1 && Direction!=1))return;
        if(Spread()+Direction<0 || Spread()+Direction>=SpreadCount)
        {
            Reject(Direction<0?First:Last);
            return;
        }
        Message=NoNotice;Delta=Direction;Turn=0.;Set(Turning);
    }
    void Close()
    {
        if(State==Turning){CloseSoon=true;return;}
        if(State==Aligning){Set(Lowering);return;}
        if(State==Reading || State==Opening)Set(Closing);
    }
    bool Queue(Event Action)
    {
        if(!InUse() || Action==None)return false;
        if(WhenClosed==None)WhenClosed=Action;
        if(Action==LetGo)Unlatched=true;
        Close();
        return true;
    }
    void Obstructed(Notice Why)
    {
        // A moving neighbour can take the space needed for the *closing* arc too.
        // Give the unchanged rigid book back to the original hand immediately.
        if(!InUse())return;
        Fold=Turn=0.;Delta=0;Message=Why;
        Set(Lowering);
    }
    // Advance by game seconds. No long frame may skip the occupancy check.
    // ready means the constrained body, not merely the requested pose, has arrived.
    bool Advance(double Dt,bool Ready)
    {
        if(!InUse())return false;
        Dt=Bound(Dt,0.,.05);
        Timer+=Dt;
        switch(State)
        {
        case Aligning:
            Lift=Bound(Lift+Dt/.78,0.,1.);
            if(Lift>=1. && Ready)Set(Opening);
            else if(Timer>3.)Obstructed(ApproachBlocked);
            break;
        case Opening:
            Fold=Bound(Fold+Dt/.93,0.,1.);
            if(Fold>=1.)Set(Reading);
            break;
        case Turning:
            Turn=Bound(Turn+Dt/.83,0.,1.);
            if(Turn>=1.)
            {
                Index[Volume]+=Delta;
                Delta=0;Turn=0.;
                Set(CloseSoon?Closing:Reading);
                CloseSoon=false;
            }
            break;
        case Closing:
            Fold=Bound(Fold-Dt/.83,0.,1.);
            if(Fold<=0.)Set(Lowering);
            break;
        case Lowering:
            Lift=Bound(Lift-Dt/.78,0.,1.);
            // Allow a short final settling interval before handing back to a
            // pending drop. A blocked return never forces the handle into place.
            if(Lift<=0. && (Ready || Timer>1.65))return true;
            break;
        default:break;
        }
        return false;
    }
};
struct Mark
{
    double X,Y,Z;
    Mark operator+(Mark B)const{return {X+B.X,Y+B.Y,Z+B.Z};}
    Mark operator-(Mark B)const{return {X-B.X,Y-B.Y,Z-B.Z};}
    Mark operator*(double T)const{return {X*T,Y*T,Z*T};}
};
inline double Dot(Mark A,Mark B){return A.X*B.X+A.Y*B.Y+A.Z*B.Z;}
inline Mark Unit(Mark A){const double L=std::sqrt(Dot(A,A));return L>1.e-12?A*(1./L):Mark{0.,0.,1.};}
struct Size
{
    int Book;
    double W,H;
    explicit Size(int Volume):Book(Volume==1?1:0),W(Book?12.8:19.2),H(Book?18.5:25.5){}
    // The original rigid frame includes the marker and a convex spine. The
    // photograph on the salon cover lies sideways. Its hinge runs along +Y.
    Mark Oriented(Mark A)const{return Book?A:Mark{A.Y,-A.X,A.Z};}
    Mark Origin()const{return Book?Mark{.14847,0.,0.}:Mark{-.65,-.1305,0.};}
    Mark Local(Mark A)const{return Origin()+Oriented(A-Mark{W*.5,0.,0.});}
    // The entire fold, including the high point of a bowed corner and the tassel.
    Mark Space()const{return {W+.82,H*.5+(Book?.75:1.73),.5*W+2.35};}
    Mark Axis()const{return {0.,0.,.5*W-.19};}
    double Depth(double TanHFov,double VerticalRatio)const
    {
        const double X=Bound(TanHFov,.12,3.);
        const double Y=X*Bound(VerticalRatio,.26,2.);
        const double Width=(W+.65)/(.83*X);
        const double Height=(.50*H+(Book?.45:1.35))/(.81*Y);
        return Bound((Width>Height?Width:Height)+3.,W+17.5,86.);
    }
    double Travel(double TanHFov,double VerticalRatio)const
    {
        const double Y=Bound(TanHFov,.12,3.)*Bound(VerticalRatio,.26,2.);
        const double Need=W+.55+(.5*H+.22)/(.922*Y)+1.80;
        return Bound(Need-Depth(TanHFov,VerticalRatio),1.6,.77*W);
    }
};
}
