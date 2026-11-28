#pragma once
#include "Effect/MassEffectExecution.h"
#include "MassDamageExecution.generated.h"

UCLASS(DisplayName="Mass Basic Damage Execution")
class MASSBILITY_API UMassDamageExecution : public UMassEffectExecution
{
    GENERATED_BODY()
public:
    static FGameplayTag DamageParameterTag();
    virtual bool ValidateParameters(TConstArrayView<FMassEffectSetByCallerValue> Values, FString& Error) const override;
    virtual bool Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const override;
};
