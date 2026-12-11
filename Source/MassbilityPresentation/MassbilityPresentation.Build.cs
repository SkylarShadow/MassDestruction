using UnrealBuildTool;

public class MassbilityPresentation : ModuleRules
{
    public MassbilityPresentation(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Massbility", "MassEntity" });
        PrivateDependencyModuleNames.AddRange(new[] { "MassCore", "MassCommon", "Niagara", "AnimGraphRuntime" });
    }
}
