// Pick the actual cooked maps through their existing material instances.
// Keep this a bounded hint during camera travel. There is no blocking disk
// wait, global pool change, hidden streaming view or change of texture bias.
#pragma once
#include "Engine/Texture2D.h"

namespace ML56Print
{
    template<typename T>
    static void Page(const FString& View,const T& Skins,bool Issue,bool Inspect,int32 Take)
    {
        const bool Drawing=View==TEXT("Scale") || View==TEXT("Trestle") || View==TEXT("Spread") ||
            View==TEXT("StudioSeat") || View==TEXT("Desk") || View==TEXT("Drafting");
        const bool Tools=View==TEXT("Pavilion") || View==TEXT("Driver");
        const bool OpenBook=View==TEXT("Signature");
        const bool Jacket=View==TEXT("Folium");
        if(!(Drawing||Tools||OpenBook||Jacket))return;
        if(Issue && FParse::Param(FCommandLine::Get(),TEXT("QStockMips56")))return;
        TArray<UTexture2D*,TInlineAllocator<4>> Maps;
        for(const auto& Skin:Skins)
        {
            if(!(Drawing && (Skin.Name==TEXT("PlancheEtch") || Skin.Name==TEXT("PlancheInk"))) &&
               !(Tools && Skin.Name==TEXT("ScalePrint")) &&
               !(OpenBook && (Skin.Name==TEXT("Quire0") || Skin.Name==TEXT("Quire1"))) &&
               !(Jacket && Skin.Name==TEXT("GiltFoil")))continue;
            auto* Material=Skin.Item.Get();
            if(!Material)continue;
            auto* Sheet=Cast<UTexture2D>(Material->K2_GetTextureParameterValue(TEXT("Albedo")));
            if(!Sheet || Maps.Contains(Sheet))continue;
            Maps.Add(Sheet);
            const bool Request=Issue && !Sheet->ShouldMipLevelsBeForcedResident();
            if(Request)Sheet->SetForceMipLevelsToBeResident(3.5f);
#if !UE_BUILD_SHIPPING
            if(Inspect)
            {
                UE_LOG(LogTemp,Display,TEXT("ML56_ATLAS stage=%s view=%s shot=%d map=%s mips=%d total=%d ready=%d request=%d"),
                    Issue?TEXT("enter"):TEXT("shutter"),*View,Take,*Sheet->GetName(),
                    Sheet->GetNumResidentMips(),Sheet->GetNumMips(),int32(Sheet->IsFullyStreamedIn()),int32(Request));
            }
#endif
        }
    }
}
