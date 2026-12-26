#include "QilanFabrics.h"
#include "QilanAirflow.h"
#include "Dom/JsonObject.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "GameFramework/Actor.h"

#include "QilanFabricsContact.inl"
#include "QilanRunner.inl"

// Co-rotated rest panels are pre-cut in metre units with pins and seams. Simulate only
// the free residual motion, including inertia, aerodynamic pressure and stretch/shear
// constraints. The fitted environment envelope bounds travel against glass and furniture.
void FQilanClothSystem::FPanel::Join(int32 A,int32 B,float Strength)
{
    if(InvMass[A]+InvMass[B]<=0)return;
    Stitches.Add({A,B,(Rest[A]-Rest[B]).Size(),Compliance*Strength,0});
}

bool FQilanClothSystem::Load(AActor* Site,const TSharedPtr<FJsonObject>& World)
{
    if(!World->HasField(TEXT("fabric")))return true;
    TArray<uint8> Stream;
    if(!FFileHelper::LoadFileToArray(Stream,*(FPaths::ProjectContentDir()/TEXT("QilanData/cloth.bin"))))return false;
    if(World->GetArrayField(TEXT("fabric")).Num()>FabricCount)return false;
    int32 Total=0,Guided=0;
    for(const auto& Item:World->GetArrayField(TEXT("fabric")))
    {
        const auto& F=Item->AsObject();
        FPanel& A=Cloth.AddDefaulted_GetRef();
        A.MeterKey=F->GetStringField(TEXT("key"));
        A.Kind=F->GetStringField(TEXT("kind"));
        A.Rows=F->GetIntegerField(TEXT("rows"));A.Cols=F->GetIntegerField(TEXT("cols"));
        A.bReverse=F->GetBoolField(TEXT("reverse"));
        A.Mass=F->GetNumberField(TEXT("density"));A.Damping=F->GetNumberField(TEXT("damping"));
        A.Compliance=F->GetNumberField(TEXT("compliance"));A.Response=F->GetNumberField(TEXT("response"));
        A.Range=F->GetNumberField(TEXT("travel"));
        if(F->HasField(TEXT("pocket")))
        {
            const auto& Rails=F->GetArrayField(TEXT("pocket"));
            if(Rails.Num()!=2)return false;
            for(int32 Side=0;Side<2;++Side)
            {
                const auto& Limits=Rails[Side]->AsArray();
                if(Limits.Num()!=3)return false;
                auto& Bound=Side==0?A.PocketMin:A.PocketMax;
                for(int32 Axis=0;Axis<3;++Axis)Bound[Axis]=float(Limits[Axis]->AsNumber());
                if(Bound.ContainsNaN())return false;
            }
            A.bGuided=true;++Guided;
        }
        const int32 Off=F->GetIntegerField(TEXT("offset"));
        const int32 N=A.Rows*A.Cols;
        const bool bLight=F->HasField(TEXT("horizon")) && F->GetIntegerField(TEXT("horizon"))==2;
        const int32 Stride=bLight?44:36;
        if(Off<0 || A.Cols<2 || A.Rows<2 || N>100000 || Off+Stride*N>Stream.Num())return false;
        if(bLight)A.Hemispheres.SetNum(N);
        A.Rest.SetNum(N);A.Free.SetNum(N);A.InvMass.SetNum(N);A.UV.SetNum(N);
        A.Render.SetNum(N);A.Normals.SetNum(N);A.Tangents.SetNum(N);
        A.Center=FVector3f::ZeroVector;
        for(int32 I=0;I<N;++I)
        {
            float D[11]; FMemory::Memcpy(D,Stream.GetData()+Off+I*Stride,Stride);
            if(bLight)A.Hemispheres[I]=FLinearColor(D[9],D[10],1.f,1.f);
            A.Rest[I]=FVector3f(D[0],D[1],D[2]); A.Center+=A.Rest[I];
            if(A.bGuided)for(int32 Axis=0;Axis<3;++Axis)
            {
                const float C=A.Rest[I][Axis];
                if(C<A.PocketMin[Axis]-.0001f || C>A.PocketMax[Axis]+.0001f)
                {
                    UE_LOG(LogTemp,Error,TEXT("QILAN_BAD_CURTAIN %s vertex=%d axis=%d at=%.6f [%.6f,%.6f]"),
                           *F->GetStringField(TEXT("key")),I,Axis,C,A.PocketMin[Axis],A.PocketMax[Axis]);
                    return false;
                }
            }
            A.UV[I]=FVector2D(D[6],D[7]);A.Free[I]=D[8];
        }
        A.Center/=float(N); A.P=A.Rest;A.Previous=A.Rest;
        if(!Rig(A,*F,Stream))return false;
        A.Layout();
        A.Front=FVector3f::CrossProduct(A.P[A.Cols-1]-A.P[0],A.P[N-A.Cols]-A.P[0]).GetSafeNormal();
        const int32 W=A.Cols;
        for(int32 I=0;I<N;++I)
        {
            const FVector3f DU=A.P[I+(I%W==W-1?-1:1)]-A.P[I];
            const FVector3f DV=A.P[I+(I>=N-W?-W:W)]-A.P[I];
            A.InvMass[I]=A.Free[I]/FMath::Max(.000035f,FVector3f::CrossProduct(DU,DV).Size()*A.Mass);
        }
        for(int32 I=0;I<N;++I)
        {
            if(I%W+1<W)A.Join(I,I+1,1);
            if(I+W<N)A.Join(I,I+W,.6f);
            if(I+W<N && I%W+1<W){A.Join(I,I+W+1,4);A.Join(I+1,I+W,4);}
            if(I%W+2<W)A.Join(I,I+2,100);
            if(I+W*2<N)A.Join(I,I+W*2,88);
        }
        UProceduralMeshComponent* Object=NewObject<UProceduralMeshComponent>(Site,FName(*F->GetStringField(TEXT("key"))));
        A.Surface=Object; Site->AddInstanceComponent(Object);Object->SetMobility(EComponentMobility::Movable);
        Object->SetupAttachment(Site->GetRootComponent());
        Object->SetCanEverAffectNavigation(false);Object->SetGenerateOverlapEvents(false);
        Object->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const FString Tag=F->GetStringField(TEXT("mat"));
        const FString Path=FString::Printf(TEXT("/Game/Qilan/Materials/MI_%s.MI_%s"),*Tag,*Tag);
        UMaterialInterface* Textile=LoadObject<UMaterialInterface>(nullptr,*Path);
        if(!Textile)return false;
        Object->SetCastShadow(A.Kind!=TEXT("voile"));
        if(A.Kind==TEXT("voile"))Object->SetTranslucentSortPriority(3);
        auto& Dye=Weaves.FindOrAdd(Tag);
        if(!Dye.IsValid())Dye=UMaterialInstanceDynamic::Create(Textile,Site);
        A.PresentHooks(true);A.Present(true);Object->SetMaterial(0,Dye.Get());Object->RegisterComponent();
        Total+=N;
    }
    LoadGuards(*World);
    UE_LOG(LogTemp,Display,TEXT("QILAN_TEXTILES %d panels %d particles guides=%d drives=%d"),Cloth.Num(),Total,Guided,Drives.Num());
    return true;
}
void FQilanClothSystem::UpdateDaylight(const FLinearColor& Flux)
{
    for(auto& Pair:Weaves)
        if(Pair.Value.IsValid())Pair.Value->SetVectorParameterValue(TEXT("SkyFlux"),Flux);
}
void FQilanClothSystem::FPanel::Present(bool bFirst)
{
    if(!Surface.IsValid())return;
    const int32 W=Cols,N=P.Num();
    MinP=MaxP=P[0];
    for(int32 I=0;I<N;++I)
    {
        const int32 U1=I+(I%W+1<W?1:0),U0=I-(I%W?1:0);
        const int32 V1=I+(I<N-W?W:0),V0=I-(I>=W?W:0);
        const FVector3f Du=P[U1]-P[U0],Dv=P[V1]-P[V0];
        // Cross products have units of m²; UE's default 1e-8 *squared*
        // tolerance loses valid normals on sub-centimetre yarn grids.
        FVector3f N0=FVector3f::CrossProduct(Du,Dv);
        if(N0.SizeSquared()<1.e-18f)
            N0=FVector3f::CrossProduct(Rest[U1]-Rest[U0],Rest[V1]-Rest[V0]);
        const FVector3f Normal=N0.GetSafeNormal(1.e-18f,FVector3f(0,0,1));
        Normals[I]=FVector(bReverse?-Normal:Normal);
        // Follow the flattened UV chart, not the world axis. The material
        // keeps the authored two-sided RG visibility and unchanged UVs.
        const FVector2D S=UV[U1]-UV[U0],T=UV[V1]-UV[V0];
        const double Det=S.X*T.Y-S.Y*T.X;
        const FVector3f Across=Det>1.e-10?Du*float(T.Y)-Dv*float(S.Y):Du;
        const FVector3f Yarn=Across.GetSafeNormal(1.e-18f,Du.GetSafeNormal(1.e-14f,FVector3f(1,0,0)));
        Tangents[I]=FProcMeshTangent(FVector(Yarn),bReverse);
        Render[I]=FVector(P[I])*100.;
        for(int32 J=0;J<3;++J)
        {
            MinP[J]=FMath::Min(MinP[J],P[I][J]);MaxP[J]=FMath::Max(MaxP[J],P[I][J]);
        }
        auto& Span=RowZ[I/W];
        if(I%W==0)Span=FVector2f(P[I].Z,P[I].Z);
        else {Span.X=FMath::Min(Span.X,P[I].Z);Span.Y=FMath::Max(Span.Y,P[I].Z);}
    }
    if(bFirst)
    {
        TArray<int32> Indices;Indices.Reserve((Rows-1)*(Cols-1)*6);
        for(int32 I=0;I<N-W;++I)
        {
            if((I+1)%W==0)continue;
            if(bReverse)Indices.Append({I,I+1,I+1+W,I,I+1+W,I+W});
            else Indices.Append({I,I+1+W,I+1,I,I+W,I+1+W});
        }
        Surface->CreateMeshSection_LinearColor(0,Render,Indices,Normals,UV,Hemispheres,Tangents,false,false);
    }
    else Surface->UpdateMeshSection_LinearColor(0,Render,Normals,UV,Hemispheres,Tangents,false);
}

void FQilanClothSystem::FPanel::Step(float Dt,float Now,float Gain,const QVent::Patch& Patch,const FVector3f* Walker)
{
    const bool LocalContact=Touch.Live();
    const float D=FMath::Exp(-Dt*Damping);
    const float TimeScale=1.f/(Dt*Dt);
    const float Impulse=Gain*Response*FMath::Min(13.f,.46f/Mass);
    const bool bHanging=Kind==TEXT("curtain")||Kind==TEXT("voile");
    const float Recovery=bHanging?25.f:35.f;
    // The rest mesh was settled under gravity. Retain its supporting tension, and use
    // residual gravity for bending below the hem. Drag increases with cloth areal density.
    for(int32 I=0;I<P.Num();++I)
    {
        const float F=Free[I];
        if(F<.001f)continue;
        const FVector3f R=Rest[I];
        const float T=Now*1.40f-R.X*.68f-R.Y*.43f;
        const float Wave=.38f+.33f*FMath::Sin(T)+.18f*FMath::Sin(T*.387f+R.Y*.32f)
            +.151f*FMath::Sin(Now*2.61f-R.X*1.05f-R.Y*1.65f+.33f*R.Z)
            +.067f*FMath::Sin(6.43f*R.X+9.32f*R.Y+R.Z*2.73f-Now*4.87f);
        const auto Local=Patch.At(I,Rows,Cols);
        FVector3f Wind=FVector3f(Local.X,Local.Y,Local.Z)*(Wave*Impulse);
        if(Walker)
        {
            // Soft contact. Repel only nearby free cloth, before the usual XPBD limits.
            const FVector3f Gap=R-(*Walker);
            const float Locality=FMath::Max(0.f,1.f-Gap.SizeSquared()/.0484f);
            Wind+=Front*(.72f*Locality*Locality*FMath::Clamp((Gap|Front)*20.f,-1.f,1.f));
        }
        if(LocalContact && Touch.Owns(I)){Touch.Air(I,Wind*F);continue;}
        const FVector3f A=(R-P[I])*Recovery+(Wind+FVector3f(0,0,-.114f))*F;
        const FVector3f V=(P[I]-Previous[I])*(D*FMath::Min(1.f,F+.63f));
        Previous[I]=P[I];P[I]+=V+A*Dt*Dt;
    }
    for(FStitch& Link:Stitches)Link.Lambda=0;
    // XPBD distance, shear, and second-neighbour bending constraints.
    for(int32 Sweep=0;Sweep<3;++Sweep)
    {
        for(FStitch& Link:Stitches)
        {
            const int32 A=Link.A,B=Link.B;
            if(LocalContact && (Touch.Owns(A)||Touch.Owns(B)))continue;
            const FVector3f Diff=P[A]-P[B];
            const float L=Diff.Size();
            if(L<1.e-6f)continue;
            const float Alpha=Link.Softness*TimeScale;
            const float Delta=(-(L-Link.Rest)-Alpha*Link.Lambda)/(InvMass[A]+InvMass[B]+Alpha);
            Link.Lambda+=Delta;
            const FVector3f Off=Diff*(Delta/L);
            P[A]+=Off*InvMass[A];P[B]-=Off*InvMass[B];
        }
        for(int32 I=0;I<P.Num();++I)
        {
            if(LocalContact && Touch.Owns(I))continue;
            if(Free[I]<.001f){P[I]=Rest[I];continue;}
            const float Limit=Range*Free[I];
            FVector3f Shift=P[I]-Rest[I];
            const float Len2=Shift.SizeSquared();
            if(Len2>Limit*Limit)Shift*=Limit*FMath::InvSqrt(Len2);
            if(bHanging)
            {
                const float Normal=Shift|Front;
                Shift+=Front*(FMath::Clamp(Normal,-.013f,.013f)-Normal);
                Shift.Z=FMath::Max(Shift.Z,-.009f);
            }
            P[I]=Rest[I]+Shift;
            // Support limits were fitted against the swept plant, rail and
            // cabinetry envelopes. Enforce them at all three XPBD projections
            // without exposing a wall to walking and without rebounding the hem.
            if(bGuided)
            {
                for(int32 Axis=0;Axis<3;++Axis)
                {
                    const float Trial=P[I][Axis];
                    const float Allowed=FMath::Clamp(Trial,PocketMin[Axis],PocketMax[Axis]);
                    P[I][Axis]=Allowed;
                    if(Allowed!=Trial && (Allowed-Previous[I][Axis])*(Trial-Allowed)>0.f)
                        Previous[I][Axis]=Allowed;
                }
            }
        }
    }
    if(LocalContact)Touch.Advance(State());
}

// Normal walking uses the actual pleated surface, without putting a solid
// across a window. Keep the dressed stacks and every fully open route unchanged.
bool FQilanClothSystem::Brush(const FVector& From,FVector& To)const
{
    bool Drawn=false;
    for(const FDrive& D:Drives)if(D.Current>0.f){Drawn=true;break;}
    if(!Drawn)return true;
    const FVector Move=To-From;
    const double Step=Move.Size2D();
    if(Step<1.e-5)return true;
    int32 Leaf=INDEX_NONE;
    double Hit=8.8;
    if(Select(From,FVector(Move.X/Step,Move.Y/Step,0.),Hit,&Leaf,nullptr,true)<0 || !Cloth.IsValidIndex(Leaf) || Cloth[Leaf].Here<=0.f)return true;
    // TryStep subdivides at 4.5 cm. Ease over 5.6 cm, then slide or retreat.
    if(Hit<=3.3)return false;
    const double Ease=(Hit-3.2)/5.6;
    To.X=From.X+Ease*Move.X;To.Y=From.Y+Ease*Move.Y;
    return true;
}

void FQilanClothSystem::Tick(float Dt,const FVector& Eye,float Now,const QVent::Network& Airflow,int32 Circuits,const FVector& Forward,bool bWalking)
{
    DriveTick(Dt,Eye,Circuits);
    constexpr float Step=1.f/60.f;
    Accum=FMath::Min(3*Step,Accum+Dt);
    if(Accum<Step)
    {
        for(auto& A:Cloth)if(A.bMoving){A.Present(false);A.PresentHooks(false);A.bMoving=false;}
        Obstacles.Reset();
        return;
    }
    const int32 Steps=FMath::Min(3,FMath::FloorToInt(Accum/Step));
    Accum-=Steps*Step;
    const FVector3f Look=FVector3f(Forward);
    const int32 EyeRoom=QVent::RoomAt({Eye.X*.01,Eye.Y*.01,Eye.Z*.01});
    struct FDistance{int32 Index;float D2,Score;};
    TArray<FDistance,TInlineAllocator<96>> Candidates;
    const FVector3f Here=FVector3f(Eye*.01);
    for(int32 I=0;I<Cloth.Num();I++)
    {
        const float D2=(Here-Cloth[I].Center).SizeSquared();
        if(D2>=9.f*9.f && !Cloth[I].Touch.Live())continue;
        const auto& P=Cloth[I];
        const float Aim=FMath::Clamp(((P.Center-Here).GetSafeNormal()|Look),-1.f,1.f);
        const int32 Room=QVent::RoomAt({P.Center.X,P.Center.Y,P.Center.Z});
        Candidates.Add({I,D2,P.Touch.Live()?(I==Foreground?-1001.f:-1000.f):QVent::Priority(FMath::Sqrt(D2),Aim,P.bGuided,EyeRoom,Room)});
    }
    Candidates.Sort([](const FDistance& A,const FDistance& B){return A.Score<B.Score;});
    VisibleAir.Reset();
    Active=0;TravelMM=0;PinError=0;int32 N=0;
    for(const auto& E:Candidates)
    {
        FPanel& A=Cloth[E.Index];
        if(Active>=10 || (N+A.P.Num()>22000 && Active>1))break;
        if(!A.Surface.IsValid())continue;
        N+=A.P.Num();++Active;
        const float Fade=FMath::Clamp((9.f-FMath::Sqrt(E.D2))*.34f,0.f,1.f);
        if(A.LastAdvance>=0.f && Now-A.LastAdvance>.47f)
        {
            // A panel can be many metres outside the simulation budget while
            // the door closes. Do not replay its stale launch velocity.
            const float Tail=FMath::Exp(-4.1f*(Now-A.LastAdvance));
            for(int32 I=0;I<A.P.Num();++I)
                A.Previous[I]=A.P[I]=A.Rest[I]+(A.P[I]-A.Rest[I])*Tail;
        }
        A.LastAdvance=Now;
        QVent::Patch Patch;
        auto Location=[](const FVector3f& V){return QVent::Point{V.X,V.Y,V.Z};};
        Patch.Sample(Airflow,A.Rows,A.Cols,Location(A.Center),Location(A.Front),
            [&](int I){return Location(A.Rest[I]);});
        if(A.Touch.Live())PrepareContact(A);
        const bool NearWalker=bWalking && A.Rail>=0 && A.Here>0.f && FMath::Abs((A.Center-Here)|A.Front)<.31f;
        for(int32 I=Steps-1;I>=0;--I)A.Step(Step,Now-I*Step,Fade,Patch,NearWalker?&Here:nullptr);
        auto& Meter=VisibleAir.AddDefaulted_GetRef();
        Meter.Panel=E.Index;Meter.Room=Patch.RoomID;
        Meter.JetX=float(Patch.ApertureMean.X);Meter.JetY=float(Patch.ApertureMean.Y);
        Meter.SumX=float(Patch.LocalMean.X);Meter.SumY=float(Patch.LocalMean.Y);
        Meter.PeakMPS=Patch.MaxFlow;
        A.Present(false);
        if(A.bMoving){A.PresentHooks(false);A.bMoving=false;}
        for(int32 I=0;I<A.P.Num();++I)
        {
            const float MM=(A.P[I]-A.Rest[I]).Size()*1000;
            Meter.SumSquare+=MM*MM;Meter.PeakMM=FMath::Max(Meter.PeakMM,MM);
            TravelMM=FMath::Max(TravelMM,MM);
            if(A.Free[I]==0)PinError=FMath::Max(PinError,MM);
        }
    }
    for(auto& A:Cloth)if(A.bMoving){A.Present(false);A.PresentHooks(false);A.bMoving=false;}
    Obstacles.Reset();
}

FString FQilanClothSystem::WindReport()const
{
    FString Text=TEXT(",\"gust\":[");
    bool First=true;
    for(const auto& M:VisibleAir)
    {
        if(!Cloth.IsValidIndex(M.Panel))continue;
        if(!First)Text+=TEXT(",");
        First=false;
        const auto& A=Cloth[M.Panel];
        const float RMS=FMath::Sqrt(M.SumSquare/float(FMath::Max(1,A.P.Num())));
        Text+=FString::Printf(TEXT("[\"%s\",%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.3f]"),
            *A.MeterKey,M.Room,M.JetX,M.JetY,M.SumX,M.SumY,M.PeakMPS,RMS,M.PeakMM);
    }
    return Text+TEXT("]");
}
