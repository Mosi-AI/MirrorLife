// Included once by QilanGouache.cpp. Desired wrist motion and measured nib
// contact are deliberately separate. No teleport, collision bypass or UI ink.
void FQilanGouache::Guide(FVector& Position,FRotator& Wrist,double Dt)
{
    if(!Ready || Hands.TestingDrops || !Hands.Mode || Hands.Lower.Run)return;
    const int32 Pen=Implement(Hands.Holding);
    if(Pen<0 || Hands.Pickup.Active)return;
    auto* C=Hands.Items[Hands.Holding].Shape.Get();
    if(!C)return;
    const FVector Eye=Hands.Owner.Lens->GetComponentLocation();
    const auto Current=C->GetComponentTransform();
    const FVector Measured=Current.GetLocation();
    const double Frame=FMath::Clamp(Dt,0.,.067);
    const bool Near=FVector::DistSquared(Measured,Eye)<165.*165.;
    Here=Near && !Lowering?Aim(Eye,Hands.Direction,Pen):FAim();
    if(Here.Live())Outside=0.;
    else Outside+=Frame;
    if(Pressed && !Here.Live() && Outside>.37)
    {
        const bool AtTin=Shell.IsValid() && Lid<.99 && Hands.Stowed!=Tin &&
            QGouache::RayBox(Shell->GetComponentTransform(),FVector::ZeroVector,
                Shell->GetScaledBoxExtent(),Eye,Hands.Direction)<159.;
        Notify(!Near?Far:AtTin?NeedsOpen:NoContact);
    }
    if(Stage==Free && (!Pressed || !Here.Live()))return;
    const FVector Right=Hands.Owner.Lens->GetRightVector().GetSafeNormal2D();
    const FVector Back=-Hands.Owner.Lens->GetForwardVector().GetSafeNormal2D();
    const double Arm=Tip[Pen].Size();
    const double Rest=QGrip::LiftAllowance(Hands.Items[Hands.Holding].Kg,Hands.Owner.GetWorld()->GetGravityZ())-.58;
    auto Begin=[&](const FAim& Next)
    {
        const bool SameTable=Stage!=Free && Goal.Area!=QWash::Rinse && Next.Area!=QWash::Rinse;
        const double Saw=SameTable?5.2:20.6;
        const double High=FMath::Max(Goal.Point.Z,Next.Point.Z);
        // Clear both water-jar rims and the two standing spare brushes
        // before a traverse, even after starting beside the waterline.
        LiftZ=FMath::Max(FMath::Max(High+4.1,Basin.Z-5.5+Saw),Measured.Z-Arm-.29)+Arm+Rest;
        Hold=Measured;Hold.Z+=Rest;
        Command=Current.GetRotation();
        ApproachTime=Grad=0.;
        Stage=Raise;Goal=Next;
        Paint->Field.Raise();
    };
    if(Here.Live() && (Stage==Free || Stage==Return || !Here.Same(Goal)))Begin(Here);
    else if(Here.Live())Goal=Here;
    if(!Mounted && Pressed && Here.Area==QWash::Sheet && Stage!=Return)
    {
        Mount(true);Notify(Fresh);
    }
    if(Stage!=Return && (Outside>.145 || Lowering) && Goal.Live())Begin(FAim());
    const auto Turn=[&](const FQuat& Q)
    {
        const double Angle=Command.AngularDistance(Q);
        if(Angle>8.35*Frame && Angle>1.e-7)Command=FQuat::Slerp(Command,Q,8.35*Frame/Angle).GetNormalized();
        else Command=Q;
    };
    auto Seek=[&](const FVector& P,double Rate)
    {
        Hold+=(P-Hold).GetClampedToMaxSize(Rate*Frame);
    };
    if(Stage==Raise)
    {
        Hold.Z=FMath::Clamp(LiftZ,Hold.Z-112.*Frame,Hold.Z+142.*Frame);
        if(Measured.Z>=LiftZ-Rest-.69)
        {
            Stage=Goal.Live()?Transit:Return;
            ApproachTime=0.;
        }
    }
    if(Stage==Return)
    {
        FRotator Flat=Wrist;
        if(Lowering)Flat=FRotator(0.,Wrist.Yaw,0.);
        Turn(Flat.Quaternion());
        if(Lowering)
        {
            // Level above the actual support before deferring to the
            // shared five-ray Enter controller. Keep its original centre.
            Hold.Z=LiftZ;
        }
        else
        {
            const bool Turned=Current.GetRotation().AngularDistance(Flat.Quaternion())<.14;
            FVector BackTo=Position;
            if(!Turned)BackTo.Z=FMath::Max(LiftZ,Position.Z);
            Seek(BackTo,155.);
            if(Turned && (Hold-Position).SizeSquared()<.36)Stage=Free;
        }
        ApproachTime+=Frame;
        if(ApproachTime>1.2 && !Lowering)Stage=Free;
    }
    else if(Stage==Transit || Stage==Approach || Stage==Writing)
    {
        const bool Wash=Goal.Area==QWash::Rinse;
        const bool Page=Goal.Area==QWash::Sheet;
        const auto HandAxis=(Goal.Normal+(Wash?FVector(0.,.095,0.):
            (Right*(Page?.283:.132)+Back*(Page?.188:.089)))).GetSafeNormal();
        const FQuat Inclined=FRotationMatrix::MakeFromYX(-HandAxis,Right).ToQuat();
        Turn(Inclined);
        const FVector Ideal=Goal.Point-Inclined.RotateVector(Tip[Pen]);
        const FVector At=Current.TransformPosition(Tip[Pen]);
        if(Stage==Transit)
        {
            Seek(FVector(Ideal.X,Ideal.Y,LiftZ),152.);
            if(FVector::DistSquared2D(Measured,Ideal)<.68*.68 && Current.GetRotation().AngularDistance(Inclined)<.095)
            {
                ApproachTime=0.;Stage=Approach;
            }
        }
        else
        {
            const bool Land=Pressed && Here.Same(Goal);
            const double Force=FMath::Clamp(Power/.228,0.,1.);
            const double Hover=Wash?5.64:1.48;
            const double Pad=Land?(Pen==QWash::Lead?.012:.006-.022*Force):Hover;
            const FVector Target=Ideal+Goal.Normal*Pad+FVector(0.,0.,Rest+(Land?Grad:0.));
            Seek(Target,Stage==Writing?94.:106.);
            if(Land && (At-Goal.Point).SizeSquared()<.44)Stage=Writing;
            if(!Land){Grad=0.;Stage=Approach;}
            if(Land && !Wash && Stage==Writing && FVector::DistSquared2D(At,Goal.Point)<.32*.32 &&
               C->GetPhysicsLinearVelocity().SizeSquared()<8.*8.)
            {
                // Compensate only for a small residual in the gravity spring.
                // Even at the limit the actual tip must pass contact tests.
                const double Error=FVector::DotProduct(At-Goal.Point,Goal.Normal)-Pad;
                Grad=FMath::Clamp(Grad-FMath::Clamp(Error,-.19,.19)*Frame*4.7,-.197,.173);
            }
        }
    }
    Position=Hold;Wrist=Command.Rotator();
}
void FQilanGouache::TouchPaper(int32 Pen,double Dt)
{
    auto& Art=Paint->Field;
    Touch=0;LastGap=0.;
    if(Pen<0 || Hands.Lower.Run || Lowering || !Hands.Mode || !Pressed || (!Mounted && Goal.Area==QWash::Sheet) ||
       Stage!=Writing || !Here.Same(Goal) || Dt<=0. || Dt>.14)
    {Art.Raise();Power=0.;return;}
    const auto* Tool=Hands.Items[Tools[Pen]].Shape.Get();
    if(!Tool){Art.Raise();return;}
    const auto Current=Tool->GetComponentTransform();
    const FVector Nib=Current.TransformPosition(Tip[Pen]);
    PointNow=Nib;
    const auto Axis=Current.GetRotation().GetAxisY();
    if(FVector::DotProduct(Axis,Goal.Normal)>-.72 || FVector::DistSquared(Nib,Here.Point)>4.5*4.5)
    {Art.Raise();Power=0.;return;}
    QWash::Trace Actual;
    int32 Exclude=INDEX_NONE;
    bool Hit=false;
    if(Goal.Area==QWash::Sheet)
    {
        Hit=Leaf.ContactAt(QGouache::Pt(Nib),Pen==QWash::Lead,Actual);
    }
    else if(Goal.Area==QWash::Rinse)
    {
        Hit=QWash::WashContact(QGouache::Pt(Nib-Basin),Actual);
    }
    else if((Goal.Area==QWash::Cake || Goal.Area==QWash::Well) && Shell.IsValid() && !Moving && Lid>.999)
    {
        const auto Body=Shell->GetComponentTransform();
        const FTransform Tray=Goal.Area==QWash::Well?Bend(Lid)*Body:Body;
        Hit=QWash::PaletteContact(QGouache::Pt(Tray.InverseTransformPosition(Nib)),Goal.Area,Goal.Index,Actual);
        Exclude=Tin;
    }
    LastGap=Actual.Gap;
    const FVector Eye=Hands.Owner.Lens->GetComponentLocation();
    if(!Hit || !Visible(Eye,Goal.Area==QWash::Rinse?FVector(Nib.X,Nib.Y,Basin.Z):Nib,
            Tools[Pen],Exclude,.174))
    {Art.Raise();Power=0.;return;}
    Power=FMath::Min(.39,Power+Dt);
    const float Ramp=FMath::Clamp(float(Power/.225),0.f,1.f);
    const float Speed=FMath::Clamp(float(Tool->GetPhysicsLinearVelocity().Size()/68.),0.f,1.f);
    const float Force=Actual.Zone==QWash::Sheet?(.26f+.69f*Ramp)*(.99f-Speed*.377f):.936f;
    Touch=Actual.Zone;
    const bool Applied=Art.Touch(Pen,Actual.Zone,Actual.Slot,float(Actual.U*QWash::Width),
        float(Actual.V*QWash::Height),Force,float(Dt));
    if(Applied)++Events;
    else if(Pen!=QWash::Lead && Art.Tips[Pen].Water<.043f)Notify(NeedsWater);
}
void FQilanGouache::Tick(double Delta)
{
    if(!Ready || Hands.TestingDrops)return;
    const double Dt=FMath::Clamp(Delta,0.,.1);
    if(Notice>0. && (Notice-=Dt)<=0.)Note=Quiet;
    if(Confirm>0.)Confirm-=Dt;
    if(Moving)Swing(Dt);
    // Never leave a deferred release locked by an overhang or obstruction.
    // Timeout does not force the item through the obstacle.
    if(Lowering && (Parking+=FMath::Clamp(Delta,0.,.25))>3.25)
    {
        const bool Unlatched=WaitMouse;
        Release();
        Hands.SetDownNotice(4);
        if(Unlatched)Hands.Unclasp();
    }
    if(Lowering && Stage==Return && IsTool(Hands.Holding))
    {
        auto* C=Hands.Items[Hands.Holding].Shape.Get();
        const bool Settled=C && C->GetUpVector().Z>.992 && C->GetPhysicsLinearVelocity().SizeSquared()<24.*24. &&
            C->GetPhysicsAngularVelocityInDegrees().SizeSquared()<41.*41.;
        if(Settled || ApproachTime>1.35)
        {
            const bool Unlatched=WaitMouse;
            Release();
            Hands.AskSetDown();
            if(Unlatched)Hands.Unclasp();
        }
    }
    // Slow renderers can still make contact. Cap the amount transferred
    // per sample, and break the stroke after a long pause.
    TouchPaper(Implement(Hands.Holding),Delta>.38?Delta:Dt);
    if(Events>0 || Mounted)Paint->Field.Advance(float(Dt));
    ShowPaint(Dt);
}
FString FQilanGouache::Status()const
{
    if(!Ready)return {};
    const int32 Body=Hands.Holding>=0?Hands.Holding:Hands.Picked;
    const int32 Pen=Implement(Body);
    const int32 Role=Hands.Button==Tab?4:Hands.Button==Catch || Owns(Body)?0:Pen>=0?Pen+1:-1;
    if(Role<0)return {};
    const auto& A=Paint->Field;
    const QWash::Brush* TipLoad=Pen>=0 && Pen<2?&A.Tips[Pen]:nullptr;
    const int32 Charge=TipLoad?FMath::RoundToInt(TipLoad->Load*100.f):0;
    const int32 Water=TipLoad?FMath::RoundToInt(TipLoad->Water*100.f):0;
    const auto Tone=QWash::ColourChip(TipLoad?TipLoad->Tone:QWash::Colour{},0);
    const int32 RGB=int32(Tone.R)*65536+int32(Tone.G)*256+int32(Tone.B);
    // role, lid, moving, pointer target, pan index, measured contact, pressure,
    // stroke count, painted mm, last swatch, pigment %, water %, advisory,
    // page (0 underlay/1 blank/2 used), revision, transfers, stage, gap mm,
    // actual nib world centimetres, coloured water %, mixed wells.
    return FString::Printf(TEXT(",\"paint\":[%d,%.3f,%d,%d,%d,%d,%d,%d,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,%.3f,%.3f,%.3f,%d,%d,%d,%d,%d]"),
        Role,Lid,int32(Moving),int32(Here.Area),Here.Index,Touch,int32(Pressed),A.Strokes,A.Distance,
        TipLoad?TipLoad->Swatch:-1,Charge,Water,int32(Note),Mounted?(A.Marked?2:1):0,A.Generation,Events,
        int32(Stage),LastGap*10.,PointNow.X,PointNow.Y,PointNow.Z,
        FMath::RoundToInt(A.Waterjar.Load*100.f),FMath::RoundToInt(A.Pool[0].Load*100.f),
        FMath::RoundToInt(A.Pool[1].Load*100.f),FMath::RoundToInt(A.Pool[2].Load*100.f),RGB);
}
FString FQilanGouache::Hint()const
{
    if(!Ready)return {};
    if(Hands.Button==Catch)return Lid>.99?TEXT("Fold the enamel lid"):TEXT("Open the watercolours");
    if(Hands.Button==Tab)return Confirm>0.?TEXT("Tap again for fresh paper"):TEXT("Paper tab");
    if(IsTool(Hands.Holding))return TEXT("V  Dip, mix or draw");
    return {};
}
