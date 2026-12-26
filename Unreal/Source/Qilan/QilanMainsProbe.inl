// Developer-only offline regression. Move the lens, keep the station index
// unchanged, and exercise both directions of the real command parser.
// Never enabled by a message or in a streamed or rendered session.
#if !UE_BUILD_SHIPPING
    static const bool TestIncoming=FParse::Param(FCommandLine::Get(),TEXT("QIncomingProbe")) &&
        FParse::Param(FCommandLine::Get(),TEXT("nullrhi")) &&
        FParse::Param(FCommandLine::Get(),TEXT("unattended")) &&
        FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")) &&
        !FParse::Param(FCommandLine::Get(),TEXT("QPinProbe")) &&
        !FParse::Param(FCommandLine::Get(),TEXT("QServiceProbe")) &&
        !FCString::Strifind(FCommandLine::Get(),TEXT("URL="));
    if(TestIncoming && Owner.Lens && Owner.StreamFPS==0 && Owner.GalleryCount>0)
    {
        static bool Measured=false;
        if(Measured)return;
        Measured=true;
        const FVector Was=Owner.Lens->GetComponentLocation();
        const QSupply::Model Original=M;
        const auto Flags=[&]()->int32
        {
            return int32(M.Main) | (int32(M.Open(QSupply::VInlet))<<1) |
                (int32(M.Open(QSupply::VGas))<<2) | (int32(M.Open(QSupply::VCook))<<3) |
                (int32(M.In(QSupply::PHob))<<4);
        };
        const TCHAR* Keys[]={TEXT("master"),TEXT("inlet"),TEXT("gas"),TEXT("cook"),TEXT("hob")};
        int32 Failed=0,Actions=0,HintChecks=0,TouchChecks=0;
        int32 Hit[5]={INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE};
        TArray<int32> TouchPoints[5];
        for(int32 I=0;I<Parts.Num();++I)
        {
            const FPiece* Part=Target(First+I);
            if(Part)for(int32 J=0;J<5;++J)if(Part->Terminal.Key==Keys[J])
            {
                if(Hit[J]==INDEX_NONE)Hit[J]=First+I;
                TouchPoints[J].Add(First+I);
            }
        }
        for(int32 K=0;K<Owner.Stations.Num();++K)
        {
            const auto& View=Owner.Stations[K];
            Owner.Lens->SetWorldLocation(View.Eye);
            int32 Mask[2]={},Change[2]={};
            const int32 Location=FuelRoom();
            bool Good=Owner.Lens->GetComponentLocation().Equals(View.Eye,.03);
            for(int32 Start=0;Start<2;++Start)
            {
                for(int32 Index=0;Index<5;++Index)
                {
                    M=Original;
                    M.SetMain(Start!=0);
                    M.Valve(QSupply::VInlet,Start!=0);
                    M.Valve(QSupply::VGas,Start!=0);
                    M.Valve(QSupply::VCook,Start!=0);
                    M.Plug(QSupply::PHob,Start!=0);
                    const int32 BeforeBits=Flags(),BitToTest=1<<Index;
                    FTerminal Terminal;
                    Good=Good && Decode(Keys[Index],Terminal);
                    const bool Allowed=(Location==1)||(Location==2&&Index>=3);
                    Good=Good && ((Access(Terminal)==EAccess::Allowed)==Allowed);
                    ++HintChecks;
                    for(const int32 Actual:TouchPoints[Index])
                    {
                        const FString Tip=Hint(Actual);
                        const bool Blocked=Tip.Contains(TEXT("B1 utility room"));
                        Good=Good && !Tip.IsEmpty() && (Blocked!=Allowed);
                        if(Blocked)Good=Good && (Tip.Contains(TEXT("kitchen"))==(Index>=3));
                        ++TouchChecks;
                    }
                    const bool Took=Input(FString::Printf(TEXT("net_%s_%d"),Keys[Index],1-Start));
                    const int32 Difference=Flags()^BeforeBits;
                    if(Took)Mask[Start]|=BitToTest;
                    if(Difference==BitToTest)Change[Start]|=BitToTest;
                    Good=Good && BeforeBits==(Start?31:0) && Difference==(Took?BitToTest:0);
                    ++Actions;
                }
            }
            const int32 Expect=Location==1?31:Location==2?24:0;
            Good=Good && Mask[0]==Expect && Mask[1]==Expect && Change[0]==Expect && Change[1]==Expect;
            if(!Good)++Failed;
            UE_LOG(LogTemp,Display,TEXT("QILAN_INCOMING n=%d key=%s zone=%d on=%d off=%d changedOn=%d changedOff=%d ok=%d"),
                K,*View.Name,Location,Mask[0],Mask[1],Change[0],Change[1],int32(Good));
        }
        M=Original;
        Owner.Lens->SetWorldLocation(Was);
        if(HintChecks!=Actions||TouchChecks!=Actions)++Failed;
        for(int32 J=0;J<5;++J)
            if(TouchPoints[J].Num()!=(J==4?0:J==1?2:1))++Failed;
        if(TouchPoints[1].Num()==2)
        {
            UE_LOG(LogTemp,Display,TEXT("QILAN_GATE_INLETS first=%d second=%d"),TouchPoints[1][0],TouchPoints[1][1]);
        }
        UE_LOG(LogTemp,Display,TEXT("QILAN_GATE_HINTS areas=%d touch=%d targets=%d,%d,%d,%d,%d"),
            HintChecks,TouchChecks,Hit[0],Hit[1],Hit[2],Hit[3],Hit[4]);
        UE_LOG(LogTemp,Display,TEXT("QILAN_INCOMING_END views=%d seats=%d actions=%d failed=%d"),
            Owner.GalleryCount,Owner.Stations.Num()-Owner.GalleryCount,Actions,Failed);
        if(!Failed)FPlatformMisc::RequestExit(false);else FPlatformMisc::RequestExitWithStatus(false,3);
        return;
    }
#endif
