#pragma once
#include "CoreMinimal.h"
#include "Effect/MassEffectExecutionTypes.h"
#include "MassEffectExecution.generated.h"
struct FMassEffectSetByCallerValue;

/** Stateless class-default strategy. Inputs and requirements live in code, not editable bindings. */
UCLASS(Abstract, BlueprintType)
class MASSBILITY_API UMassEffectExecution : public UObject
{
    GENERATED_BODY()
public:
    virtual bool ValidateParameters(TConstArrayView<FMassEffectSetByCallerValue> Values, FString& Error) const;
    virtual bool Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const;
};
