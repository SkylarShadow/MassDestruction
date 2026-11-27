#pragma once
#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "Effect/MassEffectExecutionTypes.h"
#include "MassGASExecution.generated.h"

class UMassGASSubsystem;
struct FMassGASExecutionInput
{
    const UMassGASSubsystem& Bridge;
    const FGameplayEffectSpec& Spec;
    UAbilitySystemComponent* Source = nullptr;
    UAbilitySystemComponent* Target = nullptr;
    bool ReadParameter(FGameplayTag Tag, float& Value) const;
    bool ReadAttribute(FGameplayTag Tag, bool bSource, float& Value) const;
};

/** Only subclasses with the declared contract are supported by the bridge. */
UCLASS(Abstract, BlueprintType)
class MASSBILITYGAS_API UMassGASExecution : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, Category="Bridge") FGameplayTag ExecutionTag;
    UPROPERTY(EditDefaultsOnly, Category="Bridge") TArray<FMassExecutionAttributeDefinition> AttributeBindings;
    UPROPERTY(EditDefaultsOnly, Category="Bridge") TArray<FMassExecutionParameterDefinition> Parameters;
    virtual bool Evaluate(const FMassGASExecutionInput& Input, TArray<FGameplayModifierEvaluatedData>& Results) const;
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Input,
        FGameplayEffectCustomExecutionOutput& Output) const override;
};

UCLASS()
class MASSBILITYGAS_API UMassGASDamageExecution : public UMassGASExecution
{
    GENERATED_BODY()
public:
    UMassGASDamageExecution();
    virtual bool Evaluate(const FMassGASExecutionInput& Input, TArray<FGameplayModifierEvaluatedData>& Results) const override;
};

/** The generic bridge GE dispatches only to registered bridge-compatible executions. */
UCLASS()
class MASSBILITYGAS_API UMassGASDispatchExecution : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Input,
        FGameplayEffectCustomExecutionOutput& Output) const override;
};
