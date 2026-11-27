#pragma once
#include "Effect/MassEffectExecution.h"
#include "MassDamageExecution.generated.h"

/** Basic damage: Parameters[0] is damage; Health is bound directly during compilation. */
UCLASS(DisplayName="Mass Basic Damage Execution")
class MASSBILITY_API UMassDamageExecution : public UMassEffectExecution
{
    GENERATED_BODY()
public:
    UMassDamageExecution();
    virtual bool Validate(FString& OutError) const override;
    virtual bool Compile(const UMassRuntimeSubsystem& Runtime, uint16 LayoutId,
        TConstArrayView<FGameplayTag> ParameterTags, FMassCompiledExecution& OutBinding, FString& OutError) const override;
    virtual bool Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const override;
};
