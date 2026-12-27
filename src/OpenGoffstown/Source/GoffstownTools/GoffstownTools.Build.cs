using UnrealBuildTool;

public class GoffstownTools : ModuleRules
{
    public GoffstownTools(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory,"..","OpenGoffstown"));
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "Landscape", "Foliage", "ImageWrapper",
            "ProceduralMeshComponent", "MaterialEditor", "AssetTools", "OpenGoffstown"
        });
    }
}
