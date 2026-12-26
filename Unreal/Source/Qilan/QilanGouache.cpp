#include "QilanGouache.h"
#include "QilanHandling.h"
#include "QilanPawn.h"
#include "QilanEnvelope.h"
#include "QilanGrip.h"
#include "QilanPortal.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "CollisionQueryParams.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHI.h"
#include "UObject/StrongObjectPtr.h"

namespace QGouache
{
    static QWash::Point Pt(const FVector& V){return {V.X,V.Y,V.Z};}
    static FVector World(const QWash::Point& P){return FVector(P.X,P.Y,P.Z);}
    static FVector Read(const TSharedPtr<FJsonValue>& Value)
    {
        const auto& A=Value->AsArray();
        return A.Num()==3?FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber())*100.:FVector::ZeroVector;
    }
    static QClear::V Vec(const FVector& V){return {V.X,V.Y,V.Z};}
    static QClear::OBB Bounds(const FTransform& T,FVector Half)
    {
        const auto Q=T.GetRotation();
        return {Vec(T.GetLocation()),Vec(Half),{Vec(Q.GetAxisX()),Vec(Q.GetAxisY()),Vec(Q.GetAxisZ())}};
    }
    static double RayBox(const FTransform& T,const FVector& C,const FVector& H,const FVector& Eye,const FVector& Ray)
    {
        const FVector A=T.InverseTransformPosition(Eye)-C,D=T.InverseTransformVectorNoScale(Ray);
        double Near=0.,Far=200.;
        for(int32 i=0;i<3;++i)
        {
            if(FMath::Abs(D[i])<1.e-8){if(FMath::Abs(A[i])>H[i])return 1.e6;continue;}
            const double a=(-H[i]-A[i])/D[i],b=(H[i]-A[i])/D[i];
            Near=FMath::Max(Near,FMath::Min(a,b));Far=FMath::Min(Far,FMath::Max(a,b));
            if(Near>Far)return 1.e6;
        }
        return Near;
    }
}
#include "QilanGouacheTint.inl"

FQilanGouache::FQilanGouache(FQilanHands& In):Hands(In){}
FQilanGouache::~FQilanGouache()=default;

bool FQilanGouache::Add(UPrimitiveComponent* Part,const TSharedPtr<FJsonObject>& Data)
{
    if(!Part || !Data->HasField(TEXT("gouache")))return false;
    const auto& A=Data->GetArrayField(TEXT("gouache"));
    if(A.IsEmpty())return false;
    const int32 Role=int32(A[0]->AsNumber());
    if(Role==0 && A.Num()==8)
    {
        CapCell=int32(A[1]->AsNumber());Pin=QGouache::Read(A[2]);
        Arc=FMath::DegreesToRadians(A[3]->AsNumber());
        LidLocal=Pin+QGouache::Read(A[4]);Half=QGouache::Read(A[5]);
        LidShare=A[6]->AsNumber()/FMath::Max(.001,A[7]->AsNumber());
        return false; // The original lower tin is still a graspable body.
    }
    if(Role>=4 && Role<=6 && A.Num()==2)
    {
        Tip[Role-4]=QGouache::Read(A[1]);
        return false;
    }
    if(Role==1)Cap.Add(Part);
    else if(Role==2 && A.Num()==6)
    {
        const auto& Z=A[5]->AsArray();
        if(int32(A[1]->AsNumber())!=QWash::Leaf::Cols || int32(A[2]->AsNumber())!=QWash::Leaf::Rows ||
           Z.Num()!=QWash::Leaf::Cols*QWash::Leaf::Rows)return false;
        Leaf.DU=QGouache::Pt(QGouache::Read(A[3]));
        Leaf.DV=QGouache::Pt(QGouache::Read(A[4]));
        for(int32 I=0;I<Z.Num();++I)Leaf.Z[I]=Z[I]->AsNumber()*100.;
        Sheet=Part;Stock.Add(Part);
    }
    else if(Role==3)Jar=Part;
    else if(Role==7)Stock.Add(Part);
    else return false;
    return true;
}
void FQilanGouache::Setup()
{
    auto Lookup=[this](const TCHAR* Name)
    {
        return Hands.Items.IndexOfByPredicate([Name](const auto& V){return V.ID==Name;});
    };
    Tin=Lookup(TEXT("NookPaintbox"));
    Tools[0]=Lookup(TEXT("NookWoodBrush"));
    Tools[1]=Lookup(TEXT("NookBlueBrush"));
    Tools[2]=Lookup(TEXT("NookPencil"));
    if(Tin<0 || Cap.IsEmpty() || CapCell<=0 || !Sheet.IsValid() || !Jar.IsValid() || !Leaf.Mount() ||
       Half.GetMin()<=0. || Arc<2.8 || Arc>3.14 || LidShare<=0. || LidShare>=.45)return;
    for(int32 I=0;I<3;++I)if(Tools[I]<0 || Tip[I].Y<8. || Tip[I].Y>10.)return;
    auto& V=Hands.Items[Tin];
    Shell=Cast<UQilanEnvelope>(V.Shape.Get());
    if(!Shell.IsValid() || Shell->CellCount()!=CapCell+1)return;
    IdleCOM=V.MassShift;
    for(auto& Ref:Cap)if(auto* C=Ref.Get())
    {
        C->AttachToComponent(Shell.Get(),FAttachmentTransformRules::KeepRelativeTransform);
        C->SetRelativeTransform(FTransform::Identity,false,nullptr,ETeleportType::TeleportPhysics);
    }
    Basin=Jar->GetComponentLocation();
    Leaf.Corner=QGouache::Pt(Sheet->GetComponentLocation());
    Mount(false);
    Ready=PaintSetup();
    UE_LOG(LogTemp,Display,TEXT("QILAN_GOUACHE ready=%d cells=%d nib=%d,%d,%d corner=%s bath=%s"),
        int32(Ready),CapCell+1,Tools[0],Tools[1],Tools[2],*QGouache::World(Leaf.Corner).ToString(),*Basin.ToString());
}
void FQilanGouache::Reset()
{
    if(!Ready)return;
    Release();
    Moving=LastOpen=false;Want=0.;Notice=Confirm=0.;Note=Quiet;
    if(!SetLid(0.))Notify(Obstructed);
    Paint->Field.Reset();
    Mount(false);SendColour();
    Events=0;
}
void FQilanGouache::Release()
{
    Pressed=Lowering=WaitMouse=false;
    Here=Goal=FAim();
    Outside=Grad=ApproachTime=Power=LastGap=Parking=0.;
    PointNow=FVector::ZeroVector;
    Touch=0;Stage=Free;
    if(Paint)Paint->Field.Raise();
}
int32 FQilanGouache::Implement(int32 Body)const
{
    if(Body>=0)for(int32 I=0;I<3;++I)if(Tools[I]==Body)return I;
    return INDEX_NONE;
}
void FQilanGouache::Notify(ENote Value)
{
    if(Note==Value && Notice>.47)return;
    Note=Value;Notice=Value==Replace?2.5:1.6;
    Hands.Owner.NextSignal=0.f;
}
FString FQilanGouache::Identifier(int32 Button)
{
    return Button==Catch?TEXT("NookLatch"):TEXT("NookDeckle");
}
FTransform FQilanGouache::Bend(double U)const
{
    const FQuat Rotation(FVector::ForwardVector,Arc*U);
    return FTransform(Rotation,Pin-Rotation.RotateVector(Pin));
}
FTransform FQilanGouache::BoxAt(const FTransform& Pose,double U)const
{
    const FTransform World=Bend(U)*Pose;
    return FTransform(World.GetRotation(),World.TransformPosition(LidLocal));
}
bool FQilanGouache::SetLid(double U)
{
    if(!Shell.IsValid())return false;
    if(U==Lid)return true;
    const FTransform T=Bend(U);
    if(!Shell->SetCellPose(CapCell,CapCell+1,T))return false;
    for(const auto& Ref:Cap)if(auto* C=Ref.Get())C->SetRelativeTransform(T,false,nullptr,ETeleportType::TeleportPhysics);
    Lid=U;
    auto& Item=Hands.Items[Tin];
    Item.MassShift=IdleCOM+(T.TransformPosition(LidLocal)-LidLocal)*LidShare;
    if(Item.Active)
    {
        Shell->SetCenterOfMass(FVector::ZeroVector);
        Item.NaturalCentre=Shell->GetComponentTransform().InverseTransformPosition(Shell->GetCenterOfMass());
        Shell->SetCenterOfMass(Item.MassShift-Item.NaturalCentre);
    }
    return true;
}
bool FQilanGouache::Wide(const UBoxComponent* B)const{return B && B==Shell.Get() && Extended(Tin);}
bool FQilanGouache::Allowed(const FTransform& Pose,double U)const
{
    const FTransform T=BoxAt(Pose,U);
    const auto Box=QGouache::Bounds(T,Half);
    const FVector P=T.GetLocation();
    for(const auto& Weak:Hands.Colliders)
    {
        const auto* Other=Weak.Get();
        if(!Other || Other==Shell.Get() || Other->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        if(FVector::DistSquared(P,Other->GetComponentLocation())>
           FMath::Square(Other->GetScaledBoxExtent().Size()+Half.Size()+.12))continue;
        if(QClear::clearance(Box,QGouache::Bounds(Other->GetComponentTransform(),Other->GetScaledBoxExtent()))<.024)return false;
    }
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(QilanGouacheLid),true);
    return !Hands.Owner.GetWorld()->OverlapBlockingTestByChannel(P,T.GetRotation(),ECC_Visibility,
        FCollisionShape::MakeBox(Half),Query);
}
bool FQilanGouache::Clear(const FTransform& Pose)const{return Lid<=0. || Allowed(Pose,Lid);}
void FQilanGouache::Extra(const FTransform& Pose,TArray<QClear::OBB>& Result)const
{
    if(Lid>0.)Result.Add(QGouache::Bounds(BoxAt(Pose,Lid),Half));
}
void FQilanGouache::Swing(double Delta)
{
    if(!Moving || !Shell.IsValid())return;
    const double Begin=Lid,End=FMath::Clamp(Want,Begin-Delta/.59,Begin+Delta/.59);
    // At 169 degrees, a full sweep is about 211 mm at the far edge.
    // Keep substeps shorter than the narrowest pencil and stop at contact.
    const int32 Steps=FMath::Max(1,FMath::CeilToInt(FMath::Abs(End-Begin)*124.));
    const auto Pose=Shell->GetComponentTransform();
    double Safe=Begin;
    for(int32 I=1;I<=Steps;++I)
    {
        const double Probe=I==Steps?End:FMath::Lerp(Begin,End,double(I)/Steps);
        if(!Allowed(Pose,Probe))break;
        Safe=Probe;
    }
    if(!SetLid(Safe) || Safe!=End)
    {
        Moving=false;Notify(Obstructed);
        return;
    }
    if(Lid==Want){Moving=false;Hands.Owner.NextSignal=0.f;}
}
bool FQilanGouache::Visible(const FVector& Eye,const FVector& To,int32 Skip,int32 Skip2,double Skin)const
{
    const FVector D=To-Eye;
    const double Len=D.Size();
    if(Len<11. || Len>168. || Hands.BehindLiftDoor(Eye,D/Len,Len))return false;
    const FVector Ray=D/Len,End=To-Ray*Skin,Mid=(Eye+To)*.5;
    // Query-enabled rigid cells and the actual static triangles are tested
    // separately. A physics-only wall or closed drawer must still occlude.
    const auto* Ex=Hands.Items.IsValidIndex(Skip)?Hands.Items[Skip].Shape.Get():nullptr;
    const auto* Ex2=Hands.Items.IsValidIndex(Skip2)?Hands.Items[Skip2].Shape.Get():nullptr;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(QilanPaintRay),true);
    FHitResult Hit;
    if(Hands.Owner.GetWorld()->LineTraceSingleByChannel(Hit,Eye,End,ECC_Visibility,Query))return false;
    for(const auto& Ref:Hands.Colliders)
    {
        auto* C=Ref.Get();
        if(!C || C==Ex || C==Ex2 || C->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        const FVector H=C->GetScaledBoxExtent();
        const double Radius=H.Size()+(Wide(C)?8.:0.);
        if(FVector::DistSquared(Mid,C->GetComponentLocation())>FMath::Square(Radius+.5*Len))continue;
        if(!Wide(C) && QGouache::RayBox(C->GetComponentTransform(),FVector::ZeroVector,H,Eye,Ray)>=Len-Skin)continue;
        if(!C->IsQueryCollisionEnabled() || C->LineTraceComponent(Hit,Eye,End,Query))return false;
    }
    if(Hands.Owner.Portals)
    {
        bool Blocked=false;
        Hands.Owner.Portals->Reach(Eye,End,Blocked);
        if(Blocked)return false;
    }
    return true;
}

void FQilanGouache::Select(const FVector& Eye,const FVector& Ray)
{
    if(!Ready || !Shell.IsValid() || Hands.Holding>=0 || Hands.FetchNext)return;
    if(Hands.Stowed!=Tin && FVector::DistSquared(Eye,Shell->GetComponentLocation())<175.*175.)
    {
        const auto T=BoxAt(Shell->GetComponentTransform(),Lid);
        // Keep the centre of a closed tin as the original grasp point.
        // The three shallow brass arcs identify the tab near its front edge.
        const FVector PickHalf(Lid>.05?6.72:2.49,Lid>.05?3.29:.791,Half.Z);
        const FVector CatchAt(0.,Lid>.05?0.:2.746,0.);
        const double D=QGouache::RayBox(T,CatchAt,PickHalf,Eye,Ray);
        if(D<157. && D<Hands.Distance+(Hands.Picked==Tin?.119:0.) &&
           Visible(Eye,Eye+Ray*D,Tin))
        {
            FHitResult Hit;
            if(!Shell->LineTraceComponent(Hit,Eye,Eye+Ray*D,FCollisionQueryParams::DefaultQueryParam) ||
               D*(1.-double(Hit.Time))<.131)
            {
                Hands.Picked=Hands.Panel=INDEX_NONE;
                Hands.Button=Catch;Hands.Distance=FMath::Min(D,Hands.Distance);return;
            }
        }
    }
    if(FVector::DistSquared(Eye,QGouache::World(Leaf.Corner))>184.*184.)return;
    QWash::Trace Hit;
    if(Leaf.Cast(QGouache::Pt(Eye),QGouache::Pt(Ray),Hit) && QWash::Leaf::Clip(Hit) &&
       Hit.Range<Hands.Distance && Visible(Eye,QGouache::World(Hit.Surface),INDEX_NONE,INDEX_NONE,.19))
    {
        Hands.Picked=Hands.Panel=INDEX_NONE;Hands.Distance=Hit.Range;Hands.Button=Tab;
    }
}

bool FQilanGouache::Toggle(int32 Button)
{
    if(!Ready || !Hands.Mode || Hands.TestingDrops || Hands.Lower.Run || Hands.FetchNext)return false;
    if(Button==Tab)
    {
        if(Hands.Button!=Tab || Hands.Holding>=0)return false;
        // The marked sheet is never lost to a stray click. A second
        // independent press on the cloth pull within 2.5 seconds is required.
        // A repeated packet cannot count as a second physical tap.
        if(Mounted && Paint->Field.Marked && Confirm>2.35)return true;
        if(Mounted && Paint->Field.Marked && Confirm<=0.)
        {
            Confirm=2.5;Notify(Replace);return true;
        }
        if(Mounted && !Paint->Field.Marked){Mount(false);Notify(Original);}
        else{Paint->Field.ReplaceSheet();Mount(true);Notify(Fresh);}
        Confirm=0.;
        return true;
    }
    if(!Shell.IsValid() || Hands.Stowed==Tin)return false;
    if(Hands.Holding>=0?!Owns(Hands.Holding):!(Owns(Hands.Picked) || Hands.Button==Catch))return false;
    const auto Eye=Hands.Owner.Lens->GetComponentLocation();
    if(!Visible(Eye,BoxAt(Shell->GetComponentTransform(),Lid).GetLocation(),Tin) &&
       !Visible(Eye,Shell->GetComponentLocation(),Tin))return false;
    if(Moving){Notify(LiftFirst);return true;}
    Want=Lid<=0.?1.:Lid>=1.?0.:(LastOpen?0.:1.);
    LastOpen=Want>0.;Moving=true;Note=Quiet;Notice=0.;
    Hands.Owner.NextSignal=0.f;
    return true;
}

FQilanGouache::FAim FQilanGouache::Aim(const FVector& Eye,const FVector& Ray,int32 Pen)const
{
    using namespace QGouache;
    FAim Best;
    if(Pen<0 || Pen>2 || Ray.Z>-.24)return Best;
    const int32 Held=Tools[Pen];
    QWash::Trace Trace;
    double Nearest=168.;
    auto Accept=[&](const FTransform& Base,QWash::Trace T,FVector Normal,int32 Skip2)
    {
        if(T.Range>=Nearest)return;
        const auto P=Base.TransformPosition(World(T.Surface));
        const FVector Verify=T.Zone==QWash::Rinse?P+FVector(0.,0.,.87):P;
        if(!Visible(Eye,Verify,Held,Skip2,.098))return;
        Best.Area=T.Zone;Best.Index=T.Slot;
        Best.Point=P;Best.Normal=Normal;Nearest=T.Range;
    };
    if(Leaf.Cast(Pt(Eye),Pt(Ray),Trace) && !QWash::Leaf::UnderTape(Trace))
        Accept(FTransform::Identity,Trace,FVector::UpVector,INDEX_NONE);
    if(Pen==QWash::Lead)return Best;
    if(QWash::WashAim(Pt(Eye-Basin),Pt(Ray),Trace))
        Accept(FTransform(Basin),Trace,FVector::UpVector,INDEX_NONE);
    if(!Moving && Lid>.999 && Shell.IsValid() && Hands.Stowed!=Tin &&
       Shell->GetUpVector().Z>.93 && Shell->GetPhysicsLinearVelocity().SizeSquared()<144.)
    {
        const FTransform Pose=Shell->GetComponentTransform();
        for(int32 Side=0;Side<2;++Side)
        {
            const bool Inner=Side!=0;
            const FTransform T=Inner?Bend(Lid)*Pose:Pose;
            const auto P=Pt(T.InverseTransformPosition(Eye));
            const auto D=Pt(T.InverseTransformVectorNoScale(Ray));
            if(!QWash::Palette(P,D,Inner,Trace))continue;
            const auto N=T.GetRotation().GetAxisZ()*(Inner?-1.:1.);
            if(N.Z<.78)continue;
            // The folded half itself can block a ray to its neighbour.
            FHitResult Prior;
            const FVector Pick=Eye+Ray*Trace.Range;
            if(Shell->LineTraceComponent(Prior,Eye,Pick,FCollisionQueryParams::DefaultQueryParam) &&
               Trace.Range*(1.-double(Prior.Time))>.274)continue;
            Accept(T,Trace,N,Tin);
        }
    }
    return Best;
}

bool FQilanGouache::Pressure(bool Down)
{
    if(!Ready || !IsTool(Hands.Holding))return false;
    if(Hands.Lower.Run || Lowering || !Hands.Mode)Down=false;
    if(Down==Pressed)return true;
    Pressed=Down;Touch=0;Power=Grad=0.;
    Paint->Field.Raise();
    if(Down){Confirm=Notice=0.;Note=Quiet;}
    Hands.Owner.NextSignal=0.f;
    return true;
}
bool FQilanGouache::SetDown()
{
    if(!Ready || !Engaged() || !IsTool(Hands.Holding))return false;
    if(Lowering)
    {
        const bool Drop=WaitMouse;
        Release();
        if(Drop)Hands.Release(false);
        return true;
    }
    Pressure(false);
    Lowering=true;Outside=.29;Parking=ApproachTime=0.;
    return true;
}
bool FQilanGouache::WaitForLevel()
{
    if(!Lowering)return false;
    WaitMouse=true;
    return true;
}
#include "QilanGouacheStroke.inl"
