#include "QilanCue.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "UnrealClient.h"

namespace QCueRoom {
    inline FVector At(QSlate::V XY,double Z){
        return FVector((QSlate::OriginX+XY.X)*100.,(QSlate::OriginY+XY.Y)*100.,(QSlate::Bed+Z)*100.);
    }
    inline QSlate::V3 Local(FVector V){
        return {{V.X*.01-QSlate::OriginX,V.Y*.01-QSlate::OriginY},V.Z*.01-QSlate::Bed};
    }
    inline FVector To(QSlate::V3 V){return At(V.XY,V.Z);}
    inline FQuat Rot(QSlate::Q A){return FQuat(A.X,A.Y,A.Z,A.W).GetNormalized();}
    inline int32 BallSlot(const FString& Key){
        if(Key.Len()!=6||!Key.StartsWith(TEXT("Ball"),ESearchCase::CaseSensitive))return -1;
        if(Key[4]<'0'||Key[4]>'1'||Key[5]<'0'||Key[5]>'9')return -1;
        const int32 I=(Key[4]-'0')*10+Key[5]-'0';return I<16?I:-1;
    }
}
bool FQilanCue::Attach(const FString& Name,UStaticMeshComponent* Mesh)
{
    const int32 Id=Name==TEXT("Shaft")?Shaft:Name==TEXT("Axis")?Axis:Name==TEXT("Object")?ObjectRay:
        Name==TEXT("Rebound")?Rebound:Name==TEXT("Ghost")?Disk:Name==TEXT("Place")?Target:QCueRoom::BallSlot(Name);
    if(!Mesh||Id<0||Id>=Slots||Parts[Id].Mesh.IsValid())return false;
    Parts[Id].Mesh=Mesh;Parts[Id].Dock=Mesh->GetComponentTransform();
    Mesh->SetAffectDistanceFieldLighting(false);
    if(Id>Shaft){
        Mesh->SetCastShadow(false);
        Mesh->SetVisibleInRayTracing(false);
        Show(Id,false);
    }
    return true;
}
bool FQilanCue::Setup()
{
    int32 Found=0;
    for(auto& P:Parts)Found+=int32(P.Mesh.IsValid());
    if(!Found)return true; // Earlier or exterior-only scene files have no table.
    if(Found!=Slots||!Owner.Site||!Owner.Hands)return false;
    for(int32 I=0;I<16;++I){
        const auto& A=Screen.Game.D.Balls[I];
        const FVector P=QCueRoom::At(A.P,A.Z);
        if(!P.Equals(Parts[I].Dock.GetLocation(),.026))return false;
        // Kinematic receivers for independent household props. The balls
        // themselves use one authoritative fixed-step contact simulation.
        auto* C=NewObject<USphereComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Movable);
        C->SetupAttachment(Owner.Site->GetRootComponent());
        C->SetRelativeLocation(P);
        C->InitSphereRadius(float(QSlate::Radius*100.));
        C->SetCanEverAffectNavigation(false);
        C->SetGenerateOverlapEvents(false);
        C->SetHiddenInGame(true);C->SetVisibility(false);
        C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        C->SetCollisionObjectType(ECC_WorldDynamic);
        C->SetCollisionResponseToAllChannels(ECR_Ignore);
        C->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
        C->RegisterComponent();Guards[I]=C;
    }
    Ready=true;Present();
    UE_LOG(LogTemp,Display,TEXT("QILAN_CUE balls=16 guides=5 edges=%d"),QSlate::Shape().Number);
    return true;
}
bool FQilanCue::Close()const
{
    if(!Ready||!Owner.Lens||Owner.bSeated||Owner.InsideCar()||Owner.QueuedStation>=0)return false;
    const auto E=QCueRoom::Local(Owner.GetActorLocation());
    return E.Z>.06&&E.Z<2.38&&std::abs(E.XY.X)<2.83&&std::abs(E.XY.Y)<3.52;
}
bool FQilanCue::Clear()const
{
    const FVector Centre=QCueRoom::At({},.157);
    for(const auto& Body:Owner.Hands->Items){
        const auto* Mesh=Body.Shape.Get();
        if(!Mesh||!Mesh->IsRegistered()||Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        const FVector Delta=(Mesh->Bounds.Origin-Centre).GetAbs();
        const FVector Half=Mesh->Bounds.BoxExtent;
        if(Delta.X<82.+Half.X&&Delta.Y<145.+Half.Y&&Delta.Z<17.3+Half.Z)return false;
    }
    return true;
}
int32 FQilanCue::Select(const FVector& Eye,const FVector& Direction,double& Distance)const
{
    if(!Close()||Playing())return -1;
    double Span=Distance*.01;
    const int32 Code=QSlate::Touch(Screen.Game.D,QCueRoom::Local(Eye),{{Direction.X,Direction.Y},Direction.Z},Span);
    if(Code>=0)Distance=Span*100.;
    return Code;
}
double FQilanCue::Aspect()const
{
    const auto* View=Owner.GetWorld()->GetGameViewport();
    const auto Size=View&&View->Viewport?View->Viewport->GetSizeXY():FIntPoint(16,9);
    return Size.X>0&&Size.Y>0?double(Size.X)/Size.Y:16./9.;
}
bool FQilanCue::Press(int32 Key)
{
    if(!IsKey(Key)||!Close()||Playing()||!Owner.Hands)return false;
    auto& H=*Owner.Hands;
    if(!H.Mode||H.TestingDrops||H.Holding>=0||H.FetchNext||H.Lower.Run||H.Button!=Key||
       H.Pull.Active()||Owner.Leap>.15f)return false;
    // The hand selector already rejected all earlier solids, panels,
    // carried articles and portals. Check the actual pointing ray again.
    double Distance=218.;
    if(Select(Owner.Lens->GetComponentLocation(),H.Direction,Distance)!=Key)return false;
    return BeginGame();
}
bool FQilanCue::StartAtMark()
{
    // Only the measured starting mark offers a direct key. Anywhere else use the hand selector.
    if(!Close()||Playing()||!Owner.Hands||Owner.Hands->Busy()||Owner.Leap>.15f)return false;
    const FVector E=Owner.GetActorLocation();
    if(FVector::Dist2D(E,QCueRoom::At({0.,-2.426},.641))>18.)return false;
    const FVector ToCloth=QCueRoom::At({0.,-1.},0.)-E;
    double Span=218.;
    if(Select(E,ToCloth.GetSafeNormal(),Span)<0)return false;
    return BeginGame();
}
bool FQilanCue::BeginGame()
{
    if(!Clear()){Screen.Refuse(1);Owner.NextSignal=0.;return false;}
    auto& H=*Owner.Hands;
    ReturnLens=Owner.Lens->GetRelativeTransform();OriginalFov=Owner.Lens->FieldOfView;
    StartStation=Owner.Station;
    H.Leave();
    Owner.RemoteMotion=Owner.VelocityInput=FVector::ZeroVector;
    Owner.PendingLook=FVector2D::ZeroVector;
    Screen.Enter();Screen.Tick(0.,Aspect());
    CheckDelay=.21;NativeClick=false;
    Camera();Present();Owner.NextSignal=0.;
    return true;
}
void FQilanCue::Camera()
{
    const auto& V=Screen.Frame;
    const FVector Eye=QCueRoom::To(V.Eye);
    const FRotator Aim=V.Low?(QCueRoom::To(V.Target)-Eye).Rotation():FRotator(-90.,0.,0.);
    Owner.Lens->SetWorldLocationAndRotation(Eye,Aim,false,nullptr,ETeleportType::TeleportPhysics);
    Owner.Lens->SetFieldOfView(float(V.Fov));
}
void FQilanCue::Leave()
{
    if(StartStation<0)return;
    Screen.Exit();StartStation=-1;
    if(Owner.Lens){
        Owner.Lens->SetRelativeTransform(ReturnLens,false,nullptr,ETeleportType::TeleportPhysics);
        Owner.Lens->SetFieldOfView(OriginalFov);
    }
    Owner.RemoteMotion=Owner.VelocityInput=FVector::ZeroVector;
    Owner.PendingLook=FVector2D::ZeroVector;
    NativeClick=false;Owner.NextSignal=0.;
    Present();
}
void FQilanCue::Reset()
{
    if(!Ready)return;
    Leave();Screen.Reset();Present();
}
bool FQilanCue::Input(const FString& Op)
{
    if(!Op.StartsWith(TEXT("cue_"),ESearchCase::CaseSensitive)||Op.Len()>30)return false;
    if(!Playing()||!Close()||Owner.Station!=StartStation)return false;
    // Never promote arbitrary browser text to a ray hit.
    char Key[27]{};
    for(int32 I=4;I<Op.Len();++I){
        const auto C=Op[I];
        if(!((C>='a'&&C<='z')||(C>='0'&&C<='9')||C=='_'))return false;
        Key[I-4]=char(C);
    }
    if(Op==TEXT("cue_down")&&!Clear()){
        Screen.Refuse(1);Leave();return true;
    }
    const int Before=Screen.Game.Stamp;
    const bool Done=Screen.Action(std::string_view(Key));
    if(!Screen.Open)Leave();
    else if(Done||Before!=Screen.Game.Stamp){
        Dirty=true;
        Owner.NextSignal=0.;
    }
    return Done;
}
void FQilanCue::Show(int32 Id,bool Value)
{
    auto& P=Parts[Id];
    if(P.Visible==Value)return;
    if(auto* M=P.Mesh.Get()){
        M->SetVisibility(Value,true);M->SetHiddenInGame(!Value,true);
    }
    P.Visible=Value;
}
void FQilanCue::Place(int32 Id,const FTransform& T)
{
    if(auto* M=Parts[Id].Mesh.Get()){
        Show(Id,true);
        if(!M->GetComponentTransform().Equals(T,1.e-7))
            M->SetWorldTransform(T,false,nullptr,ETeleportType::TeleportPhysics);
    }
}
void FQilanCue::LineMesh(int32 Id,QSlate::V P,QSlate::V N,double LengthM)
{
    if(LengthM<.004||N.Len2()<.75){Show(Id,false);return;}
    const FVector D(N.X,N.Y,0.);
    const FTransform T(D.Rotation(),QCueRoom::At(P,.00191),FVector(LengthM,1.83,1.));
    Place(Id,T);
}
void FQilanCue::AimGeometry()
{
    using namespace QCueRoom;
    const auto& G=Screen.Game;
    const bool PlayingHere=Playing(),Placement=PlayingHere&&G.State==QSlate::Phase::Place;
    const bool Stick=PlayingHere&&G.CueVisible()&&G.Shaft.Valid;
    if(!PlayingHere)Place(Shaft,Parts[Shaft].Dock);
    else if(Stick||(PlayingHere&&G.Following())){
        const auto& A=G.Shaft;
        const FVector Back(A.Rear.X,A.Rear.Y,A.Slope);
        const FVector Butt=At(A.Tip,A.Z)+Back*(100.*(QSlate::Length+G.Gap()));
        Place(Shaft,FTransform(FQuat::FindBetweenNormals(FVector::UpVector,-Back),Butt));
    }else Show(Shaft,false);
    if(Placement)Place(Target,FTransform(At(G.D.Balls[0].P,.0021)));else Show(Target,false);
    if(!Stick||!Screen.Guidance||G.State==QSlate::Phase::Swing){
        for(int32 I=Axis;I<=Disk;++I)Show(I,false);
        return;
    }
    const auto Route=G.Path();
    const auto& H=Route.Cue;
    const auto P=G.D.Balls[0].P;
    const double Rad=QSlate::Radius;
    LineMesh(Axis,P+Route.Axis*(Rad+.001),Route.Axis,H.T-2.*Rad-.002);
    const bool Ball=H.Ball>0;
    if(Ball){
        Place(Disk,FTransform(At(Route.Ghost,.0021)));
        LineMesh(ObjectRay,G.D.Balls[H.Ball].P+Route.To*(Rad+.003),Route.To,
            std::min(.457,Route.Object.T-Rad-.012));
    }else{Show(Disk,false);Show(ObjectRay,false);}
    const double Run=Ball?.133:.285;
    if(H.Drop>=0||Route.After.Len2()<.9){Show(Rebound,false);return;}
    const auto Second=G.D.Cast(Route.Ghost+Route.After*.002,Route.After,0);
    LineMesh(Rebound,Route.Ghost+Route.After*(Rad+.002),Route.After,
        std::min(Run,Second.T-Rad-.003));
}
void FQilanCue::Present()
{
    if(!Ready)return;
    for(int32 I=0;I<16;++I){
        const auto& A=Screen.Game.D.Balls[I];
        const FVector P=QCueRoom::At(A.P,A.Z);
        Place(I,FTransform(QCueRoom::Rot(A.Rotation),P));
        if(auto* C=Guards[I].Get()){
            if(!C->GetComponentLocation().Equals(P,.0001))
                C->SetWorldLocation(P,false,nullptr,ETeleportType::TeleportPhysics);
        }
    }
    AimGeometry();Dirty=false;
}
void FQilanCue::Tick(double Dt)
{
    if(!Ready)return;
    if(Playing()&&(!Close()||StartStation!=Owner.Station||
       (Owner.bStreaming&&(Owner.bIdleStream||!Owner.bViewerConfirmed))))Leave();
    if(Playing()&&(CheckDelay-=Dt)<=0.){
        CheckDelay=.285;
        if(!Clear()){Screen.Refuse(1);Leave();}
    }
    const bool Active=Playing();
    const auto Previous=Screen.Game.State;
    const int Before=Screen.Game.Stamp;
    const bool Rolling=Screen.Game.Locked();
    if(!Active&&!Rolling&&!Screen.Block&&!Dirty)return;
    Screen.Tick(Dt,Active?Aspect():16./9.);
    if(Active)Camera();
    if(Dirty||Rolling||Screen.Game.State!=Previous||Screen.Game.Stamp!=Before||
       Screen.Game.State==QSlate::Phase::Draw)Present();
    if(Screen.Game.State!=Previous)Owner.NextSignal=0.f;
}

void FQilanCue::Native(APlayerController* PC)
{
    if(!Playing()||!PC||Owner.bStreaming)return;
    auto Press=[PC](const FKey& K){return PC->WasInputKeyJustPressed(K);};
    if(Press(EKeys::Escape)||Press(EKeys::BackSpace)){Leave();return;}
    auto& G=Screen.Game;
    if(Press(EKeys::One))Input(TEXT("cue_new_0"));
    if(Press(EKeys::Two))Input(TEXT("cue_new_1"));
    if(Press(EKeys::Three))Input(TEXT("cue_new_2"));
    if(Press(EKeys::R))Input(FString::Printf(TEXT("cue_new_%d"),G.Rule.Mode));
    if(Press(EKeys::E))Input(TEXT("cue_eye"));
    if(Press(EKeys::H))Input(TEXT("cue_hint"));
    if(Press(EKeys::F))Input(TEXT("cue_put"));
    if(G.Robot()||G.Locked())return;
    if(G.State==QSlate::Phase::Aim||G.State==QSlate::Phase::Place){
        float X=0,Y=0;int32 W=0,H=0;
        PC->GetViewportSize(W,H);
        if(!Screen.Frame.Low&&PC->IsInputKeyDown(EKeys::LeftMouseButton)&&W>0&&H>0&&PC->GetMousePosition(X,Y)){
            const auto TargetPoint=Screen.Frame.Ray(double(X)/W,double(Y)/H);
            if(G.State==QSlate::Phase::Place)G.Place(TargetPoint,false);
            else G.Aim(TargetPoint-G.D.Balls[0].P,G.Offset);
            Dirty=true;
        }
        if(Press(EKeys::Enter))Input(TEXT("cue_ok"));
        if(G.State==QSlate::Phase::Aim){
            const int32 S=int32(Press(EKeys::Right))-int32(Press(EKeys::Left));
            if(S)Dirty=G.Aim(G.Look.Rotated(S*QSlate::Deg*.125),G.Offset)||Dirty;
            const double U=double(Press(EKeys::D))-double(Press(EKeys::A));
            const double V=double(Press(EKeys::W))-double(Press(EKeys::S));
            if(U||V)Dirty=G.Aim(G.Look,G.Offset+QSlate::V{.166*U,.166*V})||Dirty;
        }
    }
    // Start from a fresh edge. The click which entered the table cannot shoot.
    if(Press(EKeys::SpaceBar))NativeClick=Input(TEXT("cue_down"));
    if(PC->WasInputKeyJustReleased(EKeys::SpaceBar)&&NativeClick){
        NativeClick=false;
        const int32 P=FMath::Clamp(FMath::RoundToInt(G.Charge*1000.),1,1000);
        Input(FString::Printf(TEXT("cue_f_%d"),P));
    }
}
FString FQilanCue::Line()const
{
    const auto& G=Screen.Game;
    const TCHAR* Phase=G.State==QSlate::Phase::Place?TEXT("Click to place white - Enter to confirm"):
        G.State==QSlate::Phase::End?TEXT("Rack finished"):G.State==QSlate::Phase::Run?TEXT("In play"):
        G.Robot()?TEXT("Opponent aiming"):TEXT("Click aim, arrows trim, WASD spin, hold Space to shoot");
    if(Screen.ArmReset>=0)return TEXT("Press the same rack key again to restart. Backspace leaves the table.");
    if(G.State==QSlate::Phase::End)return FString::Printf(TEXT("Player %d wins. 1 practice / 2 local / 3 computer / Backspace leave"),G.Rule.Winner+1);
    return FString::Printf(TEXT("8-ball   P%d   %s   %d%%   1/2/3 mode   E view   H hint   Backspace leave"),
        G.Rule.Turn+1,Phase,int32(FMath::RoundToInt(G.Charge*100.)));
}
FString FQilanCue::Status()const
{
    if(!Ready)return TEXT("null");
    const auto& G=Screen.Game;
    const auto& S=G.D.Shot;
    const auto& R=G.Rule;
    const auto& C=G.D.Balls[0];
    const auto& E=G.LastSound;
    int32 Note=G.Pause>0.?int32(G.Hint):int32(R.Outcome);
    if(!Playing()&&!Close()&&!G.Locked())
        return FString::Printf(TEXT("{\"active\":0,\"near\":0,\"rack\":%d,\"shots\":%d}"),G.Round,G.Shots);
    FString Out=FString::Printf(TEXT("{\"active\":%d,\"near\":%d,\"mode\":%d,\"phase\":%d,\"turn\":%d,\"suit\":%d,\"won\":%d,\"score\":[%d,%d],\"open\":%d,\"head\":%d,\"bot\":%d,\"note\":%d,\"block\":%d,"),
        int32(Playing()),int32(Close()),R.Mode,int32(G.State),R.Turn,R.Group(),R.Winner,G.Wins[0],G.Wins[1],
        int32(R.Opening),int32(R.Behind),int32(G.Robot()),Note,Screen.Block);
    Out+=FString::Printf(TEXT("\"mask\":%d,\"want\":%d,\"pots\":%d,\"rails\":%d,\"first\":%d,\"shots\":%d,\"rack\":%d,\"placed\":%d,\"arm\":%d,\"step\":%d,\"reject\":%d,"),
        G.D.LiveMask(),R.Goals(G.D.LiveMask()),S.Sunk,S.Rails,S.First,G.Shots,G.Round,G.Placed,
        Screen.ArmReset,G.Stamp,G.Rejected);
    Out+=FString::Printf(TEXT("\"aim\":[%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%d,%.4f],\"ball\":[%.5f,%.5f],"),
        QSlate::AngleOf(G.Look)/QSlate::Deg,G.Offset.X,G.Offset.Y,G.Power,G.Charge,G.Shaft.Tilt/QSlate::Deg,
        int32(G.Shaft.Valid),G.Speed,C.P.X,C.P.Y);
    if(Playing()){
        const auto Relative=G.Shaft.English*(QSlate::TipImpact::MaxOffset*1000.);
        Out+=FString::Printf(TEXT("\"tip\":[%.3f,%.3f],"),Relative.X,Relative.Y);
    }
    const auto Route=Playing()&&G.CueVisible()?G.Path():QSlate::AimPath();
    Out+=FString::Printf(TEXT("\"guide\":[%d,%d,%d,%d],\"view\":[%d,%.6f,%.6f],\"chime\":[%d,%d,%d,%.3f,%.3f,%.3f"),
        int32(Screen.Guidance),Route.Cue.Ball,Route.Cue.Drop,Route.Object.Drop,int32(Screen.Frame.Low),
        Screen.Frame.Width,Screen.Frame.Height,G.SoundID,E.Kind,E.Index,E.Force,E.At.X,E.At.Y);
    // Keep the legacy six fields verbatim. One sequence number and at
    // most four packed transients, present only while at the table.
    if(Playing()||G.Locked()){
        const auto& Echo=G.D.Taps;
        Out+=FString::Printf(TEXT(",%d"),Echo.Serial);
        for(int32 I=0;I<Echo.Used;++I){
            const int32 Code=Echo.Pack(I);
            if(Code>=0)Out+=FString::Printf(TEXT(",%d"),Code);
        }
    }
    Out+=TEXT("],\"pos\":[");
    for(int32 I=0;I<16;++I){
        if(I)Out+=TEXT(",");
        const auto& B=G.D.Balls[I];
        Out+=FString::Printf(TEXT("[%.5f,%.5f,%.5f,%d]"),B.P.X,B.P.Y,B.Z,B.Hole);
    }
    return Out+TEXT("]}");
}
