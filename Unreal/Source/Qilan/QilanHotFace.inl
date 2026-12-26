// Included once, beside the existing procedural surface and infusion helpers.
// Geometry is copied into the component by Submit. Recycle the staging
// arrays across vessels and frames, and allocate the heat grid on demand.
struct FQilanDrinks::FSurfaceBuffer
{
    QDrinkMesh::FMesh Main,Skirt,Beads,Crowns;
    TArray<FVector> Boundary;
    TUniquePtr<QSimmer::FGrid> Grid;
    int Domes=0;
    void Begin()
    {
        Domes=0;
        Boundary.Reset();
        for(auto* B:{&Main,&Skirt,&Beads,&Crowns})
        {
            B->V.Reset();B->N.Reset();B->F.Reset();B->UV.Reset();
            B->Colors.Reset();B->Tangents.Reset();
        }
    }
    static QSimmer::Vec Local(const FVector& P){return {P.X,P.Y,P.Z};}
    static FVector Native(QSimmer::Vec P){return FVector(P.X,P.Y,P.Z);}
    template<class TCup>
    void Animate(TCup& C,const QDrinkMesh::FServing& Blend,const FVector& Center,
                 const FVector& Normal,int32 First,int32 Width,QDrinkMesh::FTone Tone,
                 double SampleTime,double Distance)
    {
        auto& Cache=C.HeatView;
        const bool Blocked=C.Bath.Any() || C.Waterline.Open() ||
            (C.Lid && (!C.Lid->Open() || C.Lid->Bottle())) ||
            C.Crema>.0001 || C.Prepared || Blend.Rosette;
        const QSimmer::Inputs Q{C.Bath.Heat.Celsius,Cache.Excess,C.Drink.Ml,Distance,
            C.Incoming>0.?SampleTime-C.Incoming:1000.,Normal.Z,C.Bath.Stove,Cache.Firing,
            Blocked,C.Pouring,Blend.Bead!=nullptr};
        QSimmer::Frame Heat;
        const bool Visible=Heat.Read(Cache,Q,SampleTime);
        Cache.Active=false;
        if(!Visible || Main.V.Num()!=First+1+QSimmer::Rows*Width)return;
        if(!Grid)Grid=MakeUnique<QSimmer::FGrid>();
        const auto Read=[&](int I){return Local(Main.V[First+I]);};
        const auto Move=[&](int I,double Delta,QSimmer::Vec Gradient)
        {
            const int32 K=First+I;
            Main.V[K]+=Normal*Delta;
            auto& N=Main.N[K];
            N=(N-Native(Gradient)).GetSafeNormal();
            const FVector Axis=FMath::Abs(N.X)>.91?FVector::RightVector:FVector::ForwardVector;
            Main.Tangents[K]=FProcMeshTangent(FVector::VectorPlaneProject(Axis,N).GetSafeNormal(),false);
        };
        if(!Grid->Build(Heat,C.Shape,uint32(C.Body),Local(Center),Local(Normal),Width,Read,Move))return;
        Cache.Active=true;Cache.Next=SampleTime+Heat.Period;
        const auto Emit=[&](QSimmer::Vec P,QSimmer::Vec N,double Edge,double Light)
        {
            auto CrownTone=Tone;
            CrownTone.Alpha=(.075+.118*Edge+.14*Tone.Alpha)*Light;
            return Crowns.Add(Native(P),Native(N),CrownTone,(.03+.41*Edge)*Light);
        };
        Domes=Grid->Crowns(C.Shape,Emit,[&](int A,int B,int D){Crowns.Face(A,B,D);});
    }
};
