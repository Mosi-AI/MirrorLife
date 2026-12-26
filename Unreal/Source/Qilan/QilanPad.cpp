#include "QilanDrinks.h"
#include "QilanHandling.h"
#include "QilanGrip.h"
#include "QilanTartine.h"
#include "QilanCellulose.h"
#include "QilanSoak.h"
#include "QilanPawn.h"
#include "Components/BoxComponent.h"
#include "QilanPlumbing.h"
#include "Dom/JsonObject.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"

struct FQilanDrinks::FPad
{
    int32 Body=INDEX_NONE;
    QCellulose::Pad Core;
    FTransform Last=FTransform::Identity;
    double DryKg=0.,DryDisplacement=0.,LastFill=-1.,LastForce=-1.,LastColor=-1.,LastPigment=-1.;
    double At=0.,OnTop=0.,Seen=-30.,Clock=0.;
    bool Down=false,Touch=false,HaveLast=false,Cloth=false;
    double LastGel=-1.,LastAnchor=0.,Sag=0.,PrevSag=-1.;
    double PrevFace[9]={};
    double GrossMl()const{
        double Ml=Core.Stored().Ml;
        for(const auto& P:Pool)Ml+=P.Drink.Ml;
        return Ml;
    }
    struct FDrip
    {
        QPour::Mix Drink;
        double Time=0.;
        int32 Color=0;
        FVector Position=FVector::ZeroVector;
    } Pool[4];
};

void FQilanDrinks::AddPad(int32 Body,const TSharedPtr<FJsonObject>& Data)
{
    if(!Hands.Items.IsValidIndex(Body) || IsPad(Body) || !Data)return;
    const auto& A=Data->GetArrayField(TEXT("pad"));
    if(A.Num()!=4)return;
    const auto& V=Hands.Items[Body];
    const double Cap=A[0]->AsNumber(),Wide=A[1]->AsNumber(),Length=A[2]->AsNumber();
    if(Cap<5. || Cap>240. || Wide<1. || Length<2. || Cap>V.Half.X*V.Half.Y*V.Half.Z*8.)return;
    const auto Filter=MakeShared<FPad>();
    Pads.Add(Filter);
    Filter->Cloth=V.ID==TEXT("VanityHandTowel");
    Filter->Body=Body;
    Filter->Core.Cap=Cap;Filter->Core.Wide=Wide;Filter->Core.Long=Length;
    Filter->DryKg=V.Kg;
    Filter->DryDisplacement=V.Volume;
}
bool FQilanDrinks::IsPad(int32 Index)const
{
    return PadFor(Index)!=nullptr;
}
FQilanDrinks::FPad* FQilanDrinks::PadFor(int32 Index)const
{
    for(const auto& Slot:Pads)if(Slot->Body==Index)return Slot.Get();
    return nullptr;
}
void FQilanDrinks::ResetPad()
{
    for(const auto& Slot:Pads)ResetOne(*Slot);
}
void FQilanDrinks::ResetOne(FPad& Pad)
{
    auto* Filter=&Pad;
    auto& V=Hands.Items[Filter->Body];
    const auto Old=*Filter;
    *Filter=FPad{};
    Filter->Cloth=Old.Cloth;Filter->Body=Old.Body;Filter->DryKg=Old.DryKg;Filter->DryDisplacement=Old.DryDisplacement;
    Filter->Core.Wide=Old.Core.Wide;Filter->Core.Long=Old.Core.Long;Filter->Core.Cap=Old.Core.Cap;
    V.Kg=Old.DryKg;V.Volume=Old.DryDisplacement;
    for(auto& Coating:V.Coatings)if(Coating.IsValid()){
        Coating->SetRelativeScale3D(FVector(1.));
        Coating->SetRelativeLocation(FVector::ZeroVector);
        const TArray<float> Data={0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f};
        Coating->SetCustomPrimitiveDataFloatArray(5,Data);
    }
}
void FQilanDrinks::Press(bool Down)
{
    if(!Down)WipeTarget=INDEX_NONE;
    for(const auto& Slot:Pads){
        Slot->Down=Down && Slot->Body==Hands.Holding;
        if(!Slot->Down)Slot->Touch=false;
    }
}
FVector FQilanDrinks::WipeAim(FVector Dest,FRotator& Wrist,double Dt)
{
    auto* Filter=PadFor(Hands.Holding);
    if(!Filter)return Dest;
    auto& Pad=*Filter;
    const auto& Body=Hands.Items[Pad.Body];
    const auto Eye=Owner.GetActorLocation();
    const auto Line=(Dest-Eye).GetSafeNormal();
    const float Step=float(FMath::Min(1.,Dt*8.));
    Wrist=FQuat::Slerp(Wrist.Quaternion(),FRotator(0.,Wrist.Yaw,0.).Quaternion(),Step).Rotator();
    Hands.Initial.Pitch=Wrist.Pitch;Hands.Initial.Roll=Wrist.Roll;
    FHitResult Hit;
    // The user deliberately lowers the pad with V. Trace the surface under
    // the pointer, keeping the same collision sweep as any grasped object.
    bool Contact=false;
    // Looking through the pad can hit the stone behind a deep bowl.
    // While the grip is over the opening keep it under the hand to wring
    // it out. Moving deliberately over the worktop enables wiping again.
    const bool Bowl=Owner.Plumbing && (Owner.Plumbing->OverBowl(Dest) ||
        (Body.Shape.IsValid() && Owner.Plumbing->OverBowl(Body.Shape->GetComponentLocation())));
    bool Found=!Bowl && Line.Z<-.10 && Trace(Eye,Eye+Line*322.,Hit,Pad.Body,true);
    int32 Dish=INDEX_NONE;
    if(!Bowl && Pad.Down && Line.Z<-.10 && !Table.IsEmpty()){
        // Physics bodies deliberately ignore Visibility. Do not trace
        // through a nearer island, closed drawer front or another prop.
        FHitResult Face;
        if(Trace(Eye,Eye+Line*322.,Face,Pad.Body) && Face.GetComponent() &&
           (!Found || Face.Time<=Hit.Time+.00012)){
            const auto* Part=Face.GetComponent();
            const int32 BodyIndex=Hands.Items.IndexOfByPredicate([Part](const auto& V){return V.Shape.Get()==Part;});
            if(Table.Contains(BodyIndex) || Hands.Breakfast->Knife(BodyIndex)){
                Hit=Face;Found=true;Dish=BodyIndex;
            }
        }
    }
    const int32 Prior=WipeTarget;
    WipeTarget=INDEX_NONE;
    if(Found && Hit.ImpactNormal.Z>=.865 &&
       !Owner.DrinkDrain(Hit.ImpactPoint) && FVector::Dist(Hit.ImpactPoint,Dest)<76. &&
       (Dish>=0 || !Hit.GetComponent() || Hit.GetComponent()->Mobility!=EComponentMobility::Movable)){
        Contact=true;
        WipeTarget=Dish;
        if(Table.Contains(Dish) && Prior!=Dish)
            Table.FindChecked(Dish).Previous=Hands.Items[Dish].Shape->GetComponentTransform();
        if(Table.Contains(Dish) && !Pad.Cloth && Table.FindChecked(Dish).Kind==1 && Body.Shape.IsValid()){
            // Follow the sloped shoulder under the user's V stroke. Keep
            // the wrist level over the well and use the nearer of the two
            // equivalent long-axis orientations to avoid a 180 degree flip.
            const auto& N=Hit.ImpactNormal;
            if(N.Z<.99){
                const auto Present=Body.Shape->GetComponentQuat();
                const auto Direction=N.Rotation().Yaw-90.;
                const double Turn=FMath::FindDeltaAngleDegrees(Present.Rotator().Yaw,Direction);
                const auto Level=FRotator(0.,Direction+(FMath::Abs(Turn)>90.?180.:0.),0.);
                const auto Goal=FQuat::FindBetweenNormals(FVector::UpVector,N)*Level.Quaternion();
                Wrist=FQuat::Slerp(Present,Goal,FMath::Min(.42,9.*Dt)).Rotator();
            }
        }
        if(Pad.Down){
            const FVector P=Hit.ImpactPoint+Hit.ImpactNormal*(Body.Half.Z+.039);
            const auto From=Body.Shape->GetComponentLocation();
            const double Distance=FVector::Distance(From,P);
            Dest=FMath::Lerp(From,P,FMath::Min(1.,Dt*119./FMath::Max(.01,Distance)));
        }
    }
    Pad.Touch=Contact;
    return Dest;
}
QPour::Mix FQilanDrinks::Sponge(int32 Index,FVector At,QPour::Mix Q,int32 Color,double Dt)
{
    auto* Filter=PadFor(Index);
    if(!Filter)return Q;
    auto& V=Hands.Items[Index];
    if(!V.Shape.IsValid())return Q;
    const auto L=V.Shape->GetComponentTransform().InverseTransformPosition(At);
    Filter->Seen=Now;
    RinseSoap(Index,At,FMath::Max(0.,Q.Ml-Q.Dye));
    return Filter->Core.Supply(Q,Color,L.X,L.Y,FMath::Max(.001,Dt));
}
double FQilanDrinks::Moisture(int32 Index)const
{
    const auto* Filter=PadFor(Index);
    return Filter?Filter->Core.Stored().Ml/Filter->Core.Cap:0.;
}
double FQilanDrinks::Stored()const
{
    double Ml=0.;
    for(const auto& Slot:Pads)Ml+=Slot->GrossMl();
    return Ml;
}


bool FQilanDrinks::TickPad(double Dt)
{
    if(Dt<=0.)return false;
    bool Any=false;
    for(const auto& Slot:Pads)Any|=TickCore(*Slot,Dt);
    return Any;
}
bool FQilanDrinks::TickCore(FPad& Pad,double Dt)
{
    auto& V=Hands.Items[Pad.Body];
    auto* C=V.Shape.Get();
    const bool Held=Hands.Holding==Pad.Body;
    if(!C || (!V.Active && Pad.GrossMl()<1.e-8 && !HasGelWork(Pad.Body) && !Film.Live && !Film.Marked && !Pad.HaveLast))return false;
    if(!Held)Pad.Down=Pad.Touch=false;
    const FTransform T=C->GetComponentTransform();
    const auto Position=T.GetLocation();
    const auto Axis=T.GetUnitAxis(EAxis::Z);
    const auto Down=T.InverseTransformVectorNoScale(FVector::DownVector);
    auto& F=Pad.Core;
    if(!Pad.HaveLast || FVector::Distance(Pad.Last.GetLocation(),Position)>47.)Pad.Last=T;
    Pad.HaveLast=true;
    const double Span=FVector::Distance(Pad.Last.GetLocation(),Position);
    const double Speed=Span/FMath::Max(.001,Dt);
    const int32 Steps=FMath::Clamp(FMath::CeilToInt(FMath::Max(Span/.54,Dt*72.)),1,42);
    const double Gap=Dt/Steps;
    const bool Squeeze=Held && Pad.Down && !Pad.Touch;
    const double Force=Squeeze?1.:Held && Pad.Down?.165:0.;
    // Integrate intermediate poses too. One fast 12 Hz swipe must leave a
    // continuous trail. A second film under the furniture remains untouched.
    const bool Landed=FMath::Abs(Axis.Z)>.64;
    const double Side=Down.Z<0.?-1.:1.;
    const double SoleZ=Side*V.Half.Z;
    const double Rate=Film.Ambient.At(Position.X,Position.Y,Position.Z);
    const double Before=F.Drawn;
    const double Vapour=F.Dry;
    int32 Contacts=0;
    for(int32 K=1;K<=Steps;++K){
        FTransform Next;
        Next.Blend(Pad.Last,T,double(K)/Steps);
        if(!Squeeze && Landed && !Film.P.empty()){
            for(int I=0;I<F.N;++I){
                const double X=F.X(I),Y=F.Y(I);
                const FVector Q=Next.TransformPosition(FVector(X,Y,SoleZ));
                const int Id=Film.Find(QFilm::Grid::Index(Q.X),QFilm::Grid::Index(Q.Y),Q.Z,.49);
                if(Id<0)continue;
                auto& Cell=Film.P[Id];
                const double Dist=Q.Z-Cell.Level();
                if(Dist>.31 || Q.Z<Cell.Z-.28)continue;
                const double Contact=(1.-FMath::SmoothStep(.12,.31,Dist))*(Side<0.?1.:.43);
                const double Weight=Contact*(Pad.Down?.998:Held?.37:.655);
                if(F.Blot(I,Cell,Gap,Weight,Speed)>.0000001)++Contacts;
            }
        }
        const double Expelled=F.Shed;
        F.Step(Gap,Force,Down.X,Down.Y,Rate,[&](int I,QPour::Mix Q,int Hue){
            const double X=F.X(I),Y=F.Y(I);
            auto& Edge=Pad.Pool[(X>=0.?1:0)+(Y>=0.?2:0)];
            if(Edge.Drink.Ml==0.){
                Edge.Time=Now;
                const double Rx=FMath::Abs(Down.X)>.24?FMath::Sign(Down.X)*V.Half.X:X;
                const double Ry=FMath::Abs(Down.Y)>.24?FMath::Sign(Down.Y)*V.Half.Y:Y;
                Edge.Position=FVector(Rx,Ry,SoleZ);
            }
            if(Q.Dye>Edge.Drink.Dye || !Edge.Color)Edge.Color=Hue;
            Edge.Drink.Add(Q);
        });
        BlotSoap(Pad.Body,Next,V.Half,Gap,F.Press,F.Shed-Expelled);
        if(Held && Pad.Down && Pad.Touch && Landed && WipeTarget>=0 && Span>.0001){
            const auto Solvent=F.Stored();
            const double CleanWater=FMath::Max(0.,Solvent.Ml-Solvent.Dye);
            if(WipeTable(Pad.Body,Next,V.Half,(Position-Pad.Last.GetLocation())/Steps,
                         Gap,F.Press,CleanWater))++Contacts;
        }
    }
    Film.Vapour.Add(F.Dry-Vapour,0.);
    Pad.Last=T;
    if(F.Drawn>Before || Contacts>0){
        Recently=FMath::Max(Recently,Now+.91);Pad.Seen=Now;DrawTime=0.;
    }
    Pad.OnTop=Contacts>0?Now+.23:Pad.OnTop;
    for(auto& E:Pad.Pool){
        if(E.Drink.Ml<=0. || (E.Drink.Ml<.074 && Now-E.Time<.19))continue;
        const auto Emit=T.TransformPosition(E.Position)+FVector(0.,0.,-.115);
        const auto SpeedAt=V.Active?C->GetPhysicsLinearVelocityAtPoint(Emit):FVector::ZeroVector;
        const auto Vel=SpeedAt.GetClampedToMaxSize(116.)+FVector(0.,0.,-6.-15.*F.Press);
        const double R=FMath::Clamp(FMath::Pow(E.Drink.Ml*.2387,1./3.),.036,.255);
        Shoot(Pad.Body,E.Color,Emit,Vel,E.Drink,R,0);
        E=FPad::FDrip{};Recently=FMath::Max(Recently,Now+1.33);
    }
    const auto Water=F.Stored();
    double Gel=0.;
    const double Weight=Pad.DryKg+SoapOn(Pad.Body,&Gel)*.001023+Water.Ml*QImmerse::FreshKgPerMl*(1.+Water.Extra()*Water.Ratio());
    if(FMath::Abs(Weight-V.Kg)>.000105 || (Weight<=Pad.DryKg+.00003 && V.Kg>Pad.DryKg+.00003)){
        V.Kg=Weight;
        if(V.Active){
            C->SetMassOverrideInKg(NAME_None,float(Weight),true);
            if(Held && Hands.Hand.IsValid()){
                auto* H=Hands.Hand.Get();
                QGrip::Tune(*H,Weight);
            }
        }
    }
    const double Filled=Water.Ml/F.Cap;
    const double Residue=F.Shade();
    const double Height=Pad.Cloth?QSoak::Loft(Filled,F.Press):1.-.548*F.Press;
    const bool OnFace=(Pad.Touch&&Pad.Down)||(!Held&&Landed);
    const double Anchor=OnFace?SoleZ*(1.-Height):0.;
    // Nine conservative probes let the folded ends droop when lifted and
    // settle back onto the vanity before a corner can break through stone.
    double Freedom=0.;
    if(Pad.Cloth && Held && !OnFace && FMath::Abs(Axis.Z)>.65){
        Freedom=(.278+.154*Filled)*(1.-F.Press);
        for(int X=-1;X<=1;++X)for(int Y=-1;Y<=1;++Y)if(Freedom>.0001){
            FVector Low=T.TransformPosition(FVector(X*V.Half.X*.94,Y*V.Half.Y*.95,SoleZ*Height));
            FHitResult Check;
            if(Trace(Low+FVector(0.,0.,.21),Low-FVector(0.,0.,Freedom+.063),Check,Pad.Body))
                Freedom=FMath::Clamp(Low.Z-Check.ImpactPoint.Z-.042,0.,Freedom);
        }
    }
    Pad.Sag=FMath::Min(Freedom,Pad.Sag+Dt*2.25);
    double Face[9]={},MaxMl[9]={};
    for(int K=0;K<F.N;++K){
        const int A=(K%F.W*3+1)/F.W+3*(K/F.W*3/F.H);
        Face[A]+=F.P[K].Wet.Ml;
        MaxMl[A]+=F.Part(K);
    }
    bool Moved=false;
    for(int K=0;K<9;++K){
        Face[K]=FMath::Clamp(Face[K]/MaxMl[K],0.,1.);
        Moved|=FMath::Abs(Face[K]-Pad.PrevFace[K])>.011;
    }
    if(FMath::Abs(Pad.LastFill-Filled)>.004 || FMath::Abs(Pad.LastForce-F.Press)>.004 ||
       FMath::Abs(Pad.LastColor-Residue)>.006 || Pad.LastPigment!=F.Tone ||
       FMath::Abs(Pad.LastGel-Gel)>.004 || FMath::Abs(Pad.LastAnchor-Anchor)>.004 ||
       Moved || FMath::Abs(Pad.PrevSag-Pad.Sag)>.004){
        Pad.LastGel=Gel;Pad.LastAnchor=Anchor;
        Pad.LastFill=Filled;Pad.LastForce=F.Press;Pad.LastColor=Residue;Pad.LastPigment=F.Tone;
        const TArray<float> Info={float(Filled),float(Residue),float(F.Press),float(F.Tone),float(Gel),
            float(Face[0]),float(Face[1]),float(Face[2]),float(Face[3]),float(Face[4]),float(Face[5]),
            float(Face[6]),float(Face[7]),float(Face[8]),float(Pad.Sag)};
        for(int K=0;K<9;++K)Pad.PrevFace[K]=Face[K];
        Pad.PrevSag=Pad.Sag;
        const FVector Scale(1.+(Pad.Cloth?.021:.052)*F.Press,1.+(Pad.Cloth?.017:.025)*F.Press,Height);
        // During contact compress toward the touching face; in the air both
        // faces collapse toward the grip. Collision remains a swept envelope.
        for(auto& Coat:V.Coatings)if(Coat.IsValid()){
            Coat->SetRelativeScale3D(Scale);
            Coat->SetRelativeLocation(FVector(0.,0.,Anchor));
            Coat->SetCustomPrimitiveDataFloatArray(5,Info);
        }
    }
    Pad.At=Water.Ml;
    if(!Held && Pad.GrossMl()<1.e-7 && F.Press<.0001 && Now>Recently && !Film.Live && !Film.Marked)Pad.HaveLast=false;
    return Held || Pad.GrossMl()>1.e-7 || Now<Recently || F.Press>.0001;
}
FString FQilanDrinks::PadStatus(int32 Index)const
{
    auto* Filter=PadFor(Index);
    if(!Filter)return FString();
    const auto& S=*Filter;
    return FString::Printf(TEXT(",\"pad\":[%.3f,%.2f,%.3f,%d,%d,%d,%.4f,%.3f,%.3f,%.3f]"),
        S.At,S.Core.Cap,S.Core.Press,int32(S.Touch),int32(S.OnTop>Now),int32(S.Down),
        Hands.Items[Index].Kg,S.Core.Drawn,S.Core.Shed,S.Core.Shade());
}
