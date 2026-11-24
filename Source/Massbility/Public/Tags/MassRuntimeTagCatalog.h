// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/MassTypes.h"
#include "GameplayTagContainer.h"

struct MASSBILITY_API FMassCompiledRuntimeTagCatalog
{
	/** Assigns bits only to explicitly supplied tags; ancestors are never added implicitly. */
	bool Compile(const TArray<FGameplayTag>& InRuntimeTags, FString& OutError,
		const TMap<FGameplayTag, FGameplayTag>& InParentOverrides = {});
	const TArray<FGameplayTag>& GetTagsByIndex() const { return TagsByIndex; }
    //将设计期 Tag 转换为 FMassTagMask
	bool BuildMask(const FGameplayTagContainer& Tags, FMassTagMask& OutMask, FString& OutError) const;
	bool BuildMask(const TArray<FGameplayTag>& Tags, FMassTagMask& OutMask, FString& OutError) const;
	/** Projects only tags represented by this catalog; unknown tags are intentionally ignored. */
	void BuildMaskFiltered(const FGameplayTagContainer& Tags, FMassTagMask& OutMask) const;
	bool IsCompiled() const { return bCompiled; }

private:
	bool BuildMaskInternal(TConstArrayView<FGameplayTag> Tags, FMassTagMask& OutMask, FString& OutError) const;
	TArray<FGameplayTag> TagsByIndex;
	TMap<FGameplayTag, uint16> TagToIndex;
	TMap<FGameplayTag, FGameplayTag> ParentOverrides;
	bool bCompiled = false;
};
