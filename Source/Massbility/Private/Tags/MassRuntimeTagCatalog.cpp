// Copyright MassDestruction. All Rights Reserved.

#include "Tags/MassRuntimeTagCatalog.h"

#include "GameplayTagsManager.h"

namespace
{
	void AddTagAndParents(const FGameplayTag Tag, TArray<FGameplayTag>& InOutTags)
	{
		if (!Tag.IsValid())
		{
			return;
		}

		FString TagName = Tag.ToString();
		while (!TagName.IsEmpty())
		{
			const FGameplayTag CurrentTag = UGameplayTagsManager::Get().RequestGameplayTag(FName(*TagName), false);
			if (CurrentTag.IsValid() && !InOutTags.Contains(CurrentTag))
			{
				InOutTags.Add(CurrentTag);
			}

			int32 SeparatorIndex = INDEX_NONE;
			if (!TagName.FindLastChar(TEXT('.'), SeparatorIndex))
			{
				break;
			}
			TagName.LeftInline(SeparatorIndex, EAllowShrinking::No);
		}
	}
}

bool FMassCompiledRuntimeTagCatalog::Compile(const TArray<FGameplayTag>& InRuntimeTags, FString& OutError,
	const TMap<FGameplayTag, FGameplayTag>& InParentOverrides)
{
	TagsByIndex.Reset();
	TagToIndex.Reset();
	ParentOverrides.Reset();
	bCompiled = false;
	OutError.Reset();

	TSet<FGameplayTag> ExplicitTags;
	for (const FGameplayTag Tag : InRuntimeTags)
	{
		if (!Tag.IsValid() || !UGameplayTagsManager::Get().RequestGameplayTag(Tag.GetTagName(), false).IsValid())
		{
			OutError = TEXT("Runtime tag catalog contains an invalid gameplay tag.");
			return false;
		}
		if (ExplicitTags.Contains(Tag))
		{
			OutError = FString::Printf(TEXT("Runtime Tags contains duplicate '%s'."), *Tag.ToString());
			return false;
		}
		ExplicitTags.Add(Tag);
		AddTagAndParents(Tag, TagsByIndex);
	}

	if (TagsByIndex.Num() > Massbility::MaxRuntimeTags)
	{
		OutError = FString::Printf(TEXT("Runtime tag catalog expands to %d tags, exceeding the maximum of %d."), TagsByIndex.Num(), Massbility::MaxRuntimeTags);
		TagsByIndex.Reset();
		return false;
	}

	TagsByIndex.Sort([](const FGameplayTag& A, const FGameplayTag& B) { return A.ToString() < B.ToString(); });
	for (const TPair<FGameplayTag, FGameplayTag>& Rule : InParentOverrides)
	{
		if (!Rule.Key.IsValid() || !Rule.Value.IsValid() || Rule.Key == Rule.Value
			|| !Rule.Key.MatchesTag(Rule.Value) || TagsByIndex.Contains(Rule.Key)
			|| !TagsByIndex.Contains(Rule.Value) || InParentOverrides.Contains(Rule.Value))
		{
			OutError = FString::Printf(TEXT("Invalid parent override '%s' -> '%s': child must be absent and its strict parent present; chained overrides are not supported."),
				*Rule.Key.ToString(), *Rule.Value.ToString());
			return false;
		}
	}
	ParentOverrides = InParentOverrides;
	for (int32 Index = 0; Index < TagsByIndex.Num(); ++Index)
	{
		TagToIndex.Add(TagsByIndex[Index], static_cast<uint16>(Index));
	}
	bCompiled = true;
	return true;
}

bool FMassCompiledRuntimeTagCatalog::BuildMask(const FGameplayTagContainer& Tags, FMassTagMask& OutMask, FString& OutError) const
{
	TArray<FGameplayTag> TagArray;
	Tags.GetGameplayTagArray(TagArray);
	return BuildMaskInternal(TagArray, OutMask, OutError);
}

bool FMassCompiledRuntimeTagCatalog::BuildMask(const TArray<FGameplayTag>& Tags, FMassTagMask& OutMask, FString& OutError) const
{
	return BuildMaskInternal(Tags, OutMask, OutError);
}

void FMassCompiledRuntimeTagCatalog::BuildMaskFiltered(const FGameplayTagContainer& Tags,
	FMassTagMask& OutMask) const
{
	OutMask.Reset();
	if (!bCompiled)
	{
		return;
	}
	TArray<FGameplayTag> TagArray;
	Tags.GetGameplayTagArray(TagArray);
	for (const FGameplayTag Tag : TagArray)
	{
		if (!Tag.IsValid())
		{
			continue;
		}
		for (int32 Index = 0; Index < TagsByIndex.Num(); ++Index)
		{
			if (Tag.MatchesTag(TagsByIndex[Index]))
			{
				OutMask.Set(static_cast<uint16>(Index));
			}
		}
	}
}

bool FMassCompiledRuntimeTagCatalog::BuildMaskInternal(const TConstArrayView<FGameplayTag> Tags, FMassTagMask& OutMask, FString& OutError) const
{
	OutMask.Reset();
	OutError.Reset();
	if (!bCompiled)
	{
		OutError = TEXT("Runtime tag catalog has not been compiled.");
		return false;
	}

	for (const FGameplayTag Tag : Tags)
	{
		if (!Tag.IsValid())
		{
			OutError = TEXT("Cannot compile an invalid gameplay tag into a Mass runtime mask.");
			return false;
		}
		const FGameplayTag* Replacement = ParentOverrides.Find(Tag);
		const FGameplayTag EffectiveTag = Replacement ? *Replacement : Tag;
		if (!TagToIndex.Contains(EffectiveTag))
		{
			OutError = FString::Printf(TEXT("Gameplay tag '%s' is missing from Runtime Tags. Add it or configure an explicit child-to-parent override in Massbility Settings."), *Tag.ToString());
			return false;
		}
		for (int32 Index = 0; Index < TagsByIndex.Num(); ++Index)
		{
			if (EffectiveTag.MatchesTag(TagsByIndex[Index]))
			{
				OutMask.Set(static_cast<uint16>(Index));
			}
		}
	}
	return true;
}
