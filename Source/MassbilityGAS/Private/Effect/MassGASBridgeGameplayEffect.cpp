#include "Effect/MassGASBridgeGameplayEffect.h"
#include "Execution/MassGASExecution.h"
UMassGASBridgeGameplayEffect::UMassGASBridgeGameplayEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    FGameplayEffectExecutionDefinition Entry;
    Entry.CalculationClass = UMassGASDispatchExecution::StaticClass();
    Executions.Add(Entry);
}

UMassGASDamageGameplayEffect::UMassGASDamageGameplayEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    FGameplayEffectExecutionDefinition Entry;
    Entry.CalculationClass = UMassGASDamageExecution::StaticClass();
    Executions.Add(Entry);
}
