using UnrealBuildTool;

public class MassbilityEditor : ModuleRules
{
    public MassbilityEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "Massbility", "GameplayTags", "AssetRegistry",
            "UnrealEd", "PropertyEditor", "Slate", "SlateCore", "DeveloperSettings", "Projects"
        });
    }
}
