// First-person piloting and automatic hand-back of the same five-link ARL rig.
// The pilot camera is mounted ahead of the propeller guards. The frame, the
// four rotor transforms and all collision primitives follow one root transform.
bool FRobotResidents::Pilot(bool Enable)
{
    if(!Owner.Stations.IsValidIndex(Owner.Station) ||
       Owner.Stations[Owner.Station].Name!=TEXT("RoofDrone") ||
       Owner.QueuedStation>=0 || Flight.Links()!=5 || !Flight.Rate)return false;
    if(Enable==Piloting)return true;
    if(!Enable){
        ReturnHome();
        Owner.GoTo(Owner.Station,true);
        return true;
    }
    if(Owner.bSeated || Owner.bInCar)return false;
    if(Owner.Hands)Owner.Hands->Leave();
    AirPos=Flight.Anchor();
    // A docked craft first rises clear of its landing gear and roof parapet.
    AirYaw=88.;
    AirRoll=AirPitch=0.;
    AirVelocity=FVector::ZeroVector;
    Piloting=true;Returning=false;Lock=Follow=false;
    Owner.RemoteMotion=Owner.VelocityInput=FVector::ZeroVector;
    Owner.PendingLook=FVector2D::ZeroVector;
    Owner.bFly=Owner.bMoved=true;
    Owner.LensTarget=91.f;
    const FRotator Facing(-17.,AirYaw,0.);
    Owner.SetActorLocationAndRotation(AirPos+Facing.Vector()*32.,Facing);
    Owner.NextSignal=0.f;
    UE_LOG(LogRobotLife,Display,TEXT("VISIT58_COCKPIT on xyz=%s"),*AirPos.ToCompactString());
    return true;
}
void FRobotResidents::ReturnHome()
{
    if(!Piloting)return;
    Piloting=false;Returning=true;
    AirVelocity=FVector::ZeroVector;
    Owner.RemoteMotion=Owner.VelocityInput=FVector::ZeroVector;
    Owner.PendingLook=FVector2D::ZeroVector;
    Owner.NextSignal=0.f;
    UE_LOG(LogRobotLife,Display,TEXT("VISIT58_COCKPIT return xyz=%s"),*AirPos.ToCompactString());
}
FVector FRobotResidents::ClearSky(FVector Desired)const
{
    // Stay over the property. The lower airspace is the surveyed open lawn;
    // outside it, fly above the building and tree crowns. Clip each component
    // of an outward move at the low-flight boundary, never teleport upwards.
    const bool Low=AirPos.Z<980.;
    const bool Yard=Desired.X>=1510. && Desired.X<=2600. && Desired.Y>=1960. && Desired.Y<=3200.;
    const bool OnPad=FMath::Abs(AirPos.X-2030.)<60. && FMath::Abs(AirPos.Y-1125.)<60.;
    if(Low && OnPad){
        Desired.X=AirPos.X;Desired.Y=AirPos.Y;
        Desired.Z=FMath::Min(980.,AirPos.Z+FMath::Max(0.,Desired.Z-AirPos.Z));
        return Desired;
    }
    if(Low){
        Desired.X=FMath::Clamp(Desired.X,1510.,2600.);
        Desired.Y=FMath::Clamp(Desired.Y,1960.,3200.);
    }else{
        Desired.X=FMath::Clamp(Desired.X,120.,4300.);
        Desired.Y=FMath::Clamp(Desired.Y,0.,3900.);
    }
    Desired.Z=FMath::Clamp(Desired.Z,Low||Yard?82.:980.,2540.);
    const auto XYZ=[](const FVector& P){return QClear::V{P.X,P.Y,P.Z};};
    auto Solids=[&](const QClear::OBB& Body,QClear::V Move,double Pad,QClear::Hit& Hit){
        for(const auto& B:Owner.Solids){
            if(B.Center.Z+B.Half.Z< FMath::Min(AirPos.Z,Desired.Z)-16.)continue;
            QClear::OBB Obstacle{XYZ(B.Center),XYZ(B.Half),{{B.C,B.S,0.},{-B.S,B.C,0.},{0.,0.,1.}}};
            QClear::sweep(Body,Move,Obstacle,Pad,Hit);
        }
    };
    bool Clipped=false;
    const auto At=QClear::slide(QClear::OBB{XYZ(AirPos),{26.,26.,12.}},XYZ(Desired),1.,Solids,Clipped);
    return FVector(At.x,At.y,At.z);
}
void FRobotResidents::Fly(const FVector& Input,const FRotator& View,double Dt)
{
    if(!Piloting || !(Dt>0.))return;
    const auto Facing=FRotator(0.,View.Yaw,0.);
    const FVector Side=FRotationMatrix(Facing).GetUnitAxis(EAxis::Y);
    FVector Axis=View.Vector()*Input.X+Side*Input.Y+FVector::UpVector*Input.Z;
    FVector Goal=Axis.GetClampedToMaxSize(1.)*(Input.GetAbsMax()>1.01?755.:369.);
    const bool TakeOff=AirPos.Z<980. && FMath::Abs(AirPos.X-2030.)<60. && FMath::Abs(AirPos.Y-1125.)<60.;
    if(TakeOff)Goal=FVector(0.,0.,195.);
    // Exponential drag and bounded acceleration make the response independent
    // of render rate, with automatic braking when the controls are released.
    const FVector DV=((Goal-AirVelocity)*(1.-FMath::Exp(-6.7*Dt))).GetClampedToMaxSize(1370.*Dt);
    const FVector Next=ClearSky(AirPos+(AirVelocity+DV*.5)*Dt);
    const FVector Actual=(Next-AirPos)/Dt;
    AirVelocity+=DV;
    for(int32 K=0;K<3;++K)if(FMath::Abs(Actual[K])<.1)AirVelocity[K]=0.;
    AirPos=Next;AirYaw=View.Yaw;
    AirRoll=FMath::Lerp(AirRoll,FMath::Clamp(FVector::DotProduct(Actual,Side)*.024,-16.,16.),1.-FMath::Exp(-6.*Dt));
    AirPitch=FMath::Lerp(AirPitch,FMath::Clamp(-FVector::DotProduct(Actual,Facing.Vector())*.024,-17.,17.),1.-FMath::Exp(-6.*Dt));
    const FRotator Eye(FMath::Clamp(View.Pitch,-79.,66.),View.Yaw,AirRoll*.35);
    Owner.SetActorLocationAndRotation(AirPos+Eye.Vector()*32.,Eye);
    Owner.NextSignal=FMath::Min(Owner.NextSignal,.068f);
}
void FRobotResidents::Copter(double Dt)
{
    if(Piloting && Owner.bStreaming && Owner.bIdleStream)Pilot(false);
    if(!Piloting && !Returning){Flight.Pose(Dt);return;}
    if(Returning){
        // Return via the high corridor, then resume the landing leg of the
        // authored route at its real hover transform.
        const double Hover=.75*Flight.Frames/Flight.Rate;
        const FTransform Goal=Flight.Sample(Hover,0);
        const FVector Dock=Goal.GetLocation();
        const FVector Via=AirPos.Z<Dock.Z-.5?FVector(AirPos.X,AirPos.Y,Dock.Z):Dock;
        AirPos+=(Via-AirPos).GetClampedToMaxSize(420.*Dt);
        AirYaw=FMath::FixedTurn(AirYaw,Goal.Rotator().Yaw,105.*Dt);
        AirPitch*=FMath::Exp(-7.*Dt);AirRoll*=FMath::Exp(-7.*Dt);
        if(FVector::DistSquared(AirPos,Dock)<.25 && FMath::Abs(FRotator::NormalizeAxis(AirYaw-Goal.Rotator().Yaw))<1.){
            Flight.PlaceAt(Hover,FTransform::Identity);
            Returning=false;Owner.NextSignal=0.f;return;
        }
    }
    const double Span=double(Flight.Frames)/Flight.Rate;
    // Sample only the powered part of the blade cycle during manual flight.
    double At=Flight.Time+Dt;
    if(At<Span*.16 || At>=Span*.8)At=Span*.16;
    const FTransform Root=Flight.Sample(At,0);
    const FQuat Turn=FRotator(AirPitch,AirYaw,AirRoll).Quaternion()*Root.GetRotation().Inverse();
    Flight.PlaceAt(At,FTransform(Turn,AirPos-Turn.RotateVector(Root.GetLocation())));
}
