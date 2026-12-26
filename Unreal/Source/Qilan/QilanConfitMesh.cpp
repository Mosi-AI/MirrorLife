#include "QilanTartine.h"
#include "ProceduralMeshComponent.h"

namespace QTartMesh
{
    struct Mesh
    {
        TArray<FVector> P,N;
        TArray<FVector2D> U;
        TArray<FColor> Ink;
        TArray<int32> F;
        TArray<FProcMeshTangent> T;
        int32 Add(FVector V,FVector Normal,FLinearColor Color,double Roughness=.209,double Glint=.66)
        {
            Normal=Normal.GetSafeNormal();
            const auto Axis=FMath::Abs(Normal.X)>.84?FVector::RightVector:FVector::ForwardVector;
            T.Add(FProcMeshTangent(FVector::VectorPlaneProject(Axis,Normal).GetSafeNormal(),false));
            N.Add(Normal);U.Emplace(Roughness,Glint);Ink.Add(Color.ToFColor(false));return P.Add(V);
        }
        void Face(int32 A,int32 B,int32 C){F.Add(A);F.Add(C);F.Add(B);}
        void Panel(int32 A,int32 B,int32 C,int32 D){Face(A,B,C);Face(C,D,A);}
        void Show(UProceduralMeshComponent* To)
        {
            if(!To)return;
            auto* Prev=To->GetNumSections()?To->GetProcMeshSection(0):nullptr;
            if(F.IsEmpty()){if(Prev)To->ClearAllMeshSections();return;}
            if(Prev && Prev->ProcVertexBuffer.Num()==P.Num() && Prev->ProcIndexBuffer.Num()==F.Num() &&
                FMemory::Memcmp(Prev->ProcIndexBuffer.GetData(),F.GetData(),F.Num()*sizeof(int32))==0)
                To->UpdateMeshSection(0,P,N,U,Ink,T);
            else To->CreateMeshSection(0,P,F,N,U,Ink,T,false);
        }
        void Seed(FVector At,FVector Radius,double Angle,FLinearColor Color,double Rough=.293)
        {
            const double c=std::cos(Angle),s=std::sin(Angle);
            constexpr int32 Count=7;
            const int32 L=P.Num();
            for(int32 k=0;k<=4;++k)
            {
                const double z=std::sin((k-2)*.778),r=std::cos((k-2)*.778);
                for(int32 j=0;j<Count;++j)
                {
                    const double a=j*(2.*QTart::Pi/Count);
                    FVector v(r*std::cos(a),r*std::sin(a),z);
                    auto Spin=[&](FVector q){return FVector(q.X*c-q.Y*s,q.Y*c+q.X*s,q.Z);};
                    Add(At+Spin(v*Radius),Spin(v/Radius),Color,Rough,.44);
                }
            }
            for(int32 k=0;k<4;++k)for(int32 j=0;j<Count;++j)
            {
                const int32 A=L+Count*k+j,B=L+Count*k+(j+1)%Count;
                Panel(A,B,B+Count,A+Count);
            }
        }
    };
    FLinearColor Color(double K,double Thickness)
    {
        const double Light=QTart::Ease(1.-Thickness/.176);
        const double Reed=QTart::Sat(.59+.21*std::sin(K)+.21*std::cos(K*.67));
        return FLinearColor(float(.138+.105*Reed+.168*Light),float(.004+.012*Reed+.011*Light),
                            float(.019+.024*Reed+.012*Light));
    }
    void Pot(Mesh& Art,const QTart::Jar& Jar)
    {
        // The outside is the existing pressed glass, including its mould
        // lines. Fit the cooked fruit inside the measured glass bore.
        if(Jar.Left<.0004)return;
        constexpr int32 Count=72,Rows=19;
        const double R=QTart::Jar::Radius;
        const double Sector=2.*QTart::Pi/Count;
        Art.Add(FVector(.0,.0,Jar.Level(.0,.0)),FVector::UpVector,Color(5.,.19));
        for(int32 r=1;r<=Rows;++r)
        {
            const double d=R*double(r)/Rows;
            for(int32 i=0;i<Count;++i)
            {
                const double a=Sector*i;
                const double x=d*std::cos(a),y=d*std::sin(a);
                const double sx=Jar.Level(x-.037,y)-Jar.Level(x+.037,y);
                const double sy=Jar.Level(x,y-.037)-Jar.Level(x,y+.037);
                const double seed=17.*y+2.1*std::sin(x*5.)+.51*x*y;
                Art.Add(FVector(x,y,Jar.Level(x,y)),FVector(sx,sy,.074),Color(seed,.158),
                    .174+.022*std::cos(4.*seed),.93);
                const int32 A=1+Count*(r-1)+i,B=1+Count*(r-1)+(i+1)%Count;
                if(r==1)Art.Face(0,A,B);
                else Art.Panel(A-Count,A,B,B-Count);
            }
        }
        const int32 Start=Art.P.Num();
        for(int32 k=0;k<=7;++k)for(int32 j=0;j<Count;++j)
        {
            const double a=j*Sector;
            const FVector radial(std::cos(a),std::sin(a),0.);
            const auto p=radial*R;
            const double h=Jar.Level(p.X,p.Y);
            const double seed=6.6*a+std::sin(8.*a-2.5*k)+.79*k;
            Art.Add(p+FVector(.0,.0,FMath::Lerp(QTart::Bottom,h,k/7.)),radial,
                    Color(seed,.21),.248);
            if(k>0)
            {
                const int32 A=Start+Count*k+j,B=Start+Count*k+(j+1)%Count;
                Art.Panel(A-Count,B-Count,B,A);
            }
        }
        const int32 Foot=Art.P.Num();
        for(int32 i=0;i<Count;++i)
        {
            const double a=i*Sector;
            const FVector r(std::cos(a),std::sin(a),0.);
            Art.Add(QTart::Jar::HeelR*r+FVector(0.,0.,QTart::Jar::HeelZ),
                    r*.137-FVector::UpVector,Color(3.+a,.2),.303);
        }
        const int32 C=Art.Add(FVector(0.,0.,QTart::Jar::HeelZ),-FVector::UpVector,Color(3.,.2));
        for(int32 i=0;i<Count;++i)
        {
            const int32 j=(i+1)%Count;
            Art.Face(C,Foot+j,Foot+i);
            Art.Panel(Foot+i,Foot+j,Start+j,Start+i);
        }
        FRandomStream Seed(89173);
        for(int32 i=0;i<51;++i)
        {
            const double Angle=Seed.FRandRange(.0f,6.283f);
            const double d=i<20?1.865:Seed.FRandRange(.16f,1.72f);
            const double x=std::cos(Angle)*d,y=std::sin(Angle)*d;
            const double top=Jar.Level(x,y),h=top-QTart::Bottom;
            const double fillet=i<20?.15+.73*Seed.FRand():1.;
            const double scale=Seed.FRandRange(.027f,.068f);
            if(h<.12)continue;
            const bool pip=i%3==1;
            const FVector extent=pip?FVector(.068,.031,.013):FVector(scale,scale*.84,scale*.56);
            Art.Seed(FVector(x,y,QTart::Bottom+fillet*h-.006),extent,Angle,
                pip?FLinearColor(.443f,.129f,.041f):Color(i*.53,.098),pip?.35:.204);
        }
        // A broken spoon mark on the inside of the mouth was present on the
        // original art. Keep this historic residue independent of each dose.
        const int32 Ring=Art.P.Num();
        for(int32 i=0;i<=44;++i)
        {
            const double a=-.54+2.397*i/44.;
            const double t=std::sin(QTart::Pi*i/44.);
            const double z=1.741+.056*std::sin(a*2.1);
            const double w=t*(.038+.021*std::cos(a*12.));
            const FVector axis(std::cos(a),std::sin(a),0.);
            for(int32 j=-1;j<=1;++j)
                Art.Add(axis*(1.601-(j==0?.022*t:.0))+FVector(.0,.0,z+j*w),-axis,Color(a*6.,.12));
            if(i>0)for(int32 j=-1;j<=0;++j)
            {
                const int32 A=Ring+3*i+j+1;
                if(i>1)Art.Face(A-3,A-2,A+1);
                if(i<44)Art.Face(A+1,A,A-3);
            }
        }
    }

    template<class Grid,class Film> void Dress(Mesh& Art,const Grid& Base,const Film& Height,bool Steel)
    {
        using namespace QTart;
        TArray<int32> Slots;
        Slots.Init(-1,Grid::N);
        auto HeightAt=[&](int k)
        {
            return Base.Z[k]+(Height[k]>.00041?Height[k]+.009:-.017);
        };
        auto Sample=[&](int i)
        {
            if(Slots[i]>=0)return Slots[i];
            const double z=HeightAt(i);
            auto Neighbour=[&](int j)
            {return j>=0 && j<Grid::N && std::abs(i%Grid::W-j%Grid::W)<=1 && Base.Z[j]>-5.?
                z+Clip(HeightAt(j)-z,-.13,.13):z;};
            const double sx=Neighbour(i-1)-Neighbour(i+1),sy=Neighbour(i-Grid::W)-Neighbour(i+Grid::W);
            const double x=Grid::X(i),y=Grid::Y(i);
            const double t=Height[i],v=Sat(t/.101);
            const double dye=x*13.25-y*5.3+.63*std::sin(21.1*y+2.6*x);
            const auto pigment=Color(dye,t);
            const double wave=.018*std::sin(24.*y+11.5*x);
            const int k=Art.Add(FVector(x,y,z),FVector(sx,sy,.16),pigment,.316-.127*v+wave,.23+.71*v);
            Slots[i]=k;return k;
        };
        auto Flake=[&](int i,int j,int k)
        {
            if(Base.Z[i]<-5. || Base.Z[j]<-5. || Base.Z[k]<-5. ||
                std::max({Height[i],Height[j],Height[k]})<.00042)return;
            // A channel breaking through the curled tip should interrupt
            // the paint. No unsupported ribbons across the empty space.
            const double peak=std::max({Base.Z[i],Base.Z[j],Base.Z[k]});
            if(peak-std::min({Base.Z[i],Base.Z[j],Base.Z[k]})>.29)return;
            Art.Face(Sample(i),Sample(j),Sample(k));
        };
        for(int i=0;i+Grid::W<Grid::N;++i)
        {
            if(i%Grid::W==Grid::W-1)continue;
            const int b=i+1,c=i+1+Grid::W,d=i+Grid::W;
            if(Height[i]+Height[b]+Height[c]+Height[d]<.00042)continue;
            if(std::abs(HeightAt(i)-HeightAt(c))<std::abs(HeightAt(b)-HeightAt(d)))
            {Flake(i,b,c);Flake(c,d,i);}
            else{Flake(b,c,d);Flake(d,i,b);}
        }
        for(int i=0;i<Grid::N;++i)
        {
            if(Slots[i]<0 || Height[i]<.035)continue;
            const FVector Q=Art.P[Slots[i]];
            // The visible boundary coincides with the measured rolled edge,
            // even where both cells remain wet up to the very last sample.
            if(Steel)for(int j:{i+1,i+Grid::W})
            {
                if(j>=Grid::N || Slots[j]<0 || Height[j]<.00042)continue;
                const int across=j==i+1?Grid::W:1;
                for(int side:{-1,1})
                {
                    const int a=i+across*side,b=j+across*side;
                    if(a>=0 && b<Grid::N && Base.Z[a]>-5. && Base.Z[b]>-5.)continue;
                    const FVector B=Art.P[Slots[j]];
                    const FVector Normal=j==i+1?FVector(0.,side,0.):FVector(side,0.,0.);
                    const int k=Art.Add(FVector(Q.X,Q.Y,Base.Z[i]-.008),Normal,Color(i,.14),.233);
                    Art.Add(FVector(B.X,B.Y,Base.Z[j]-.008),Normal,Color(j,.14),.233);
                    if((j==i+1)==(side<0))Art.Panel(k,k+1,Slots[j],Slots[i]);
                    else Art.Panel(k,Slots[i],Slots[j],k+1);
                }
            }
            const uint32 Hash=uint32(i)*198739u+376789u;
            if((Hash%79u)!=5u || Height[i]<.054)continue;
            const bool Pip=Hash%5u==2u;
            const auto Tone=Pip?FLinearColor(.413f,.109f,.051f):Color(i*.31,.19);
            Art.Seed(Q-FVector(.0,.0,.005),FVector(.051,.021,.015),Hash%73u*.09,Tone,Pip?.35:.18);
        }
    }
}
void FQilanTartine::Render(bool Force)
{
    if(!Ready)return;
    const double Ml[]={Food.Tool[0].Ml,Food.Tool[1].Ml,Food.Pot.Left,Food.Garnish};
    for(int32 k=0;k<4;++k)
    {
        if(!Force && PreviousMl[k]==Ml[k])continue;
        PreviousMl[k]=Ml[k];
        QTartMesh::Mesh Layer;
        if(k==2)QTartMesh::Pot(Layer,Food.Pot);
        else if(k==3)QTartMesh::Dress(Layer,Food.Cake,Food.Fruit,false);
        else QTartMesh::Dress(Layer,Food.Knife,Food.Tool[k].Layer,true);
        Layer.Show(Paint[k].Get());
    }
    Drawn=Food.Update;
}
