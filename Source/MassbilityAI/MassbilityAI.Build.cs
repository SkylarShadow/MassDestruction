using UnrealBuildTool;
public class MassbilityAI : ModuleRules
{
    public MassbilityAI(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "GameplayTags", "Massbility", "MassEntity", "MassCore", "StateTreeModule", "MassAIBehavior" });
        PublicDependencyModuleNames.AddRange(new[] { "NavigationSystem", "DeveloperSettings" });
        PrivateDependencyModuleNames.AddRange(new[] { "MassMovement", "MassCommon", "MassSignals" });
        if (Target.bBuildEditor)
            PrivateDependencyModuleNames.AddRange(new[] { "StateTreeEditorModule", "PropertyBindingUtils" });
    }
}
