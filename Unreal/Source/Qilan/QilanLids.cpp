#include "QilanLids.h"
#include "QilanDrinks.h"
#include "QilanHandling.h"
#include "QilanTartine.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"

namespace QLidData
{
    using Row=TArray<TSharedPtr<FJsonValue>>;
    static FVector Vec(QLid::Point P){return FVector(P.X,P.Y,P.Z);}
    static QLid::Point Local(const FVector& V){return {V.X,V.Y,V.Z};}
    static QLid::Point Point(const Row& Values,int32 Start=0)
    {
        return {Values[Start]->AsNumber(),Values[Start+1]->AsNumber(),Values[Start+2]->AsNumber()};
    }
}

TSharedPtr<FQilanLids> FQilanLids::Read(const TSharedPtr<FJsonObject>& Data)
{
    using namespace QLidData;
    if(!Data.IsValid() || !Data->HasField(TEXT("spoutLid")))return nullptr;
    const auto& Top=Data->GetObjectField(TEXT("spoutLid"));
    if(!Top.IsValid() || Top->GetIntegerField(TEXT("version"))!=1)return nullptr;
    auto Result=MakeShared<FQilanLids>();
    auto& P=Result->Motion;
    P.Duration=Top->GetNumberField(TEXT("duration"));
    if(!(P.Duration>.25 && P.Duration<3.))return nullptr;
    for(const auto& E:Top->GetArrayField(TEXT("joints"))){
        const auto& D=E->AsObject();
        if(!D.IsValid())return nullptr;
        const auto& A=D->GetArrayField(TEXT("axis"));const auto& V=D->GetArrayField(TEXT("pivot"));
        if(A.Num()!=3 || V.Num()!=3)return nullptr;
        QLid::Joint J;
        J.Pivot=Point(V);J.Axis=Point(A);
        if(FMath::Abs(J.Axis.Dot(J.Axis)-1.)>.0001)return nullptr;
        J.Axis=J.Axis.Normal({0.,0.,1.});
        J.Radians=FMath::DegreesToRadians(D->GetNumberField(TEXT("angle")));
        J.A=D->GetNumberField(TEXT("a"));J.B=D->GetNumberField(TEXT("b"));
        if(!(J.A>=0. && J.B<=1. && J.B>J.A+.01 && FMath::Abs(J.Radians)<3.1))return nullptr;
        for(const auto& T:D->GetArrayField(TEXT("tests"))){
            const auto& Test=T->AsArray();
            if(Test.Num()!=4 || Test[3]->AsNumber()<=0.)return nullptr;
            J.Tests.push_back({Point(Test),Test[3]->AsNumber()});
        }
        if(J.Tests.empty())return nullptr;
        P.Joints.push_back(MoveTemp(J));
        Result->Art.Add(D->GetStringField(TEXT("art")));
    }
    if(P.Joints.empty() || P.Joints.size()>3)return nullptr;
    for(const auto& E:Top->GetArrayField(TEXT("bars"))){
        const auto& S=E->AsArray();
        if(S.Num()!=8)return nullptr;
        const int I=int(S[0]->AsNumber());
        if(I< -1 || I>=int(P.Joints.size()) || S[7]->AsNumber()<=0.)return nullptr;
        P.Bars.push_back({I,Point(S,1),Point(S,4),S[7]->AsNumber()});
    }
    for(const auto& E:Top->GetArrayField(TEXT("plate"))){
        const auto& S=E->AsArray();
        if(S.Num()!=3 || !(S[0]->AsNumber()>0. && S[2]->AsNumber()>S[1]->AsNumber()))return nullptr;
        P.Plates.push_back({S[0]->AsNumber(),S[1]->AsNumber(),S[2]->AsNumber()});
    }
    if(P.Plates.empty())return nullptr;
    if(Top->HasField(TEXT("screw"))){
        if(P.Joints.size()!=1)return nullptr;
        const auto& Screw=Top->GetObjectField(TEXT("screw"));
        if(!Screw.IsValid())return nullptr;
        auto& Collar=P.Joints[0].Screw;
        Collar.Radius=Screw->GetNumberField(TEXT("radius"));
        Collar.Height=Screw->GetNumberField(TEXT("height"));
        if(!(Collar.Radius>1.75 && Collar.Radius<2.15 &&
             Collar.Height>17. && Collar.Height<21.))return nullptr;
        const auto& Links=Screw->GetArrayField(TEXT("links"));
        if(Links.Num()!=2)return nullptr;
        for(const auto& Link:Links){
            const FString Key=Link->AsString();
            if(Key.IsEmpty() || Result->Art.Contains(Key))return nullptr;
            Result->Art.Add(Key);
        }
    }
    return Result;
}

bool FQilanLids::Bind(UPrimitiveComponent* Body,const FVector& Pivot,
                      const TMultiMap<FString,TWeakObjectPtr<UPrimitiveComponent>>& Artwork)
{
    if(!Body)return false;
    Shell=Body;Origin=Pivot;
    for(int32 I=0;I<Art.Num();++I){
        TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;
        Artwork.MultiFind(Art[I],Parts);
        if(Parts.IsEmpty())return false;
        for(const auto& P:Parts){
            auto* Piece=P.Get();
            if(!Piece || !Piece->AttachToComponent(Body,FAttachmentTransformRules::KeepWorldTransform))return false;
            Layers.Add(FLayer{P,Piece->GetRelativeTransform(),I});
        }
    }
    return !Layers.IsEmpty();
}

void FQilanLids::Present()
{
    for(const auto& Layer:Layers){
        auto* Part=Layer.Part.Get();
        if(!Part)continue;
        FQuat Q;
        FVector From,To;
        if(Motion.Bottle()){
            const auto& Screw=Motion.Joints[0].Screw;
            const auto Pose=Screw.At(Motion.U);
            if(Layer.Joint==0){
                Q=FQuat(FVector::RightVector,-Pose.Fold)*FQuat(FVector::UpVector,Pose.Thread);
                From=Origin;
                To=Origin+QLidData::Vec(Pose.Offset);
            }else{
                const int32 I=Layer.Joint-1;
                const auto Base=Screw.At(0.);
                const auto Axes=[I](const QClosure::State& S){
                    return FRotationMatrix::MakeFromZY(QLidData::Vec(S.AxisZ(I)),
                                                       QLidData::Vec(S.AxisY())).ToQuat();
                };
                Q=(Axes(Pose)*Axes(Base).Inverse()).GetNormalized();
                From=Origin+QLidData::Vec(Base.Link[I]);
                To=Origin+QLidData::Vec(Pose.Link[I]);
            }
        }else{
            const auto& Joint=Motion.Joints[Layer.Joint];
            Q=FQuat(QLidData::Vec(Joint.Axis),Joint.Angle(Motion.U));
            From=To=Origin+QLidData::Vec(Joint.Pivot);
        }
        const FTransform Spin(Q,To-Q.RotateVector(From));
        Part->SetRelativeTransform(Layer.Rest*Spin,false,nullptr,ETeleportType::TeleportPhysics);
    }
}

bool FQilanLids::Advance(double Dt)
{
    auto* Body=Shell.Get();
    if(!Body || (Motion.Goal?Open():Shut()))return false;
    auto* World=Body->GetWorld();
    if(!World)return false;
    const auto& Frame=Body->GetComponentTransform();
    const bool Steady=Frame.GetUnitAxis(EAxis::Z).Z>.946 &&
        (!Body->IsSimulatingPhysics() || Body->GetPhysicsAngularVelocityInRadians().SizeSquared()<FMath::Square(2.1));
    FCollisionQueryParams Params(SCENE_QUERY_STAT(QilanLid),true);
    Params.AddIgnoredComponent(Body);
    const auto Sweep=[&](QLid::Point From,QLid::Point To,double Radius){
        return World->SweepTestByChannel(Frame.TransformPosition(Origin+QLidData::Vec(From)),
            Frame.TransformPosition(Origin+QLidData::Vec(To)),FQuat::Identity,
            ECC_PhysicsBody,FCollisionShape::MakeSphere(float(Radius)),Params);
    };
    const bool Changed=Motion.Advance(Dt,Steady,Sweep);
    if(Changed)Present();
    return Changed;
}

bool FQilanLids::Blocks(const FVector& A,const FVector& B)const
{
    return !Open() || Motion.First(QLidData::Local(A),QLidData::Local(B),.354)<FVector::Dist(A,B)-1.e-5;
}

double FQilanLids::Contact(const FVector& A,const FVector& B,double FallbackCm)const
{
    if(auto* Body=Shell.Get()){
        const auto& T=Body->GetComponentTransform();
        const auto X=QLidData::Local(T.InverseTransformPosition(A)-Origin);
        const auto Y=QLidData::Local(T.InverseTransformPosition(B)-Origin);
        const double First=Motion.First(X,Y,.052);
        if(First<FVector::Dist(A,B)-1.e-5)return First;
    }
    return FallbackCm;
}

FString FQilanLids::Status()const
{
    return FString::Printf(TEXT(",\"lid\":[%.4f,%d,%d]"),Motion.U,int32(Motion.Goal),int32(Motion.Blocked));
}

bool FQilanDrinks::ToggleLid(int32 Body)
{
    auto* C=Ready?Cup(Body):nullptr;
    if(!C || !C->Lid)return false;
    C->Lid->Toggle();
    C->Ready=true;C->Still=0.;
    return true;
}

double FQilanDrinks::CoverHit(int32 Body,const FVector& From,const FVector& To,double DefaultCm)
{
    if(auto* C=Cup(Body))if(C->Lid)return C->Lid->Contact(From,To,DefaultCm);
    // Plumbing's OBB is broad phase only. The empty corner by the rounded
    // tip cannot redirect the stream or wash anything off the blade.
    if(Hands.Breakfast && Hands.Breakfast->Knife(Body))
    {
        auto* Steel=Hands.Items[Body].Shape.Get();
        FHitResult Contact;
        if(Steel && Steel->LineTraceComponent(Contact,From,To,FCollisionQueryParams::DefaultQueryParam))
            return FVector::Dist(From,Contact.ImpactPoint);
        return FVector::Dist(From,To);
    }
    return DefaultCm;
}

void FQilanDrinks::StepCovers(FCup& C,double Dt)
{
    if(C.Lid){
        if(Tip && Hands.Holding==C.Body && !C.Lid->Bottle())C.Lid->Close();
        if(C.Lid->Advance(Dt)){
            C.Still=0.;C.Ready=true;
            if(!C.Lid->Bottle() && !C.Lid->Raised())C.LastLevel=-1.;
        }
        // Preserve exterior buoyancy and the dry mass centre under water,
        // but disable mouth exchange while a bottle is sealed.
        if(C.Lid->Sealed())C.Waterline.Arc=0.;
    }
    StepCup(C,Dt);
    if(C.Lid && C.Surface.IsValid()){
        const bool Show=C.Lid->Bottle() || C.Lid->Raised();
        if(C.Surface->IsVisible()!=Show)C.Surface->SetVisibility(Show);
    }
}
