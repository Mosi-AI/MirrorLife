using UnrealBuildTool;

public class Qilan : ModuleRules
{
    public Qilan(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new [] { "Core", "CoreUObject", "Engine", "Json" });
        PrivateDependencyModuleNames.AddRange(new [] { "InputCore", "ImageWrapper", "PhysicsCore", "Chaos", "RHI", "RenderCore", "HairStrandsCore", "ProceduralMeshComponent", "Slate", "SlateCore" });
    }
}
