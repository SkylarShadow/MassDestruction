#pragma once

#include "CoreMinimal.h"
#include "Core/MassTypes.h"
#include "GameplayTagContainer.h"
#include "Mass/EntityHandle.h"
#include "MassEffectExecutionTypes.generated.h"

class UMassEffectExecution;
class UMassRuntimeSubsystem;
struct FMassCompiledAttributeLayout;
struct FMassVitalFragment;
struct FMassAttributeFragment;

UENUM(BlueprintType)
enum class EMassExecutionTiming : uint8 { OnApplication, Periodic };

USTRUCT(BlueprintType)
struct MASSBILITY_API FMassExecutionAttributeDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    FGameplayTag AttributeTag;
    /** Missing optional attributes compile to an invalid handle; the strategy must handle this. */
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    bool bOptional = false;
    /** Source inputs are read-only. Bridge requests capture them when submitted. */
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    bool bSource = false;
};

USTRUCT(BlueprintType)
struct MASSBILITY_API FMassExecutionParameterDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    FGameplayTag DataTag;
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    float DefaultValue = 0.0f;
};

USTRUCT(BlueprintType)
struct MASSBILITY_API FMassEffectExecutionDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly, Instanced, Category="Execution")
    TObjectPtr<UMassEffectExecution> Execution;
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    EMassExecutionTiming Timing = EMassExecutionTiming::OnApplication;
};

/** Value context copied into a Spec and retained by periodic effects. */
struct MASSBILITY_API FMassEffectExecutionContext
{
    FVector Origin = FVector::ZeroVector;
    FVector Direction = FVector::ZeroVector;
    uint32 RequestTick = 0;
    uint8 SourceAttributeCount = 0;
    TStaticArray<FGameplayTag, Massbility::MaxExecutionAttributes> SourceAttributeTags;
    TStaticArray<float, Massbility::MaxExecutionAttributes> SourceAttributeValues = {};
    bool bSourceCaptured = false;
};

/** Owned by an Effect variant. Strategy lifetime is held by the registered Definition. */
struct MASSBILITY_API FMassCompiledExecution
{
    const UMassEffectExecution* Strategy = nullptr;
    EMassExecutionTiming Timing = EMassExecutionTiming::OnApplication;
    uint16 LayoutId = Massbility::InvalidId;
    uint8 AttributeCount = 0;
    uint8 ParameterCount = 0;
    TStaticArray<FMassAttributeHandle, Massbility::MaxExecutionAttributes> Attributes;
    TStaticArray<uint8, Massbility::MaxEffectSetByCallerValues> ParameterIndices = {};
};

struct MASSBILITY_API FMassExecutionParameters
{
    const FMassCompiledExecution& Binding;
    const FMassCompiledAttributeLayout& Layout;
    const FMassVitalFragment& Vitals;
    const FMassAttributeFragment& Attributes;
    const TStaticArray<float, Massbility::MaxEffectSetByCallerValues>& ParameterValues;
    FMassEntityHandle Source;
    FMassEntityHandle Target;
    FMassEffectExecutionContext Context;
    uint32 CurrentTick = 0;
    float MagnitudeScale = 1.0f;
    float ParameterScale = 1.0f;
    const UMassRuntimeSubsystem* Runtime = nullptr;

    bool ReadAttribute(uint8 BindingIndex, float& OutValue) const;
    bool ReadParameter(uint8 BindingIndex, float& OutValue) const;
};

/** Fixed-size, transactional Add outputs. Binding indices cannot escape the declared attribute set. */
struct MASSBILITY_API FMassExecutionResult
{
    bool Add(uint8 AttributeBindingIndex, float Delta);
    bool Commit(const FMassCompiledExecution& Binding, const FMassCompiledAttributeLayout& Layout,
        FMassVitalFragment& Vitals, FMassAttributeFragment& Attributes) const;
private:
    struct FChange { uint8 Index = 0; float Delta = 0; };
    TStaticArray<FChange, Massbility::MaxExecutionOutputs> Changes;
    uint8 Count = 0;
    bool bValid = true;
};
