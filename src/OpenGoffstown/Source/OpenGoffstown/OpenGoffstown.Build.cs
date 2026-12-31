using UnrealBuildTool;

public class OpenGoffstown : ModuleRules
{
    public OpenGoffstown(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        string VersionFile = System.IO.Path.Combine(ModuleDirectory,"..","..","..","..","VERSION");
        ExternalDependencies.Add(VersionFile);
        string Version = System.IO.File.ReadAllText(VersionFile).Trim();
        PublicDefinitions.Add("GOFF_VERSION=\"" + Version + "\"");
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "ApplicationCore", "Engine", "EnhancedInput", "InputCore", "ProceduralMeshComponent", "ChaosVehicles", "PhysicsCore", "Landscape", "Slate", "SlateCore", "Sockets" });
    }
}
