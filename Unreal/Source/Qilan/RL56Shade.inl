// Weave J. Include this file alone for RL56BuildShade in QilanLight.cpp.
// Caller owns placement, render flags, collision and lighting.
// Local centimetres, silk centre at Z=0.
#pragma once
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include <initializer_list>

static bool RL56BuildShade(UProceduralMeshComponent* Mesh, UMaterialInterface* Silk,
    UMaterialInterface* Frost, UMaterialInterface* Bronze, UMaterialInterface* Dark, double RiseCM)
{
    if (!IsValid(Mesh) || !IsValid(Silk) || !IsValid(Frost) || !IsValid(Bronze) ||
        !IsValid(Dark) || !FMath::IsFinite(RiseCM) || RiseCM < 20.0) return false;

    struct FSurface56
    {
        TArray<FVector> P, N;
        TArray<FVector2D> UV;
        TArray<FProcMeshTangent> Tangent;
        TArray<int32> Index;

        void Vertex(FVector V, FVector Normal, FVector Across, double U, double S, bool Flip=false)
        {
            P.Add(V);
            N.Add(Normal);
            UV.Emplace(U,S);
            Tangent.Emplace(Across,Flip);
        }

        // UE procedural meshes expose the clockwise face. All shading normals
        // point out of the material, even for the inner cloth and the underside.
        void Face(int32 A, int32 B, int32 C)
        {
            const FVector Cross=FVector::CrossProduct(P[B]-P[A],P[C]-P[A]);
            const double D=FVector::DotProduct(Cross,N[A]+N[B]+N[C]);
            if (FMath::Abs(D)<1.e-12) return;
            Index.Add(A);
            Index.Add(D<0. ? B : C);
            Index.Add(D<0. ? C : B);
        }

        void Join(int32 A, int32 B, int32 Count)
        {
            for (int32 I=0; I<Count; ++I) {
                Face(A+I,B+I,A+I+1);
                Face(A+I+1,B+I,B+I+1);
            }
        }
    };
    FSurface56 Cloth, Lens, Metal, Cord;
    constexpr double Pi56=3.14159265358979323846;
    constexpr double Turn=2.*Pi56;
    constexpr int32 Folds=116, StepsPerFold=8, Sides=Folds*StepsPerFold;
    constexpr double Radius=24.18, Neck=4.42, Mouth=18.04;
    const double Low=-FMath::Acos(Mouth/Radius);
    const double High=FMath::Acos(Neck/Radius);
    const double Rise=22./(FMath::Sin(High)-FMath::Sin(Low));
    const double Mid=-11.-Rise*FMath::Sin(Low);
    const FVector Up(0.,0.,1.);
    // UV0 is sampled directly. Binding, Hairline and the braid have different
    // physical swatch widths. Metric UVs are computed here, once, in cm.
    constexpr double SilkCM=11.8, AurumCM=23.7, WireCM=4.7;
    const int32 WarpTurns=int32(FMath::RoundToInt(Turn*Radius/SilkCM));

    // Silk goes to zero relief at both welded hems. Differentiate the actual
    // pleat, including its taper, for smooth tangents and correct moving glints.
    auto Skin=[&](bool Inner, int32 Rows)
    {
        double Length=0., LastR=0., LastZ=0.;
        for (int32 Row=0; Row<=Rows; ++Row) {
            const double T=double(Row)/Rows;
            const double Phi=Low+(High-Low)*T;
            const double C=FMath::Cos(Phi), S=FMath::Sin(Phi);
            const double Z=Mid+Rise*S, R=Radius*C-(Inner ? .17 : 0.);
            // A smooth, slack-free binding at each edge. Straight warp lines
            // gather towards the narrow ring without an axial ripple.
            const double W=FMath::Cos(Pi56*T), W2=W*W, W4=W2*W2, W8=W4*W4;
            const double Envelope=1.-W8*W4;
            const double Slope=12.*Pi56*W8*W2*W*FMath::Sin(Pi56*T)/(High-Low);
            const double Amp=Inner ? 0. : .064*Envelope*C;
            const double Grad=Inner ? 0. : .064*(Slope*C-Envelope*S);
            if (Row) Length+=FMath::Sqrt((R-LastR)*(R-LastR)+(Z-LastZ)*(Z-LastZ));
            LastR=R; LastZ=Z;
            const int32 Start=Cloth.P.Num();
            double Perimeter=0.;
            for (int32 I=0; I<=Sides; ++I) {
                const double U=double(I)/Sides;
                const double A=I==Sides?0.:Turn*U;
                // Vary pleat width and depth around the loom, never along
                // the drop. Integer harmonics meet at the cut in both value
                // and first derivative. Q stays small at the closing seam.
                const double Q=Turn*double(I%StepsPerFold)/StepsPerFold
                    +.31*FMath::Sin(7.*A)+.17*FMath::Sin(17.*A)+.072*FMath::Sin(29.*A);
                const double DQ=Folds+2.17*FMath::Cos(7.*A)+2.89*FMath::Cos(17.*A)+2.088*FMath::Cos(29.*A);
                const double Weight=1.+.055*FMath::Cos(5.*A)+.04*FMath::Sin(13.*A);
                const double DW=-.275*FMath::Sin(5.*A)+.52*FMath::Cos(13.*A);
                const double Rib=FMath::Cos(Q)-.102*FMath::Cos(2.*Q);
                const double Fold=Weight*Rib;
                const double DR=Amp*(DW*Rib+Weight*DQ*(-FMath::Sin(Q)+.204*FMath::Sin(2.*Q)));
                const FVector Rad(FMath::Cos(A),FMath::Sin(A),0.);
                const FVector Bin(-Rad.Y,Rad.X,0.);
                const double Rho=R+Amp*Fold;
                const FVector Tx=(Bin*Rho+Rad*DR).GetSafeNormal();
                const FVector Meridian=Rad*(-Radius*S+Grad*Fold)+Up*(Rise*C);
                const FVector Norm=FVector::CrossProduct(Tx,Meridian).GetSafeNormal();
                const FVector Pos=Rad*Rho+Up*Z;
                if (I) Perimeter+=(Pos-Cloth.P.Last()).Size();
                Cloth.Vertex(Pos,Inner ? -Norm : Norm,Tx,Perimeter,Length/SilkCM,Inner);
            }
            // Arc length, not angular distance, through each valley. A fixed
            // integer number of repeats closes every row without a UV jump.
            for (int32 I=0; I<Sides; ++I)
                Cloth.UV[Start+I].X*=double(WarpTurns)/Perimeter;
            Cloth.UV[Start+Sides].X=double(WarpTurns);
            if (Row) Cloth.Join(Start-Sides-1,Start,Sides);
        }
    };
    Skin(false,24);
    Skin(true,12);

    struct FProfile56 { double R,Z; };
    // Ordered radius, height pairs follow the outside profile bottom to top.
    // Separate tangent frames at shoulders retain the narrow brushing bevels.
    auto Turned=[&](FSurface56& Part, int32 Count, std::initializer_list<FProfile56> Profile)
    {
        const double MaxRadius=[&](){
            double R=0.;
            for (auto Knot:Profile) R=FMath::Max(R,Knot.R);
            return R;
        }();
        const bool IsLens=(&Part==&Lens);
        const double Pitch=IsLens ? Turn*MaxRadius :
            ((&Part==&Metal) ? AurumCM : ((&Part==&Cord) ? WireCM : SilkCM));
        const int32 Turns=FMath::Max(1,int32(FMath::RoundToInt(Turn*MaxRadius/Pitch)));
        const double PlanarSpan=IsLens ? 2.*MaxRadius : Pitch;
        double V=0.;
        auto A=*Profile.begin();
        for (auto It=Profile.begin()+1; It!=Profile.end(); ++It) {
            const auto B=*It;
            const int32 Start=Part.P.Num();
            const double DR=B.R-A.R, DZ=B.Z-A.Z;
            const double Len=FMath::Sqrt(DR*DR+DZ*DZ);
            const double Next=V+Len/Pitch;
            // A small collar can be shorter than one swatch around its
            // circumference. Unroll its side onto an annular strip to avoid
            // squeezing an entire repeat across a few mm of turned metal.
            const bool Annular=(&Part==&Metal) && Turns==1 && Len<.8*(A.R+B.R);
            for (int32 J=0; J<2; ++J) {
                const auto K=J?B:A;
                for (int32 I=0; I<=Count; ++I) {
                    const double U=double(I)/Count, Angle=I==Count?0.:Turn*U;
                    const FVector Rad(FMath::Cos(Angle),FMath::Sin(Angle),0.);
                    const FVector Normal=(Rad*DZ-Up*DR)/Len;
                    const FVector Pos=Rad*K.R+Up*K.Z;
                    if (DZ==0.) {
                        // Planar projection avoids pinching the illuminated frost at the pole.
                        Part.Vertex(Pos,Normal,FVector(1.,0.,0.),.5+Pos.X/PlanarSpan,
                            .5+Normal.Z*Pos.Y/PlanarSpan);
                    } else if (Annular) {
                        const double RingUV=(.5*(A.R+B.R)+(J ? .5 : -.5)*Len)/Pitch;
                        const FVector Along=(Rad*DR+Up*DZ)/Len;
                        const FVector Across=Along*Rad.X-FVector(-Rad.Y,Rad.X,0.)*Rad.Y;
                        Part.Vertex(Pos,Normal,Across,.5+RingUV*Rad.X,.5-RingUV*Rad.Y);
                    } else {
                        Part.Vertex(Pos,Normal,FVector(-Rad.Y,Rad.X,0.),U*Turns,J?Next:V);
                    }
                }
            }
            Part.Join(Start,Start+Count+1,Count);
            A=B; V=Next;
        }
    };

    Turned(Cloth,Sides,{{Mouth-.17,-11.},{Mouth,-11.}});
    Turned(Cloth,Sides,{{Neck,11.},{Neck-.17,11.}});

    // The underside has one continuous solid profile, split at material seams.
    // All sections use identical boundary rings. The cloth stops at -11 cm.
    // The clear emitting face reaches R=17.20 cm at Z=-11.40 cm, normal -Z.
    constexpr int32 Aperture=192;
    Turned(Lens,Aperture,{{0.,-11.40},{17.20,-11.40},{17.26,-11.384},{17.31,-11.345}});
    Turned(Cord,Aperture,{{17.31,-11.345},{17.39,-11.366},{17.475,-11.36}});
    Turned(Metal,Aperture,{{17.475,-11.36},{17.65,-11.38},{18.08,-11.48},{18.26,-11.52},
                           {18.37,-11.49},{18.445,-11.395},{18.45,-11.21},{18.405,-11.078},
                           {18.27,-10.947},{18.03,-11.00},{17.81,-11.035},{17.475,-11.053}});
    Turned(Cord,Aperture,{{17.475,-11.053},{17.35,-11.075},{17.31,-11.05}});
    Turned(Lens,Aperture,{{17.31,-11.05},{17.20,-11.02},{0.,-11.02}});

    // Upper cap, cable gland and slim dark strain relief.
    Turned(Metal,112,{{0.,10.91},{4.32,10.91},{5.13,10.93},{5.20,11.03},
                      {5.16,11.14},{4.81,11.29},{2.32,11.52},{1.60,11.70},
                      {1.43,11.87},{1.43,12.09},{0.,12.09}});
    Turned(Cord,64,{{0.,12.05},{1.31,12.05},{1.31,12.23},{0.,12.23}});
    Turned(Metal,64,{{0.,12.18},{1.18,12.18},{1.18,12.93},{1.09,13.05},
                     {.70,13.15},{.60,14.08},{.52,14.17},{0.,14.17}});
    const double Cap=RiseCM-2.06;
    Turned(Cord,24,{{0.,14.08},{.17,14.08},{.17,Cap-1.01},{0.,Cap-1.01}});
    Turned(Cord,40,{{0.,14.13},{.37,14.13},{.29,14.70},{.19,14.80},{0.,14.80}});
    Turned(Metal,56,{{0.,Cap-1.18},{.53,Cap-1.18},{.63,Cap-1.08},
                     {.63,Cap-.36},{.94,Cap-.20},{1.06,Cap+.03},{0.,Cap+.03}});
    // Only the upper circular edge contacts the ceiling, never a coplanar disc.
    Turned(Metal,112,{{0.,Cap},{4.75,Cap},{4.99,Cap+.08},{5.15,Cap+.26},
                      {5.15,Cap+.49},{5.04,Cap+.58},{0.,Cap+.58}});
    Turned(Cord,112,{{0.,Cap+.53},{5.03,Cap+.53},{5.17,Cap+.70},
                     {5.17,RiseCM-.10},{5.08,RiseCM},{4.98,RiseCM-.035},{0.,RiseCM-.035}});

    FSurface56* Sections[]={&Cloth,&Lens,&Metal,&Cord};
    UMaterialInterface* Materials[]={Silk,Frost,Bronze,Dark};
    const TArray<FLinearColor> Empty;
    for (int32 Section=0; Section<4; ++Section) {
        const auto& S=*Sections[Section];
        Mesh->SetMaterial(Section,Materials[Section]);
        Mesh->CreateMeshSection_LinearColor(Section,S.P,S.Index,S.N,S.UV,Empty,S.Tangent,false,false);
    }
    return Mesh->GetNumSections()>=4;
}
