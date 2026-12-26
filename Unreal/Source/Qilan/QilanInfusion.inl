// Real liquid cut faces reuse the material slots of the still life. In particular a
// translucent liquid behind pressed glass cannot appear in the opaque scene lookup
// of the outer glass. Suspended fruit pulp, coffee foam and milk scatter in volume.
namespace QDrinkMesh
{
    template<typename TCup>
    UMaterialInterface* Recipe(const TCup& Cup,const TCHAR* Name)
    {
        const FName Key(Name);
        for(const auto& Weak:Cup.Artwork)
        {
            auto* Component=Cast<UMeshComponent>(Weak.Get());
            if(!Component)continue;
            const int32 Slot=Component->GetMaterialIndex(Key);
            if(Slot>=0)if(auto* Source=Component->GetMaterial(Slot))return Source;
        }
        return nullptr;
    }
    template<typename TCups>
    UMaterialInterface* Original(const TCups& Drinks,const TCHAR* Name)
    {
        for(const auto& Cup:Drinks)
            if(auto* Found=Recipe(Cup,Name))return Found;
        return nullptr;
    }
    // Slots can already hold a live drink. A dynamic material cannot
    // itself be a parent. Copy its overrides without tinting the source.
    static UMaterialInstanceDynamic* NewServingMaterial(UMaterialInterface* Source,UObject* Outer)
    {
        auto* Existing=Cast<UMaterialInstanceDynamic>(Source);
        auto* Parent=Existing?Existing->Parent.Get():Source;
        if(!Parent || Parent->IsA<UMaterialInstanceDynamic>())return nullptr;
        auto* Result=UMaterialInstanceDynamic::Create(Parent,Outer);
        if(Result && Existing)Result->CopyParameterOverrides(Existing);
        return Result;
    }
    struct FServing
    {
        UMaterialInterface* Head=nullptr;
        UMaterialInterface* Core=nullptr;
        UMaterialInterface* Bead=nullptr;
        bool Rosette=false,West=false;
        double Fraction=1.;
        double Fill=0.;
        void Texture(FMesh& M,const FVector& Center,const FVector& Normal)const
        {
            if(!Head)return;
            // Fit the milk pour to the free surface. Project along the original
            // handle bearing. The design follows the moving meniscus, rather than
            // rotating with the arbitrary seam used to triangulate a clipped cap.
            const double Yaw=FMath::DegreesToRadians(West?-14.7:20.6);
            const FVector X=FVector::VectorPlaneProject(FVector(FMath::Cos(Yaw),FMath::Sin(Yaw),0.),Normal).GetSafeNormal();
            const FVector Y=FVector::CrossProduct(Normal,X);
            double Extent=0.;
            if(Rosette)for(const FVector& P:M.V)Extent=FMath::Max(Extent,(P-Center).SizeSquared());
            const double R=FMath::Max(.11,FMath::Sqrt(Extent));
            const double Erode=1.-FMath::SmoothStep(.20,.94,Fill);
            for(int32 Index=0;Index<M.V.Num();++Index)
            {
                M.Colors[Index]=FLinearColor::White;
                const FVector Delta=M.V[Index]-Center;
                double U=FVector::DotProduct(Delta,X),V=FVector::DotProduct(Delta,Y);
                if(!Rosette){M.UV[Index]=FVector2D(.5+.11*U,.5+.11*V);continue;}
                U/=R;V/=R;
                const double D=FMath::Min(1.,U*U+V*V);
                const double Turn=Erode*(.42+2.16*D+.12*FMath::Sin(U*10.+V*5.));
                const double C=FMath::Cos(Turn),S=FMath::Sin(Turn);
                const double A=U*C+V*S,B=V*C-U*S;
                const double Scale=1.+Erode*.54;
                M.UV[Index]=FVector2D((West?.75:.25)+.249*FMath::Clamp(Scale*A,-.994,.994),
                    .50+.498*FMath::Clamp(Scale*B,-.994,.994));
                M.Tangents[Index]=FProcMeshTangent(X,false);
            }
        }
    };
    static void Assign(UProceduralMeshComponent* To,int32 Section,UMaterialInterface* Material)
    {
        if(Material && To->GetMaterial(Section)!=Material)To->SetMaterial(Section,Material);
    }
    // The empty Hasami has no Meniscus_ artwork of its own. Reuse the
    // same native single-layer-water parent as the left cup. These parameters
    // match Studio/ue_materials.py at full strength. The independent infusion
    // is optical only: no pigment is ever added to the mass or water ledgers.
    template<class TCup>
    void TeaStrength(TCup& C)
    {
        auto* M=C.TeaSkin.Get();
        if(!M || C.Drink.Ml<.002)return;
        const double X=QPour::Sat((C.Drink.Portion[0]+C.Drink.TeaDose())/C.Drink.Ml);
        if(FMath::Abs(X-C.TeaLast)<.002 && !(X==0. && C.TeaLast!=0.))return;
        C.TeaLast=X;
        const float T=float(X);
        M->SetVectorParameterValue(TEXT("TeaParticles"),FLinearColor(.00009f+.02721f*T,.00023f+.01207f*T,.00031f+.00289f*T,1.f));
        M->SetVectorParameterValue(TEXT("TeaExtinction"),FLinearColor(.0037f+.2533f*T,.00114f+.57986f*T,.0008f+1.2522f*T,1.f));
        M->SetVectorParameterValue(TEXT("BrewThrough"),FLinearColor(1.f-.064f*T,1.f-.186f*T,1.f-.383f*T,1.f));
    }
    template<class TCup,class TCups>
    FServing Serve(TCup& C,const TCups& Cups,const FString& Name,const FTone& Tone)
    {
        FServing L;
        // In a third cup leave water on the existing continuous vertex tint.
        // Never replace clear glass or water with a dark core on the first drop.
        // Preserve the original full-strength recipe gates for other servings.
        if(C.Drink.TeaDose()>0. && C.TeaSlot<0 && C.Drink.Dye<=.972*C.Drink.Ml)return L;
        if(C.TeaSlot>=0 && C.Drink.Ml>=.002 && C.Drink.Dye-C.Drink.Portion[0]<1.e-7)
        {
            auto* Parent=Recipe(C,TEXT("TeaAmber"));
            if(!Parent)Parent=Original(Cups,TEXT("TeaAmber"));
            if(Parent)
            {
                if(!C.TeaSkin.IsValid())
                {
                    C.TeaSkin=NewServingMaterial(Parent,C.Surface.Get());
                    C.TeaLast=-1.;
                }
                TeaStrength(C);
                if(C.TeaSkin.IsValid())
                {
                    L.Head=C.TeaSkin.Get();
                    L.Core=Original(Cups,TEXT("BlackTea"));
                    L.Bead=Original(Cups,TEXT("TeaBloom"));
                    L.Fraction=C.TeaLast;L.Fill=QPour::Sat(C.Drink.Ml/FMath::Max(C.Shape.Capacity,.002));
                    return L;
                }
            }
        }
        if(C.Type<=0 || C.Type>QPour::Mix::Count || C.Drink.Ml<.002)return L;
        L.Fraction=C.Drink.Portion[C.Type-1]/FMath::Max(C.Drink.Ml,.002);
        L.Fill=QPour::Sat(C.Drink.Ml/FMath::Max(.01,C.Start));
        const bool Plain=L.Fraction>.972;
        if(Plain && C.Type==1)
        {
            L.Head=Recipe(C,TEXT("TeaAmber"));
            if(!L.Head)L.Head=Original(Cups,TEXT("BlackTea"));
            L.Core=Original(Cups,TEXT("BlackTea"));
            L.Bead=Recipe(C,TEXT("AmberPot"));
            if(!L.Bead)L.Bead=Recipe(C,TEXT("TeaBloom"));
        }
        else if(Plain && C.Type==2)
        {
            auto* Surface=Recipe(C,TEXT("Rosetta"));
            L.Rosette=Surface && C.Prepared && C.Original==2 && C.Crema<.001;
            L.West=Name==TEXT("DiningCoffeeWest");
            // Freshly extracted espresso has independent crema and its own
            // marbling. Only the two prepared breakfast coffees use this atlas.
            if(L.Rosette)
            {
                L.Head=Surface;
                L.Core=Recipe(C,TEXT("Coffee"));
                L.Bead=Recipe(C,TEXT("Crema"));
            }
            else if(C.Crema<.001)L.Head=L.Core=Original(Cups,TEXT("Coffee"));
        }
        else if(Plain && C.Type==3)
        {
            L.Head=Original(Cups,TEXT("Valencia"));
            L.Core=Original(Cups,TEXT("Citronade"));
            L.Bead=Original(Cups,TEXT("FineFroth"));
        }
        else if(Plain && C.Type==4)
        {
            L.Head=L.Core=Original(Cups,TEXT("Froth"));
            L.Bead=Original(Cups,TEXT("FineFroth"));
        }
        else if(!Plain)
        {
            // Use the real component concentrations. Even a tiny trace of a
            // second ingredient must not recolour the entire glass as cream.
            const double Load=(C.Drink.Portion[1]+C.Drink.Portion[2]+C.Drink.Portion[3])/C.Drink.Ml;
            if(Load>.17)
            {
                auto* To=C.Surface.Get();
                auto* M=Cast<UMaterialInstanceDynamic>(To->GetMaterial(0));
                if(!M || M->GetOuter()!=To)
                {
                    auto* Base=Original(Cups,TEXT("Valencia"));
                    M=Base?UMaterialInstanceDynamic::Create(Base,To):nullptr;
                }
                if(M)
                {
                    const FLinearColor Hue=Tone.Color*float(1.13+.17*Load);
                    M->SetVectorParameterValue(TEXT("Pigment"),FLinearColor(Hue.R,Hue.G,Hue.B,1.f));
                    L.Head=L.Core=M;
                }
            }
        }
        return L;
    }
    // A stable capillary line of small bubbles. Their locations follow the
    // perimeter on both sides of a vertical cut, including when tilted.
    static void Pearls(FMesh& B,const FServing& L,const FVector& Center,const FVector& Normal,
                       const TArray<FVector>& Rim,double Lift,uint32 Key)
    {
        if(!L.Bead || !L.Head || Rim.Num()<3 || Lift<.005)return;
        FVector U,V;Normal.FindBestAxisVectors(U,V);
        V=FVector::CrossProduct(Normal,U);
        FRandomStream Seed(int32(Key&0x7fffffff));
        const int32 Count=L.Rosette?54:Key==3?87:22;
        // Select the rim by polar angle in local cup space. A changing segment
        // count cannot reshuffle the random pattern.
        for(int32 I=0;I<Count;++I)
        {
            const double Phi=Seed.FRand()*6.283185307;
            const double Q=Seed.FRand(),Rho=(I%11==0?.72:.90)+.065*Seed.FRand();
            const FVector Dir(FMath::Cos(Phi),FMath::Sin(Phi),0.);
            double Best=-99.;int32 Chosen=0;
            for(int32 J=0;J<Rim.Num();++J)
            {
                const double K=FVector::DotProduct((Rim[J]-Center).GetSafeNormal(),Dir);
                if(K>Best){Best=K;Chosen=J;}
            }
            const FVector D=Rim[Chosen]-Center;
            const double R=(L.Rosette?.015+.027*Q:.018+.048*Q)*FMath::Min(1.,D.Size()*.51);
            const double Wall=FMath::SmoothStep(.914,1.,Rho);
            const FVector P=Center+D*Rho+Normal*(Lift*Wall+.026*R);
            const FTone White{FLinearColor::White,1.};
            const int32 Peak=B.Add(P+Normal*R*.486,Normal,White);
            for(int32 J=0;J<6;++J)
            {
                const double A=J*1.047197551;
                const FVector Outer=U*FMath::Cos(A)+V*FMath::Sin(A);
                B.Add(P+Outer*R,Outer,White);
            }
            for(int32 J=0;J<6;++J)B.Face(Peak,Peak+1+J,Peak+1+(J+1)%6);
        }
    }
}

