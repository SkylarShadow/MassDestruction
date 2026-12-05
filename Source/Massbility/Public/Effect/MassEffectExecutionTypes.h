#pragma once
#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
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
struct MASSBILITY_API FMassEffectExecutionDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    TSubclassOf<UMassEffectExecution> Execution;
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    EMassExecutionTiming Timing = EMassExecutionTiming::OnApplication;
};

/** Explicit caller parameters survive delayed/periodic execution. No automatic attribute snapshots. */
struct MASSBILITY_API FMassEffectExecutionContext
{
    FVector Origin = FVector::ZeroVector;
    FVector Direction = FVector::ZeroVector;
    uint32 RequestTick = 0;
    uint8 ParameterCount = 0;
    TStaticArray<FGameplayTag, Massbility::MaxEffectSetByCallerValues> ParameterTags;
    TStaticArray<float, Massbility::MaxEffectSetByCallerValues> ParameterValues = {};
};

struct MASSBILITY_API FMassCompiledExecution
{
    const UMassEffectExecution* Strategy = nullptr;
    EMassExecutionTiming Timing = EMassExecutionTiming::OnApplication;
    uint16 LayoutId = Massbility::InvalidId;
};

using FMassExternalAttributeReader = TFunction<bool(FMassEntityHandle, FGameplayTag, float&)>;

struct MASSBILITY_API FMassExecutionParameters
{
    const FMassCompiledExecution& Binding;
    const FMassCompiledAttributeLayout& Layout;
    const FMassVitalFragment& Vitals;
    const FMassAttributeFragment& Attributes;
    FMassEntityHandle Source;
    FMassEntityHandle Target;
    FMassEffectExecutionContext Context;
    uint32 CurrentTick = 0;
    float ParameterScale = 1.0f;
    const UMassRuntimeSubsystem* Runtime = nullptr;
    const FMassExternalAttributeReader* ExternalAttributeReader = nullptr;

    bool ReadSourceAttribute(FGameplayTag Tag, float& Value) const;
    bool ReadTargetAttribute(FGameplayTag Tag, float& Value) const;
    bool ReadParameter(FGameplayTag Tag, float& Value) const;
};

/** Target-only changes commit atomically after all calculations succeed. */
struct MASSBILITY_API FMassExecutionResult
{
    bool AddTargetAttribute(FGameplayTag Tag, float Delta);
    bool Commit(const UMassRuntimeSubsystem& Runtime, const FMassCompiledAttributeLayout& Layout,
        FMassVitalFragment& Vitals, FMassAttributeFragment& Attributes) const;
private:
    struct FChange { FGameplayTag Tag; float Delta = 0; };
    TStaticArray<FChange, Massbility::MaxExecutionOutputs> Changes;
    uint8 Count = 0;
    bool bValid = true;
};
