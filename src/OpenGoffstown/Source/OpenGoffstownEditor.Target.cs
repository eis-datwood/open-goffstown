using UnrealBuildTool;

public class OpenGoffstownEditorTarget : TargetRules
{
    public OpenGoffstownEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("OpenGoffstown");
        ExtraModuleNames.Add("GoffstownTools");
    }
}
