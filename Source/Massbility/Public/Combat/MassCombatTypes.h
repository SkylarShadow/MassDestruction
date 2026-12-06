// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Effect/MassEffectTypes.h"
#include "Mass/EntityHandle.h"
#include "MassCombatTypes.generated.h"

USTRUCT(BlueprintType)
struct MASSBILITY_API FMassHealthEvent
{
	GENERATED_BODY()

	/** Ephemeral Mass handle parts; consumers must not persist them across despawn. */
	UPROPERTY(BlueprintReadOnly)
	int32 EntityIndex = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly)
	int32 EntitySerial = 0;
	UPROPERTY(BlueprintReadOnly)
	float PreviousHealth = 0.0f;
	UPROPERTY(BlueprintReadOnly)
	float CurrentHealth = 0.0f;
	UPROPERTY(BlueprintReadOnly)
	float MaxHealth = 0.0f;
	UPROPERTY(BlueprintReadOnly)
	float Damage = 0.0f;
};


struct MASSBILITY_API FMassDeathEvent
{
	FMassEntityHandle Victim;
	FMassEntityHandle Source;
	FMassEffectId EffectId;
	uint32 DeathTick = 0;
};

