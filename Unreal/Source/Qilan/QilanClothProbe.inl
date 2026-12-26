// Local fixed-step replay of the same pinch and release packets sent by a
// browser, through the full ray / obstruction / cloth path of the packed home.
#if !UE_BUILD_SHIPPING
    static const bool ClothTest=FParse::Param(FCommandLine::Get(),TEXT("QClothReach"))&&
        FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))&&FParse::Param(FCommandLine::Get(),TEXT("unattended"))&&
        !FCString::Strifind(FCommandLine::Get(),TEXT("PixelStreamingURL="));
    if(ClothTest&&Owner.Cloth&&Owner.Lens)
    {
        struct FPinchRay {const TCHAR* Place;const TCHAR* Article;int32 X,Y;};
        static const FPinchRay Marks[]={
        {TEXT("Guest"),TEXT("Textile_049"),565,689},
        {TEXT("Guest"),TEXT("Textile_048"),441,700},
        {TEXT("Soak"),TEXT("Textile_054"),437,816},
        {TEXT("Wardrobe"),TEXT("Textile_063"),469,577},
        {TEXT("Wardrobe"),TEXT("Textile_070"),538,353},
        {TEXT("Wardrobe"),TEXT("Textile_057"),295,412},
        {TEXT("Cuff"),TEXT("Textile_059"),288,443},
        {TEXT("Cuff"),TEXT("Textile_067"),686,484},
        {TEXT("Bathline"),TEXT("Textile_054"),164,897},
        {TEXT("ShadeSalon"),TEXT("Textile_005"),497,541},
        {TEXT("ShadeSuite"),TEXT("Textile_027"),535,534},
        {TEXT("ShadeSuite"),TEXT("Textile_026"),563,539},
        {TEXT("ShadeStudy"),TEXT("Textile_047"),544,613},
        {TEXT("ShadeStudy"),TEXT("Textile_046"),564,605}
        };
        static int32 Trial=-1;
        static double Phase=-.13,NextSample=0.;
        static bool Squeezed=false,Released=false;
        Phase+=Dt;
        if((Trial<0&&Phase>=0.)||Phase>=2.24)
        {
            ++Trial;
            if(Trial==int32(UE_ARRAY_COUNT(Marks)))
            {
                UE_LOG(LogTemp,Display,TEXT("QILAN_CLOTH_END attempts=%d"),Trial);
                FPlatformMisc::RequestExit(false);
            }
            if(Trial<int32(UE_ARRAY_COUNT(Marks)))
            {
                const auto& Row=Marks[Trial];
                const int32 Spot=Owner.Stations.IndexOfByPredicate([&](const auto& S){return S.Name==Row.Place;});
                if(Spot<0){FPlatformMisc::RequestExitWithStatus(false,3);return;}
                Owner.GoTo(Spot,true);
                Owner.Lens->SetFieldOfView(Owner.Stations[Spot].Fov);
                Phase=0.;NextSample=.08;Squeezed=Released=false;
                UE_LOG(LogTemp,Display,TEXT("QILAN_CLOTH_BEGIN camera=%s id=%s target=%d,%d"),Row.Place,Row.Article,Row.X,Row.Y);
            }
        }
        if(Trial>=0&&Trial<int32(UE_ARRAY_COUNT(Marks)))
        {
            const auto& Row=Marks[Trial];
            if(!Squeezed&&Phase>=.18)
            {
                Input(FString::Printf(TEXT("pick_%d_%d"),Row.X,Row.Y));
                Squeezed=true;
            }
            else if(Squeezed&&!Released)
            {
                if(Phase<.92)
                {
                    const double A=FMath::SmoothStep(.26,.72,Phase);
                    const int32 X=Row.X+FMath::RoundToInt(9.*A);
                    const int32 Y=Row.Y-FMath::RoundToInt(91.*A);
                    Input(FString::Printf(TEXT("hand_%d_%d"),X,Y));
                }
                else
                {
                    Input(TEXT("drop"));
                    Input(TEXT("end"));
                    Released=true;
                }
            }
            if(Phase>=NextSample)
            {
                const FString All=Owner.Cloth->Status();
                const int32 Start=All.Find(TEXT(",\"clothGrip\":"));
                const FString Report=Start<0?FString(TEXT("none")):All.Mid(Start+13);
                UE_LOG(LogTemp,Display,TEXT("QILAN_CLOTH_GRIP sample=%d sec=%.4f key=%d grasp=%d pins=%.5f motion=%.5f record=%s"),
                    Trial,Phase,Button,Owner.Cloth->Clasped(),Owner.Cloth->PinError,Owner.Cloth->TravelMM,*Report);
                NextSample+=.064;
            }
        }
    }
#endif
