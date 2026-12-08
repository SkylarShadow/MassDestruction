// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Attributes/MassAttributeSet.h"
#include "GameplayTagContainer.h"
#include "Visual/MassUnitVisualTrait.h"

#include "MassUnitDefinition.generated.h"

class UMassAbilityDefinition;
class UMassUnitBehaviorTrait;
class UMassUnitMovementTrait;
class UMassUnitShapeTrait;
class UMassUnitSeparationTrait;
class UMassUnitNavigationTrait;
class UMassUnitAvoidanceTrait;

USTRUCT(BlueprintType)
struct FMassAttributeInitialValue
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Massbility|Attributes")
	FGameplayTag AttributeTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Massbility|Attributes")
	float Value = 0.0f;
};

/** 大规模实体的Data asset */
UCLASS(BlueprintType)
class MASSBILITY_API UMassUnitDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	virtual void PostLoad() override;
	const UMassUnitAvoidanceTrait* GetAvoidanceTrait() const;
	const UMassUnitBehaviorTrait* GetBehaviorTrait() const { return BehaviorTrait; }
	const TArray<TObjectPtr<UMassAttributeSet>>& GetAttributeSets() const { return AttributeSets; }
	const TArray<FMassAttributeInitialValue>& GetInitialAttributeValues() const { return InitialAttributeValues; }
	float GetInitialHealth() const { return InitialHealth; }
	float GetInitialMaxHealth() const { return InitialMaxHealth; }
	float GetInitialMoveSpeed() const { return InitialMoveSpeed; }
	float GetDyingDuration() const { return DyingDuration; }
	float GetDeadDuration() const { return DeadDuration; }
	const UMassUnitMovementTrait* GetMovementTrait() const { return MovementTrait; }
	const UMassUnitSeparationTrait* GetSeparationTrait() const { return SeparationTrait; }
	const UMassUnitNavigationTrait* GetNavigationTrait() const { return NavigationTrait; }
	const UMassUnitVisualTrait* GetVisualTrait() const { return VisualTrait; }
	const UMassUnitShapeTrait* GetMovementShape() const { return MovementShape; }
	const UMassUnitShapeTrait* GetHitShape() const { return HitShape; }
	bool ShouldDebugMovementShape() const { return bDebugMovementShape; }
	bool ShouldDebugHitShape() const { return bDebugHitShape; }
	FColor GetMovementShapeDebugColor() const { return MovementShapeDebugColor; }
	FColor GetHitShapeDebugColor() const { return HitShapeDebugColor; }
	int32 GetTeamId() const { return TeamId; }
	const FGameplayTagContainer& GetInitialRuntimeTags() const { return InitialRuntimeTags; }
	const TArray<TObjectPtr<UMassAbilityDefinition>>& GetAbilities() const { return Abilities; }

private:
	/** Null preserves legacy automatic targeting/abilities. A configured idle tree explicitly takes control. */
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category = "Massbility|AI", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMassUnitBehaviorTrait> BehaviorTrait;

	/** Optional presentation configuration; simulation also supports invisible units. */
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category = "Massbility|Visual", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMassUnitVisualTrait> VisualTrait;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Attributes", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UMassAttributeSet>> AttributeSets;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Attributes", meta = (AllowPrivateAccess = "true"))
	TArray<FMassAttributeInitialValue> InitialAttributeValues;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Unit", meta = (ClampMin = "0.0", AllowPrivateAccess = "true"))
	float InitialHealth = 100.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Unit", meta = (ClampMin = "0.0", AllowPrivateAccess = "true"))
	float InitialMaxHealth = 100.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Unit", meta = (ClampMin = "0.0", AllowPrivateAccess = "true"))
	float InitialMoveSpeed = 300.0f;

	/** Time from death confirmation to Dead. Zero transitions in the same processing pass. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Lifecycle", meta = (ClampMin = "0.0", Units = "s", AllowPrivateAccess = "true"))
	float DyingDuration = 0.5f;

	/** Time spent as Dead before automatic removal. Zero removes the entity immediately after Dying. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Lifecycle", meta = (ClampMin = "0.0", Units = "s", AllowPrivateAccess = "true"))
	float DeadDuration = 5.0f;
    
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category = "Massbility|Movement", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMassUnitMovementTrait> MovementTrait;

	/** Configuration only; a Navigate To task starts a navigation request. */
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category = "Massbility|Navigation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMassUnitNavigationTrait> NavigationTrait;

	UPROPERTY(Instanced)
	TObjectPtr<UMassUnitSeparationTrait> SeparationTrait;

	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category="Massbility|Avoidance", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UMassUnitAvoidanceTrait> AvoidanceTrait;
    
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category = "Massbility|Movement", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMassUnitShapeTrait> MovementShape;
    
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category = "Massbility|Hit", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMassUnitShapeTrait> HitShape;

	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Debug")
	bool bDebugMovementShape = false;

	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Debug")
	FColor MovementShapeDebugColor = FColor::Cyan;

	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Debug")
	bool bDebugHitShape = false;

	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Debug")
	FColor HitShapeDebugColor = FColor::Orange;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Unit", meta = (AllowPrivateAccess = "true"))
	int32 TeamId = 0;   //TODO: 要不要移出，或者单独分一个fragment

	/** Author-time tags. The entity receives only the compiled mask at spawn. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Tags", meta = (AllowPrivateAccess = "true"))
	FGameplayTagContainer InitialRuntimeTags; //单位出生时具备的Tag，可以填 敌人类型之类的

	/** Ordered ability slots. Phase 3 supports at most four entries per unit. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Massbility|Abilities", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UMassAbilityDefinition>> Abilities;
};
