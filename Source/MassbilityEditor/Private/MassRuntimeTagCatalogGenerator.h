#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class UMassRuntimeSettings;

struct FMassRuntimeTagUsage
{
    FGameplayTag Tag;
    FString Source;
};

struct FMassRuntimeTagScan
{
    TArray<FMassRuntimeTagUsage> Usages;
    TArray<FString> Errors;
    int32 AssetCount = 0;
};

/** Editor-only collector. Never modifies configuration during validation. */
class FMassRuntimeTagCatalogGenerator
{
public:
    /** Resolve serialized class names before comparing with the supported classes/derived classes. */
    static bool IsSupportedAssetClass(const FTopLevelAssetPath& AssetClassPath,
        const TSet<FTopLevelAssetPath>& SupportedClasses);
    static FMassRuntimeTagScan Scan();
    static bool Generate(const UMassRuntimeSettings& Settings, const FMassRuntimeTagScan& Scan,
        TArray<FGameplayTag>& OutTags, FString& OutReport);
    static bool Validate(const UMassRuntimeSettings& Settings, const FMassRuntimeTagScan& Scan, FString& OutReport);
};
