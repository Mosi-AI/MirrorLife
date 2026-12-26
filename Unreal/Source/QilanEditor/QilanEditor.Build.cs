using UnrealBuildTool;

public class QilanEditor : ModuleRules
{
    public QilanEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new [] { "Core", "CoreUObject", "Engine", "Json" });
        PrivateDependencyModuleNames.AddRange(new [] { "Qilan", "UnrealEd", "AssetRegistry", "StaticMeshDescription", "MeshDescription", "MeshUtilitiesCommon" });
    }
}
