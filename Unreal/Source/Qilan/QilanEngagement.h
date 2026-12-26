#pragma once
// Shared game/replay kernel. Millimetres along a constrained, three-leg path,
// kilograms, seconds, newtons. Parameters below tune the *interaction*, not
// a test specimen, a wiring design or a certification measurement.
#include <cmath>

namespace QPin
{
inline constexpr double Clip(double X,double A,double B){ return X<A?A:X>B?B:X; }
inline constexpr double Abs(double X){ return X<0.?-X:X; }
inline constexpr double Sign(double X){ return X<0.?-1.:X>0.?1.:0.; }

struct Lead
{
    int Poles=3,Amp=10,Aux=0;
    double PinMM=18.,EarthMM=21.,ContactMM=7.5,EarthContactMM=10.5;
    double ClearMM=25.,ParkMM=9.,SpanMM=70.;
    static constexpr double Stroke=32.5;
    static constexpr double Slop=.007, EndDrag=.23, CrossDrag=.060;
    enum EReason { Normal,Short,Skew,Obstacle,Cancelled,Reverse };

    // The web controller delivers thousandth-unit coordinates. Subtracting
    // two of them can bias an exact boundary by a few binary ULPs.
    static constexpr double GestureEpsilon=1.e-9;

    bool Installed=false,Wanted=true,Connected=true,Held=false,Manual=false;
    bool Returning=false,Running=false;
    int Direction=1,Blocked=Normal;
    double Position=0.,X=0.,Force=0.,Peak=0.,Threshold=0.,Offset=0.;
    double Speed=0.,Hand=0.,AnchorX=0.,AnchorY=0.,StrokeDrag=0.,Age=0.;
    static double Smooth(double V){ V=Clip(V,0.,1.);return V*V*(3.-2.*V); }
    double Total()const{return 2.*Stroke+SpanMM;}
    double Travel(double D)const{return Clip((D-Stroke)/SpanMM,0.,1.);}
    double Rise(double D)const{return Clip(D<Total()*.5?D:Total()-D,0.,Stroke);}
    bool Seated()const{return X<=0.;}
    bool Parked()const{return X>=Total();}
    bool LN()const{return X<=ContactMM;}
    int PE()const{return Poles==3?int(X<=EarthContactMM):-1;}
    double LongestMM()const{return Poles==3?EarthMM:PinMM;}
    // The longest blade leads. The gate starts opening 0.3 mm before
    // the face and clears the blades at 1 mm insertion.
    double GateProgress(double D)const{return Clip((LongestMM()+.3-D)/1.3,0.,1.);}
    double Shutter()const{return Smooth(GateProgress(X));}
    bool Guard()const{return Total()-X>=LongestMM()+.3;}
    bool Moving()const{return Installed&&(Held||Running);}
    // Multi-pin withdrawal gauge reference, never used as a hand load.
    int GaugeN()const{return Poles==2?40:Amp==16?54:50;}
    double BreakN()const{return Poles==2?10.6:Amp==16?18.8:15.1;}
    double ClipN()const{return Poles==2?3.1:Amp==16?4.7:4.1;}
    double MaxHandN()const{return BreakN()*1.46;}
    const char* Phase()const
    {
        if(Returning)return "return";
        if(Seated())return "seat";
        if(Parked())return "park";
        const double D=Direction>0?X:Total()-X;
        return D<Stroke?"release":D>Stroke+SpanMM?"align":"free";
    }
    bool Fit(const double* V,int Rating,int Other,double Span)
    {
        if((V[0]!=2.&&V[0]!=3.)||(Rating!=10&&Rating!=16)||(Rating==16&&V[0]!=3.)||
           (Other!=0&&Other!=2&&Other!=3)||!(Span>25.&&Span<180.))return false;
        for(int I=0;I<10;++I)if(!std::isfinite(V[I]))return false;
        if(V[1]<10.||V[1]>=V[5]||V[3]<=0.||V[3]>=V[1]||V[5]>Stroke||
           V[6]<=0.||V[6]>=V[1]||V[7]<12.||V[8]<9.||V[9]<12.)return false;
        if(V[0]==2.?(V[2]!=0.||V[4]!=0.):(V[2]<=V[1]||V[2]>=V[5]||V[4]<=V[3]||V[4]>=V[2]))return false;
        Poles=int(V[0]);Amp=Rating;Aux=Other;PinMM=V[1];EarthMM=V[2];ContactMM=V[3];
        EarthContactMM=V[4];ClearMM=V[5];ParkMM=V[6];SpanMM=Span;
        Installed=true;Threshold=BreakN();return true;
    }

    // Spring blades, shutter ramp, protective contact and the passive clip
    // have different force envelopes. Static retention exceeds sliding drag.
    // Each ramp spans multiple integration steps, even at the speed limit.
    double Resistance(double D,double Dir)const
    {
        const double Drag=.52+.38*Smooth(1.-Abs(2.*D/Total()-1.));
        const double Working=Smooth((ContactMM+1.2-D)/2.4);
        const double Earth=Poles==3?Smooth((EarthContactMM+1.2-D)/2.4):0.;
        const double Coupling=Poles==3?.79*Working+.21*Earth:Working;
        const double Bite=Smooth((ParkMM+1.6-(Total()-D))/3.2);
        const double Socket=(BreakN()-.52)*Coupling;
        const double Catch=(ClipN()-.52)*Bite;
        if(Dir>0.)return Drag+Socket+.82*Catch;
        // Virtual work for a preloaded gate: axial effort follows the
        // slope of its actual smooth travel. Normalize 6*t*(1-t) by its
        // peak of 1.5, retaining the tuned hand-force peak below.
        const double Gate=GateProgress(D);
        const double GateLoad=4.*Gate*(1.-Gate);
        const double Close=Smooth(1.-Abs(D-ContactMM+1.1)/2.6);
        return Drag+.69*Socket+Catch+BreakN()*(.32*GateLoad+.33*Close);
    }
    void ResetLoad()
    {
        Blocked=Normal;Returning=false;Manual=false;Peak=Force=Offset=StrokeDrag=Age=0.;
        Hand=X;Threshold=Resistance(X,double(Direction));
    }
    void Request(bool Insert)
    {
        if(!Installed)return;
        if(!Held&&Wanted==Insert&&Blocked==Normal)return;
        Held=false;Wanted=Insert;Direction=Insert?-1:1;
        ResetLoad();
        Running=!(Insert?Seated():Parked());
        // The guide catches contrary momentum on a command reversal.
        // Do not coast through the opposite electrical detent.
        if(!Running||(Wanted?Speed>0.:Speed<0.))Speed=0.;
    }
    bool Grab(double U,double V)
    {
        if(!Installed||Moving()||(!Seated()&&!Parked()))return false;
        Direction=Seated()?1:-1;
        ResetLoad();AnchorX=U;AnchorY=V;Held=true;
        return true;
    }
    static constexpr double Stiffness=1.16; // N/mm, virtual hand compliance
    // The same screen displacement produces the same pre-load on any grip.
    // Once the local spring yields, map the remaining gesture to its own
    // guided path length. A storage clip releases earlier than a live socket.
    static constexpr double GripGain=280.; // N per normalized viewport height
    double ReleaseDrag() const {return Slop+(Direction>0?BreakN():ClipN())/GripGain;}
    void Drag(double U,double V)
    {
        if(!Held)return;
        const double Side=Abs(U-AnchorX);
        StrokeDrag=(V-AnchorY)*Direction;
        if(!Manual&&Side<=Slop+GestureEpsilon&&Abs(StrokeDrag)<=Slop+GestureEpsilon)return;
        Manual=true;
        Offset=Side*(2.4/CrossDrag);
        if(Blocked==Obstacle)return;
        Blocked=Side>CrossDrag+GestureEpsilon?Skew:
            StrokeDrag<-Slop-GestureEpsilon?Reverse:Normal;
        Wanted=Direction<0;
        // Sideways loading is stopped by the slot edges. A trace remains
        // recoverable until release by moving back inside the alignment band.
        if(Blocked!=Normal){Hand=X;Speed=0.;return;}
        const double BreakDrag=ReleaseDrag();
        const double Preload=(BreakDrag-Slop)*GripGain/Stiffness;
        const double Early=Clip((StrokeDrag-Slop)/(BreakDrag-Slop),0.,1.);
        const double StrokeT=Clip((StrokeDrag-BreakDrag)/(EndDrag-BreakDrag),0.,1.);
        const double Overrun=1.18*BreakN()/Stiffness;
        const double Goal=Early*Preload+StrokeT*(Total()+Overrun-Preload);
        Hand=Direction>0?Goal:Total()-Goal;
        if((Hand-X)*Speed<0.)Speed=0.;
        if(StrokeDrag<BreakDrag&&((Direction>0&&Seated())||(Direction<0&&Parked())))Blocked=Short;
    }
    void LetGo(bool Accept)
    {
        if(!Held)return;
        Held=false;
        // A tap and a panel request share the exact same force solver.
        const bool Tap=Accept&&!Manual;
        const bool Good=Accept&&Blocked==Normal;
        const bool Passed=Direction>0?!LN():Seated();
        // Preserve a full stroke delivered between ticks by a thin client.
        const bool Full=StrokeDrag>=EndDrag-.001-GestureEpsilon;
        if(Tap||(Good&&(Passed||Full)))
        {
            Wanted=Direction<0;Blocked=Normal;
        }
        else
        {
            if(!Accept)Blocked=Cancelled;
            else if(Blocked==Normal)Blocked=Short;
            // Never re-energize a disconnected load on cancellation.
            Wanted=Connected;
            Returning=Wanted!=(Direction<0);
        }
        Running=!(Wanted?Seated():Parked());
        if(!Running){Speed=Force=0.;Returning=false;}
        else if(Wanted?Speed>0.:Speed<0.)Speed=0.;
        Hand=X;
    }

    // CanStep performs swept volume tests. Contact opens once and stays
    // released through bounce or reversal until the hard seat is reached.
    // Return true if a break occurred even when both edges fell in one frame.
    template<class Sweep>
    bool Step(double Dt,const Sweep& CanStep)
    {
        if(!Moving()||!(Dt>0.))return false;
        bool Broke=false;
        Dt=Clip(Dt,0.,.20);
        const int N=int(std::ceil(Dt*480.));
        const double H=Dt/N;
        for(int I=0;I<N&&Moving();++I)
        {
            Age+=H;
            if(Held&&(!Manual||Blocked==Skew||Blocked==Reverse||Blocked==Obstacle))
            {
                Force=Speed=0.;continue;
            }
            if(!Held)
            {
                // The assistant advances a compliant handle, not the plug.
                // The extra distance lets the final detent close under load.
                const double Rate=Returning?191.:236.;
                const double Goal=Wanted?-MaxHandN()/Stiffness:Total()+MaxHandN()/Stiffness;
                Hand+=Clip(Goal-Hand,-Rate*H,Rate*H);
            }
            const double Applied=Clip(Stiffness*(Hand-X),-MaxHandN(),MaxHandN());
            Force=Abs(Applied);Peak=Peak>Force?Peak:Force;
            const double Dir=Abs(Speed)<.08?(Applied==0.?double(Direction):Sign(Applied)):Sign(Speed);
            Threshold=Resistance(X,Dir);
            if(Abs(Speed)<.08&&Force<=Threshold){Speed=0.;continue;}
            // Semi-implicit Euler. Viscosity limits the snap after breakaway.
            // The two guide bends and hard stops dissipate momentum; they
            // cannot cut the corner or carry axial speed into a lateral hit.
            const double Mass=Poles==2?.108:Amp==16?.158:.133;
            const double Friction=.641*Threshold;
            const double Damping=.0335;
            const double V=(Speed+H*1000./Mass*(Applied-Dir*Friction))/(1.+H*1000./Mass*Damping);
            Speed=Dir*V<0.?0.:Clip(V,-305.,305.);
            double Next=Clip(X+Speed*H,0.,Total());
            const double Bends[2]={Stroke,Stroke+SpanMM};
            for(double Bend:Bends)
            {
                if((X-Bend)*(Next-Bend)<0.){Next=Bend;Speed=0.;break;}
            }
            if(Next!=X&&!CanStep(X,Next))
            {
                Speed=0.;Blocked=Obstacle;Hand=X;
                if(!Held&&Wanted!=Connected)
                {
                    Returning=true;Wanted=Connected;
                    if(Wanted?Seated():Parked()){Running=Returning=false;Force=0.;}
                }
                break;
            }
            X=Next;Position=X/Total();
            if(Connected&&!LN()){Connected=false;Broke=true;}
            if(Seated())Connected=true;
            if(Seated()||Parked())
            {
                Speed=0.;
                if(!Held&&(Wanted?Seated():Parked())){Running=Returning=false;Force=0.;}
            }
        }
        return Broke;
    }
};
}
