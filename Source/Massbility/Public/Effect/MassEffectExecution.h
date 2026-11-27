#pragma once

#include "CoreMinimal.h"
#include "Effect/MassEffectExecutionTypes.h"
#include "MassEffectExecution.generated.h"

/** Shared, immutable native strategy. Never store per-application state on this object. */
UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class MASSBILITY_API UMassEffectExecution : public UObject
{
    GENERATED_BODY()
public:
    /** Optional for local-only effects; required for cross-system execution. */
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    FGameplayTag ExecutionTag;
    /** Ordered target attribute bindings, used by ReadAttribute and Result.Add. */
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    TArray<FMassExecutionAttributeDefinition> AttributeBindings;
    /** Ordered inputs; ReadParameter returns the scaled SetByCaller value/default. */
    UPROPERTY(EditDefaultsOnly, Category="Execution")
    TArray<FMassExecutionParameterDefinition> Parameters;

    virtual bool Validate(FString& OutError) const;
    bool HasSameConfiguration(const UMassEffectExecution& Other) const;
    virtual bool Compile(const UMassRuntimeSubsystem& Runtime, uint16 LayoutId,
        TConstArrayView<FGameplayTag> ParameterTags, FMassCompiledExecution& OutBinding, FString& OutError) const;
    virtual bool Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const;
};
