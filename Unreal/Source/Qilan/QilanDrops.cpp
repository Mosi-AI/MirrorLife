// Internal desktop QA. The drop fixtures are local files and cannot be
// selected through the public viewer, a data-channel message or a URL.
#include "QilanHandling.h"
#include "QilanEnvelope.h"
#include "QilanPawn.h"
#include "Engine/World.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// A development run can preview an edited world/collision pair. The named
// local folder is chosen once on startup, never through a viewer message.
FString FQilanHands::ContactDirectory()
{
#if !UE_BUILD_SHIPPING
    const TCHAR* Cmd=FCommandLine::Get();
    FString Name;
    if(!FCString::Strifind(Cmd,TEXT("PixelStreamingURL=")) &&
       !FCString::Strifind(Cmd,TEXT("PixelStreaming2URL=")) &&
       FParse::Value(Cmd,TEXT("MLWorld="),Name))
    {
        bool bValid=Name.Len()>0 && Name.Len()<=48;
        for(const TCHAR C:Name)
            bValid=bValid && ((C>='a' && C<='z') || (C>='A' && C<='Z') ||
                              (C>='0' && C<='9') || C=='_' || C=='-');
        if(bValid)
        {
            const FString Pair=FPaths::ProjectSavedDir()/TEXT("MirrorLife/Worlds")/Name;
            if(FPaths::FileExists(Pair/TEXT("world.json")) && FPaths::FileExists(Pair/TEXT("rigid.bin")))
            {
                UE_LOG(LogTemp,Display,TEXT("MIRRORLIFE_WORLD %s"),*Name);
                return Pair;
            }
        }
        UE_LOG(LogTemp,Error,TEXT("MLWorld requires a named world.json and rigid.bin pair in Saved/MirrorLife/Worlds. Using the original home."));
    }
    FString Root;
    if(FParse::Param(Cmd,TEXT("nullrhi")) && FCString::Strifind(Cmd,TEXT("QDropTest=")) &&
        !FCString::Strifind(Cmd,TEXT("PixelStreamingURL=")) && FParse::Value(Cmd,TEXT("QTestSite="),Root))
        return Root;
#endif
    return FPaths::ProjectContentDir()/TEXT("QilanData");
}

void FQilanHands::SetupDrops()
{
#if !UE_BUILD_SHIPPING
    FString File;
    if(!FParse::Value(FCommandLine::Get(),TEXT("QDropTest="),File) ||
       FCString::Strifind(FCommandLine::Get(),TEXT("PixelStreamingURL="))!=nullptr)return;
    FString Source;
    TSharedPtr<FJsonObject> Data;
    if(!FFileHelper::LoadFileToString(Source,*File) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),Data) || !Data ||
        Data->GetStringField(TEXT("unit"))!=TEXT("metre"))
    {
        UE_LOG(LogTemp,Error,TEXT("QILAN_DROPS failed to read metric tests"));
        FPlatformMisc::RequestExit(false);return;
    }
    auto Load=[&](const TCHAR* Key,TArray<FDrop>& Out)
    {
        if(!Data->HasField(Key))return;
        for(const auto& Row:Data->GetArrayField(Key))
        {
            const auto& Values=Row->AsObject();
            const FString ID=Values->GetStringField(TEXT("id"));
            const int32 Index=Items.IndexOfByPredicate([&](const FRigid& R){return R.ID==ID;});
            if(Index<0){UE_LOG(LogTemp,Error,TEXT("QILAN_DROPS missing %s"),*ID);continue;}
            const auto Point=[&](const TCHAR* Field)
            {
                const auto& P=Values->GetArrayField(Field);
                return FVector(P[0]->AsNumber(),P[1]->AsNumber(),P[2]->AsNumber())*100.;
            };
            FDrop& T=Out.AddDefaulted_GetRef();
            T.Index=Index;T.Zone=Values->GetStringField(TEXT("zone"));
            T.Yaw=Values->GetNumberField(TEXT("yaw"));
            T.Floor=Values->GetNumberField(TEXT("floor"))*100.;
            T.Start=Point(TEXT("start"));T.Target=Point(TEXT("target"));
            const double Adjustment=Items[Index].Half.Z-Point(TEXT("half")).Z;
            T.Start.Z+=Adjustment;
            T.Target.Z+=Adjustment;
        }
    };
    if(Data->HasField(TEXT("lifts")))
    {
        for(const auto& Entry:Data->GetArrayField(TEXT("lifts")))
        {
            const FString ID=Entry->AsString();
            const int32 Index=Items.IndexOfByPredicate([&](const FRigid& R){return R.ID==ID;});
            if(Index>=0)ProbeLifts.Add(Index);
            else UE_LOG(LogTemp,Error,TEXT("No lift fixture for %s"),*ID);
        }
    }
    if(Data->HasField(TEXT("runners")))
    {
        for(const auto& Entry:Data->GetArrayField(TEXT("runners")))
        {
            const FString ID=Entry->AsString();
            const int32 Index=Items.IndexOfByPredicate([&](const FRigid& V){return V.ID==ID;});
            if(Index>=0 && Joints.IsValidIndex(Items[Index].HomeTray))TraySamples.Add(Index);
            else UE_LOG(LogTemp,Error,TEXT("Invalid shelf for %s"),*ID);
        }
    }
    Load(TEXT("drops"),Drops);
    Load(TEXT("extra"),Checks);
    TestingDrops=true;
    UE_LOG(LogTemp,Display,TEXT("QILAN_DROPS begin=%d checks=%d"),Drops.Num(),Checks.Num());
#endif
}

void FQilanHands::MeasureDrops(double Dt)
{
#if !UE_BUILD_SHIPPING
    static const bool Detailed=FParse::Param(FCommandLine::Get(),TEXT("QDropTrace"));
    const double SettleTime=Detailed?8.0:3.5;
    if(++DropFrame<7)return;
    if(!ProbeLifts.IsEmpty() && MeasureLifts())return;
    if(!TraySamples.IsEmpty())
    {
        MeasureTray(Dt);
        if(TraySamples.IsEmpty())TraySeconds=0.;
        return;
    }
    if(DropStep<0)
    {
        // The final runner reports at full extension. Wait for the normal
        // hand/joinery update to finish its return before teleporting fixtures.
        for(const auto& J:Joints)
        {
            if(J.Tray.IsEmpty() || (J.Target==0. && J.U<=0.))continue;
            if((TraySeconds+=Dt)>3.5)
            {
                UE_LOG(LogTemp,Error,TEXT("QILAN_DROPS tray not closed %s U=%.5f target=%.5f"),*J.ID,J.U,J.Target);
                TestingDrops=false;
                FPlatformMisc::RequestExit(false);
            }
            return;
        }
        TraySeconds=0.;
        for(FDrop& D:Drops)
        {
            FRigid& V=Items[D.Index];
            auto* C=V.Shape.Get();
            C->SetWorldLocationAndRotation(D.Start,FRotator(0.,D.Yaw,0.),false,nullptr,ETeleportType::TeleportPhysics);
            Simulate(V);
            C->SetPhysicsLinearVelocity(FVector::ZeroVector);
            C->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        }
        DropTime=0.;DropStep=0;return;
    }
    DropTime+=Dt;++DropStep;
    for(FDrop& D:Drops)
    {
        FRigid& V=Items[D.Index];
        const auto* C=V.Shape.Get();
        const FVector P=C->GetComponentLocation();
        const auto* PShape=Cast<UQilanEnvelope>(C);
        const double Height=PShape ? PShape->LowerExtent() :
            FVector::DotProduct(C->GetComponentQuat().UnrotateVector(FVector::UpVector).GetAbs(),C->GetScaledBoxExtent());
        const double Base=P.Z-Height-D.Floor;
        D.Lowest=FMath::Min(D.Lowest,Base);
        const double Speed=C->GetPhysicsLinearVelocity().Size();
        D.MaxSpeed=FMath::Max(D.MaxSpeed,Speed);
        if(D.First<0. && Base<.15)D.First=DropTime;
        if(Detailed && (DropStep==1 || DropTime<1.8 || DropStep%6==0 || DropTime>=SettleTime))
        {
            const FQuat Rot=C->GetComponentQuat();
            UE_LOG(LogTemp,Display,TEXT("QILAN_TRAJECTORY %s %s %.5f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f"),
                *V.ID,*D.Zone,DropTime,P.X*.01,P.Y*.01,P.Z*.01,Rot.X,Rot.Y,Rot.Z,Rot.W,Base*10.,Speed);
        }
        if(DropTime<SettleTime)continue;
        const FVector Centre=C->GetComponentTransform().InverseTransformPosition(C->GetCenterOfMass());
        UE_LOG(LogTemp,Display,TEXT("QILAN_CONTACT %s %s first=%.4f lowMM=%.4f endMM=%.4f dzMM=%.3f xyMM=%.3f cms=%.4f peak=%.2f kg=%.4f z=%.5f x=%.6f y=%.6f comError=%.6f tilt=%.2f"),
            *V.ID,*D.Zone,D.First,D.Lowest*10.,Base*10.,(P.Z-D.Target.Z)*10.,FVector::Dist2D(P,D.Target)*10.,
            Speed,D.MaxSpeed,C->GetMass(),P.Z*.01,P.X*.01,P.Y*.01,FVector::Distance(Centre,V.MassShift)*10.,
            FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(C->GetUpVector().Z,-1.,1.))));
    }
    if(DropTime<SettleTime)return;
    for(const auto& D:Drops)Reset(Items[D.Index]);
    Drops.Reset();
    if(!Checks.IsEmpty())
    {
        Drops.Add(Checks[0]);
        Checks.RemoveAt(0);
        DropStep=-1;
        return;
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_DROPS complete frames=%d"),DropFrame);
    TestingDrops=false;
    FPlatformMisc::RequestExit(false);
#endif
}


#if !UE_BUILD_SHIPPING
// Time initial contact without the browser, renderer or transport. Each lift
// starts on the actual saucer or cradle and uses the normal spring handle.
// Wall time includes Chaos substeps between ticks. The swept target and the
// first motion frame are measured separately.
void FQilanHands::MeasureTray(double Dt)
{
    // A loose object in the real pull-out, before any floor trials.
    // The normal guarded runner integrates its own stroke on this frame.
    auto& V=Items[TraySamples[0]];
    auto& J=Joints[V.HomeTray];
    auto* C=V.Shape.Get();
    TraySeconds+=Dt;
    if(TrayStep==0)
    {
        J.Target=1.;TrayStep=1;TraySeconds=TrayTilt=TraySlip=TrayRest=0.;
        return;
    }
    if(TrayStep==1 && J.U==1.)
    {
        Simulate(V);
        C->WakeAllRigidBodies();
        TrayStep=2;TraySeconds=0.;
    }
    if(TrayStep>=2)
    {
        const auto Home=V.Home*J.Turn(J.U);
        const double Error=10.*FVector::Dist(C->GetComponentLocation(),Home.GetLocation());
        const double Angle=FMath::RadiansToDegrees(C->GetComponentQuat().AngularDistance(Home.GetRotation()));
        TraySlip=FMath::Max(TraySlip,Error);
        TrayTilt=FMath::Max(TrayTilt,Angle);
        if(TrayStep==2)TrayRest=TraySlip;
        if(J.U==J.Target && TraySeconds>(TrayStep==2?.63:1.42))
        {
            ++TrayStep;TraySeconds=0.;
            if(TrayStep<7)J.Target=(TrayStep%2)?0.:1.;
        }
    }
    if(TrayStep>=7 || TraySeconds>3.5)
    {
        UE_LOG(LogTemp,Display,TEXT("QILAN_TRAY_TEST %s completed=%d restMM=%.4f deltaMM=%.4f angle=%.4f end=%.4f"),
            *V.ID,int32(TrayStep>=7),TrayRest,TraySlip,TrayTilt,J.U);
        Reset(V);J.Target=0.;
        TraySamples.RemoveAt(0);TrayStep=0;
    }
}

bool FQilanHands::MeasureLifts()
{
    const int32 Index=ProbeLifts[0];
    auto& V=Items[Index];
    auto* C=V.Shape.Get();
    check(C && Hand.IsValid());
    // Desktop-only fitted socket stress. Replay a real lift, lateral movement,
    // centring approach and release, using the live guide, convex sweeps and
    // Chaos hand. This test never directly positions a held body.
    static const bool SocketPass=FParse::Param(FCommandLine::Get(),TEXT("QSeatProbe"));
    if(SocketPass && FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
    {
        const FVector Rest=V.Home.GetLocation();
        const double Dt=FMath::Clamp(double(Owner.GetWorld()->GetDeltaSeconds()),.001,.25);
        int32 Profile=0;
        FParse::Value(FCommandLine::Get(),TEXT("QSeatGains="),Profile);
        if(!ProbeFrame)
        {
            ProbeTime=0.;PeakMs=0.;MotionAt=-1.;PeakSweep=0.;LastMs=0.;
            Direction=(Rest-Owner.GetActorLocation()).GetSafeNormal();
            TestingDrops=false;Mode=true;Picked=Index;
            Grab(Index);
            TestingDrops=true;Mode=false;Picked=-1;
            check(Pickup.Active);
            if(Profile>0)
            {
                const float Omega=62.f+Profile*18.f;
                auto* H=Hand.Get();
                H->SetLinearStiffness(Omega*Omega);
                H->SetLinearDamping(1.87f*Omega);
                H->SetAngularStiffness(Omega*Omega*.72f);
                H->SetAngularDamping(1.68f*Omega);
            }
        }
        const double Hold=.08+.11*((ProbeLifts.Num()/2)%5);
        const double T=ProbeTime-Hold;
        const FVector P=C->GetComponentLocation(),Delta=P-Rest;
        const double Angle=FMath::RadiansToDegrees(V.Home.GetRotation().AngularDistance(C->GetComponentQuat()));
        if(T>=0. && T<1.35)
        {
            PeakMs=FMath::Max(PeakMs,Delta.Z*10.);
            if(MotionAt<0. && Delta.Z>V.HomeLift)MotionAt=T;
            PeakSweep=FMath::Max(PeakSweep,Delta.Size2D()*10.);
        }
        if(T>=2.6 && Holding>=0)Release(false);
        if(Holding>=0)
        {
            const FVector Asked=(T<0. || T>=1.35)?Rest:Rest+FVector(.0,4.023,4.908);
            FVector Goal;
            Pickup.Filter(P,Asked,0.,Dt,Goal);
            Blocked=false;
            MoveGrip(Goal,V.Home.Rotator());
            if(FParse::Param(FCommandLine::Get(),TEXT("QSeatTrace")) && T>=-.08 && T>=LastMs)
            {
                FVector Aim;
                FRotator A;
                Hand->GetTargetLocationAndRotation(Aim,A);
                const FVector Kept=Aim-V.Home.GetRotation().RotateVector(GripArm)-Rest;
                UE_LOG(LogTemp,Display,TEXT("QILAN_PIN %s t=%.3f req=%.3f tgt=%.3f pos=[%.3f,%.3f,%.3f] deg=%.4f vz=%.3f axis=%d blocked=%d"),
                    *V.ID,T,(Goal.Z-Rest.Z)*10.,Kept.Z*10.,Delta.X*10.,Delta.Y*10.,Delta.Z*10.,
                    Angle,C->GetPhysicsLinearVelocity().Z,int32(Pickup.Axial()),int32(Blocked));
                LastMs=T+(T<.52?.019:.094);
            }
        }
        if(T>=4.6)
        {
            UE_LOG(LogTemp,Display,TEXT("QILAN_SOCKET %s hold=%.3f rise=%.3f slide=%.3f exit=%.4f drift=%.3f speed=%.4f deg=%.3f"),
                *V.ID,Hold,PeakMs,PeakSweep,MotionAt,Delta.Size()*10.,C->GetPhysicsLinearVelocity().Size(),Angle);
            Reset(V);
            ProbeLifts.RemoveAt(0);ProbeFrame=0;
            if(ProbeLifts.IsEmpty())FPlatformMisc::RequestExit(false);
            return true;
        }
        ProbeTime+=Dt;++ProbeFrame;
        return true;
    }
    const double Start=FPlatformTime::Seconds();
    if(ProbeFrame==0)
    {
        ProbeStart=Start;
        Grab(Index);
        ProbeTime=FPlatformTime::Seconds()-Start;
        PeakMs=PeakSweep=0.;MotionAt=-1.;
    }
    else
    {
        PeakMs=FMath::Max(PeakMs,(Start-LastMs)*1000.);
        if(MotionAt<0. && FVector::Dist(C->GetComponentLocation(),V.Home.GetLocation())>1.)
            MotionAt=1000.*(Start-ProbeStart);
    }
    if(ProbeFrame>=26)
    {
        const double Rise=C->GetComponentLocation().Z-V.Home.GetLocation().Z;
        UE_LOG(LogTemp,Display,TEXT("QILAN_LIFT_TEST %s initMs=%.3f motionMs=%.3f peakMs=%.3f sweepMs=%.3f riseMM=%.3f"),
            *V.ID,1000.*ProbeTime,MotionAt,PeakMs,PeakSweep,Rise*10.);
        Release(false);
        Reset(V);
        ProbeLifts.RemoveAt(0);ProbeFrame=0;
        return true;
    }
    const double T0=FPlatformTime::Seconds();
    const FVector Destination=V.Home.GetLocation()+FVector(0.,0.,7.84);
    MoveGrip(Destination,V.Home.Rotator());
    PeakSweep=FMath::Max(PeakSweep,(FPlatformTime::Seconds()-T0)*1000.);
    LastMs=Start;
    ++ProbeFrame;
    return true;
}
#endif

