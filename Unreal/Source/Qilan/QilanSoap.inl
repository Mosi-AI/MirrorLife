// Included by QilanDrinkMesh.cpp to reuse the existing water-thread mesh,
// haze lighting and procedural buffers. Soap has no potable Mix or cup path.
#include "QilanSoak.h"
#include "QilanGrip.h"
#include "Dom/JsonObject.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"

struct FQilanDrinks::FSoap
{
    struct FHead
    {
        int32 Body=INDEX_NONE,Kind=0;
        QSoak::Cylinder Ram;
        FString ArtKey;
        TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;
        TArray<FVector> Origins;
        double Capacity=0.,Density=0.,FullKg=0.,Travel=0.,Last=0.;
        FVector Lip=FVector::ZeroVector,Guide=FVector::ZeroVector,Radial=FVector::ForwardVector;
        FTransform Prev=FTransform::Identity;
        uint32 Thread=0;
        void Pose(){
            for(int32 I=0;I<Parts.Num();++I)
                if(Parts[I].IsValid())Parts[I]->SetRelativeLocation(Origins[I]-FVector(0.,0.,Travel*Ram.Stroke));
        }
        FVector Nozzle(const FTransform& T)const{
            return T.TransformPosition(Lip-FVector(0.,0.,Travel*Ram.Stroke));
        }
    };
    struct FPearl
    {
        FVector P=FVector::ZeroVector,V=FVector::ZeroVector;
        double Ml=0.,Age=0.;
        int32 Skip=INDEX_NONE,Kind=0,Hop=0;
        uint32 Thread=0;
    };
    struct FSmear
    {
        FVector P=FVector::ZeroVector,N=FVector::UpVector;
        QSoak::Foam Mass;
        int32 Kind=0;
        double Age=0.,Lift=0.,Edge[12]={};
    };
    TArray<FHead> Heads;
    TArray<FPearl> Falling;
    TArray<FSmear> Smears;
    TMap<int32,QSoak::Foam> Loaded;
    TWeakObjectPtr<UProceduralMeshComponent> Visual;
    uint32 Serial=0;
    double Sub=0.,Washed=0.,Changed=0.;
    bool Dirty=false;
};

void FQilanDrinks::AddPump(int32 Index,const TSharedPtr<FJsonObject>& Data,const FVector& Correction)
{
    if(!Data || !Hands.Items.IsValidIndex(Index))return;
    const auto& A=Data->GetObjectField(TEXT("soapPump"));
    auto Vec=[&](const TCHAR* Field){
        const auto& R=A->GetArrayField(Field);
        return R.Num()==3?FVector(R[0]->AsNumber(),R[1]->AsNumber(),R[2]->AsNumber()):FVector::ZeroVector;
    };
    FSoap::FHead H;
    H.Body=Index;H.ArtKey=A->GetStringField(TEXT("art"));
    H.Kind=int32(A->GetNumberField(TEXT("kind")));
    H.FullKg=Hands.Items[Index].Kg;
    H.Density=A->GetNumberField(TEXT("density"));
    H.Capacity=A->GetNumberField(TEXT("capacity"));
    H.Travel=A->GetNumberField(TEXT("travel"));
    H.Lip=Vec(TEXT("lip"))-Correction;H.Guide=Vec(TEXT("guide"))-Correction;
    H.Radial=Vec(TEXT("radial")).GetSafeNormal();
    H.Ram.Dose=A->GetNumberField(TEXT("dose"));
    H.Ram.Initial=A->GetNumberField(TEXT("initial"));
    H.Ram.Bore=A->GetNumberField(TEXT("radius"));
    H.Ram.Reset();
    if(H.Ram.Initial<=0. || H.Ram.Initial>H.Capacity || H.Density<=0. ||
       H.FullKg-H.Ram.Initial*H.Density<.025 || H.Ram.Dose<=.05 || H.Ram.Dose>5. ||
       H.Travel<.1 || H.Travel>1.6 || H.Ram.Bore<.06 || H.Ram.Bore>.35)return;
    if(!Soap)Soap=MakeShared<FSoap>();
    Soap->Heads.Add(MoveTemp(H));
}

void FQilanDrinks::BindPumps()
{
    if(!Soap)return;
    for(auto& H:Soap->Heads){
        Art.MultiFind(H.ArtKey,H.Parts);
        auto& Item=Hands.Items[H.Body];
        for(auto& Part:H.Parts){
            if(Part.IsValid())Part->AttachToComponent(Item.Shape.Get(),FAttachmentTransformRules::KeepWorldTransform);
            H.Origins.Add(Part.IsValid()?Part->GetRelativeLocation():FVector::ZeroVector);
        }
    }
    Soap->Visual=Drawable(false);
}

void FQilanDrinks::ResetPumps()
{
    if(!Soap)return;
    auto& Q=*Soap;
    Q.Falling.Reset();Q.Smears.Reset();Q.Loaded.Reset();
    Q.Sub=Q.Washed=Q.Changed=0.;Q.Dirty=false;Q.Serial=0;
    if(Q.Visual.IsValid())Q.Visual->ClearAllMeshSections();
    for(auto& H:Q.Heads){
        H.Ram.Reset();H.Thread=0;H.Last=-10.;H.Pose();
        auto& I=Hands.Items[H.Body];I.Kg=H.FullKg;
        if(I.Shape.IsValid()){
            H.Prev=I.Shape->GetComponentTransform();
            if(I.Active)I.Shape->SetMassOverrideInKg(NAME_None,float(I.Kg),true);
        }
    }
}

// A held absorbent pad can itself be the receiver. Only enable the adjacent
// pump if this exact nozzle has a clear vertical path to the held object.
int32 FQilanDrinks::PumpIndex(int32 Index)const
{
    if(!Soap || Index<0 || !Hands.Items.IsValidIndex(Index))return INDEX_NONE;
    if(!IsPad(Index))return Soap->Heads.IndexOfByPredicate([&](const auto& H){return H.Body==Index;});
    if(Hands.Holding!=Index || !Hands.Items[Index].Shape.IsValid())return INDEX_NONE;
    const auto* Pad=Hands.Items[Index].Shape.Get();
    double Best=28.;int32 Choice=INDEX_NONE;
    for(int32 I=0;I<Soap->Heads.Num();++I){
        const auto& H=Soap->Heads[I];
        const auto* C=Hands.Items[H.Body].Shape.Get();
        if(!C || C->GetUpVector().Z<.965)continue;
        const auto P=H.Nozzle(C->GetComponentTransform());
        if(FVector::DistSquared(P,Pad->GetComponentLocation())>31.*31.)continue;
        FHitResult Hit;
        if(Trace(P,P+FVector(0.,0.,-Best),Hit,H.Body) && Hit.GetComponent()==Pad){
            Choice=I;Best=Hit.Distance;
        }
    }
    return Choice;
}

bool FQilanDrinks::NozzleBlocked(int32 I)const
{
    const auto& H=Soap->Heads[I];
    const auto* Body=Hands.Items[H.Body].Shape.Get();
    if(!Body || H.Parts.IsEmpty())return true;
    const auto& T=Body->GetComponentTransform();
    const auto U=Body->GetUpVector();
    const auto OutPoint=H.Nozzle(T);
    FHitResult Hit;
    // The rest-position shell is already swept by the pickup. Check the
    // last 1 mm below the outlet and the remaining descent of the plunger.
    return Trace(OutPoint+U*.047,OutPoint-U*(H.Travel*(1.-H.Ram.Stroke)+.105),Hit,H.Body);
}

bool FQilanDrinks::Pump(int32 Index)
{
    const int32 I=PumpIndex(Index);
    if(I<0 || !Ready)return false;
    auto& H=Soap->Heads[I];const auto* C=Hands.Items[H.Body].Shape.Get();
    if(!C)return false;
    if(H.Ram.Start(C->GetUpVector().Z,NozzleBlocked(I))){
        H.Prev=C->GetComponentTransform();
        H.Thread=++Soap->Serial;Soap->Dirty=true;
    }
    return true;
}

FString FQilanDrinks::PumpHint(int32 Index)const
{
    const int32 I=PumpIndex(Index);
    if(I<0)return FString();
    const auto& H=Soap->Heads[I];
    return FString::Printf(TEXT("L   %s   %.0f / %.0f mL     %.2f mL per press%s"),
        H.Kind?TEXT("Dish soap"):TEXT("Hand wash"),H.Ram.Left,H.Capacity,H.Ram.Dose,
        IsPad(Index)?TEXT("     V   Wipe / squeeze"):TEXT(""));
}

FString FQilanDrinks::PumpStatus(int32 Index)const
{
    if(!Soap)return FString();
    FString Out;
    const int32 I=PumpIndex(Index);
    if(I>=0){
        const auto& H=Soap->Heads[I];
        const auto* C=Hands.Items[H.Body].Shape.Get();
        const int Block=C?H.Ram.Obstacle(C->GetUpVector().Z,NozzleBlocked(I)):3;
        Out=FString::Printf(TEXT(",\"pump\":[%.4f,%.2f,%.4f,%.3f,%.4f,%d,%d]"),
            H.Ram.Left,H.Capacity,H.Ram.Stroke,H.Ram.Dose,H.Ram.Spent,Block,H.Kind);
    }
    if(I>=0 || IsPad(Index)){
        double Cloth=0.,Core=0.,Airborne=0.,OnStone=0.,Total=0.;
        for(const auto& E:Soap->Loaded){
            if(Hands.Items[E.Key].ID==TEXT("VanityHandTowel"))Cloth+=E.Value.Ml;
            else Core+=E.Value.Ml;
        }
        for(const auto& H:Soap->Heads)Total+=H.Ram.Spent;
        for(const auto& P:Soap->Falling)Airborne+=P.Ml;
        for(const auto& S:Soap->Smears)OnStone+=S.Mass.Ml;
        OnStone+=WareGel(); // Includes gel retained by non-porous moving dishes.
        const double Imbalance=Total-Core-Cloth-Airborne-OnStone-Soap->Washed;
        Out+=FString::Printf(TEXT(",\"suds\":[%.4f,%.4f,%.4f],\"gel\":[%.4f,%.4f,%.4f,%.7f]"),
            Core,Cloth,Soap->Washed,Airborne,OnStone,Total,Imbalance);
    }
    return Out;
}
double FQilanDrinks::SoapOn(int32 Index,double* Shade)const
{
    const auto* G=Soap?Soap->Loaded.Find(Index):nullptr;
    if(Shade)*Shade=G?G->Shade():0.;
    return G?G->Ml:0.;
}

double FQilanDrinks::SpendGel(int32 Pad,double Amount)
{
    if(auto* G=Soap?Soap->Loaded.Find(Pad):nullptr)return G->Take(Amount);
    return 0.;
}
void FQilanDrinks::FlushGel(double Amount)
{
    if(Soap && Amount>0.)Soap->Washed+=Amount;
}

void FQilanDrinks::RinseSoap(int32 Index,const FVector& At,double Water)
{
    if(!Soap || Water<=1.e-9)return;
    if(Index>=0){
        auto* V=Soap->Loaded.Find(Index);
        if(V)Soap->Washed+=V->Rinse(Water,Hands.Items[Index].ID==TEXT("VanityHandTowel")?73.:43.);
        return;
    }
    // A clean stream does not dissolve neighbouring shelves or both sides
    // of a slab. Only count the water within a puddle's own contact radius.
    for(int32 I=Soap->Smears.Num()-1;I>=0;--I){
        auto& S=Soap->Smears[I];
        const auto Rel=At-S.P;
        const double R=1.14+FMath::Min(2.65,FMath::Sqrt(S.Mass.Ml)*1.85);
        if(FMath::Abs(Rel.Dot(S.N))>.23 || Rel.SizeSquared()>R*R)continue;
        const double WaterHere=Water*(1.-Rel.SizeSquared()/(R*R));
        Soap->Washed+=S.Mass.Rinse(WaterHere,3.2);
        Water-=WaterHere;
        if(S.Mass.Ml<=1.e-9)Soap->Smears.RemoveAtSwap(I,1,EAllowShrinking::No);
        Soap->Dirty=true;
        if(Water<1.e-8)return;
    }
}

void FQilanDrinks::BlotSoap(int32 Index,const FTransform& T,const FVector& Half,double Dt,double Press,double Expelled)
{
    if(!Soap)return;
    auto& Q=*Soap;
    const double Cap=Hands.Items[Index].ID==TEXT("VanityHandTowel")?9.6:6.3;
    if(!Q.Smears.IsEmpty()){
        for(int32 I=Q.Smears.Num()-1;I>=0;--I){
            auto& S=Q.Smears[I];
            const auto L=T.InverseTransformPosition(S.P).GetAbs()-Half;
            if(L.X>.05 || L.Y>.05 || L.Z>.29 || L.Z<-.24)continue;
            auto& G=Q.Loaded.FindOrAdd(Index);
            const double Want=S.Mass.Ml*(1.-FMath::Exp(-Dt*(16.+35.*Press)));
            S.Mass.Take(Want-G.Store(Want,Cap));Q.Dirty=true;
            if(S.Mass.Ml<.00004 && G.Ml+S.Mass.Ml<=Cap){
                G.Store(S.Mass.Take(S.Mass.Ml),Cap);
                Q.Smears.RemoveAtSwap(I,1,EAllowShrinking::No);
            }
        }
    }
    if(auto* V=Q.Loaded.Find(Index)){
        V->Rest(Dt,QSoak::Clamp01(Moisture(Index)*4.5),Press);
        // Shed liquid already enters the ordinary water solver. Soap removed
        // with it belongs to the non-potable wash ledger, never a drink.
        if(Expelled>0.)Q.Washed+=V->Rinse(Expelled,18.);
    }
}

void FQilanDrinks::StepPumps(double Dt)
{
    if(!Soap)return;
    auto& Q=*Soap;
    const bool Active=Q.Heads.ContainsByPredicate([](const auto& H){return H.Ram.Busy();});
    if(!Active && !Q.Dirty && Q.Falling.IsEmpty() && Q.Smears.IsEmpty()){Q.Sub=0.;return;}
    Q.Sub+=Dt;
    constexpr double Step=QSoak::Step;
    const int32 Steps=FMath::Min(61,FMath::FloorToInt((Q.Sub+1.e-10)/Step));
    if(!Steps)return;
    Q.Sub=FMath::Max(0.,Q.Sub-Steps*Step);
    const bool Changed=Active || !Q.Falling.IsEmpty();
    const double Clock=Now-Q.Sub;
    for(int32 K=0;K<Steps;++K){
        for(int32 I=Q.Falling.Num()-1;I>=0;--I){
            auto& D=Q.Falling[I];
            const FVector End=D.P+(D.V-FVector(0.,0.,.5*QPour::Gravity*Step))*Step;
            D.V.Z-=QPour::Gravity*Step;D.Age+=Step;
            FHitResult Hit;
            if(!Trace(D.P,End,Hit,D.Skip)){
                if(D.Age<2.7 && End.Z>-1480.){D.P=End;continue;}
                // Passed the world runoff boundary.
                Q.Washed+=D.Ml;
            }else{
                const FVector At=Hit.ImpactPoint,N=Hit.ImpactNormal.GetSafeNormal();
                const auto* Object=Hit.GetComponent();
                const bool MovingBody=Object && Object->Mobility==EComponentMobility::Movable;
                const int32 Body=MovingBody?Hands.Items.IndexOfByPredicate([&](const auto& V){return V.Shape.Get()==Object;}):INDEX_NONE;
                if(IsPad(Body)){
                    auto& G=Q.Loaded.FindOrAdd(Body);
                    const double Cap=Hands.Items[Body].ID==TEXT("VanityHandTowel")?9.6:6.3;
                    D.Ml=G.Store(D.Ml,Cap);
                    Recently=Now+1.;
                }else if(Body>=0){
                    Dampen(Body,At,D.Ml);
                    // A little undiluted gel can sit on an upward saucer.
                    // It cannot lather until water reaches it. Deflect the excess.
                    auto* Ware=Table.Find(Body);
                    if(Ware && Ware->Kind==1 && N.Z>.73){
                        const auto L=Object->GetComponentTransform().InverseTransformPosition(At);
                        QCare::Point P{L.X,L.Y,L.Z};
                        if(FMath::Abs(P.Z-QCare::Bearing(P))<.17){
                            P.Z=QCare::Plate(P.Radius());
                            if(auto* S=Ware->Film.Target(P,1.31))D.Ml=S->Gel.Store(D.Ml,.048);
                        }
                    }
                }
                if(D.Ml>1.e-9){
                    if(Owner.DrinkDrain(At)){Q.Washed+=D.Ml;}
                    else if(MovingBody || N.Z<.66){
                        if(D.Hop<4){
                            // Deflect off non-absorbent surfaces. Never fix a gel
                            // patch to a world point on a moving cup or drawer.
                            FVector Side=FVector::VectorPlaneProject(FVector::DownVector,N);
                            if(Side.IsNearlyZero())Side=FVector(D.V.X,D.V.Y,0.);
                            if(Side.IsNearlyZero())Side=FVector::ForwardVector;
                            D.Skip=Body;D.P=At+N*.087;D.V=Side.GetSafeNormal()*13.+N*4.;
                            if(Body>=0){
                                const auto T=Object->GetComponentTransform();
                                const auto Local=T.InverseTransformPosition(At);
                                const auto Half=Hands.Items[Body].Half;
                                const auto Down=T.InverseTransformVectorNoScale(FVector::DownVector);
                                FVector Target=Local;
                                double BestCost=1.e6;
                                for(int J=0;J<3;++J)if(FMath::Abs(Down[J])<.92)
                                    for(int Sign:{-1,1}){
                                        const double Cost=(Half[J]-Sign*Local[J])*(1.-.77*Down[J]*Sign);
                                        if(Cost<BestCost){Target=Local;Target[J]=Sign*(Half[J]+.121);BestCost=Cost;}
                                    }
                                D.P=T.TransformPosition(Target)+N*.12;D.V=FVector(0.,0.,-8.);
                            }
                            ++D.Hop;D.Thread=0;
                            continue;
                        }
                        Q.Washed+=D.Ml;
                    }else{
                        auto* P=Q.Smears.FindByPredicate([&](const auto& M){
                            return (M.P-At).SizeSquared()<1.46 && FMath::Abs(M.N.Dot(At-M.P))<.092 && M.N.Dot(N)>.98;
                        });
                        if(!P && Q.Smears.Num()<96){
                            P=&Q.Smears.AddDefaulted_GetRef();P->P=At;P->N=N;P->Kind=D.Kind;
                            // The machined caddy's collision triangles are
                            // 0.7-0.8 mm below its flat bearing. Use the
                            // authored bearing only for this optical offset.
                            if(N.Z>.995)for(const auto& Slab:Owner.HandSupports){
                                const auto Delta=At-Slab.Center;
                                const double Raise=Slab.Half.Z-Delta.Z;
                                if(Raise<=P->Lift || Raise>.098)continue;
                                if(FMath::Abs(Delta.X*Slab.C+Delta.Y*Slab.S)<=Slab.Half.X &&
                                   FMath::Abs(Delta.Y*Slab.C-Delta.X*Slab.S)<=Slab.Half.Y)
                                    P->Lift=Raise;
                            }
                        }
                        if(P){P->Mass.Store(D.Ml,2000.);P->Age=0.;}
                        else Q.Washed+=D.Ml;
                        Q.Dirty=true;
                    }
                }
            }
            Q.Falling.RemoveAt(I,1,EAllowShrinking::No);
        }
        if(!Active)continue;
        for(auto& H:Q.Heads){
            if(!H.Ram.Busy())continue;
            auto& Item=Hands.Items[H.Body];
            auto* Shape=Item.Shape.Get();if(!Shape)continue;
            const auto Current=Shape->GetComponentTransform();
            FTransform Pose;
            Pose.Blend(H.Prev,Current,double(K+1)/Steps);
            const FVector Up=Pose.GetUnitAxis(EAxis::Z);
            const bool Block=K==0 && NozzleBlocked(int32(&H-Q.Heads.GetData()));
            const double Ml=H.Ram.Next(Up.Z,Block);
            if(Ml<=0.)continue;
            const FVector Exit=H.Nozzle(Pose);
            auto& D=Q.Falling.AddDefaulted_GetRef();
            D.P=Exit;
            const auto Carry=Item.Active?Shape->GetPhysicsLinearVelocityAtPoint(Exit):FVector::ZeroVector;
            D.V=Carry.GetClampedToMaxSize(204.)-Up*H.Ram.ExitSpeed(Ml);
            D.Ml=Ml;D.Kind=H.Kind;D.Skip=H.Body;D.Thread=H.Thread;
            H.Last=Clock-(Steps-1-K)*Step;
        }
    }
    if(Active)for(auto& H:Q.Heads){
        auto& Item=Hands.Items[H.Body];
        auto* Shape=Item.Shape.Get();if(!Shape)continue;
        H.Prev=Shape->GetComponentTransform();H.Pose();
        const double Kg=H.FullKg-H.Ram.Spent*H.Density;
        if(FMath::Abs(Item.Kg-Kg)>.000001){
            Item.Kg=Kg;
            if(Item.Active){
                Shape->SetMassOverrideInKg(NAME_None,float(Kg),true);
                if(Hands.Holding==H.Body && Hands.Hand.IsValid()){
                    auto* GripHandle=Hands.Hand.Get();
                    QGrip::Tune(*GripHandle,Kg);
                }
            }
        }
    }
    for(auto& S:Q.Smears){S.Age+=Step*Steps;S.Mass.Rest(Step*Steps,0.,0.);}
    if(Changed || Q.Dirty || Q.Changed<=Now){
        double Youngest=3.;
        for(const auto& S:Q.Smears)Youngest=FMath::Min(Youngest,S.Age);
        Q.Changed=Now+FMath::Max(.072,.46*Youngest);
        Q.Dirty=false;DrawPumps();
    }
}
void FQilanDrinks::DrawPumps()
{
    using namespace QDrinkMesh;
    auto& Q=*Soap;
    if(!Q.Visual.IsValid())return;
    FMesh Mesh;
    constexpr int Sides=8;
    auto Tint=[](int32 Kind,double Alpha){
        return FTone{Kind?FLinearColor(.189f,.285f,.082f):FLinearColor(.515f,.264f,.057f),Alpha};
    };
    auto AxisX=[](const FVector& Axis){
        const FVector Ref=FMath::Abs(Axis.Y)<.82?FVector::RightVector:FVector::ForwardVector;
        return FVector::CrossProduct(Ref,Axis).GetSafeNormal();
    };
    auto Loop=[&](const FVector& P,const FVector& Axis,double R,FTone Tone,double OutPoint){
        const FVector U=AxisX(Axis),V=FVector::CrossProduct(Axis,U);
        const int32 B=Mesh.V.Num();
        for(int J=0;J<Sides;++J){
            const double A=QSoak::Tau*J/Sides;
            const FVector D=U*FMath::Cos(A)+V*FMath::Sin(A);
            Mesh.Add(P+R*D,(D+OutPoint*Axis).GetSafeNormal(),Tone);
        }
        return B;
    };
    auto Joins=[&](int32 I,int32 J){
        if(!Q.Falling.IsValidIndex(J))return false;
        const auto& A=Q.Falling[I];const auto& B=Q.Falling[J];
        return A.Thread && A.Thread==B.Thread && (A.P-B.P).SizeSquared()<11.56;
    };
    auto Width=[&](int32 I){
        const auto& A=Q.Falling[I];
        const bool L=Joins(I,I-1),R=Joins(I,I+1);
        if(!L && !R)return .83*QSoak::Radius(A.Ml);
        const double Len=((L?(A.P-Q.Falling[I-1].P).Size():0.)+
            (R?(A.P-Q.Falling[I+1].P).Size():0.))/((L&&R)?2.:1.);
        return FMath::Clamp(FMath::Sqrt(A.Ml/(.5*QSoak::Tau*FMath::Max(.026,Len))),.039,.181);
    };
    for(int32 I=Q.Falling.Num()-1;I>=0;--I){
        const auto& D=Q.Falling[I];
        const auto Axis=D.V.GetSafeNormal();
        const auto Tone=Tint(D.Kind,.523);
        const auto* Tail=I>0?&Q.Falling[I-1]:nullptr;
        const bool Link=Joins(I,I-1),Behind=Joins(I,I+1);
        const double R=Width(I);
        const int32 Root=Loop(D.P,Axis,R,Tone,0.);
        if(!Behind){
            FVector Top=D.P-Axis*(1.32*R);
            if(D.Thread && D.Age<.012){
                if(const auto* H=Q.Heads.FindByPredicate([&](const auto& P){return P.Thread==D.Thread;}))
                    if(const auto* Part=Hands.Items[H->Body].Shape.Get()){
                        const auto End=H->Nozzle(Part->GetComponentTransform());
                        if((End-D.P).SizeSquared()<.47)Top=End-Axis*.056;
                    }
            }
            const auto Base=Loop(Top,Axis,R*.44,Tone,-1.81);
            Mesh.Bridge(Base,Root,Sides);
            const auto Cap=Mesh.Add(Top-Axis*R*.108,-Axis,Tone);
            for(int J=0;J<Sides;++J)Mesh.Face(Cap,Base+(J+1)%Sides,Base+J);
        }
        if(Link){
            const double Rt=Width(I-1);
            Mesh.Bridge(Root,Loop(Tail->P,Tail->V.GetSafeNormal(),Rt,Tone,0.),Sides);
        }else{
            const auto End=Loop(D.P+Axis*(1.09*R),Axis,R*.64,Tone,1.42);
            Mesh.Bridge(Root,End,Sides);
            const auto Cap=Mesh.Add(D.P+Axis*(1.43*R),Axis,Tone);
            for(int J=0;J<Sides;++J)Mesh.Face(Cap,End+J,End+(J+1)%Sides);
        }
    }
    // A low, rounded lens of concentrated gel. Clip each radial spoke to
    // the same measured stone slab, to prevent a bridge across a basin edge.
    for(auto& S:Q.Smears){
        if(S.Mass.Ml<1.e-6)continue;
        constexpr int N=12;
        const auto U=AxisX(S.N),V=FVector::CrossProduct(S.N,U);
        const double W=1.-S.Mass.Dryness;
        const double R=FMath::Clamp(FMath::Sqrt(S.Mass.Ml)*1.65,.064,3.21)*
            (.71+.29*QSoak::Ramp(S.Age/.28))*(.91+.09*W);
        const double H=FMath::Clamp(2.*S.Mass.Ml/(.5*QSoak::Tau*R*R),.018,.254)*(.19+.81*W);
        const double Bubble=S.Mass.Bubbles*.83;
        const double Alpha=.14+.28*W;
        const auto Dye=Tint(S.Kind,Alpha);
        const auto Center=Mesh.Add(S.P+S.N*(.017+S.Lift+H),S.N,Dye,Bubble);
        const int32 Mid=Mesh.V.Num();
        for(int K=0;K<2;++K){
            for(int J=0;J<N;++J){
                const double A=QSoak::Tau*J/N;
                const FVector Ax=U*FMath::Cos(A)+V*FMath::Sin(A);
                if(!S.Edge[J]){
                    const FVector Base=S.P+S.N*.065;
                    double Max=3.59;
                    FHitResult Clip;
                    if(Trace(Base,Base+Ax*Max,Clip))Max=FMath::Max(.015,Clip.Distance-.043);
                    double Last=.014;
                    for(int I=1;I<=6;++I){
                        const FVector P=Base+Ax*(I*Max/6.);
                        FHitResult Surface;
                        if(!Trace(P,P-S.N*.135,Surface) || Surface.ImpactNormal.Dot(S.N)<.972 ||
                           FMath::Abs(Surface.Distance-.065)>.019)break;
                        Last=I*Max/6.;
                    }
                    S.Edge[J]=Last;
                }
                const auto Limit=FMath::Min(S.Edge[J],R*(.988+.072*FMath::Sin(A*3.+S.P.Y)+.037*FMath::Cos(5.*A+S.P.X)));
                const auto P=S.P+Ax*(Limit*(K?.991:.746))+S.N*(.015+S.Lift+H*(K?.011:.521));
                const auto Normal=(S.N+Ax*((K?1.46:.57)*H/FMath::Max(.12,R))).GetSafeNormal();
                Mesh.Add(P,Normal,Tint(S.Kind,K?.068:Alpha),Bubble*(.79+.15*FMath::Cos(J*6.72)));
            }
        }
        for(int J=0;J<N;++J)Mesh.Face(Center,Mid+J,Mid+(J+1)%N);
        Mesh.Bridge(Mid+N,Mid,N);
    }
    Mesh.Submit(Q.Visual.Get());
}
bool FQilanDrinks::HasGelWork(int32 Index)const
{
    if(!Soap)return false;
    if(const auto* V=Soap->Loaded.Find(Index))
        if(V->Ml>1.e-9 && (V->Dryness<1. || V->Bubbles>.001))return true;
    if(Soap->Smears.IsEmpty())return false;
    auto* C=Hands.Items[Index].Shape.Get();
    if(!C)return false;
    const auto& T=C->GetComponentTransform();
    const auto Half=Hands.Items[Index].Half;
    return Soap->Smears.ContainsByPredicate([&](const auto& S){
        const auto Gap=T.InverseTransformPosition(S.P).GetAbs()-Half;
        return Gap.X<=.05 && Gap.Y<=.05 && FMath::Abs(Gap.Z)<.29;
    });
}
