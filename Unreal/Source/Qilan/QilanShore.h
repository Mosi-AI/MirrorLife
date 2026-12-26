#pragma once
#include "QilanSpill.h"

// Optical reconstruction of QFilm's finite volumes; never deposits a drop
// in another tile. A quarter-pitch sample is 2.95 mm. Near a free front,
// neighbouring cells choose the same midpoint splits on their shared edge.
namespace QShore
{
    using QPour::Sat;
    using QSpill::Smooth;
    constexpr double Step=QFilm::Pitch;
    constexpr int Sides[4]={5,7,3,1};
    struct Point
    {
        QSpill::RGB Tint;
        double X=0.,Y=0.,Z=0.,Nx=0.,Ny=0.,Cover=0.,Finish=.89;
        bool Split=false;
        int Id=-1;
    };
    struct Sample
    {
        double Floor=0.,Height=0.,Mark=0.,Opacity=0.,Rough=0.,Bead=0.;
        QSpill::RGB Premult;
        int Next[4]={-1,-1,-1,-1};
        bool Curb[4]{};
    };
    struct Patch
    {
        const Sample* At[9]{};
        bool Outside[9]{};
        double CenterX=0.,CenterY=0.,CenterZ=0.,EyeX=0.,EyeY=0.,EyeZ=0.;
        bool Fine=false;
        // An unsupported corner fades *before* its boundary, including a
        // concave corner. An empty neighbour known to be on the same plane
        // may carry a fractional contact edge, always on that same plane.
        Point Evaluate(double X,double Y)const
        {
            const double U[3]={.5*(.5-X)*(.5-X),.75-X*X,.5*(.5+X)*(.5+X)};
            const double V[3]={.5*(.5-Y)*(.5-Y),.75-Y*Y,.5*(.5+Y)*(.5+Y)};
            const double Du[3]={X-.5,-2.*X,X+.5},Dv[3]={Y-.5,-2.*Y,Y+.5};
            double Floor=0.,Base=0.,Albedo=0.,H=0.,F=0.,SlopeX=0.,SlopeY=0.,Overhang=0.;
            double Fx=0.,Fy=0.,Limit=1.,Lens=0.,Finish=0.;
            QSpill::RGB Tint;
            for(int J=0;J<3;++J)for(int I=0;I<3;++I)
            {
                const double W=U[I]*V[J];
                if(W<=0.)continue;
                const auto* P=At[I+3*J];
                if(!P){
                    if(Outside[I+3*J])Overhang+=W;
                    const double A=I==1?0.:.5-(I-1)*X;
                    const double B=J==1?0.:.5-(J-1)*Y;
                    Limit=(std::min)(Limit,A*A+B*B);
                    continue;
                }
                Floor+=W*P->Floor;Base+=W;
                if(P->Opacity<=0.)continue;
                const double Dx=Du[I]*V[J],Dy=Dv[J]*U[I];
                const double A=W*P->Opacity;
                F+=W*P->Mark;Fx+=Dx*P->Mark;Fy+=Dy*P->Mark;
                Tint.Plus(P->Premult,W);Albedo+=A;
                H+=W*P->Height;
                SlopeX+=Dx*P->Height;SlopeY+=Dy*P->Height;
                Finish+=A*P->Rough;Lens+=A*P->Bead;
            }
            Point P;
            P.X=CenterX+X*Step;P.Y=CenterY+Y*Step;
            const double Ground=Base>0.?Floor/Base:CenterZ;
            // At an exterior vertex B-spline weights have compact support.
            // A 0.27 threshold excludes cells that touch only diagonally.
            // An edge probe only bounds the real edge between two tile
            // centres. Roll off at the last confirmed support, not halfway
            // to the next unsupported tile. Isolated untested drops live on.
            const double Boundary=Smooth(0.,.087,Limit)*(1.-Smooth(.011,.124,Overhang));
            const double Contour=Smooth(.267,.811,F)*Boundary;
            const double Distance=(EyeX-P.X)*(EyeX-P.X)+(EyeY-P.Y)*(EyeY-P.Y)+(EyeZ-Ground)*(EyeZ-Ground);
            P.Split=Fine && (F<.966 || Limit<.087 || Overhang>.0) && Distance<160000.;
            P.Z=Ground+.018+H*(.43+.57*Contour);
            if(Albedo<=1.e-9)return P;
            P.Tint=Tint.Scale(1./Albedo);
            P.Cover=Sat(Albedo*Contour/(std::max)(F,.001));
            const double Bead=Lens/Albedo;
            const double Edge=(1.-Contour)*Bead;
            // A curved liquid front rolls a broad reflection across the
            // grain. Free fluid alone carries a meniscus, not the dry ring.
            P.Finish=QPour::Bound(Finish/Albedo-.073*Edge,.263,.96);
            P.Nx=-(SlopeX+.129*Edge*Fx)/Step;
            P.Ny=-(SlopeY+.129*Edge*Fy)/Step;
            return P;
        }

        template<class Add,class Face>
        void Emit(Add& AddPoint,Face& AddFace)const
        {
            Point Grid[25];
            unsigned Ready=0;
            const auto Fetch=[&](int I)->Point&{
                if(!(Ready&(1u<<I))){
                    Grid[I]=Evaluate((I%5-2)*.25,(I/5-2)*.25);
                    Ready|=1u<<I;
                }
                return Grid[I];
            };
            const auto Vertex=[&](Point& P){
                if(P.Id<0)P.Id=AddPoint(P);
                return P.Id;
            };
            const auto Triangle=[&](int A,int B,int C){
                auto& U=Fetch(A);auto& V=Fetch(B);auto& W=Fetch(C);
                if(U.Cover+V.Cover+W.Cover<.000021)return;
                const int First=Vertex(U),Second=Vertex(V),Third=Vertex(W);
                AddFace(First,Second,Third);
            };
            // Endpoint-triggered refinement creates matching subdivisions on
            // shared boundaries. The saturated interior stays coarse.
            constexpr int Ring[]={14,24,22,20,10,0,2,4,14};
            for(int J=0;J<8;++J){
                const int A=12,B=Ring[J],C=Ring[J+1];
                const bool X=Fetch(A).Split,Y=Fetch(B).Split,Z=Fetch(C).Split;
                const int AB=(A+B)/2,BC=(B+C)/2,CA=(C+A)/2;
                switch(int(X)+int(Y)+int(Z)){
                case 0:Triangle(A,B,C);break;
                case 1:{
                    const int U=X?A:Y?B:C,V=X?B:Y?C:A,W=X?C:Y?A:B;
                    const int D=(U+V)/2,E=(W+U)/2;
                    Triangle(U,D,E);Triangle(D,V,W);Triangle(D,W,E);
                    break;
                }
                default:
                    Triangle(A,AB,CA);Triangle(B,BC,AB);
                    Triangle(C,CA,BC);Triangle(AB,BC,CA);break;
                }
            }
        }
    };
    template<class Add,class Face>
    inline void Build(const QFilm::Grid& Film,const QSpill::Palette& Palette,double EyeX,double EyeY,double EyeZ,
                      double Now,Add&& AddPoint,Face&& AddFace)
    {
        std::vector<Sample> Layer(Film.P.size());
        for(int I=0;I<int(Film.P.size());++I){
            const auto& C=Film.P[I];
            auto& P=Layer[I];
            P.Floor=C.Z;
            const double X=EyeX-C.X*Step,Y=EyeY-C.Y*Step,Z=EyeZ-C.Z;
            const double D=X*X+Y*Y+Z*Z;
            if(D>1910.*1910.)continue;
            for(int J=0;J<4;++J){
                int Adj=C.Adj[J];
                P.Curb[J]=Adj==QFilm::Edge || Adj==QFilm::Wall;
                if(Adj==QFilm::Unknown)Adj=Film.Find(C.X+QFilm::DX[J],C.Y+QFilm::DY[J],C.Z,.08);
                if(Adj<0 || Adj>=int(Film.P.size()))continue;
                const auto& Other=Film.P[Adj];
                const int Back=Other.Adj[J^2];
                if((Back==I || Back==QFilm::Unknown) && std::abs(Other.Z-C.Z)<.08)
                    P.Next[J]=Adj;
                else P.Curb[J]=true;
            }
            if(!C.Visible() || D>=1900.*1900.)continue;
            const auto Tone=QSpill::Read(C,Palette);
            P.Opacity=Tone.Opacity*(1.-Smooth(1610.*1610.,1900.*1900.,D));
            if(P.Opacity<.00001){P.Opacity=0.;continue;}
            P.Mark=Smooth(.000005,.019,P.Opacity);
            P.Rough=Tone.Finish;P.Bead=Tone.Bead;
            P.Premult=Tone.Dye.Scale(P.Opacity);
            P.Height=.003+.003*Tone.Moist+(std::min)(1.42,C.Free.Ml/QFilm::Area);
            if(Tone.Bead>0. && C.Wake>.0001)
                P.Height+=.018*C.Wake*Tone.Bead*std::sin(5.1*C.X+2.47*C.Y-Now*24.7);
        }
        for(int I=0;I<int(Film.P.size());++I){
            const auto& S=Layer[I];
            Patch P;
            bool Draw=S.Opacity>0.;
            P.At[4]=&S;
            for(int J=0;J<4;++J)if(S.Next[J]>=0){
                const auto& A=Layer[S.Next[J]];
                P.At[Sides[J]]=&A;
                Draw=Draw || A.Opacity>0.;
            }
            if(!Draw)continue;
            const auto& C=Film.P[I];
            for(int J=0;J<4;++J){
                const int K=(J+1)%4;
                const auto* A=P.At[Sides[J]];
                const auto* B=P.At[Sides[K]];
                const int L=A?A->Next[K]:-1,R=B?B->Next[J]:-1;
                const int D=L>=0?L:R;
                const int Diagonal=Sides[J]+Sides[K]-4;
                if(D>=0 && (L==R || L<0 || R<0) && std::abs(Layer[D].Floor-C.Z)<.08)
                    P.At[Diagonal]=&Layer[D];
            }
            // A missed support can be the direct neighbour of one patch
            // and diagonal to another. Use all confirmed probes around the
            // same world coordinate for both. A single unchecked direction
            // must not leave a seam along a wet table edge.
            for(int L=0;L<9;++L)if(!P.At[L]){
                const int X=C.X+L%3-1,Y=C.Y+L/3-1;
                for(int J=0;J<4;++J){
                    const int Probe=Film.Find(X-QFilm::DX[J],Y-QFilm::DY[J],C.Z,.08);
                    if(Probe>=0 && Layer[Probe].Curb[J]){P.Outside[L]=true;break;}
                }
            }
            P.CenterX=C.X*Step;P.CenterY=C.Y*Step;P.CenterZ=C.Z;
            P.EyeX=EyeX;P.EyeY=EyeY;P.EyeZ=EyeZ;
            P.Fine=Film.P.size()<5600;
            P.Emit(AddPoint,AddFace);
        }
    }
}
