// Interaction adapter. Only the last held fold and one preceding release can
// run the high frequency solve. Idle panels retain the original air budget.
QFiber::Sheet<FVector3f> FQilanClothSystem::FPanel::State()
{
    return {P.GetData(),Previous.GetData(),Rest.GetData(),Free.GetData(),InvMass.GetData(),
            P.Num(),Cols,Range,PocketMin,PocketMax,bGuided,TravelAxis,Outward};
}
void FQilanClothSystem::FPanel::Layout()
{
    using QFiber::Cut;
    Pattern=Kind==TEXT("curtain")?Cut::Drape:Kind==TEXT("voile")?Cut::Sheer:
            Kind==TEXT("shirt")?Cut::Poplin:Kind==TEXT("knit")?Cut::Knit:
            Kind==TEXT("duvet")?Cut::Quilt:Kind==TEXT("terry")?Cut::Terry:
            Kind==TEXT("throw")?Cut::Wool:Cut::Linen;
    if(bGuided && Rail<0)
    {
        const auto U=Rest[Cols-1]-Rest[0];
        TravelAxis=FMath::Abs(U.X)>=FMath::Abs(U.Y)?0:1;
    }
    RowZ.SetNum(Rows);
    if(Rail>=0)return; // A header tap is still a valid motor command.

    // Keep seams registered with their separately modelled bindings, buttons
    // and cuffs. A finger on the hem may catch the neighbouring loose face;
    // the fully sewn middle of a pillow must not act as a movable target.
    const int32 Count=Rest.Num();
    TArray<float> Gap;
    Gap.SetNumUninitialized(Count);
    Catchable.SetNumUninitialized(Count);
    for(int32 I=0;I<Count;++I)Gap[I]=Free[I]>.001f?0.f:1.f;
    for(int32 Pass=0;Pass<2;++Pass)
    {
        const int32 Sign=Pass?1:-1;
        for(int32 K=0;K<Count;++K)
        {
            const int32 I=Pass?Count-1-K:K;
            if(Gap[I]==0.f)continue;
            if((Pass && I%Cols<Cols-1)||(!Pass && I%Cols>0))
                Gap[I]=FMath::Min(Gap[I],Gap[I+Sign]+(Rest[I]-Rest[I+Sign]).Size());
            const int32 J=I+Cols*Sign;
            if(J>=0 && J<Count)Gap[I]=FMath::Min(Gap[I],Gap[J]+(Rest[I]-Rest[J]).Size());
        }
    }
    for(int32 I=0;I<Count;++I)Catchable[I]=uint8(Gap[I]<=.043f);
}

void FQilanClothSystem::LoadGuards(const FJsonObject& World)
{
    TSet<int32> Walk;
    if(World.HasField(TEXT("walkOnly")))
        for(const auto& Index:World.GetArrayField(TEXT("walkOnly")))Walk.Add(int32(Index->AsNumber()));
    auto Import=[&](const TCHAR* Name,bool bSolids)
    {
        if(!World.HasField(Name))return;
        const auto& Group=World.GetArrayField(Name);
        for(int32 I=0;I<Group.Num();++I)
        {
            if(bSolids && Walk.Contains(I))continue;
            const auto& Box=Group[I]->AsArray();
            if(Box.Num()<3)continue;
            const auto& P=Box[0]->AsArray();
            const auto& D=Box[1]->AsArray();
            if(P.Num()!=3||D.Num()!=3)continue;
            auto Vector=[](const auto& V)
            {
                return FVector3f(float(V[0]->AsNumber()),float(V[1]->AsNumber()),float(V[2]->AsNumber()));
            };
            const float Yaw=FMath::DegreesToRadians(float(Box[2]->AsNumber()));
            Structure.Add({Vector(P),Vector(D)*.5f,FMath::Cos(Yaw),FMath::Sin(Yaw),false});
        }
    };
    Import(TEXT("solids"),true);
    Import(TEXT("bathSupports"),false);
    Import(TEXT("handSupports"),false);

    // The exported paired sheer identifies the glass side even for a rotated
    // return bay. If the pair is absent keep the original fully fitted limits.
    for(int32 I=0;I+1<Cloth.Num();++I)
    {
        auto& A=Cloth[I];
        const auto& B=Cloth[I+1];
        if(A.Rail<0||B.Pattern!=QFiber::Cut::Sheer||!B.bGuided)continue;
        const int32 Cross=1-A.TravelAxis;
        const float Offset=A.Center[Cross]-B.Center[Cross];
        if(FMath::Abs(Offset)>.06f && FMath::Abs(Offset)<.19f && (A.Center-B.Center).Size()<.34f)
            A.Outward=Offset>0.f?1:-1;
    }
}
void FQilanClothSystem::StartContact(int32 Index,const QFiber::Hit& Hit,const FVector& Direction)
{
    auto& A=Cloth[Index];
    if(!A.Touch.Begin(A.State(),A.Pattern,Hit,FVector3f(-Direction)))return;
    if(!A.bGuided)
    {
        const auto Grid=A.State();
        for(const auto& B:Cloth)if(A.Touch.NearLayer(B.MinP,B.MaxP))
            A.Touch.Layer(Grid,B.P.GetData(),B.P.Num(),B.Cols,&A==&B);
    }
    if(Index!=Foreground)
    {
        if(Settling!=Index && Cloth.IsValidIndex(Settling))
        {
            auto& Previous=Cloth[Settling];
            Previous.Touch.End(Previous.State());
        }
        Settling=Foreground;
        Foreground=Index;
    }
}
void FQilanClothSystem::PrepareContact(FPanel& A)
{
    A.Touch.Prepare(A.State());
    for(const auto& B:Structure)A.Touch.Obstacle(B);
    for(const auto& B:Obstacles)A.Touch.Obstacle({(B.Min+B.Max)*.5f,(B.Max-B.Min)*.5f,1.f,0.f,true});
}
bool FQilanClothSystem::GripSignal(FVector& PosCm,float& Intensity,float& Wet)const
{
    PosCm=FVector::ZeroVector;Intensity=0.f;Wet=0.f;
    if(!Cloth.IsValidIndex(Grip.Leaf))return false;
    const auto& C=Cloth[Grip.Leaf].Touch;
    if(!C.Holding())return false;
    PosCm=FVector(C.Position)*100.;
    Intensity=C.Rub;
    return true;
}
FString FQilanClothSystem::GripStatus()const
{
    if(!Cloth.IsValidIndex(Foreground)||!Cloth[Foreground].Touch.Live())return TEXT(",\"clothGrip\":null");
    const auto& A=Cloth[Foreground];
    const auto& C=A.Touch;
    const TCHAR* Mode=!C.Holding()?TEXT("settle"):Grip.Moved?TEXT("rail"):TEXT("pinch");
    return FString::Printf(TEXT(",\"clothGrip\":{\"id\":\"%s\",\"kind\":\"%s\",\"held\":%d,\"mode\":\"%s\",\"p\":[%.4f,%.4f,%.4f],\"pull\":%.1f,\"force\":%.2f,\"strain\":%.4f,\"rub\":%.3f,\"contacts\":%d}"),
            *A.MeterKey,*A.Kind,int32(C.Holding()),Mode,C.Position.X,C.Position.Y,C.Position.Z,
            C.Travel*1000.f,C.Force,C.Peak,C.Rub,C.Contacts);
}
