#pragma once
#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "MassGASExecution.generated.h"

class UMassGASSubsystem;
struct MASSBILITYGAS_API FMassGASExecutionInput
{
    const UMassGASSubsystem& Bridge;
    const FGameplayEffectSpec& Spec;
    UAbilitySystemComponent* Source = nullptr;
    UAbilitySystemComponent* Target = nullptr;
    bool ReadParameter(FGameplayTag Tag, float& Value) const;
    bool ReadSourceAttribute(FGameplayTag Tag, float& Value) const;
    bool ReadTargetAttribute(FGameplayTag Tag, float& Value) const;
};

/** Immutable CDO strategy; declare required parameters and reads in code. */
UCLASS(Abstract, BlueprintType)
class MASSBILITYGAS_API UMassGASExecution : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    virtual bool ValidateParameters(const FGameplayEffectSpec& Spec, FString& Error) const;
    virtual bool Evaluate(const FMassGASExecutionInput& Input, TArray<FGameplayModifierEvaluatedData>& Results) const;
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Input,
        FGameplayEffectCustomExecutionOutput& Output) const override;
};

UCLASS()
class MASSBILITYGAS_API UMassGASDamageExecution : public UMassGASExecution
{
    GENERATED_BODY()
public:
    virtual bool ValidateParameters(const FGameplayEffectSpec& Spec, FString& Error) const override;
    virtual bool Evaluate(const FMassGASExecutionInput& Input, TArray<FGameplayModifierEvaluatedData>& Results) const override;
};

UCLASS()
class MASSBILITYGAS_API UMassGASDispatchExecution : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Input,
        FGameplayEffectCustomExecutionOutput& Output) const override;
};
