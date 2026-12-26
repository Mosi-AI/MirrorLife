// The wet spot already lives on the body's local frame. Keep waterline,
// drop and contact history on that same frame while the utensil rotates.
// Called from the drinks implementation, independently of a visible camera.
namespace QTable
{
    inline QCare::Point Sample(FVector P){return {P.X,P.Y,P.Z};}
    inline FVector Local(QCare::Point P){return FVector(P.X,P.Y,P.Z);}
}
void FQilanDrinks::BindTable(const TSharedPtr<FJsonObject>& World)
{
    Table.Reset();Ingredients.Reset();DishSurface.Reset();
    if(!World || !World->HasField(TEXT("tableware")))return;
    const auto& Info=World->GetObjectField(TEXT("tableware"));
    if(Info->GetIntegerField(TEXT("version"))!=1)return;
    auto ByName=[this](const FString& Id){
        return Hands.Items.IndexOfByPredicate([&](const auto& Body){return Body.ID==Id;});
    };
    for(const auto& E:Info->GetArrayField(TEXT("ware"))){
        const auto& Data=E->AsArray();
        if(Data.Num()!=3)continue;
        const FString Key=Data[0]->AsString();
        const int32 Index=ByName(Key);
        if(Index<0 || Table.Contains(Index))continue;
        FTableItem Row;
        Row.Kind=int32(Data[1]->AsNumber());
        if(Row.Kind<1 || Row.Kind>4)continue;
        Row.CupIndex=Cups.IndexOfByPredicate([Index](const FCup& C){return C.Body==Index;});
        if(Row.Kind!=1 && Row.CupIndex<0)continue;
        for(const auto& Value:Data[2]->AsArray()){
            const auto& Ring=Value->AsArray();
            if(Ring.Num()!=2 || Row.Inner.Num()>=48)break;
            const double R=Ring[0]->AsNumber(),H=Ring[1]->AsNumber();
            if(!(R>0. && R<17. && H>0. && H<28.) || (!Row.Inner.IsEmpty() && Row.Inner.Last().H>=H))break;
            Row.Inner.Add(QCare::Span{R,H});
        }
        if(Row.Kind!=1 && Row.Inner.Num()<2)continue;
        Row.bSeed=Key==TEXT("GalleyTumbler");
        Row.bSuiteTea=Key==TEXT("SuiteMug");
        Table.Add(Index,MoveTemp(Row));
    }
    TMap<FString,int32> Foods;
    for(const auto& E:Info->GetArrayField(TEXT("food"))){
        const auto& Data=E->AsArray();
        if(Data.Num()==2)Foods.Add(Data[0]->AsString(),int32(Data[1]->AsNumber()));
    }
    for(const auto& E:Table)if(E.Value.Kind==1)Foods.Add(Hands.Items[E.Key].ID,0);
    // Use the exact convex vertices already attached to the Chaos bodies.
    // No second interpretation of the pastry, lemon or skewer scale.
    if(!Foods.IsEmpty())for(const auto& E:World->GetArrayField(TEXT("meshes"))){
        const auto& Mesh=E->AsObject();
        if(!Mesh->HasField(TEXT("body")))continue;
        const auto& Body=Mesh->GetArrayField(TEXT("body"));
        if(Body.Num()<8)continue;
        const FString Key=Body[0]->AsString();
        int32 Kind;
        if(!Foods.RemoveAndCopyValue(Key,Kind))continue;
        int32 Item=ByName(Key);
        if(Item<0)continue;
        auto* Cells=&DishSurface;
        if(Kind>0){
            auto& Food=Ingredients.AddDefaulted_GetRef();
            Food.Item=Item;Food.Kind=Kind;Cells=&Food.Surface;
        }
        bool bSkipRod=Key.StartsWith(TEXT("EmberSkewer"));
        for(const auto& Cell:Body[7]->AsArray()){
            if(bSkipRod){bSkipRod=false;continue;}
            auto& Cloud=Cells->AddDefaulted_GetRef();
            for(const auto& V:Cell->AsArray())Cloud.Append(QTable::Sample(QTea::XYZ(V)*100.));
        }
        if(Foods.IsEmpty())break;
    }
    UE_LOG(LogTemp,Display,TEXT("QILAN_TABLECARE wares=%d ingredients=%d"),Table.Num(),Ingredients.Num());
}

void FQilanDrinks::ResetTable()
{
    WipeTarget=INDEX_NONE;CareClock=0.;
    for(auto& Pair:Table){
        auto& Row=Pair.Value;
        Row.Rack=0;Row.RackUntil=-1.;Row.bSent=false;Row.bStarted=false;
        Row.Film=QCare::Film{};
        const auto* Box=Hands.Items[Pair.Key].Shape.Get();
        if(!Box)continue;
        Row.Previous=Box->GetComponentTransform();
        if(Row.bSeed || Row.bSuiteTea){
            // The inverted rack glass bears a faint line, and SuiteMug's
            // original TeaTrace is replaced at the same measured height.
            // Neither adds volume to the potable ledger.
            const auto& C=Cups[Row.CupIndex];
            const double H=Row.bSuiteTea?4.8557:C.Shape.Rim().H*.715;
            Row.Film.Level=C.Pivot.Z+H;
            Row.Film.Radius=QCare::At(Row.Inner.GetData(),Row.Inner.Num(),H);
            Row.Film.Line=Row.bSuiteTea?.32:.56;Row.Film.Hue=1;
        }
        TableArtwork(Pair.Key,Row);
    }
}

double FQilanDrinks::WareGel()const
{
    double Volume=0.;
    for(const auto& Pair:Table)Volume+=Pair.Value.Film.Stock();
    return Volume;
}
FString FQilanDrinks::TableStatus(int32 Index)const
{
    const auto* Row=Table.Find(Index);
    if(!Row)return FString();
    const auto& F=Row->Film;
    const auto* Wet=Spots.Find(Index);
    return FString::Printf(TEXT(",\"care\":[%.4f,%.4f,%.4f,%.4f,%.4f,%d]"),
        F.Clean(),F.Smear(),F.Oil(),Wet?Wet->Wet:0.,QCare::Sat(F.Stock()/.052),
        Row->RackUntil>Now?Row->Rack:0);
}

void FQilanDrinks::TableArtwork(int32 Index,FTableItem& Row)
{
    const auto& Item=Hands.Items[Index];
    const auto& F=Row.Film;
    const auto* Patch=Spots.Find(Index);
    const double Wet=Patch?Patch->Wet:0.;
    const auto Axis=Row.CupIndex<0?FVector::ZeroVector:Cups[Row.CupIndex].Pivot;
    float Data[27]={float(Axis.X),float(Axis.Y),float(F.Level),float(F.Radius),float(F.Line),float(F.Hue)};
    F.Dot[0].Pack(Data+6,Wet);F.Dot[1].Pack(Data+14,Wet);
    if(Patch && Wet>.0001){
        Data[22]=float(Patch->Local.X);Data[23]=float(Patch->Local.Y);
        Data[24]=float(Patch->Local.Z);Data[25]=float(Patch->Radius);
    }
    Data[26]=float(Row.Kind);
    bool Changed=!Row.bSent;
    for(int32 I=0;I<27 && !Changed;++I){
        const float Old=Row.Last[I],New=Data[I];
        Changed=(New==0.f)!=(Old==0.f) || FMath::Abs(Old-New)>.0085f;
    }
    if(!Changed)return;
    FMemory::Memcpy(Row.Last,Data,sizeof(Data));Row.bSent=true;
    TArray<float> Params;Params.Append(Data,27);
    for(auto& Coating:Item.Coatings)if(Coating.IsValid())Coating->SetCustomPrimitiveDataFloatArray(9,Params);
}
void FQilanDrinks::TableContact(int32 Index,const FTransform& Tray,double Dt)
{
    // An overhead hand passing the plate or a lemon standing on an adjacent
    // counter does not count. Require a real bearing point on its top face.
    if(Tray.GetUnitAxis(EAxis::Z).Z<.87)return;
    for(const auto& Food:Ingredients){
        if(Hands.Holding==Food.Item)continue;
        const auto& V=Hands.Items[Food.Item];
        if(!V.Shape.IsValid())continue;
        const auto P=V.Shape->GetComponentTransform();
        const double Span=11.+V.Half.Size();
        if(FVector::DistSquared(Tray.GetLocation(),P.GetLocation())>Span*Span)continue;
        const FTransform Rel=P.GetRelativeTransform(Tray);
        const auto Centre=Rel.GetLocation();
        if(Centre.Z<-.16 || Centre.Z>V.Half.Size()+1.52)continue;
        // The central contact cell sits 1.29 mm above the glazed bottom.
        // Measure to the collision cells first. Project only the visual mark.
        double Gap=.081;
        QCare::Point Seat{};
        QDishContact::Cloud Local;
        bool Landed=false;
        for(const auto& Piece:Food.Surface){
            Local.Reset();
            for(const auto& Q:Piece.P)
                Local.Append(QTable::Sample(Rel.TransformPosition(QTable::Local(Q))));
            for(const auto& Face:DishSurface)
                if(QDishContact::Probe(Face,Local,Gap,Seat))Landed=true;
        }
        if(Landed){
            Seat.Z=QCare::Plate(Seat.Radius());
            Table.FindChecked(Index).Film.Food(Seat,Dt,Food.Kind);
        }
    }
}

void FQilanDrinks::TickTable(double Dt)
{
    // Relative motion is sampled for the current held pad at game rate.
    // Dry optical changes can use the same coarse cadence as the film.
    if(auto* W=Table.Find(WipeTarget))
        if(const auto* B=Hands.Items[WipeTarget].Shape.Get())W->Previous=B->GetComponentTransform();
    CareClock+=Dt;
    if(CareClock<.061)return;
    const double Step=CareClock;CareClock=0.;
    for(auto& E:Table){
        auto& W=E.Value;
        const int32 I=E.Key;
        const auto* B=Hands.Items[I].Shape.Get();
        if(!B)continue;
        if(W.Kind==1)TableContact(I,B->GetComponentTransform(),Step);
        else if(W.CupIndex>=0){
            const auto& C=Cups[W.CupIndex];
            if(!W.bStarted && (Hands.Holding==I || C.Incoming>0. || C.Angle>1.2))W.bStarted=true;
            if(W.bStarted && C.LastLevel>0. && C.Live && C.Drink.Dye>.028 && C.Drink.Ml>2. &&
               C.LastN.Z>.998 && !C.Pouring && C.Waterline.Wet<.01){
                const double R=QCare::At(W.Inner.GetData(),W.Inner.Num(),C.Head);
                W.Film.Steep(Step,C.Pivot.Z+C.Head,R,C.Drink.Ratio(),C.Type);
            }else W.Film.Forget();
        }
        const auto* Drop=Spots.Find(I);
        for(auto& S:W.Film.Dot)if(S.Gel.Ml>0.)S.Gel.Rest(Step,Drop?Drop->Wet:0.,0.);
        TableArtwork(I,W);
    }
}

void FQilanDrinks::RinseInside(const FCup& C,double FreshMl)
{
    if(FreshMl<=0. || C.Drink.Ratio()>.08)return;
    auto* Dish=Table.Find(C.Body);
    if(!Dish || Dish->Film.Line<=0.)return;
    const double Up=Frame(C).GetUnitAxis(EAxis::Z).Z;
    if(Up<.93)return;
    const double H=C.Pivot.Z+C.Shape.PlaneFor(Up,C.Drink.Ml)/Up;
    Dish->Film.Inside(FreshMl,H,C.Drink.Ratio());
}
void FQilanDrinks::RinseOuter(int32 Index,FVector Point,double Ml,double Dye,int32 Hue)
{
    auto* W=Table.Find(Index);
    if(!W || Ml<1.e-9)return;
    const auto* Box=Hands.Items[Index].Shape.Get();
    if(!Box)return;
    auto P=QTable::Sample(Box->GetComponentTransform().InverseTransformPosition(Point));
    if(W->Kind==1){
        if(FMath::Abs(P.Z-QCare::Bearing(P))>.17)return;
        P.Z=QCare::Plate(P.Radius());
    }
    if(Dye>Ml*.05)W->Film.Drop(P,Ml,Dye,Hue);
    else FlushGel(W->Film.Rinse(P,FMath::Max(0.,Ml-Dye)));
}

void FQilanDrinks::WashTable(int32 Index,int32 Rack,double Up,double Wash,double Warm,double Rinse,double DrySeconds)
{
    auto* W=Table.Find(Index);
    if(!W)
    {
        Hands.Breakfast->Wash(Index,Wash,Warm,Rinse);
        return;
    }
    W->Rack=Rack;W->RackUntil=Now+.22;
    // Broad, shallow plates receive the reflected spray above; an upright
    // tall cup cannot see most of the upward jet inside its cavity.
    const double Facing=W->Kind==1?.92+.08*FMath::Abs(Up):QSoak::Ramp((.18-Up)/1.04);
    // Outside deposits can rinse off a closed bottle. Its internal tide
    // mark is shielded until the cap is clear and the drink is emptied.
    const auto* C=Cups.IsValidIndex(W->CupIndex)?&Cups[W->CupIndex]:nullptr;
    const bool Accessible=!C || ((!C->Lid || C->Lid->Open()) && (C->Drink.Ml<=2. || C->Drink.Ratio()<=.08));
    FlushGel(W->Film.Machine(Wash,Warm,Rinse,Facing,Accessible));
    if(DrySeconds>0.){
        if(auto* Spot=Spots.Find(Index))Spot->Wet=QCare::Clear(Spot->Wet,DrySeconds*.0149);
        for(auto& S:W->Film.Dot)if(S.Gel.Ml>0.)S.Gel.Rest(DrySeconds,0.,0.);
    }
}

bool FQilanDrinks::WipeTable(int32 Pad,const FTransform& Pose,const FVector& Half,
                            FVector Shift,double Dt,double Pressed,double Water)
{
    if(Hands.Breakfast->Knife(WipeTarget))
    {
        auto* Blade=Hands.Items[WipeTarget].Shape.Get();
        if(!Blade || Blade->GetUpVector().Z<.79 || Pose.GetUnitAxis(EAxis::Z).Z<.76 || Dt<=0.)return false;
        const FVector Delta=Shift-Blade->GetPhysicsLinearVelocityAtPoint(Pose.GetLocation())*Dt;
        const double Travel=QCare::Stroke(true,true,Delta.Size2D(),Dt,Pressed);
        const double Gel=SoapOn(Pad);
        const double Removed=Hands.Breakfast->Wipe(WipeTarget,Pose,Half,Travel,Water,Gel,Pressed);
        if(Removed>.0 && Gel>.002)SpendGel(Pad,FMath::Min(Gel,Removed*.024));
        return Removed>.0;
    }
    FTableItem* W=Table.Find(WipeTarget);
    if(!W || Pose.GetUnitAxis(EAxis::Z).Z<.76 || Dt<=0.)return false;
    const auto* Box=Hands.Items[WipeTarget].Shape.Get();
    if(!Box)return false;
    const auto Tray=Box->GetComponentTransform();
    const auto Up=Tray.GetUnitAxis(EAxis::Z);
    if(Up.Z<.82)return false;
    const auto Mid=Tray.InverseTransformPosition(Pose.GetLocation());
    const auto Drag=(Tray.TransformPosition(Mid)-W->Previous.TransformPosition(Mid))*(Dt/FMath::Max(.000001,LastStep));
    const double Travel=QCare::Stroke(true,true,FVector::VectorPlaneProject(Shift-Drag,Up).Size(),Dt,Pressed);
    if(Travel<=.000001)return false;
    auto At=[&](QCare::Point P){
        if(W->Kind==1)P.Z=QCare::Bearing(P);
        const auto Local=Pose.InverseTransformPosition(Tray.TransformPosition(QTable::Local(P)));
        return QCare::Footprint(QTable::Sample(Local),Half.X,Half.Y,Half.Z);
    };
    const double Gel=SoapOn(Pad);
    if(W->Kind==1 && Gel>.002 && Water>.45){
        // A new patch on a clean plate needs an actual touched point.
        const auto Base=Pose.TransformPosition(FVector(0.,0.,-Half.Z));
        auto P=QTable::Sample(Tray.InverseTransformPosition(Base));
        P.Z=QCare::Plate(P.Radius());
        if(P.Radius()<10.72 && At(P)>.09)W->Film.Target(P,1.75);
    }
    bool Touched=false;
    for(auto& Spot:W->Film.Dot){
        if(Spot.R<=0. || (Spot.Empty() && (Gel<.002 || Water<=.45)))continue;
        double Weight=At(Spot.P);
        if(W->Kind==1){
            // Feather the edge of a stroke over an actual oil patch. Inner
            // and outer faces of the same dish are never interchangeable.
            double Sum=Weight*4.;
            for(int I=0;I<8;++I){
                const double A=QSoak::Tau*I/8.;
                auto Q=Spot.P;Q.X+=FMath::Cos(A)*Spot.R*.54;Q.Y+=FMath::Sin(A)*Spot.R*.54;
                if(Q.Radius()>10.79)continue;
                Q.Z=QCare::Plate(Q.Radius());Sum+=At(Q);
            }
            Weight=Sum/12.;
        }
        if(Weight<.045)continue;
        const double Dose=Spot.Wipe(Travel*Weight,Water,SoapOn(Pad));
        if(Dose>0.)SpendGel(Pad,Dose);
        if(Water>.45)Dampen(WipeTarget,Tray.TransformPosition(QTable::Local(Spot.P)),
                               Travel*Weight*.078*QSoak::Ramp((Water-.45)/4.45));
        Touched=true;
    }
    return Touched;
}
