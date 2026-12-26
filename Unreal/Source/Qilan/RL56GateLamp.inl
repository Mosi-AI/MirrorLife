// Local centimetres at the rectangular aperture. +Y points into the gate.
// All sections use opaque, non-emitting materials. The emitter is separate.
#pragma once
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include <initializer_list>

static bool RL56GateLampBody(UProceduralMeshComponent* Mesh, UMaterialInterface* Copper,
    UMaterialInterface* Edging, UMaterialInterface* Gasket, UMaterialInterface* Diffuser,
    int32& NumHulls)
{
    if(!IsValid(Mesh) || !IsValid(Copper) || !IsValid(Edging) || !IsValid(Gasket) || !IsValid(Diffuser))
        return false;

    struct FGateSurface56
    {
        TArray<FVector> Points, Normals;
        TArray<FVector2D> Tex;
        TArray<FProcMeshTangent> Tangents;
        TArray<int32> Indices;
        void Add(const FVector& Point, const FVector& Normal, const FVector& Across, double U, double V)
        {
            Points.Add(Point);
            Normals.Add(Normal);
            Tex.Emplace(U,V);
            Tangents.Emplace(Across,false);
        }
        void Face(int32 A,int32 B,int32 C)
        {
            // UE renders the clockwise side. The normal faces the weather.
            const FVector Cross=FVector::CrossProduct(Points[B]-Points[A],Points[C]-Points[A]);
            const double Dot=FVector::DotProduct(Cross,Normals[A]+Normals[B]+Normals[C]);
            if(FMath::Abs(Dot)<1.e-11)return;
            Indices.Add(A);
            Indices.Add(Dot<0.?B:C);
            Indices.Add(Dot<0.?C:B);
        }
        void Join(int32 A,int32 B,int32 Count)
        {
            for(int32 I=0;I<Count;++I)
            {
                Face(A+I,B+I,A+I+1);
                Face(A+I+1,B+I,B+I+1);
            }
        }
    };
    FGateSurface56 Metal, Trim, Rubber, Opal;
    struct FGatePair56 { double A,B; };
    constexpr double Swatch=23.7;
    const FVector X(1.,0.,0.), Y(0.,1.,0.), Z(0.,0.,1.);
    TArray<TArray<FVector>> Hulls;

    // Extrude a convex beveled section along the head or into the masonry.
    // The closing face of a wall gasket is omitted where it seats on stone.
    auto Extrude=[&](FGateSurface56& Part, FVector Origin, bool IntoWall, double Start, double End,
                     std::initializer_list<FGatePair56> Shape, bool Collision=false, bool OpenBack=false)
    {
        const FVector Axis=IntoWall?Y:X, U=IntoWall?Z:Y, V=IntoWall?X:Z;
        const FVector First=Origin+Axis*Start, Last=Origin+Axis*End;
        const int32 Count=int32(Shape.size());
        const FGatePair56* Outline=Shape.begin();
        const double Pitch=(&Part==&Rubber)?4.7:Swatch;
        FVector Middle=FVector::ZeroVector;
        TArray<FVector> Rim;
        for(const auto& K:Shape)
        {
            const FVector Edge=U*K.A+V*K.B;
            Rim.Add(Edge);
            Middle+=Edge/double(Count);
        }
        if(Collision)
        {
            TArray<FVector> Hull;
            for(const FVector& Ref:Rim){Hull.Add(First+Ref);Hull.Add(Last+Ref);}
            Hulls.Add(MoveTemp(Hull));
        }
        double Along=0.;
        for(int32 I=0;I<Count;++I)
        {
            const int32 J=(I+1)%Count;
            const double DA=Outline[J].A-Outline[I].A, DB=Outline[J].B-Outline[I].B;
            const FVector Normal=(U*DB-V*DA).GetSafeNormal();
            const double Next=Along+(Rim[J]-Rim[I]).Size();
            const int32 Base=Part.Points.Num();
            Part.Add(First+Rim[I],Normal,Axis,0.,-Along/Pitch);
            Part.Add(Last+Rim[I],Normal,Axis,(End-Start)/Pitch,-Along/Pitch);
            Part.Add(First+Rim[J],Normal,Axis,0.,-Next/Pitch);
            Part.Add(Last+Rim[J],Normal,Axis,(End-Start)/Pitch,-Next/Pitch);
            Part.Join(Base,Base+2,1);
            Along=Next;
        }
        for(int32 Side=0;Side<(OpenBack?1:2);++Side)
        {
            const FVector Anchor=Side?Last:First;
            const double Sign=Side?1.:-1.;
            const int32 Base=Part.Points.Num();
            auto CapPoint=[&](const FVector& Ref)
            {
                Part.Add(Anchor+Ref,Axis*Sign,U,FVector::DotProduct(Ref,U)/Pitch,
                         Sign*FVector::DotProduct(Ref,V)/Pitch);
            };
            CapPoint(Middle);
            for(const FVector& Ref:Rim)CapPoint(Ref);
            for(int32 I=0;I<Count;++I)Part.Face(Base,Base+1+I,Base+1+(I+1)%Count);
        }
    };

    // Brushed cap slopes down toward the street. Its drip edge and the shorter
    // rear cut-off are independent of the replaceable lower glass cassette.
    const FVector Zero=FVector::ZeroVector;
    Extrude(Metal,Zero,false,-18.44,18.44,
        {{-1.76,.80},{1.76,.80},{1.84,.90},{1.84,2.64},{1.78,2.71},
         {-1.78,2.60},{-1.84,2.51},{-1.84,.90}});
    TArray<FVector> HeadHull;
    for(double A:{-18.60,18.60})for(double B:{-1.90,1.90})for(double C:{.40,3.00})
        HeadHull.Emplace(A,B,C);
    Hulls.Add(MoveTemp(HeadHull));
    Extrude(Trim,Zero,false,-18.60,18.60,
        {{-1.90,2.52},{1.90,2.63},{1.90,2.94},{1.83,3.00},{-1.80,2.89},{-1.90,2.80}});
    Extrude(Metal,Zero,false,-18.48,18.48,
        {{-1.86,-.72},{-1.78,-.80},{-1.59,-.80},{-1.52,-.72},{-1.52,.93},{-1.86,.93}},true);
    Extrude(Metal,Zero,false,-18.47,18.47,
        {{1.52,-.23},{1.59,-.30},{1.78,-.30},{1.86,-.22},{1.86,.90},{1.52,.90}},true);
    Extrude(Trim,Zero,false,-18.38,18.38,
        {{-1.88,.17},{-1.85,.14},{-1.85,.27},{-1.88,.24}});
    Extrude(Rubber,Zero,false,-17.41,17.41,
        {{-.75,.63},{-.69,.53},{.69,.53},{.75,.63},{.75,.84},{-.75,.84}});
    Extrude(Opal,Zero,false,-17.2,17.2,
        {{-.60,.48},{-.52,.40},{.52,.40},{.60,.48},{.60,.60},{-.60,.60}});
    for(double Side:{-1.,1.})
    {
        Extrude(Trim,Zero,false,Side*18.46-.11,Side*18.46+.11,
            {{-1.89,-.56},{-1.81,-.64},{1.60,-.27},{1.89,-.04},{1.89,2.74},{-1.89,2.63}});
    }

    // Radius profile along +Y. The bosses meet the backplate at their broad
    // end. A socket has a machined rim and a recessed six-sided dark centre.
    auto Lathe=[&](FGateSurface56& Part,double AtX,double AtZ,int32 Sides,
                   std::initializer_list<FGatePair56> Profile)
    {
        const double Pitch=(&Part==&Rubber)?4.7:Swatch;
        FGatePair56 A=*Profile.begin();
        double Travel=0.;
        for(auto It=Profile.begin()+1;It!=Profile.end();++It)
        {
            const FGatePair56 B=*It;
            const double DY=B.A-A.A, DR=B.B-A.B;
            const double D=FMath::Sqrt(DY*DY+DR*DR);
            const int32 Start=Part.Points.Num();
            for(int32 J=0;J<2;++J)
            {
                const FGatePair56 K=J?B:A;
                for(int32 N=0;N<=Sides;++N)
                {
                    const double Phi=2.*UE_DOUBLE_PI*double(N%Sides)/Sides;
                    const FVector Radial=X*FMath::Cos(Phi)-Z*FMath::Sin(Phi);
                    const FVector Point=FVector(AtX,K.A,AtZ)+Radial*K.B;
                    const FVector Normal=(Radial*DY-Y*DR)/D;
                    if(DY==0.)
                        Part.Add(Point,Normal,X,Point.X/Pitch,-Normal.Y*Point.Z/Pitch);
                    else
                        Part.Add(Point,Normal,FVector::CrossProduct(Y,Radial),
                            2.*UE_DOUBLE_PI*.5*(A.B+B.B)*double(N)/(Sides*Pitch),
                            (Travel+double(J)*D)/Pitch);
                }
            }
            Part.Join(Start,Start+Sides+1,Sides);
            Travel+=D;
            A=B;
        }
    };

    for(double WallX:{-12.40,12.40})
    {
        const FVector Foot(WallX,0.,-7.20);
        // Rear seal is flush to Y=11.65 cm in the world. A low-voltage lead
        // enters through the right hollow arm, behind the compressed gland.
        Extrude(Rubber,Foot,true,22.51,22.65,
            {{-2.,-.86},{-1.76,-1.10},{1.76,-1.10},{2.,-.86},{2.,.86},
             {1.76,1.10},{-1.76,1.10},{-2.,.86}},false,true);
        Extrude(Metal,Foot,true,22.05,22.55,
            {{-1.96,-.82},{-1.72,-1.06},{1.72,-1.06},{1.96,-.82},{1.96,.82},
             {1.72,1.06},{-1.72,1.06},{-1.96,.82}},true);
        for(double Offset:{-1.32,1.32})
        {
            Lathe(Trim,WallX,Foot.Z+Offset,20,
                {{21.992,.094},{21.965,.122},{21.965,.202},{22.015,.26},{22.08,.26}});
            Lathe(Rubber,WallX,Foot.Z+Offset,6,{{21.985,0.},{21.985,.128}});
        }

        // A gasket and a contrasting bayonet shoulder at each end keep the
        // two removable bushings distinct from the bent copper conduit.
        Lathe(Metal,WallX,1.50,28,{{1.76,.79},{2.09,.79},{2.21,.66},{2.38,.66}});
        Lathe(Trim,WallX,1.50,28,{{2.48,.66},{2.66,.66},{2.76,.53},{2.76,.432}});
        Lathe(Trim,WallX,Foot.Z,28,{{20.98,.434},{20.98,.53},{21.08,.66},{21.22,.66}});
        Lathe(Metal,WallX,Foot.Z,28,{{21.34,.66},{21.58,.66},{21.84,.85},{22.10,.85}});
        // Short machined lands close the axial gap on each side of the O-rings.
        Lathe(Rubber,WallX,1.50,28,{{2.38,.66},{2.38,.62},{2.48,.62},{2.48,.66}});
        Lathe(Rubber,WallX,Foot.Z,28,{{21.22,.66},{21.22,.62},{21.34,.62},{21.34,.66}});

        // Rotation-minimising frame of a 9 mm circular arm. A cubic centreline
        // enters both housings horizontally. Separate sweep hulls preserve the
        // open space between arms and below the fitting during interaction.
        constexpr int32 Steps=24, Around=20;
        double Arc=0.;
        FVector Prev=FVector::ZeroVector;
        TArray<FVector> PipeCollision;
        for(int32 I=0;I<=Steps;++I)
        {
            const double T=double(I)/Steps;
            const FVector Centre(WallX,2.55+18.67*T,1.50-8.70*T*T*(3.-2.*T));
            const FVector Along=FVector(0.,18.67,-52.20*T*(1.-T)).GetSafeNormal();
            const FVector Down=FVector::CrossProduct(Along,X);
            if(I)Arc+=(Centre-Prev).Size();
            Prev=Centre;
            const int32 Start=Metal.Points.Num();
            for(int32 J=0;J<=Around;++J)
            {
                const double Phi=2.*UE_DOUBLE_PI*double(J%Around)/Around;
                const FVector Normal=X*FMath::Cos(Phi)+Down*FMath::Sin(Phi);
                const FVector Point=Centre+Normal*.45;
                Metal.Add(Point,Normal,FVector::CrossProduct(Along,Normal),
                          .90*UE_DOUBLE_PI*double(J)/(Around*Swatch),Arc/Swatch);
            }
            if(I)Metal.Join(Start-Around-1,Start,Around);
            // Ten radial samples enclose a 4.5 mm radius with <0.25 mm
            // radial clearance. Include every bend sample in its own span.
            auto CollisionRing=[&](const FVector& At,const FVector& Plane,double Radius)
            {
                for(int32 K=0;K<10;++K)
                {
                    const double Phi=2.*UE_DOUBLE_PI*double(K)/10.;
                    PipeCollision.Add(At+(X*FMath::Cos(Phi)+Plane*FMath::Sin(Phi))*Radius);
                }
            };
            if(!I)CollisionRing(FVector(WallX,1.84,1.50),-Z,.825);
            CollisionRing(Centre,Down,.474);
            if(I==Steps)CollisionRing(FVector(WallX,22.05,Foot.Z),-Z,.89);
            if(I && I%6==0)
            {
                Hulls.Add(MoveTemp(PipeCollision));
                PipeCollision.Reset();
                if(I!=Steps)CollisionRing(Centre,Down,.474);
            }
        }
    }

    FGateSurface56* Sections[]={&Metal,&Trim,&Rubber,&Opal};
    UMaterialInterface* Materials[]={Copper,Edging,Gasket,Diffuser};
    const TArray<FLinearColor> NoVertexColour;
    for(int32 I=0;I<4;++I)
    {
        const auto& S=*Sections[I];
        if(!S.Indices.Num() || S.Indices.Num()%3 || S.Points.Num()!=S.Normals.Num() ||
           S.Points.Num()!=S.Tex.Num() || S.Points.Num()!=S.Tangents.Num())return false;
        Mesh->SetMaterial(I,Materials[I]);
        Mesh->CreateMeshSection_LinearColor(I,S.Points,S.Indices,S.Normals,S.Tex,NoVertexColour,S.Tangents,false,false);
    }
    NumHulls=Hulls.Num();
    if(NumHulls!=13 || Mesh->GetNumSections()!=4)return false;
    Mesh->SetCollisionConvexMeshes(Hulls);
    return true;
}
