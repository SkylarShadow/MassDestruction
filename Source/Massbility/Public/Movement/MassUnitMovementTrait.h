#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MassEntityTypes.h"
#include "Mass/EntityHandle.h"
#include "Engine/EngineTypes.h"
#include "MassUnitMovementTrait.generated.h"

struct FMassEntityManager;
struct FMassUnitMovementFragment;

/** Asset-side configuration. One object is shared by all units using the definition. */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, BlueprintType)
class MASSBILITY_API UMassUnitMovementTrait : public UObject
{
	GENERATED_BODY()
public:
	virtual void InitializeEntity(FMassEntityManager& EntityManager, FMassEntityHandle Entity,
		FMassUnitMovementFragment& Movement) const;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Shape")
	bool bOverrideMovementShape = false;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Shape", meta = (EditCondition = "bOverrideMovementShape", ClampMin = "0"))
	float MovementRadius = 34.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Shape", meta = (EditCondition = "bOverrideMovementShape", ClampMin = "0"))
	float MovementHalfHeight = 88.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Speed", meta = (ClampMin = "0"))
	float Acceleration = 3200.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Speed", meta = (ClampMin = "0"))
	float BrakingDeceleration = 4200.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Collision")
	TEnumAsByte<ECollisionChannel> WorldCollisionChannel = ECC_WorldStatic;
};

UCLASS(EditInlineNew, DefaultToInstanced, BlueprintType)
class MASSBILITY_API UMassUnitGroundMovementTrait : public UMassUnitMovementTrait
{
	GENERATED_BODY()
public:
	virtual void InitializeEntity(FMassEntityManager& EntityManager, FMassEntityHandle Entity,
		FMassUnitMovementFragment& Movement) const override;

	UPROPERTY(EditDefaultsOnly, Category = "Movement", meta = (ClampMin = "0"))
	float GroundTraceDepth = 100.0f;
};

UCLASS(EditInlineNew, DefaultToInstanced, BlueprintType)
class MASSBILITY_API UMassUnitFloatingMovementTrait : public UMassUnitMovementTrait
{
	GENERATED_BODY()
public:
	virtual void InitializeEntity(FMassEntityManager& EntityManager, FMassEntityHandle Entity,
		FMassUnitMovementFragment& Movement) const override;
};
