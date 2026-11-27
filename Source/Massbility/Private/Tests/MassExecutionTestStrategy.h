#pragma once
#include "Effect/MassEffectExecution.h"
#include "MassExecutionTestStrategy.generated.h"

/** Native test strategy exercises optional bindings and nonlinear periodic calculations. */
UCLASS()
class UMassExecutionTestStrategy : public UMassEffectExecution
{
    GENERATED_BODY()
public:
    bool bHalfHealth = false;
    bool bInvalidOutput = false;
    virtual bool Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const override;
};
