// Copyright MassDestruction. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Output/MassOutputTypes.h"
#include "MassAbilityAction.generated.h"

UENUM(BlueprintType)
enum class EMassAbilityHitTargetPolicy : uint8
{
	Self,
	LockedTarget,
	NearestAtEvent,
};

/** Immutable, asset-owned action configuration. No per-entity state belongs on this object. */
UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class MASSBILITY_API UMassAbilityAction : public UObject
{
	GENERATED_BODY()
};

/** First supported action: resolve a target when the event fires and submit Damage/Effect outputs. */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class MASSBILITY_API UMassAbilityAction_ApplyOutputs : public UMassAbilityAction
{
	GENERATED_BODY()

public:
	EMassAbilityHitTargetPolicy GetHitTargetPolicy() const { return HitTargetPolicy; }
	const TArray<FMassAbilityOutputDefinition>& GetOutputs() const { return Outputs; }

private:
	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Targeting")
	EMassAbilityHitTargetPolicy HitTargetPolicy = EMassAbilityHitTargetPolicy::LockedTarget;

	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Output")
	TArray<FMassAbilityOutputDefinition> Outputs;
};
