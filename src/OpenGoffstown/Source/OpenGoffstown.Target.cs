using UnrealBuildTool;

public class OpenGoffstownTarget : TargetRules
{
    public OpenGoffstownTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("OpenGoffstown");
    }
}
