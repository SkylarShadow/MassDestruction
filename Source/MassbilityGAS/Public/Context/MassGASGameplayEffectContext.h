// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "Mass/EntityHandle.h"


#include "MassGASGameplayEffectContext.generated.h"

/** 逻辑来源为 Mass 实体的 GameplayEffect 使用的 GAS 上下文。 */
USTRUCT()
struct MASSBILITYGAS_API FMassGASGameplayEffectContext : public FGameplayEffectContext
{
	GENERATED_BODY()

	/** 仅权威端有效的来源身份；有意不参与网络序列化。 */
	FMassEntityHandle SourceMassEntity;
	/** Output identity for attribution only. */
	FGameplayTag SemanticTag;
	/** World-local execution registry index. Never serialized. */
	int32 ExecutionIndex = INDEX_NONE;
	/** 输出产生时记录的世界空间起点和方向。 */
	FVector_NetQuantize10 Origin = FVector::ZeroVector;
	FVector_NetQuantizeNormal Direction = FVector::ForwardVector;
	uint32 SimulationTick = 0;

	virtual UScriptStruct* GetScriptStruct() const override;
	virtual FMassGASGameplayEffectContext* Duplicate() const override;
	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FMassGASGameplayEffectContext>
	: public TStructOpsTypeTraitsBase2<FMassGASGameplayEffectContext>
{
	enum
	{
		WithNetSerializer = true,
		WithCopy = true,
	};
};

