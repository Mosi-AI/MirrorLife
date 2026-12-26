#include "QilanPawn.h"
#include "RobotLifeRig.h"
#include "QilanRemote.h"
#include "QilanHandling.h"
#include "QilanStorey.h"
#include "QilanLiftGuard.h"
#include "Components/PrimitiveComponent.h"
#include "Components/LocalLightComponent.h"

namespace QLift
{
    // +Y points out of the car. All coordinates and speeds are centimetres.
    constexpr double X=QLiftGuard::Axis, Sill=520.8;
    enum EPhase {Parked,Opening,Open,Closing,Running};
    double Ease(double U) {return U*U*(3.-2.*U);}
    double Travel(double U){return U*U*U*(10.+U*(6.*U-15.));}
}

int32 AQilanPawn::AtLift() const
{
    if(CarParts.IsEmpty())return -1;
    const FVector Eye=GetActorLocation();
    if(FMath::Abs(Eye.X-QLift::X)>77. || Eye.Y<QLift::Sill-2. || Eye.Y>711.)return -1;
    for(int32 I=0;I<QLift::StopCount;++I)
    {
        const double H=Eye.Z-QLift::Deck[I];
        if(H>27. && H<263.)return I;
    }
    return -1;
}

bool AQilanPawn::InsideCar() const
{
    const FVector P=GetActorLocation();
    return !CarParts.IsEmpty() && FMath::Abs(P.X-QLift::X)<59. && P.Y>336. && P.Y<QLift::Sill-2.
        && P.Z-CarHeight>16. && P.Z-CarHeight<238.;
}

bool AQilanPawn::AtThreshold() const
{
    const FVector P=GetActorLocation();
    return FMath::Abs(P.X-QLift::X)<59. && P.Y>474. && P.Y<546. &&
        P.Z-CarHeight>4. && P.Z-CarHeight<247.;
}

bool AQilanPawn::CarFloor(const FVector& From,const FVector& To,double Base,double& Deck) const
{
    using namespace QLift;
    Deck=-1.e6;
    if(CarParts.IsEmpty())return true;
    const double DX=FMath::Abs(To.X-X);
    if(DX>78. || To.Y>550. || To.Y<317.)return true;
    const bool Here=FMath::Abs(Base-CarHeight)<17.;
    const bool Moving=CarState==Running;
    const double Threshold=Here&&!Moving?QLiftGuard::Opening(Ease(CarDoor)):0.;
    if(To.Y>474. && To.Y<546. && DX<59.)
    {
        if(Threshold<=0. || DX>Threshold)
        {
            const bool Retreat=(From.Y>511. && To.Y>=From.Y && To.Y>534.);
            if(!Retreat)return false;
        }
    }
    if(To.Y<Sill && DX<78.)
    {
        if(!Here || !QLiftGuard::Fits(DX,To.Y))return false;
        Deck=CarHeight;
    }
    return true;
}

void AQilanPawn::LiftRequest(int32 Request)
{
    using namespace QLift;
    if(CarParts.IsEmpty() || CarState==Running)return;
    const bool Rider=InsideCar();
    const int32 Stop=AtLift();
    if(!Rider && Stop<0)return;
    const int32 ButtonId=Rider?(Request==-2?11:Request==-1?10:Request):5+Stop;
    if(Request==-2)
    {
        if((Rider || Stop==Landing) && !AtThreshold())
        {
            // A second press on CLOSE confirms closure. Do not clear the
            // pending floor, even if a beam interruption reopened the doors.
            if(CarDoor>0. && Hands && Hands->LiftBeam(CarHeight))return;
            CarState=Closing;CarHold=0.;
        }
        else return;
    }
    else
    {
        const bool Reopen=Rider && Request==-1;
        if(Request<0)Request=Rider?Landing:Stop;
        if(Request<0 || Request>=QLift::StopCount || (!Rider && Request!=Stop))return;
        if(!Reopen)Destination=Request;
        if(Reopen || Destination==Landing){CarState=Opening;CarHold=7.6;}
        else if(AtThreshold()){CarState=Opening;CarHold=2.4;}
        else CarState=Closing;
    }
    if(ButtonId>=0 && ButtonId<12)
    {
        KeyTravel[ButtonId]=.32;
        KeyLight[ButtonId]=.69;
        LiftSelection=ButtonId;
        NextLamps=0.;
    }
    NextSignal=0.;
    UE_LOG(LogTemp,Display,TEXT("QILAN_LIFT request=%d from=%d rider=%d"),Request,Landing,int32(Rider));
}

float AQilanPawn::LiftFeedback(int32 Key,float WindowLight)const
{
    using namespace QLift;
    if(Key<0 || Key>=12)return 0.f;
    const bool Hall=Key>=5 && Key<10;
    const bool Pending=Destination!=Landing;
    const bool Active=Pending && (Key==Destination || (Hall && Key==LiftSelection));
    const bool Arrived=(CarState==Opening || CarState==Open) && (Key==Landing || Key==Landing+5);
    const bool Action=Key==10?CarState==Opening:Key==11 && CarState==Closing;
    const double Day=Hall?FMath::Clamp(double(WindowLight),0.,1.):0.;
    return float((Active || Action || KeyLight[Key]>.12?5.36:Arrived?1.48:.061)*(1.+Day*2.4));
}

void AQilanPawn::UpdateCar(double Dt)
{
    using namespace QLift;
    if(CarParts.IsEmpty())return;
    const double LastZ=CarHeight,LastDoor=CarDoor;
    const int32 LastState=CarState;
    bool KeysMoving=false;
    for(int32 I=0;I<12;I++)
    {
        if(KeyTravel[I]>0.)KeysMoving=true;
        KeyTravel[I]=FMath::Max(0.,KeyTravel[I]-Dt);
        if(KeyLight[I]>.12 && KeyLight[I]-Dt<=.12)NextLamps=0.;
        KeyLight[I]=FMath::Max(0.,KeyLight[I]-Dt);
    }
    // Test the beam only while it can affect motion. A landing body in
    // another storey must never stop a closed car travelling past it.
    const bool GateBlocked=(CarState==Open || CarState==Closing) && CarDoor>0. &&
        Hands && Hands->LiftBeam(CarHeight);
    if(CarState==Opening)
    {
        CarDoor=FMath::Min(1.,CarDoor+Dt/1.03);
        if(CarDoor>=1.)CarState=Open;
    }
    else if(CarState==Open)
    {
        if(AtThreshold() || GateBlocked)CarHold=3.75;
        else if((CarHold-=Dt)<=0.)CarState=Closing;
    }
    else if(CarState==Closing)
    {
        if(AtThreshold() || GateBlocked){CarHold=3.75;CarState=Opening;}
        else if((CarDoor=FMath::Max(0.,CarDoor-Dt/1.21))<=0.)
        {
            if(Destination==Landing)CarState=Parked;
            else
            {
                bInCar=InsideCar()&&!bFly;
                CarState=Running;CarStart=CarHeight;CarTime=0.;
                CarDuration=2.48+FMath::Abs(Deck[Destination]-CarHeight)/155.;
            }
        }
    }
    else if(CarState==Running)
    {
        CarTime+=Dt;
        const double T=FMath::Clamp(CarTime/CarDuration,0.,1.);
        CarHeight=FMath::Lerp(CarStart,Deck[Destination],Travel(T));
        if(T>=1.){CarHeight=Deck[Destination];Landing=Destination;CarState=Opening;CarHold=8.4;}
        if(bInCar && !bFly)
        {
            FVector P=GetActorLocation();
            P.Z+=CarHeight-LastZ;
            FootZ=CarHeight;
            SetActorLocation(P);
        }
        if(T>=1.)bInCar=false;
    }
    if(LastState!=CarState)
    {
        NextSignal=0.f;
        UE_LOG(LogTemp,Display,TEXT("QILAN_LIFT phase=%d level=%d target=%d height=%.1f onDeck=%d"),CarState,Landing,Destination,CarHeight,int32(InsideCar()));
    }
    if(LastState!=CarState)NextLamps=0.;
    if(Dt>0. && !KeysMoving && LastZ==CarHeight && LastDoor==CarDoor && LastState==CarState)return;
    for(const FCarPart& Part:CarParts)
    {
        UPrimitiveComponent* Mesh=Part.Model.Get();
        if(!Mesh)continue;
        FVector P=Part.Home.GetLocation();
        if(Part.Kind==0 || Part.Kind==1 || Part.Kind==4 || Part.Kind==5 || Part.Kind==7 || Part.Kind==9)P.Z+=CarHeight;
        if(Part.Kind>=5 && Part.Kind<=7)
        {
            const int32 Key=Part.Kind==6?5+Part.Floor:Part.Floor;
            if(Key>=0 && Key<12)
            {
                const double Rem=KeyTravel[Key];
                const double Push=Ease(FMath::Clamp(FMath::Min((.32-Rem)/.081,Rem/.165),0.,1.));
                if(Part.Kind==6)P.Y-=Part.Stroke*Push;
                else P.X+=Part.Stroke*Push;
            }
        }
        if(Part.Kind==1 || (Part.Kind==2 && Part.Floor==Landing))P.X+=Part.Stroke*Ease(CarDoor);
        if(Part.Kind==8 || Part.Kind==9)
        {
            // Stop IDs predate B2 and are not sorted by elevation.
            const bool Trip=CarState==Running && Destination>=0 && Destination<QLift::StopCount;
            // Direction is fixed for a journey. The tail of the easing curve
            // can round to the stop height while the car is still Running.
            const int32 Sign=Trip?(Deck[Destination]>CarStart?1:-1):0;
            Mesh->SetVisibility(Part.Floor==Sign);
        }
        if(Part.Kind==3 || Part.Kind==4)
        {
            int32 Current=Landing;
            if(CarState==Running)
            {
                Current=0;
                for(int32 I=1;I<QLift::StopCount;++I)
                    if(FMath::Abs(CarHeight-Deck[I])<FMath::Abs(CarHeight-Deck[Current]))Current=I;
            }
            Mesh->SetVisibility(Current==Part.Floor);
        }
        Mesh->SetRelativeLocation(P);
    }
    if(CarLamp.IsValid())CarLamp->SetRelativeLocation(CarLampHome+FVector(0.,0.,CarHeight));
}

void AQilanPawn::JumpUp()
{
    if(bSeated){StandUp();return;}
    if(bFly || Leap>0. || LeapSpeed!=0. || QueuedStation>=0)return;
    if(WetLane && LaneDepth>88.)
    {
        bDiving=false;bMoved=true;NextSignal=0.f;return;
    }
    LeapSpeed=296.;
    bMoved=true;NextSignal=0.;
}
void AQilanPawn::IntegrateJump(double Dt)
{
    if(bFly || !bMoved || WetLane || bSeated)return;
    FVector P=GetActorLocation();
    const double Z=FMath::FInterpTo(P.Z-Leap,FootZ+WalkEye,Dt,12.);
    if(Leap>0. || LeapSpeed!=0.)
    {
        double Headroom=InsideCar()?CarHeight+223.-Z:78.;
        for(const FFootprint& B:Solids)
        {
            const double Bottom=B.Center.Z-B.Half.Z;
            if(Bottom>FootZ+WalkEye && B.Overlaps(P,17.2))Headroom=FMath::Min(Headroom,Bottom-Z-14.);
        }
        Leap+=Dt*(LeapSpeed-490.*Dt);
        LeapSpeed-=980.*Dt;
        if(Leap>Headroom){Leap=FMath::Max(0.,Headroom);LeapSpeed=FMath::Min(0.,LeapSpeed);}
        if(Leap<=0.){Leap=0.;LeapSpeed=0.;NextSignal=0.;}
    }
    P.Z=Z+Leap;SetActorLocation(P);
}
int32 AQilanPawn::ActiveAV() const
{
    if(QueuedStation>=0)return INDEX_NONE;
    if(Hands && Hands->HoldingRemote())return 0;
    if(!bSeated || !Stations.IsValidIndex(Station))return INDEX_NONE;
    return Stations[Station].SeatDevice;
}
bool AQilanPawn::UseCommand(const FString& Op)
{
    if(Op==TEXT("drone_on") || Op==TEXT("drone_off"))
        return Residents && Residents->Pilot(Op==TEXT("drone_on"));
    if(Op.StartsWith(TEXT("remote_"),ESearchCase::CaseSensitive))return Remote && Remote->Input(Op);
    if(Op==TEXT("jump"))JumpUp();
    else if(Op==TEXT("av"))
    {
        // The resident can toggle the local screen without releasing an item,
        // changing seats, changing time of day or overriding the AV breaker.
        const int32 Device=ActiveAV();
        if(Device<0 || !AVSupply(Device))return false;
        if(Device==0 && Hands && Remote && Remote->Handles(Hands->Holding))
            return Remote->Input(TEXT("remote_h_power"));
        return SystemCommand(FString::Printf(TEXT("media%d"),Device));
    }
    else if(Op==TEXT("sit"))
    {
        if(bSeated)return StandUp();
        const int32 I=NearSeat();
        if(I==INDEX_NONE)return false;
        GoTo(I);
    }
    else if(Op==TEXT("dive") || Op==TEXT("float") || Op==TEXT("shore"))
    {
        if(bFly || WetLane==0)return false;
        bDiving=Op==TEXT("dive");bShore=Op==TEXT("shore");bMoved=true;
        if(bShore){VelocityInput=RemoteMotion=FVector::ZeroVector;}
    }
    else if(Op==TEXT("turn"))
    {
        if(InsideCar())
        {
            DoorFacing=.65;
            FaceFrom=GetActorRotation();
            PendingLook=FVector2D::ZeroVector;
        }
    }
    else if(Op==TEXT("call"))LiftRequest(-1);
    else if(Op==TEXT("shut"))LiftRequest(-2);
    else if(Op==TEXT("B2"))LiftRequest(3);
    else if(Op==TEXT("B1"))LiftRequest(0);
    else if(Op==TEXT("F1"))LiftRequest(1);
    else if(Op==TEXT("F2"))LiftRequest(2);
    else if(Op==TEXT("RF") || Op==TEXT("F3"))LiftRequest(QLift::Roof);
    else if(!SystemCommand(Op))return Hands && Hands->Input(Op);
    NextSignal=0.f;
    return true;
}
FString AQilanPawn::TransitStatus() const
{
    const int32 Chair=NearSeat();
    return FString::Printf(TEXT(",\"roof\":true,\"seat\":%d,\"seatAv\":%d,\"seatName\":\"%s\",\"lift\":[%d,%d,%d,%d,%d,%.3f,%.3f,%d,%d],\"jump\":%.4f"),
        bSeated?2:Chair!=INDEX_NONE?1:0,ActiveAV(),Chair!=INDEX_NONE?*Stations[Chair].Caption:TEXT(""),
        AtLift(),Landing,Destination,CarState,int32(InsideCar()),CarHeight*.01,QLift::Ease(CarDoor),int32(AtThreshold()),
        int32(CarDoor>0. && Hands && Hands->LiftBeam(CarHeight)),Leap*.01);
}
