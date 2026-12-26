using UnrealBuildTool;

public class OpenGoffstown : ModuleRules
{
    public OpenGoffstown(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        string Version = System.IO.File.ReadAllText(System.IO.Path.Combine(ModuleDirectory,"..","..","..","..","VERSION")).Trim();
        PublicDefinitions.Add("GOFF_VERSION=\"" + Version + "\"");
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "EnhancedInput", "InputCore", "ProceduralMeshComponent", "ChaosVehicles", "PhysicsCore", "Landscape", "Slate", "SlateCore", "Sockets" });
    }
}
