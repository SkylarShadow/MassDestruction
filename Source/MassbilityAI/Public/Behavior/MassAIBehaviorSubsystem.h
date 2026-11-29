#pragma once
#include "Subsystems/WorldSubsystem.h"
#include "Behavior/MassStateTreeBehaviorTrait.h"
#include "Core/MassTypes.h"
#include "MassAIBehaviorSubsystem.generated.h"

struct FMassCompiledAIConfig
{
	const UMassStateTreeBehaviorTrait* Trait = nullptr;
	uint16 LoadoutId = Massbility::InvalidId;
	FMassTagMask RequiredTags, BlockedTags;
	TMap<FGameplayTag, uint8> AbilitySlots;
	uint32 RefreshTicks = 1, DecisionTicks = 1;
};

UCLASS()
class MASSBILITYAI_API UMassAIBehaviorSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
	virtual void Deinitialize() override;
	int32 Register(const UMassStateTreeBehaviorTrait& Trait, UMassRuntimeSubsystem& Runtime,
		uint16 LoadoutId, FString& Error);
	const FMassCompiledAIConfig* Find(int32 Id) const { return Configs.IsValidIndex(Id) ? &Configs[Id] : nullptr; }
private:
	TArray<FMassCompiledAIConfig> Configs;
	UPROPERTY(Transient)
	TArray<TObjectPtr<const UMassStateTreeBehaviorTrait>> Traits;
};
