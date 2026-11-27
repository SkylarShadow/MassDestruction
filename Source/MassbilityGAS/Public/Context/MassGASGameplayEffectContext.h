// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "Mass/EntityHandle.h"
#include "Effect/MassEffectExecutionTypes.h"

#include "MassGASGameplayEffectContext.generated.h"

/** 逻辑来源为 Mass 实体的 GameplayEffect 使用的 GAS 上下文。 */
USTRUCT()
struct MASSBILITYGAS_API FMassGASGameplayEffectContext : public FGameplayEffectContext
{
	GENERATED_BODY()

	/** 仅权威端有效的来源身份；有意不参与网络序列化。 */
	FMassEntityHandle SourceMassEntity;
	/** Registered execution identity, not a GE asset identity. */
	FGameplayTag SemanticTag;
	/** Authority-only source attributes captured at bridge submission. */
	FMassEffectExecutionContext SourceSnapshot;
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

