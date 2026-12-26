// Included after the cup frame and QTea::Density helpers in QilanDrinks.cpp.
// Both the fixed-lid and hinged-lid vessel builds use this debit path.
namespace QBoilLink
{
template<class TCup> bool Raised(const TCup& C,const FTransform& T)
{
    if constexpr(requires{C.Lid->Raised();})
    {
        if(!C.Lid || !C.Lid->Raised())return false;
        if constexpr(requires{C.Lid->Open();C.Lid->Contact(FVector{},FVector{},17.);})
        {
            if(C.Lid->Open())return true;
            // During partial opening, keep venting through the spout until
            // the real cap and bail leave this 24 mm corridor clear.
            const auto& Lip=C.Shape.Rim();
            for(const double Side:{-1.2,0.,1.2})
            {
                const FVector A=T.TransformPosition(FVector(.607*Lip.R+Side,0.,Lip.H+.17));
                const FVector B=A+T.GetUnitAxis(EAxis::Z)*13.;
                if(C.Lid->Contact(A,B,13.)<12.999)return false;
            }
        }
        return true;
    }
    else return false;
}
template<class TCup> bool Under(const TCup& C)
{
    if constexpr(requires{C.Waterline.Open();})return C.Waterline.Open();
    else return false;
}
} // namespace QBoilLink

bool FQilanDrinks::ExchangeHeat(int32 Body,double RequestMl,FSteamPort& Port)
{
    Port=FSteamPort{};
    if(!Ready || !Hands.Items.IsValidIndex(Body) || !Hands.Items[Body].Shape.IsValid())return false;
    auto* C=Cup(Body);
    if(!C)return false;
    auto& V=Hands.Items[Body];
    const FTransform T=Frame(*C);
    const bool Spouted=C->Shape.Orifice>0.;
    const bool Raised=Spouted && QBoilLink::Raised(*C,T);
    Port.Vent=!Spouted?QBoil::EVent::Pan:Raised?QBoil::EVent::Rim:QBoil::EVent::Spout;
    Port.Submerged=QBoilLink::Under(*C) || V.Wet>.81;
    if(!Port.Submerged && RequestMl>0.)
    {
        const double Solute=QImmerse::FreshKgPerMl*C->Drink.Extra(C->Type);
        Port.Debit=C->Boil.Take(C->Drink,RequestMl,Solute,C->Dry);
        if(Port.Debit>0.)
        {
            VesselVapourMl+=Port.Debit;
            InCups=FMath::Max(0.,InCups-Port.Debit);
            // Wake even a never-held kettle. StepCup refreshes the visible
            // meniscus, active inertia and wrist spring on the next tick.
            C->Ready=true;C->Still=0.;
            V.Kg=C->Dry+C->Drink.Ml*QTea::Density(C->Type,C->Drink);
            if(!V.Active)C->LastKg=V.Kg;
            // Ballast builds also track the changing liquid centroid and
            // displacement. Respect their own 42 ms recompute interval.
            auto Rebalance=[&]<class TSolver>(TSolver& Self)
            {
                if constexpr(requires{Self.Balance(*C,FVector::UpVector,false);})
                    Self.Balance(*C,T.InverseTransformVectorNoScale(FVector::UpVector),false);
            };
            Rebalance(*this);
        }
    }
    Port.Dry=C->Dry;Port.Ml=C->Drink.Ml;Port.Cap=C->Shape.Capacity;
    Port.Gross=C->Dry+C->Drink.Ml*QTea::Density(C->Type,C->Drink);
    Port.Total=C->Boil.Ml;
    const auto& Lip=C->Shape.Rim();
    if(Port.Vent==QBoil::EVent::Spout)
    {
        // The mouth centre is already expressed in the true pot frame.
        const FVector Out=FVector(C->Spout.X,C->Spout.Y,0.).GetSafeNormal();
        // End tangent of the actual swept copper outlet, cuisine.kettle().
        Port.Direction=T.TransformVectorNoScale(Out*.88446216+FVector::UpVector*.46661193).GetSafeNormal();
        Port.P=T.TransformPosition(C->Spout)+Port.Direction*.16;
        Port.Width=FMath::Sqrt(C->Shape.Orifice/UE_DOUBLE_PI);
    }
    else
    {
        // Stay beside the bail handle when the lid is lifted. The oven
        // pan has no bail, so its broader mouth emits over the surface.
        const FVector Offset=Raised?FVector(.607*Lip.R,0.,0.):FVector::ZeroVector;
        Port.P=T.TransformPosition(Offset+FVector(0.,0.,Lip.H+.17));
        Port.Direction=T.GetUnitAxis(EAxis::Z);
        Port.Width=Raised?.238*Lip.R:Lip.R*.671;
    }
    Port.Show=!Port.Submerged && !C->Pouring && T.GetUnitAxis(EAxis::Z).Z>.79 && Port.Ml>.002;
    return true;
}
