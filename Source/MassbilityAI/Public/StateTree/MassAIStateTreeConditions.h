#pragma once
#include "MassStateTreeTypes.h"
#include "GameplayTagContainer.h"
#include "MassAIStateTreeConditions.generated.h"

USTRUCT(meta = (DisplayName = "Massbility Target Valid / In Range"))
struct MASSBILITYAI_API FMassAITargetCondition : public FMassStateTreeConditionBase
{
	GENERATED_BODY()
	/** Empty checks validity only; otherwise also checks the bound ability's range and target tags. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	FGameplayTag AbilityRole;
	/** Optional additional threshold, e.g. enter retreat when the target is within 300 cm. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bTestDistance = false;
	UPROPERTY(EditAnywhere, Category = Parameter, meta = (EditCondition = "bTestDistance", ClampMin = "0", Units = "cm"))
	float Distance = 300.f;
	UPROPERTY(EditAnywhere, Category = Parameter, meta = (EditCondition = "bTestDistance"))
	bool bUse2DDistance = true;
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bInvert = false;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};
