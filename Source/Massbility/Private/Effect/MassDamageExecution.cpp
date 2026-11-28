#include "Effect/MassDamageExecution.h"
#include "Effect/MassDamageFormula.h"
#include "Effect/MassEffectTypes.h"
#include "Core/MassRuntimeSettings.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_MassDamageMagnitude, "Massbility.Data.Damage");
FGameplayTag UMassDamageExecution::DamageParameterTag() { return TAG_MassDamageMagnitude; }

bool UMassDamageExecution::ValidateParameters(TConstArrayView<FMassEffectSetByCallerValue> Values, FString& Error) const
{
    for (const auto& Value : Values)
        if (Value.DataTag == DamageParameterTag())
        {
            float Delta;
            if (EvaluateMassBasicDamage(Value.Value, Delta)) return true;
            Error = TEXT("Damage must be finite and nonnegative."); return false;
        }
    Error = TEXT("Missing required SetByCaller: Massbility.Data.Damage."); return false;
}

bool UMassDamageExecution::Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const
{
    float Damage = 0, Delta = 0;
    return Input.ReadParameter(DamageParameterTag(), Damage) && EvaluateMassBasicDamage(Damage, Delta)
        && Output.AddTargetAttribute(GetDefault<UMassRuntimeSettings>()->HealthAttributeTag, Delta);
}
