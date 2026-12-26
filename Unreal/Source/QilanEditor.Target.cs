using UnrealBuildTool;

public class QilanEditorTarget : TargetRules
{
    public QilanEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("Qilan");
        ExtraModuleNames.Add("QilanEditor");
    }
}
