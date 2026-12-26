// Measured strokes shared by the textile simulation, click test and glides.
bool FQilanClothSystem::Rig(FPanel& A,const FJsonObject& Info,const TArray<uint8>& Stream)
{
    if(!Info.HasField(TEXT("runner")))return true;
    const auto& Record=Info.GetObjectField(TEXT("runner"));
    A.TravelAxis=Record->GetIntegerField(TEXT("axis"));
    A.Period=Record->GetIntegerField(TEXT("step"));
    A.Frames=Record->GetIntegerField(TEXT("steps"));
    const int32 Offset=Record->GetIntegerField(TEXT("offset"));
    const FString Name=Record->GetStringField(TEXT("id"));
    const int32 N=A.Rest.Num();
    if(A.Frames<2||A.Frames>100||A.Period<2||A.Period>60||(A.Cols-1)%A.Period!=0||
       A.TravelAxis<0||A.TravelAxis>1||Offset<0||int64(Offset)+int64(N)*A.Frames*8>Stream.Num()||
       !A.bGuided||Name.IsEmpty()||Name.Len()>20)return false;
    for(TCHAR C:Name)if(!((C>='a'&&C<='z')||(C>='0'&&C<='9')))return false;
    A.Rail=Drives.IndexOfByPredicate([&](const FDrive& D){return D.ID==Name;});
    if(A.Rail<0)
    {
        if(Drives.Num()>=24)return false;
        A.Rail=Drives.AddDefaulted();
        FDrive& Drive=Drives[A.Rail];
        Drive.ID=Name;
        Drive.Line=(Name==TEXT("suite")||Name==TEXT("suitewest"))?3:
            (Name==TEXT("sage")||Name==TEXT("apricot"))?4:
            (Name==TEXT("guest")||Name==TEXT("study"))?2:0;
    }
    A.Dressed=A.Rest;
    A.Paths.SetNumUninitialized(N*A.Frames);
    static_assert(sizeof(FVector2f)==8);
    FMemory::Memcpy(A.Paths.GetData(),Stream.GetData()+Offset,N*A.Frames*8);
    for(const auto& V:A.Paths)if(V.ContainsNaN()||V.SizeSquared()>64.f)return false;
    const auto& L=A.Paths[(A.Frames-1)*N];const auto& R=A.Paths[A.Frames*N-1];
    auto& D=Drives[A.Rail];
    D.Stroke=FMath::Max(D.Stroke,FMath::Max(FMath::Abs(L[A.TravelAxis]),FMath::Abs(R[A.TravelAxis])));
    A.PocketMin[A.TravelAxis]=A.Rest[0][A.TravelAxis];A.PocketMax[A.TravelAxis]=A.Rest[A.Cols-1][A.TravelAxis];
    return true;
}

FVector3f FQilanClothSystem::FPanel::Sample(int32 Index,float S) const
{
    const int32 N=Dressed.Num();
    const float Phase=S*Frames;
    const int32 K=FMath::Min(Frames-1,FMath::FloorToInt(Phase));
    const auto Shift=FMath::Lerp(K?Paths[(K-1)*N+Index]:FVector2f::ZeroVector,Paths[K*N+Index],Phase-K);
    return Dressed[Index]+FVector3f(Shift.X,Shift.Y,0.f);
}

void FQilanClothSystem::FPanel::Slide(float S)
{
    if(S==Here)return;
    const int32 N=P.Num();
    // Carry velocity in the co-moving frame. Changing drive positions must
    // not impart a velocity spike to a low-rate or previously culled panel.
    Center=FVector3f::ZeroVector;
    for(int32 I=0;I<N;++I)
    {
        const FVector3f Next=Sample(I,S);
        const FVector3f Shift=Next-Rest[I];
        // A little physical lead/lag remains below the moving tape. Carry
        // both Verlet states equally: low-rate packets cannot inject energy.
        const FVector3f Drag=Touch.Owns(I)?QFiber::Trim(Shift,.019f)*(.24f*Free[I]):FVector3f::ZeroVector;
        Rest[I]=Next;P[I]+=Shift-Drag;Previous[I]+=Shift-Drag;
        if(Free[I]<.001f)P[I]=Previous[I]=Next;
        Center+=Next;
    }
    Center/=float(N);
    PocketMin[TravelAxis]=Rest[0][TravelAxis];PocketMax[TravelAxis]=Rest[Cols-1][TravelAxis];
    for(int32 I=0;I<N;++I)
    {
        const float Trial=P[I][TravelAxis];
        const float Fit=FMath::Clamp(Trial,PocketMin[TravelAxis],PocketMax[TravelAxis]);
        if(Fit!=Trial)P[I][TravelAxis]=Previous[I][TravelAxis]=Fit;
    }
    // Bending and shear links have a different target at every fold angle.
    for(auto& Edge:Stitches)Edge.Rest=(Rest[Edge.A]-Rest[Edge.B]).Size();
    Here=S;bMoving=true;
}

void FQilanClothSystem::FPanel::PresentHooks(bool First)
{
    if(Rail<0||!Surface.IsValid())return;
    TArray<int32> Faces;
    TArray<FVector> V,Norm;
    TArray<FVector2D> Tex;
    TArray<FLinearColor> Lights;
    TArray<FProcMeshTangent> T;
    // A recessed wheeled shoe, a small brass throat and a folded-in clip.
    // Both the hook and its pin follow the same vertex as the stitched tape.
    auto Block=[&](FVector C,const FVector B)
    {
        const int32 Start=V.Num();
        for(int32 Face=0;Face<6;++Face)
        {
            const int32 A=Face/2,S=Face%2?1:-1;
            const int32 J=(A+1)%3,K=(A+2)%3;
            FVector Normal=FVector::ZeroVector;Normal[A]=S;
            FVector U=FVector::ZeroVector;U[J]=1.;
            for(int32 I=0;I<4;I++)
            {
                FVector Q=C;Q[A]+=S*B[A];Q[J]+=(I==1||I==2?1.:-1.)*B[J];Q[K]+=(I>=2?S:-S)*B[K];
                V.Add(Q);
                if(First){Norm.Add(Normal);Tex.Emplace(double(I==1||I==2),double(I>=2));T.Emplace(U,false);}
            }
            if(First)
            {
                const int32 J0=Start+Face*4;
                Faces.Append({J0,J0+2,J0+1,J0,J0+3,J0+2});
            }
        }
    };
    for(int32 Col=0;Col<Cols;Col+=Period)
    {
        FVector C=FVector(P[P.Num()-Cols+Col])*100.;
        // Pair of leading edges in a closed track share a split clip.
        const double Inset=(Col==0?1.:Col==Cols-1?-1.:0.)*.483;
        C[TravelAxis]+=Inset;
        Block(C+FVector(0,0,.991),FVector(.438,.438,.278));
        Block(C+FVector(0,0,.400),FVector(.117,.117,.325));
        Block(C+FVector(0,0,.027),FVector(.319,.240,.084));
    }
    if(First)
    {
        Surface->CreateMeshSection_LinearColor(1,V,Faces,Norm,Tex,Lights,T,false,false);
        const TCHAR* Path=TEXT("/Game/Qilan/Materials/MI_Bronze.MI_Bronze");
        if(auto* Brass=LoadObject<UMaterialInterface>(nullptr,Path))Surface->SetMaterial(1,Brass);
    }
    else
    {
        auto* Strip=Surface->GetProcMeshSection(1);
        if(!Strip||Strip->ProcVertexBuffer.Num()!=V.Num())return;
        // UE retains the registered normals/UVs for unchanged attributes.
        Surface->UpdateMeshSection_LinearColor(1,V,Norm,Tex,Lights,T,false);
    }
}
double FQilanClothSystem::DriveWatts()const
{
    double Load=0.;
    for(const auto& D:Drives)
    {
        if(D.bPowered)
            Load+=D.bManual||FMath::Abs(D.Speed)<.0001f?.37:24.6;
    }
    return Load;
}
bool FQilanClothSystem::InMotion()const
{
    if(Grip.Leaf>=0 || (Cloth.IsValidIndex(Foreground)&&Cloth[Foreground].Touch.Live()) ||
       (Cloth.IsValidIndex(Settling)&&Cloth[Settling].Touch.Live()))return true;
    for(const FDrive& D:Drives)if(D.Current!=D.Target)return true;
    return false;
}
void FQilanClothSystem::Restore()
{
    Grip={};
    Foreground=Settling=INDEX_NONE;
    for(auto& A:Cloth)if(A.Touch.Live())
    {
        A.Touch.End(A.State());
        A.Previous=A.P=A.Rest;
        A.bMoving=true;
    }
    Obstacles.Reset();
    for(FDrive& D:Drives){D.Speed=0.f;D.bManual=false;D.bObstructed=false;D.Target=0.f;}
}
FString FQilanClothSystem::Status()const
{
    if(!Drives.Num())return GripStatus();
    FString Out=TEXT(",\"curtains\":[");
    for(int32 I=0;I<Drives.Num();I++)
    {
        const auto& D=Drives[I];
        if(I)Out+=TEXT(",");
        Out+=FString::Printf(TEXT("{\"id\":\"%s\",\"p\":%.4f,\"goal\":%.4f,\"power\":%d,\"line\":%d,\"blocked\":%d,\"pull\":%d}"),
            *D.ID,D.Current,D.Target,int32(D.bPowered),D.Line,int32(D.bObstructed),Grip.Rail==I?(Grip.Moved?2:1):0);
    }
    return Out+TEXT("]")+GripStatus();
}
FString FQilanClothSystem::Action(int32 Button)const
{
    if(IsFabric(Button) && Cloth.IsValidIndex(Button-FabricStart))
    {
        const auto& A=Cloth[Button-FabricStart];
        return FString(TEXT("fabric_"))+A.Kind+TEXT("_")+A.MeterKey;
    }
    return Drives.IsValidIndex(Button-600)?FString(TEXT("shade:"))+Drives[Button-600].ID:FString();
}
// Derive direction from the actual leaf. Opposing leaves share a runner
// but their leading hems move in opposite directions. No view-name cases.
void FQilanClothSystem::Take(int32 Button,const FVector& Eye,const FVector& Direction,double Reach)
{
    if(Clasped()>=0 || !IsShade(Button))return;
    int32 Leaf=INDEX_NONE;
    double Hit=FMath::Min(280.5,Reach+.48);
    QFiber::Hit Triangle;
    if(Select(Eye,Direction,Hit,&Leaf,&Triangle)!=Button || !Cloth.IsValidIndex(Leaf))return;
    auto& A=Cloth[Leaf];
    const int32 Axis=A.TravelAxis;
    double Length=0.;
    if(A.Rail>=0)
    {
        const double L=A.Sample(0,1.f)[Axis]-A.Dressed[0][Axis];
        const double R=A.Sample(A.Cols-1,1.f)[Axis]-A.Dressed[A.Cols-1][Axis];
        Length=FMath::Abs(L)>FMath::Abs(R)?L:R;
        if(FMath::Abs(Length)<.04)return;
    }
    StartContact(Leaf,Triangle,Direction);
    if(!A.Touch.Live() && A.Rail<0)return;
    Grip={};Grip.Leaf=Leaf;Grip.Rail=A.Rail;Grip.Axis=Axis;Grip.Travel=Length*100.;
    Grip.Start=Eye+Direction*Hit;Grip.Observer=Eye;Grip.Depth=Hit;Grip.Look=Direction;
    if(A.Rail<0)return;
    auto& D=Drives[A.Rail];
    Grip.At=D.Current;
    Grip.Braking=D.Current!=D.Target;
    D.bManual=false;D.Target=D.Current;D.Speed=0.f;
}
void FQilanClothSystem::Pull(const FVector& Eye,const FVector& Direction)
{
    if(!Cloth.IsValidIndex(Grip.Leaf))return;
    const double Facing=Direction|Grip.Look;
    if(FVector::DistSquared(Eye,Grip.Observer)>FMath::Square(35.) || Facing<.26)
    {
        LetGo(false);
        return;
    }
    auto& A=Cloth[Grip.Leaf];
    // A human pinch lifts the face before translating it. The capture plane
    // is perpendicular to the FIRST ray, so clicks on off-axis hems do not
    // jump. Moving the observer a few centimetres also controls depth.
    FVector Delta=Eye+Direction*(Grip.Depth/Facing)-Grip.Start;
    const double Gather=FMath::Max(0.,Delta.Size()-.32);
    if(A.Rail<0)
    {
        Delta-=Grip.Look*FMath::Min(8.4,Gather*.51);
        A.Touch.Request(FVector3f(Delta*.01));
        return;
    }
    // A separate fixed rail plane preserves both the calibrated hand stroke
    // and the light-touch motor toggle. The local pinch is never ray-picked
    // again through folds during travel.
    const int32 Across=1-Grip.Axis;
    const double Den=Direction[Across];
    const double T=FMath::Abs(Den)<.063?-1.:(Grip.Start[Across]-Eye[Across])/Den;
    const bool Valid=T>=.15 && T<=560.;
    if(Valid)
    {
        const FVector Along=Eye+Direction*T-Grip.Start;
        Delta[Grip.Axis]=Along[Grip.Axis];
        Delta.Z=Along.Z;
    }
    const double Move=Delta[Grip.Axis];
    const bool Lift=FMath::Abs(Delta.Z)>3.2 && FMath::Abs(Delta.Z)>2.*FMath::Abs(Move);
    const double Depth=(Eye-Grip.Observer)[Across];
    const double Raised=FMath::Max(0.,FMath::Abs(Delta.Z)-.52);
    Delta[Across]=Depth+A.Outward*FMath::Min(12.,Raised*.72);
    A.Touch.Request(FVector3f(Delta*.01));
    // Once a fabric pinch has visibly raised a fold it is no longer a
    // tap on the motor, even if the user returns to the original pixel.
    if(!Grip.Moved && (FMath::Abs(Delta.Z)>1.15 || FMath::Abs(Depth)>1.15))Grip.Braking=true;
    if(!Grip.Moved && (Lift || FMath::Abs(Depth)>2.6))
    {
        Grip.Braking=true;
        return;
    }
    if(!Valid || (!Grip.Moved && FMath::Abs(Move)<1.6))return;
    auto& D=Drives[Grip.Rail];
    Grip.Moved=true;
    double At=FMath::Clamp(Grip.At+Move/Grip.Travel,0.,1.);
    const double EndBand=FMath::Min(.046,2.25/FMath::Abs(Grip.Travel));
    At=At<=EndBand?0.:At>=1.-EndBand?1.:At;
    D.bManual=true;
    if(D.bObstructed && FMath::IsNearlyEqual(D.Current,float(At),.0001f))return;
    D.Target=float(At);
}
void FQilanClothSystem::LetGo(bool Confirm)
{
    if(!Cloth.IsValidIndex(Grip.Leaf))return;
    const FClasp Last=Grip;Grip={};
    auto& A=Cloth[Last.Leaf];
    A.Touch.Release(Confirm);
    if(Last.Rail<0)return;
    auto& D=Drives[Last.Rail];
    if(!Confirm)
    {
        D.bManual=false;D.Speed=0.f;D.Target=D.Current;
    }
    else if(!Last.Moved && !Last.Braking)
    {
        // A released click, never a lost pointer or breaker transition.
        A.Touch.End(A.State());
        Press(600+Last.Rail);
    }
    // A quick swipe can deliver the last packet and release together.
    // DriveTick still sweeps that sample against this frame's obstacles.
}
bool FQilanClothSystem::Press(int32 Button)
{
    const int32 I=Button-600;
    if(!Drives.IsValidIndex(I))return false;
    auto& D=Drives[I];
    if(!D.bPowered || Grip.Rail==I)return false;
    D.bManual=false;D.bObstructed=false;D.Speed=0.f;
    if(D.Current!=D.Target)D.Target=D.Current;
    else D.Target=D.Current>.5f?0.f:1.f;
    return true;
}
bool FQilanClothSystem::Command(const FString& Op)
{
    if(!Op.StartsWith(TEXT("shade_"),ESearchCase::CaseSensitive))return false;
    FString ID,Act;
    if(!Op.Mid(6).Split(TEXT("_"),&ID,&Act))return false;
    const int32 I=Drives.IndexOfByPredicate([&](const FDrive& D){return D.ID==ID;});
    if(I<0)return false;
    auto& D=Drives[I];if(!D.bPowered || Grip.Rail==I)return false;
    if(Act==TEXT("toggle"))return Press(I+600);
    float Goal=0;
    if(Act==TEXT("open"))Goal=0.f;
    else if(Act==TEXT("close"))Goal=1.f;
    else if(Act==TEXT("stop"))Goal=D.Current;
    else if(Act.StartsWith(TEXT("pos"),ESearchCase::CaseSensitive))
    {
        const FString Number=Act.Mid(3);
        if(Number.IsEmpty()||Number.Len()>3)return false;
        for(TCHAR Ch:Number)if(Ch<'0'||Ch>'9')return false;
        const int32 P=FCString::Atoi(*Number);if(P>100)return false;
        Goal=float(P)*.01f;
    }
    else return false;
    if((D.Target-D.Current)*(Goal-D.Current)<=0)D.Speed=0;
    D.bManual=false;D.Target=Goal;D.bObstructed=false;
    return true;
}
void FQilanClothSystem::Obstacle(const FVector& Position,const FVector& Extent)
{
    Obstacles.Add({FVector3f((Position-Extent)*.01),FVector3f((Position+Extent)*.01)});
}
bool FQilanClothSystem::Intercept(int32 Index,float To)const
{
    for(const FPanel& P:Cloth)
    {
        if(P.Rail!=Index)continue;
        const int32 Across=1-P.TravelAxis;
        const float L=P.Rest[0][P.TravelAxis],R=P.Rest[P.Cols-1][P.TravelAxis];
        const float NextL=P.Sample(0,To)[P.TravelAxis],NextR=P.Sample(P.Cols-1,To)[P.TravelAxis];
        for(const auto& B:Obstacles)
        {
            if(B.Min.Z>P.PocketMax.Z||B.Max.Z<P.PocketMin.Z||
               B.Max[Across]<P.PocketMin[Across]||B.Min[Across]>P.PocketMax[Across])continue;
            // Pause in front of an obstruction. The clear path always
            // remains available for opening after a blocked forward stroke.
            const float A=B.Min[P.TravelAxis]-.009f,H=B.Max[P.TravelAxis]+.009f;
            if((NextL<L&&NextL<H&&L>A)||(NextR>R&&NextR>A&&R<H))return true;
        }
    }
    return false;
}
void FQilanClothSystem::DriveTick(float Dt,const FVector& Eye,int32 Circuits)
{
    if(InMotion())Obstacle(Eye-FVector(0,0,67.),FVector(19.,19.,87.));
    for(int32 I=0;I<Drives.Num();I++)
    {
        FDrive& D=Drives[I];
        D.bPowered=(Circuits&(1<<D.Line))!=0;
        if(D.bManual)
        {
            // The clutch is independent of the motor circuit. Advance over
            // the measured cloth poses, clipping to the last 16 mm of safe
            // travel even when a single remote packet crossed the whole rail.
            const float Span=FMath::Abs(D.Target-D.Current)*D.Stroke;
            const int32 Steps=FMath::Clamp(FMath::CeilToInt(Span/.016f),1,500);
            const float Start=D.Current;
            D.Speed=0.f;
            if(D.Target!=Start)
            {
                D.bObstructed=false;
                for(int32 Step=1;Step<=Steps;++Step)
                {
                    const float Next=Step==Steps?D.Target:FMath::Lerp(Start,D.Target,float(Step)/Steps);
                    if(Intercept(I,Next))
                    {
                        D.bObstructed=true;D.Target=D.Current;break;
                    }
                    D.Current=Next;
                }
                if(D.Current!=Start)for(FPanel& A:Cloth)if(A.Rail==I)A.Slide(D.Current);
            }
            if(Grip.Rail!=I)D.bManual=false;
            continue;
        }
        if(!D.bPowered){D.Speed=0.;D.Target=D.Current;continue;}
        if(D.Current==D.Target){D.Speed=0.;continue;}
        const float Remain=FMath::Abs(D.Current-D.Target)*D.Stroke;
        // m, s. Constant speed with eased carriage acceleration and braking.
        D.Speed=FMath::Min(FMath::Min(.53f,D.Speed+Dt*1.42f),FMath::Sqrt(2.f*1.68f*Remain));
        const float Next=Remain<=D.Speed*Dt+.00008f?D.Target:D.Current+FMath::Sign(D.Target-D.Current)*D.Speed*Dt/D.Stroke;
        if(Intercept(I,Next))
        {
            D.bObstructed=true;D.Target=D.Current;D.Speed=0.f;continue;
        }
        D.Current=Next;
        for(FPanel& A:Cloth)if(A.Rail==I)A.Slide(Next);
    }
    // Interaction uses the same obstacle snapshot after the rail sweep.
}

int32 FQilanClothSystem::Select(const FVector& Eye,const FVector& Direction,double& Distance,int32* Leaf,QFiber::Hit* Contact,bool bRailsOnly)const
{
    const FVector3f O(Eye*.01),D(Direction);
    float Limit=float(Distance*.01);
    int32 Result=-1;
    for(const auto& A:Cloth)
    {
        if((bRailsOnly && A.Rail<0)||!A.Surface.IsValid())continue;
        float L=0,H=Limit;
        for(int32 K=0;K<3;++K)
        {
            const float Lo=A.MinP[K]-.002f-O[K],Hi=A.MaxP[K]+.002f-O[K];
            if(FMath::Abs(D[K])<1.e-7f)
            {
                if(Lo>0||Hi<0)H=-1.f;
                continue;
            }
            const float T=Lo/D[K],S=Hi/D[K];
            L=FMath::Max(L,FMath::Min(T,S));H=FMath::Min(H,FMath::Max(T,S));
        }
        if(H<L||H<.015f)continue;
        const int32 W=A.Cols;
        auto Face=[&](int32 I,int32 J,int32 K)
        {
            const auto& P=A.P[I];
            const FVector3f E=A.P[J]-P,F=A.P[K]-P,G=FVector3f::CrossProduct(D,F);
            const float Det=G|E;if(FMath::Abs(Det)<1.e-10f)return;
            const FVector3f R=O-P;
            const float U=(G|R)/Det;if(U<0||U>1)return;
            const FVector3f N=FVector3f::CrossProduct(R,E);
            const float V=(D|N)/Det;if(V<0||U+V>1)return;
            const float T=(F|N)/Det;
            if(T<=.015f || T>=Limit)return;
            if(A.Rail<0 && !(A.Catchable[I]||A.Catchable[J]||A.Catchable[K]))return;
            const int32 Index=int32(&A-Cloth.GetData());
            Limit=T;
            Result=A.Rail>=0?600+A.Rail:FabricStart+Index;
            if(Leaf)*Leaf=Index;
            if(Contact)*Contact=QFiber::Hit{{I,J,K},{1.f-U-V,U,V}};
        };
        for(int32 Y=0;Y<A.Rows-1;Y++)
        {
            const int32 R=Y*W;
            const float Z0=O.Z+L*D.Z,Z1=O.Z+H*D.Z;
            const float Low=FMath::Min(Z0,Z1),High=FMath::Max(Z0,Z1);
            if(FMath::Min(A.RowZ[Y].X,A.RowZ[Y+1].X)>High+.001f ||
               FMath::Max(A.RowZ[Y].Y,A.RowZ[Y+1].Y)<Low-.001f)continue;
            for(int32 I=R;I<R+W-1;I++){Face(I,I+1,I+1+W);Face(I,I+1+W,I+W);}
        }
    }
    if(Result>=0)Distance=100.*Limit;
    return Result;
}
