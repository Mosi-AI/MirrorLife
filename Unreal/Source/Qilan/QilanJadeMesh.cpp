#include "QilanJade.h"
#include "QilanPawn.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace QJadeMesh
{
struct FQuads
{
    TArray<FVector> P,N;
    TArray<int32> I;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> T;
    TArray<FLinearColor> C;
    explicit FQuads(int32 Count)
    {
        P.Reserve(4*Count);N.Reserve(4*Count);I.Reserve(6*Count);
        UV.Reserve(4*Count);T.Reserve(4*Count);C.Reserve(4*Count);
    }
    void Quad(FVector A,FVector X,FVector Y,FLinearColor Tint,FVector2D Start=FVector2D(0.,0.),
              FVector2D End=FVector2D(1.,1.))
    {
        const int32 B=P.Num();
        P.Add(A-X-Y);P.Add(A+X-Y);P.Add(A+X+Y);P.Add(A-X+Y);
        UV.Add(Start);UV.Add({End.X,Start.Y});UV.Add(End);UV.Add({Start.X,End.Y});
        const FVector Normal=FVector::CrossProduct(X,Y).GetSafeNormal();
        const FProcMeshTangent Tangent(X.GetSafeNormal(),false);
        for(int32 J=0;J<4;++J){N.Add(Normal);T.Add(Tangent);C.Add(Tint);}
        I.Add(B);I.Add(B+2);I.Add(B+1);
        I.Add(B+2);I.Add(B);I.Add(B+3);
    }
    void Mark(const FQuat& Q,FVector A,double W,double D,FLinearColor Tint)
    {
        Quad(Q.RotateVector(A),Q.RotateVector({W*.5,0.,0.}),Q.RotateVector({0.,D*.5,0.}),Tint);
    }
    void Digit(const FQuat& Q,FVector A,int V,double Scale,FLinearColor Tint)
    {
        // Constant topology: unlit apertures retain the same dark resin.
        constexpr int Mask[10]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
        constexpr int SX[7]={0,1,1,0,-1,-1,0},SY[7]={-2,-1,1,2,1,-1,0};
        for(int J=0;J<7;++J)
        {
            const bool Horizontal=SX[J]==0;
            const bool Visible=V>=0 && (Mask[V%10]&(1<<J))!=0;
            Mark(Q,A+FVector(SX[J]*.56*Scale,SY[J]*.56*Scale,0.),
                 Scale*(Horizontal?.985:.14),Scale*(Horizontal?.14:.985),
                 Visible?Tint:FLinearColor(.002f,.004f,.003f));
        }
    }
    void Display(UProceduralMeshComponent& Target)
    {
        const auto* Current=Target.GetProcMeshSection(0);
        if(Current&&Current->ProcVertexBuffer.Num()==P.Num())
            Target.UpdateMeshSection_LinearColor(0,P,N,UV,C,T,false);
        else Target.CreateMeshSection_LinearColor(0,P,I,N,UV,C,T,false,false);
    }
};
}
bool FQilanJade::Build()
{
    auto Surface=[&](const TCHAR* Path,bool Ink)->UProceduralMeshComponent*
    {
        UMaterialInterface* M=LoadObject<UMaterialInterface>(nullptr,Path);
        if(!M)return nullptr;
        auto* Piece=NewObject<UProceduralMeshComponent>(Owner.Site);
        Owner.Site->AddInstanceComponent(Piece);
        Piece->SetMobility(EComponentMobility::Movable);
        Piece->SetupAttachment(Owner.Site->GetRootComponent());
        Piece->SetRelativeLocation(Centre);
        Piece->SetCanEverAffectNavigation(false);
        Piece->SetGenerateOverlapEvents(false);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCastShadow(Ink);Piece->SetMaterial(0,M);
        if(!Ink)
        {
            Piece->SetAffectDistanceFieldLighting(false);
            Piece->SetAffectDynamicIndirectLighting(false);
        }
        Piece->RegisterComponent();
        return Piece;
    };
    // ClubTiles carries the existing 2048 px pigment, cut normal and polish
    // atlas. JadePips is a separate, low-energy driver for the LED windows.
    Glyphs=Surface(TEXT("/Game/Qilan/Materials/MI_ClubTiles.MI_ClubTiles"),true);
    Diodes=Surface(TEXT("/Game/Qilan/Materials/MI_JadePips.MI_JadePips"),false);
    if(HasGarden)
    {
        PetalInk=Surface(TEXT("/Game/Qilan/Materials/MI_ClubGarden.MI_ClubGarden"),true);
        // With an older material package leave the two original game modes
        // reachable and do not offer a deck whose faces could not be drawn.
        if(!PetalInk.IsValid())
        {
            UE_LOG(LogTemp,Warning,TEXT("QILAN_JADE garden atlas unavailable, using 136 tiles"));
            HasGarden=false;
        }
    }
    return Glyphs.IsValid()&&Diodes.IsValid();
}
void FQilanJade::DrawInk()
{
    const int32 VisibleCount=Latched?Table.DeckCount():QJade::Fixed;
    QJadeMesh::FQuads Sheet(VisibleCount);
    QJadeMesh::FQuads Petals(Table.Wide()?8:0);
    for(int32 Id=0;Id<VisibleCount;++Id)
    {
        const FTransform& Q=Tiles[Id].Last;
        const FVector A=Q.GetLocation()-Centre+Q.GetUnitAxis(EAxis::Z)*1.08;
        // The original atlas keeps its ivory spacer at index 34.
        // Never put two surfaces at the same height on a revealed flower.
        const int32 Face=Tiles[Id].Glyph;
        if(Face>=QJade::Faces&&Face<QJade::Subjects)
        {
            const int32 Set=Face-QJade::Faces;
            const double L=(Set%4)*512.,D=(Set/4)*1024.;
            Petals.Quad(A,Q.GetUnitAxis(EAxis::X)*1.304,Q.GetUnitAxis(EAxis::Y)*1.904,FLinearColor::White,
                FVector2D((L+24.)/2048.,(D+173.)/2048.),FVector2D((L+488.)/2048.,(D+851.)/2048.));
            continue;
        }
        const int32 Glyph=Face<0||Face>=QJade::Faces?34:Face;
        const double U=(Glyph%8)*256.,V=(Glyph/8)*384.;
        Sheet.Quad(A,Q.GetUnitAxis(EAxis::X)*1.304,Q.GetUnitAxis(EAxis::Y)*1.904,FLinearColor::White,
                   FVector2D((U+8.)/2048.,(V+22.)/2048.),FVector2D((U+248.)/2048.,(V+362.)/2048.));
    }
    Sheet.Display(*Glyphs.Get());
    if(auto* Ink=PetalInk.Get())
    {
        const bool Show=!Petals.P.IsEmpty();
        if(Show)Petals.Display(*Ink);
        if(Ink->IsVisible()!=Show)Ink->SetVisibility(Show);
    }
}
void FQilanJade::Readout()
{
    auto* LED=Diodes.Get();
    LED->SetVisibility(Table.Line);
    if(!Table.Line)return;
    QJadeMesh::FQuads Light(300);
    const FLinearColor Warm(.542f,.269f,.067f),Green(.091f,.412f,.279f),Clear(.465f,.422f,.291f),
        Red(.617f,.105f,.029f),Dim(.003f,.008f,.006f);
    const int32 Left=Table.Remaining();
    const bool Moving=!Table.Stable()||Table.Indicators.Busy(),Blocked=Table.Block>0;
    const FLinearColor Cue=Blocked?Red:Moving?Warm:Green;
    const int32 Choice=Table.Highlight();
    const FLinearColor KeyTone=Choice==4?Warm:Choice==3?Clear:Green;
    for(int32 J=0;J<4;++J)
    {
        const FQuat Q(FVector::UpVector,J*QJade::PiValue*.5);
        Light.Mark(Q,{-33.,56.297,3.267},.317,.317,Table.On?Green:FLinearColor(.132f,.03f,.008f));
        if(!Table.On)continue;
        const bool Dial=!Blocked&&Choice>=0&&J==Table.Player;
        Light.Mark(Q,{-29.6,56.297,3.267},.317,.317,Dial?Warm:Blocked?Red:Moving?Warm:Table.Terminal()?Green:Dim);
        const bool Setting=HasGarden&&Table.Stage==QJade::Phase::Display&&Table.NextGarden;
        Light.Mark(Q,{-26.2,56.297,3.267},.317,.317,Setting?Warm:Dial?KeyTone:J==Table.Turn?Cue:Dim);
        if(Table.Wide())
        {
            const int32 Mask=Table.Bouquet(J);
            for(int32 I=0;I<8;++I)
                Light.Mark(Q,{16.41+I*.421,59.31,3.224},.224,.154,(Mask&(1<<I))?(I<4?Warm:Green):Dim);
        }
        if(Table.Japanese())
        {
            // Reuse each rail's inset display as the public deposit light.
            Light.Mark(Q,{17.89,59.31,3.224},3.196,.296,Table.Reg.Declared[J]?Clear:Dim);
            Light.Mark(Q,{17.89,59.31,3.24},.285,.213,Table.Reg.Declared[J]?Red:Dim);
        }
        else if(Table.ShuGame())
        {
            for(int32 K=0;K<3;++K)
                Light.Mark(Q,{16.86+K*1.037,59.31,3.224},.804,.247,
                    Table.Reg.Won&(1<<J)?Green:K==Table.Reg.Missing[J]?Warm:Dim);
        }
        int32 Cards=0;
        for(const auto& A:Table.Board)if(A.Seat==J&&A.Kind==0)++Cards;
        const int32 Wall=Left>99?-1:Left;
        const FLinearColor Active=J==Table.Turn?Cue:Clear;
        for(int32 K=0;K<2;++K)
        {
            Light.Digit(Q,{17.91+(K-.5)*1.791,57.70,3.224},K?Cards:Cards/10,.956,Active);
            Light.Digit(Q,{22.38+(K-.5)*1.791,57.70,3.224},Wall<0?-1:K?Wall:Wall/10,.956,Clear);
        }
    }
    if(Table.On)
    {
        const bool Point=!Blocked&&(Table.Stage==QJade::Phase::Await||Table.Stage==QJade::Phase::Cut||
            Table.Stage==QJade::Phase::Admire||Table.Stage==QJade::Phase::Refill);
        if(HasGarden)
        {
            // Same sealed glass for both stack spacings. Replace a tick by the
            // cursor, never light two overlapping quads at the same depth.
            const int32 Active=Point?Table.NextSlot():-1;
            const int32 Bank=Active>=0?Table.TopSide():-1;
            for(int32 Rim=0;Rim<4;++Rim)
            {
                const FQuat Basis(FVector::UpVector,Rim*QJade::PiValue*.5);
                for(int32 Column=0;Column<Table.Columns(Rim);++Column)
                {
                    const bool bLitStack=Rim==Bank&&Column==Active/2;
                    Light.Mark(Basis,{QJade::WallX(Column,Table.Columns(Rim)),35.618,.012},
                               bLitStack?1.902:1.21,bLitStack?.049:.028,bLitStack?Warm:FLinearColor(.014f,.032f,.027f));
                }
            }
        }
        else if(Point)
        {
            const int Slot=Table.NextSlot();
            if(Slot>=0)Light.Mark(FQuat(FVector::UpVector,Table.TopSide()*QJade::PiValue*.5),
                {QJade::WallX(Slot/2,Table.Columns(Table.TopSide())),35.618,.012},1.902,.049,Warm);
        }
        Light.Digit(FQuat::Identity,{-1.74,3.7,.559},Left>=100?1:-1,.936,Clear);
        Light.Digit(FQuat::Identity,{0.,3.7,.559},Left/10,.936,Clear);
        Light.Digit(FQuat::Identity,{1.74,3.7,.559},Left,.936,Clear);
        for(int32 J=0;J<48;++J)
        {
            const FQuat Q(FVector::UpVector,J*QJade::PiValue/24.);
            const int32 Step=(J+48-(int32(Pulse*18.)%48))%48;
            const bool Side=((J+6)/12)%4==(Table.Stage==QJade::Phase::Cut?Table.BreakSide:Table.Turn);
            const float Gain=(Table.Motor()||Table.Cup.Shaking)&&!Blocked?(Step<10?.93f-.083f*Step:.057f):(Side?.72f:.074f);
            Light.Mark(Q,{0.,6.50,.678},J%12==0?.61:.448,J%12==0?.151:.096,Cue*Gain);
        }
    }
    Light.Display(*LED);
}
