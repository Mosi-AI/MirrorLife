// Local, fixed-camera regression for the same pointer and occlusion tests used
// by the streamed hand. No player or browser command can start this check.
#if !UE_BUILD_SHIPPING
    static const bool ServiceTest=FParse::Param(FCommandLine::Get(),TEXT("QServiceProbe"))&&
        FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))&&FParse::Param(FCommandLine::Get(),TEXT("unattended"))&&
        !FCString::Strifind(FCommandLine::Get(),TEXT("PixelStreamingURL="));
    if(ServiceTest&&Owner.Hands&&Owner.Lens)
    {
        struct FAddress {const TCHAR* Shot;const TCHAR* IDs;};
        static const FAddress Samples[]={
            {TEXT("FeedCoffee"),TEXT("espresso")},
            {TEXT("FeedGrinder"),TEXT("grinder")},
            {TEXT("FeedRice"),TEXT("rice")},
            {TEXT("FeedWash"),TEXT("washer")},
            {TEXT("FeedDryer"),TEXT("dryer")},
            {TEXT("FeedPure"),TEXT("pure")},
            {TEXT("FeedRack"),TEXT("rack")},
            {TEXT("FeedJade"),TEXT("jade")},
            {TEXT("FeedDesk"),TEXT("desk")},
            {TEXT("FeedCold"),TEXT("cold")},
            {TEXT("FeedDock"),TEXT("dock")},
            {TEXT("FeedMedia"),TEXT("media0")},
            {TEXT("FeedAir"),TEXT("air")},
            {TEXT("FeedWine"),TEXT("wine")},
            {TEXT("FeedDish"),TEXT("dish0")},
            {TEXT("FeedOskar"),TEXT("oskar")},
            {TEXT("FeedNural"),TEXT("nural")},
            {TEXT("FeedVent"),TEXT("vent")},
            {TEXT("FeedStride"),TEXT("stride")},
            {TEXT("FeedRally"),TEXT("rally")},
            {TEXT("FeedRead"),TEXT("read")},
            {TEXT("FeedPleat"),TEXT("pleat")},
            {TEXT("FeedNook"),TEXT("nook")},
            {TEXT("FeedKtv"),TEXT("ktv")},
            {TEXT("Board"),TEXT("master inlet gas")},
            {TEXT("WaterEntry"),TEXT("inlet filter boost")},
            {TEXT("DrinkingRack"),TEXT("ro replace purifier")},
            {TEXT("HeatCell"),TEXT("hot heater")},
            {TEXT("WaterZones"),TEXT("kitchen linen ground upper lower roof garden")},
            {TEXT("GasMeter"),TEXT("gas")},
            {TEXT("HobStop"),TEXT("cook")},
            {TEXT("PureSelect"),TEXT("drink")},
            {TEXT("ServicePanelX"),TEXT("master b0 b1 b2 b3 b4 b5 b6 b7 b8 b9 b10 b11 b12")},
            {TEXT("FlushSuite"),TEXT("wc0h wc0f")},
            {TEXT("FlushFamily"),TEXT("wc1h wc1f")},
            {TEXT("FlushGuest"),TEXT("wc2h wc2f")},
            {TEXT("FlushPool"),TEXT("wc3h wc3f")}
        };
        static int32 Done=-10,Tested=0,Missed=0;
        const int32 Frame=Done++;
        if(Frame>=0 && Frame<int32(UE_ARRAY_COUNT(Samples)))
        {
            const auto& Sample=Samples[Frame];
            const int32 Index=Owner.Stations.IndexOfByPredicate([&](const auto& K){return K.Name==Sample.Shot;});
            if(Index<0)
            {
                UE_LOG(LogTemp,Error,TEXT("QILAN_GRIP_MISSING %s"),Sample.Shot);
                ++Missed;return;
            }
            Owner.GoTo(Index,true);
            const auto& View=Owner.Stations[Index];
            Owner.Lens->SetFieldOfView(View.Fov);
            auto& H=*Owner.Hands;
            H.Mode=true;
            TArray<FString> Subjects;
            FString(Sample.IDs).ParseIntoArrayWS(Subjects);
            for(const FString& Subject:Subjects)
            {
                // The inlet valve has a local actuator and a dry repeater on the B1 board.
                // Require a genuine camera ray to the closest physical instance in each room.
                int32 Slot=INDEX_NONE;
                double Closest=DBL_MAX;
                for(int32 N=0;N<Parts.Num();++N)
                {
                    const auto& Candidate=Parts[N];
                    if(!Candidate.Touch||Candidate.Terminal.Key!=Subject)continue;
                    const double Gap=FVector::DistSquared(Candidate.Center,Owner.Lens->GetComponentLocation());
                    if(Gap<Closest){Slot=N;Closest=Gap;}
                }
                if(Slot<0)
                {
                    UE_LOG(LogTemp,Error,TEXT("QILAN_GRIP_MISSING %s"),*Subject);
                    ++Missed;continue;
                }
                const auto& Part=Parts[Slot];
                const FVector Eye=Owner.Lens->GetComponentLocation();
                const auto Cam=Owner.Lens->GetComponentTransform();
                const FVector P=Cam.InverseTransformPositionNoScale(Part.Center);
                const double Span=P.X*FMath::Tan(FMath::DegreesToRadians(double(View.Fov)*.5));
                const double U=FMath::RoundToDouble(500.+500.*P.Y/Span);
                const auto* Client=Owner.GetWorld()->GetGameViewport();
                const auto Size=Client&&Client->Viewport?Client->Viewport->GetSizeXY():FIntPoint(16,9);
                const double Aspect=Size.X>0&&Size.Y>0?double(Size.Y)/double(Size.X):9./16.;
                const double V=FMath::RoundToDouble(500.-500.*P.Z/(Span*Aspect));
                H.Pointer=FVector2D(U*.001,V*.001);
                H.Select();
                double Direct=280.;
                const int32 Only=Select(Eye,H.Direction,Direct);
                const bool OK=H.Button==First+Slot && P.X>0. && U>0. && U<1000. && V>0. && V<1000.;
                ++Tested;
                if(!OK)++Missed;
                UE_LOG(LogTemp,Display,TEXT("QILAN_GRIP view=%s id=%s uv=%.0f,%.0f ask=%d got=%d solo=%d limit=%.4f target=%.4f match=%d"),
                    Sample.Shot,*Subject,U,V,First+Slot,H.Button,Only,H.Distance,Direct,int32(OK));
                if(!OK)
                {
                    double DDoor=280.,DCar=280.,DSeat=280.;
                    const int32 Door=Owner.Portals?Owner.Portals->Select(Eye,H.Direction,DDoor):-1;
                    const int32 Car=Owner.GrandTour?Owner.GrandTour->Select(Eye,H.Direction,DCar):-1;
                    const int32 Seat=Owner.Office?Owner.Office->Select(Eye,H.Direction,DSeat):-1;
                    UE_LOG(LogTemp,Display,TEXT("QILAN_GRIP_HIT id=%s door=%d:%.2f car=%d:%.2f seat=%d:%.2f panel=%d item=%d eye=%s ray=%s target=%s"),
                        *Subject,Door,DDoor,Car,DCar,Seat,DSeat,H.Panel,H.Picked,*Eye.ToString(),*H.Direction.ToString(),*Part.Center.ToString());
                }
            }
            H.Mode=false;
        }
        if(Frame==int32(UE_ARRAY_COUNT(Samples)))
        {
            UE_LOG(LogTemp,Display,TEXT("QILAN_GRIP_END count=%d misses=%d"),Tested,Missed);
            FPlatformMisc::RequestExit(false);
        }
    }
#endif
