// Included once by QilanGouache.cpp. All six colour-changing materials are
// unique to this instrument. Never tint the spare brushes or printed book.
struct FQilanGouache::FPaint
{
    struct FBloom
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Skin;
        FColor Start=FColor::White;
        FColor Last=FColor::White;
        float Dry=1.f,Previous=-1.f;
    };
    FBloom Hairs[2],Tray[3],Jar;
    TStrongObjectPtr<UTexture2D> Image;
    TWeakObjectPtr<UMaterialInstanceDynamic> Paper;
    QWash::Artist Field;
    double Budget=0.,TintDelay=0.;
    static UMaterialInstanceDynamic* Find(UPrimitiveComponent* Part,const TCHAR* Key,bool Sole=false)
    {
        if(!Part)return nullptr;
        int32 At=Part->GetMaterialIndex(FName(Key));
        if(At<0 && Sole && Part->GetNumMaterials()==1)At=0;
        if(At<0)return nullptr;
        // This component alone owns the dye. There can also be other
        // physical brushes sharing its imported parent material.
        return Part->CreateDynamicMaterialInstance(At);
    }
    static void Mix(FBloom& Surface,const QWash::Puddle& Ink,bool Water=false)
    {
        const auto B=QWash::ColourChip(Ink.Tone,0);
        const float amount=QWash::Clamp(Ink.Load*(Water?3.4f:1.42f));
        const auto C=FMath::Lerp(FLinearColor::FromSRGBColor(Surface.Start),
                                FLinearColor::FromSRGBColor(FColor(B.R,B.G,B.B)),amount);
        const float grain=Water?.052f:FMath::Lerp(Surface.Dry,.273f,Ink.Water);
        const auto chip=C.ToFColor(true);
        if(chip==Surface.Last && FMath::Abs(grain-Surface.Previous)<.006f)return;
        if(auto* Material=Surface.Skin.Get())
        {
            Material->SetVectorParameterValue(TEXT("Pigment"),C);
            Material->SetScalarParameterValue(TEXT("Finish"),grain);
            if(Water)Material->SetScalarParameterValue(TEXT("Density"),.137f+.46f*amount);
        }
        Surface.Last=chip;Surface.Previous=grain;
    }
};

bool FQilanGouache::PaintSetup()
{
    Paint=MakeUnique<FPaint>();
    Paint->Paper=FPaint::Find(Sheet.Get(),TEXT("GouacheSheet"),true);
    if(!Paint->Paper.IsValid())return false;
    Paint->Jar.Skin=FPaint::Find(Jar.Get(),TEXT("GouacheRinse"),true);
    Paint->Jar.Start=FColor(157,167,159);
    int32 Bound=Paint->Jar.Skin.IsValid()?1:0;
    const FColor Marks[]={FColor(135,54,40),FColor(70,107,164),FColor(69,93,59)};
    for(int32 I=0;I<3;++I)
    {
        auto& Patch=Paint->Tray[I];
        Patch.Start=Marks[I];Patch.Dry=.492f;
        const FString Label=FString::Printf(TEXT("WashBloom%d"),I);
        for(auto& Ref:Cap)if(auto* M=FPaint::Find(Ref.Get(),*Label)){Patch.Skin=M;++Bound;break;}
    }
    for(int32 I=0;I<2;++I)
    {
        auto& Hair=Paint->Hairs[I];
        Hair.Start=FColor(111,72,42);Hair.Dry=.512f;
        for(auto& Ref:Hands.Items[Tools[I]].Coatings)
            if(auto* M=FPaint::Find(Ref.Get(),I==0?TEXT("SableRound"):TEXT("SableWash")))
            {Hair.Skin=M;++Bound;break;}
    }
    UTexture2D* T=UTexture2D::CreateTransient(QWash::W,QWash::H,PF_B8G8R8A8);
    if(!T)return false;
    T->SRGB=true;T->NeverStream=true;T->Filter=TF_Bilinear;
    T->AddressX=TA_Clamp;T->AddressY=TA_Clamp;T->UpdateResource();
    Paint->Image.Reset(T);
    Paint->Paper->SetTextureParameterValue(TEXT("Albedo"),T);
    UE_LOG(LogTemp,Display,TEXT("QILAN_GOUACHE_TINT channels=%d/6 sheet=%dx%d"),Bound,QWash::W,QWash::H);
    SendColour();Upload();
    return true;
}

void FQilanGouache::SendColour()
{
    if(!Paint)return;
    for(int32 I=0;I<2;++I)FPaint::Mix(Paint->Hairs[I],Paint->Field.Tips[I]);
    for(int32 I=0;I<3;++I)FPaint::Mix(Paint->Tray[I],Paint->Field.Pool[I]);
    FPaint::Mix(Paint->Jar,Paint->Field.Waterjar,true);
}
void FQilanGouache::Upload()
{
    auto* T=Paint->Image.Get();
    auto& Bounds=Paint->Field.Pending;
    if(!T || !T->GetResource() || !Bounds.Any())return;
    const int32 N=Bounds.X1-Bounds.X0,M=Bounds.Y1-Bounds.Y0;
    auto* Bytes=new uint8[4*N*M];
    auto* Next=reinterpret_cast<QWash::InkPixel*>(Bytes);
    for(int32 Y=Bounds.Y0;Y<Bounds.Y1;++Y)
        for(int32 X=Bounds.X0;X<Bounds.X1;++X)*Next++=Paint->Field.Texel(X,Y);
    auto* Region=new FUpdateTextureRegion2D(Bounds.X0,Bounds.Y0,0,0,N,M);
    T->UpdateTextureRegions(0,1,Region,N*4,4,Bytes,
        [](uint8* Buffer,const FUpdateTextureRegion2D* Area){delete[] Buffer;delete Area;});
    Bounds={};
}
void FQilanGouache::ShowPaint(double Dt,bool Force)
{
    if(!Paint)return;
    Paint->Budget-=Dt;Paint->TintDelay-=Dt;
    if(Paint->Budget<=0. || Force)
    {
        if(Mounted || Force)Upload();
        Paint->Budget=Touch==QWash::Sheet?.029:.083;
    }
    if(Paint->TintDelay<=0. || Force)
    {
        SendColour();Paint->TintDelay=Touch>QWash::Sheet?.052:.225;
    }
}
void FQilanGouache::Mount(bool On)
{
    if(On && Paint)ShowPaint(0.,true);
    for(const auto& Ref:Stock)if(auto* Part=Ref.Get())
    {
        Part->SetVisibility(On,false);
        Part->SetHiddenInGame(!On,false);
        Part->SetCastShadow(On);
    }
    Mounted=On;
}
