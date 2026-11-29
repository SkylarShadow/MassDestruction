#include "MassRuntimeTagCatalogGenerator.h"

#include "Ability/MassAbilityDefinition.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Core/MassRuntimeSettings.h"
#include "Effect/MassEffectDefinition.h"
#include "Entity/MassUnitDefinition.h"
#include "Behavior/MassUnitBehaviorTrait.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Tags/MassRuntimeTagCatalog.h"
#include "UObject/CoreRedirects.h"
#include "UObject/ICookInfo.h"

namespace
{
    void Add(FMassRuntimeTagScan& Scan, FGameplayTag Tag, const FString& Source)
    {
        if (!Tag.IsValid())
        {
            Scan.Errors.Add(Source + TEXT(": invalid Gameplay Tag."));
            return;
        }
        Scan.Usages.Add({Tag, Source});
    }

    template <typename TTags>
    void Add(FMassRuntimeTagScan& Scan, const TTags& Tags, const FString& Source)
    {
        for (const FGameplayTag Tag : Tags)
        {
            Add(Scan, Tag, Source);
        }
    }

    void AppendMapping(FMassRuntimeTagScan& Scan, const UMassRuntimeSettings& Settings)
    {
        int32 Index = 0;
        for (const FMassStateTagBinding& Binding : Settings.StateTagBindings)
        {
            const uint32 Flag = static_cast<uint32>(Binding.StateFlag);
            if (Flag == 0 || (Flag & (Flag - 1)) != 0)
            {
                Scan.Errors.Add(FString::Printf(TEXT("Project Settings.StateTagBindings[%d].StateFlag: expected a single nonzero state flag."), Index));
            }
            Add(Scan, Binding.GrantedTags, FString::Printf(TEXT("Project Settings.StateTagBindings[%d].GrantedTags"), Index++));
        }
    }

    FString Describe(const FMassCompiledRuntimeTagCatalog& Catalog, const FMassRuntimeTagScan& Scan,
        const TMap<FGameplayTag, FGameplayTag>& Overrides)
    {
        FString Report = FString::Printf(TEXT("Scanned %d assets. Compiled bits: %d / %d\n\n"),
            Scan.AssetCount, Catalog.GetTagsByIndex().Num(), Massbility::MaxRuntimeTags);
        int32 Index = 0;
        for (FGameplayTag Tag : Catalog.GetTagsByIndex())
        {
            Report += FString::Printf(TEXT("Bit %d: %s\n"), Index++, *Tag.ToString());
            TSet<FString> Sources;
            for (const FMassRuntimeTagUsage& Usage : Scan.Usages)
            {
                const FGameplayTag* Parent = Overrides.Find(Usage.Tag);
                if ((Parent ? *Parent : Usage.Tag).MatchesTag(Tag))
                {
                    Sources.Add(Usage.Source + (Parent ? TEXT(" [explicit parent override]") : TEXT("")));
                }
            }
            TArray<FString> SortedSources = Sources.Array();
            SortedSources.Sort();
            for (const FString& Source : SortedSources)
            {
                Report += TEXT("  ") + Source + TEXT("\n");
            }
            if (Sources.IsEmpty())
            {
                Report += TEXT("  No scanned asset references this bit (may be used by native code).\n");
            }
        }
        return Report;
    }
}

bool FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(const FTopLevelAssetPath& AssetClassPath,
    const TSet<FTopLevelAssetPath>& SupportedClasses)
{
    if (AssetClassPath.IsNull()) { return false; }
    FCoreRedirectObjectName Current(AssetClassPath);
    TSet<FCoreRedirectObjectName> VisitedNames;
    TSet<const FCoreRedirect*> VisitedRules;
    while (!VisitedNames.Contains(Current))
    {
        VisitedNames.Add(Current);
        const FCoreRedirectObjectName Next = FCoreRedirects::GetRedirectedName(ECoreRedirectFlags::Type_Class, Current);
        if (Next == Current)
        {
            return !Current.PackageName.IsNone() && !Current.ObjectName.IsNone()
                && Current.OuterName.IsNone()
                && SupportedClasses.Contains(FTopLevelAssetPath(Current.PackageName, Current.ObjectName));
        }
        // Follow chains without an arbitrary depth limit. Reusing only previously seen rules
        // cannot make progress through a valid rename chain (including growing wildcard loops).
        TArray<const FCoreRedirect*> MatchingRules;
        FCoreRedirects::GetMatchingRedirects(ECoreRedirectFlags::Type_Class, Current, MatchingRules);
        bool bHasNewRule = false;
        for (const FCoreRedirect* Rule : MatchingRules)
        {
            bHasNewRule |= !VisitedRules.Contains(Rule);
            VisitedRules.Add(Rule);
        }
        if (!bHasNewRule) { return false; }
        Current = Next;
    }
    return false;
}

FMassRuntimeTagScan FMassRuntimeTagCatalogGenerator::Scan()
{
    FMassRuntimeTagScan Result;
    // Scanning is a validation operation, not an instruction to cook every inspected asset.
    FCookLoadScope LoadScope(ECookLoadType::EditorOnly);
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    TArray<FString> Roots{TEXT("/Game")};
    for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
    {
        if (Plugin->CanContainContent() && (Plugin->GetType() == EPluginType::Project
            || FPaths::IsUnderDirectory(Plugin->GetBaseDir(), FPaths::ProjectDir())))
        {
            Roots.AddUnique(Plugin->GetMountedAssetPath());
        }
    }
    Registry.ScanPathsSynchronous(Roots, true);
    FARFilter Filter;
    Filter.bRecursivePaths = true;
    for (const FString& Root : Roots) { Filter.PackagePaths.Add(FName(*Root)); }
    const TArray<FTopLevelAssetPath> BaseClasses = {UMassUnitDefinition::StaticClass()->GetClassPathName(),
        UMassAbilityDefinition::StaticClass()->GetClassPathName(), UMassEffectDefinition::StaticClass()->GetClassPathName()};
    TSet<FTopLevelAssetPath> SupportedClasses;
    Registry.GetDerivedClassNames(BaseClasses, TSet<FTopLevelAssetPath>(), SupportedClasses);
    for (const FTopLevelAssetPath& BaseClass : BaseClasses) { SupportedClasses.Add(BaseClass); }
    // Query metadata without a class filter: an unsaved asset can still advertise an old class name.
    // Resolve each distinct serialized class once, then load only matching assets. This is bounded
    // by the actual registry contents rather than recursively expanding reverse redirects.
    TArray<FAssetData> Assets;
    if (!Registry.GetAssets(Filter, Assets))
    {
        Result.Errors.Add(TEXT("Could not query project assets from Asset Registry."));
        return Result;
    }
    TMap<FTopLevelAssetPath, bool> ClassMatches;
    Assets.RemoveAll([&](const FAssetData& Data)
    {
        bool* bMatches = ClassMatches.Find(Data.AssetClassPath);
        if (!bMatches)
        {
            bMatches = &ClassMatches.Add(Data.AssetClassPath, IsSupportedAssetClass(Data.AssetClassPath, SupportedClasses));
        }
        return !*bMatches;
    });
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.GetSoftObjectPath().ToString() < B.GetSoftObjectPath().ToString(); });
    for (const FAssetData& Data : Assets)
    {
        UObject* Asset = Data.GetAsset();
        if (!Asset)
        {
            Result.Errors.Add(Data.GetSoftObjectPath().ToString() + TEXT(": could not load asset."));
            continue;
        }
        ++Result.AssetCount;
        const FString Path = Asset->GetPathName();
        if (const UMassUnitDefinition* Unit = Cast<UMassUnitDefinition>(Asset))
        {
            Add(Result, Unit->GetInitialRuntimeTags(), Path + TEXT(".InitialRuntimeTags"));
            if (const UMassUnitBehaviorTrait* Behavior = Unit->GetBehaviorTrait())
            {
                FGameplayTagContainer Tags;
                Behavior->GetRuntimeTagRequirements(Tags);
                Add(Result, Tags, Path + TEXT(".BehaviorTrait.RuntimeTags"));
            }
        }
        else if (const UMassAbilityDefinition* Ability = Cast<UMassAbilityDefinition>(Asset))
        {
            Add(Result, Ability->GetAbilityTag(), Path + TEXT(".AbilityTag"));
            Add(Result, Ability->GetAbilityTags(), Path + TEXT(".AbilityTags"));
            Add(Result, Ability->GetRequiredOwnerTags(), Path + TEXT(".RequiredOwnerTags"));
            Add(Result, Ability->GetBlockedOwnerTags(), Path + TEXT(".BlockedOwnerTags"));
            Add(Result, Ability->GetRequiredTargetTags(), Path + TEXT(".RequiredTargetTags"));
            Add(Result, Ability->GetBlockedTargetTags(), Path + TEXT(".BlockedTargetTags"));
        }
        else if (const UMassEffectDefinition* Effect = Cast<UMassEffectDefinition>(Asset))
        {
            Add(Result, Effect->GetGrantedTags(), Path + TEXT(".GrantedTags"));
            Add(Result, Effect->GetBlockedAbilityTags(), Path + TEXT(".BlockedAbilityTags"));
        }
        else
        {
            Result.Errors.Add(Path + TEXT(": loaded asset type does not match its supported registry class."));
        }
    }
    AppendMapping(Result, *GetDefault<UMassRuntimeSettings>());
    return Result;
}

bool FMassRuntimeTagCatalogGenerator::Generate(const UMassRuntimeSettings& Settings, const FMassRuntimeTagScan& Scan,
    TArray<FGameplayTag>& OutTags, FString& OutReport)
{
    OutTags.Reset();
    if (!Scan.Errors.IsEmpty()) { OutReport = FString::Join(Scan.Errors, TEXT("\n")); return false; }
    for (const FMassRuntimeTagUsage& Usage : Scan.Usages)
    {
        const FGameplayTag* Parent = Settings.RuntimeTagParentOverrides.Find(Usage.Tag);
        OutTags.AddUnique(Parent ? *Parent : Usage.Tag);
    }
    // Keep explicit override destinations even when a source asset has been removed.
    for (const auto& Rule : Settings.RuntimeTagParentOverrides) { OutTags.AddUnique(Rule.Value); }
    FMassCompiledRuntimeTagCatalog Catalog;
    if (!Catalog.Compile(OutTags, OutReport, Settings.RuntimeTagParentOverrides)) { return false; }
    OutTags = Catalog.GetTagsByIndex();
    OutReport = TEXT("Proposed replacement of Runtime Tags. Parent override rules are preserved.\n");
    for (FGameplayTag Tag : OutTags)
    {
        if (!Settings.RuntimeTags.Contains(Tag)) { OutReport += TEXT("+ ") + Tag.ToString() + TEXT("\n"); }
    }
    for (FGameplayTag Tag : Settings.RuntimeTags)
    {
        if (!OutTags.Contains(Tag)) { OutReport += TEXT("- ") + Tag.ToString() + TEXT("\n"); }
    }
    OutReport += TEXT("\nApplying replaces the entire list, including manual additions/deletions. Cancel preserves it.\n\n");
    OutReport += Describe(Catalog, Scan, Settings.RuntimeTagParentOverrides);
    return true;
}

bool FMassRuntimeTagCatalogGenerator::Validate(const UMassRuntimeSettings& Settings, const FMassRuntimeTagScan& Scan, FString& OutReport)
{
    TArray<FString> Errors = Scan.Errors;
    FMassCompiledRuntimeTagCatalog Catalog;
    FString Error;
    if (!Catalog.Compile(Settings.RuntimeTags, Error, Settings.RuntimeTagParentOverrides)) { Errors.Add(Error); }
    else
    {
        for (const FMassRuntimeTagUsage& Usage : Scan.Usages)
        {
            FMassTagMask Mask;
            if (!Catalog.BuildMask(TArray<FGameplayTag>{Usage.Tag}, Mask, Error))
            {
                Errors.Add(Usage.Source + TEXT(": ") + Error);
            }
        }
    }
    OutReport = Errors.IsEmpty() ? TEXT("Validation passed.\n\n") : TEXT("Validation failed:\n") + FString::Join(Errors, TEXT("\n")) + TEXT("\n\n");
    if (Catalog.IsCompiled()) { OutReport += Describe(Catalog, Scan, Settings.RuntimeTagParentOverrides); }
    return Errors.IsEmpty();
}
