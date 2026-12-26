using UnrealBuildTool;

public class OpenGoffstownServerTarget : TargetRules
{
    public OpenGoffstownServerTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Server;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("OpenGoffstown");
    }
}
