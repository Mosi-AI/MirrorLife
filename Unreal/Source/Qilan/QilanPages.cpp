#include "QilanReader.h"
#include "QilanHandling.h"
#include "QilanFolio.h"
#include "QilanPawn.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace QPress
{
    FVector Vector(QQuire::Mark V){return {V.X,V.Y,V.Z};}
    FString Label(int32 Volume,int32 Stock)
    {
        if(Stock<=QQuire::Photo06)
        {
            const FString Family=Volume?TEXT("QuireWalk"):TEXT("QuirePond");
            return Family+(Stock?FString::Printf(TEXT("%02d"),Stock):FString(TEXT("Ink")));
        }
        static const TCHAR* Wrap[2][8]={
            {TEXT("Binder2"),TEXT("Mountains"),TEXT("Mountains"),TEXT("Pages"),TEXT("Vellum"),TEXT("Bookmark"),TEXT("ShellPaper"),nullptr},
            {TEXT("Binding14"),TEXT("Quarto"),TEXT("Imprints"),TEXT("Pages"),TEXT("Vellum"),TEXT("Vellum"),TEXT("Vellum"),nullptr}
        };
        return Wrap[Volume][Stock-QQuire::Board];
    }
    struct FSection
    {
        TArray<FVector> P,N;
        TArray<FVector2D> UV;
        TArray<FLinearColor> Tint;
        TArray<FProcMeshTangent> T;
        TArray<int32> Tri;
        void Point(const QQuire::Vertex& V)
        {
            const FVector Normal=Vector(V.N);
            const FVector Tangent=FVector::VectorPlaneProject(
                FMath::Abs(Normal.X)<.91?FVector::ForwardVector:FVector::RightVector,Normal).GetSafeNormal();
            P.Add(Vector(V.P));N.Add(Normal);
            T.Emplace(Tangent,false);
            // Alpha=1 bypasses the static lightmap, blue is local contact at the fold.
            Tint.Emplace(1.f,1.f,static_cast<float>(V.Shade),1.f);
            UV.Emplace(V.S,V.T);
        }
        void Submit(UProceduralMeshComponent* Mesh,int32 Slot)
        {
            auto* Old=Slot<Mesh->GetNumSections()?Mesh->GetProcMeshSection(Slot):nullptr;
            if(P.IsEmpty())
            {
                if(Old && !Old->ProcVertexBuffer.IsEmpty())Mesh->ClearMeshSection(Slot);
                return;
            }
            if(Old && Old->ProcVertexBuffer.Num()==P.Num() && Old->ProcIndexBuffer.Num()==Tri.Num() &&
                FMemory::Memcmp(Old->ProcIndexBuffer.GetData(),Tri.GetData(),Tri.Num()*sizeof(int32))==0)
            {
                Mesh->UpdateMeshSection_LinearColor(Slot,P,N,UV,Tint,T,false);
            }
            else Mesh->CreateMeshSection_LinearColor(Slot,P,Tri,N,UV,Tint,T,false,false);
        }
    };
    struct FPrinter
    {
        FSection Sections[QQuire::StockCount];
        void Quad(int Stock,const QQuire::Vertex& A,const QQuire::Vertex& B,const QQuire::Vertex& C,const QQuire::Vertex& D)
        {
            auto& Section=Sections[Stock];
            const int32 Base=Section.P.Num();
            Section.Point(A);Section.Point(B);Section.Point(C);Section.Point(D);
            // Unreal winding is reversed relative to the authored section.
            const bool Reverse=QQuire::Dot(QQuire::Cross(B.P-A.P,C.P-A.P),A.N+B.N+C.N)>0.;
            const int32 NearIndex=Base+(Reverse?3:1),FarIndex=Base+(Reverse?1:3);
            Section.Tri.Add(Base);Section.Tri.Add(NearIndex);Section.Tri.Add(Base+2);
            Section.Tri.Add(Base);Section.Tri.Add(Base+2);Section.Tri.Add(FarIndex);
        }
    };
}

bool FQilanReader::Prepare()
{
    const int32 Id=Volume();
    auto* Parent=Body();
    if(Id<0 || !Parent || !Parent->GetOwner())return false;
    if(Paper[Id].IsValid())return true;
    auto* Mesh=NewObject<UProceduralMeshComponent>(Parent->GetOwner());
    if(!Mesh)return false;
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCastShadow(true);
    Mesh->SetVisibility(false,false);
    for(int32 I=0;I<QQuire::StockCount;++I)
    {
        const FString Tag=QPress::Label(Id,I);
        const FString Path=FString::Printf(TEXT("/Game/Qilan/Materials/MI_%s.MI_%s"),*Tag,*Tag);
        auto* Mat=LoadObject<UMaterialInterface>(nullptr,*Path);
        if(!Mat)
        {
            UE_LOG(LogTemp,Warning,TEXT("QILAN_BOOK missing %s"),*Path);
            Mesh->DestroyComponent();
            return false;
        }
        Mesh->SetMaterial(I,Mat);
    }
    Mesh->SetupAttachment(Parent);
    Mesh->RegisterComponent();
    Paper[Id]=Mesh;
    return true;
}
void FQilanReader::Show()
{
    if(Visible==Book.Volume || Book.Volume<0 || !Paper[Book.Volume].IsValid())return;
    Hide();
    for(const auto& Item:Hands.Items[Hands.Holding].Coatings)
    {
        auto* Part=Item.Get();
        if(!Part || !Part->IsVisible() || Part==Paper[Book.Volume].Get())continue;
        Covered.Add(Part);
        Part->SetVisibility(false,false);
    }
    Visible=Book.Volume;
    Serial=-1;
    Paper[Visible]->SetVisibility(true,false);
}
void FQilanReader::Hide()
{
    if(Visible>=0 && Paper[Visible].IsValid())Paper[Visible]->SetVisibility(false,false);
    for(const auto& Part:Covered)if(Part.IsValid())Part->SetVisibility(true,false);
    Covered.Reset();
    Visible=Serial=-1;
}
void FQilanReader::Draw()
{
    if(Visible<0 || Visible!=Book.Volume || !Paper[Visible].IsValid())return;
    if(Serial==Book.Sequence && Book.State==QQuire::Reading)return;
    QPress::FPrinter Printer;
    QQuire::Folio<QPress::FPrinter>(Printer,Book).Emit();
    for(int32 I=0;I<QQuire::StockCount;++I)Printer.Sections[I].Submit(Paper[Visible].Get(),I);
    Serial=Book.Sequence;
}
