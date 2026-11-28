#include "Effect/MassEffectExecution.h"
#include "Effect/MassEffectTypes.h"
#include "Attributes/MassAttributeAccess.h"
#include "Attributes/MassAttributeSet.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "External/MassExternalTargetFragments.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "Engine/World.h"

bool UMassEffectExecution::ValidateParameters(TConstArrayView<FMassEffectSetByCallerValue>, FString&) const { return true; }
bool UMassEffectExecution::Execute(const FMassExecutionParameters&, FMassExecutionResult&) const { return false; }

bool FMassExecutionParameters::ReadTargetAttribute(FGameplayTag Tag, float& Value) const
{
    FMassAttributeHandle Handle;
    return Runtime && Binding.LayoutId == Layout.LayoutId && Runtime->ResolveExecutionAttribute(Layout.LayoutId, Tag, Handle)
        && FMassAttributeAccess::GetResolved(Layout, Vitals, Attributes, Handle, Value) && FMath::IsFinite(Value);
}

bool FMassExecutionParameters::ReadSourceAttribute(FGameplayTag Tag, float& Value) const
{
    if (Source == Target && Source.IsSet()) return ReadTargetAttribute(Tag, Value);
    if (!Runtime || !Runtime->GetWorld()) return false;
    const auto* Entities = Runtime->GetWorld()->GetSubsystem<UMassEntitySubsystem>();
    if (!Entities || !Entities->GetEntityManager().IsEntityValid(Source)) return false;
    const auto& Manager = Entities->GetEntityManager();
    if (Manager.GetFragmentDataPtr<FMassExternalTargetFragment>(Source))
        return ExternalAttributeReader && *ExternalAttributeReader && (*ExternalAttributeReader)(Source, Tag, Value);
    const auto* Unit = Manager.GetFragmentDataPtr<FMassUnitFragment>(Source);
    FMassAttributeHandle Handle;
    return Unit && Runtime->ResolveExecutionAttribute(Unit->AttributeLayoutId, Tag, Handle)
        && Runtime->GetAttribute(Source, Handle, Value) && FMath::IsFinite(Value);
}

bool FMassExecutionParameters::ReadParameter(FGameplayTag Tag, float& Value) const
{
    if (Context.ParameterCount > Massbility::MaxEffectSetByCallerValues) return false;
    for (uint8 I = 0; I < Context.ParameterCount; ++I)
        if (Context.ParameterTags[I] == Tag)
        { Value = Context.ParameterValues[I] * ParameterScale; return FMath::IsFinite(Value); }
    return false;
}

bool FMassExecutionResult::AddTargetAttribute(FGameplayTag Tag, float Delta)
{
    if (!bValid || Count >= Changes.Num() || !Tag.IsValid() || !FMath::IsFinite(Delta))
    { bValid = false; return false; }
    Changes[Count++] = {Tag, Delta};
    return true;
}

bool FMassExecutionResult::Commit(const UMassRuntimeSubsystem& Runtime, const FMassCompiledAttributeLayout& Layout,
    FMassVitalFragment& Vitals, FMassAttributeFragment& Attributes) const
{
    if (!bValid) return false;
    auto NewVitals = Vitals;
    auto NewAttributes = Attributes;
    for (uint8 I = 0; I < Count; ++I)
    {
        FMassAttributeHandle Handle;
        float Previous = 0;
        if (!Runtime.ResolveExecutionAttribute(Layout.LayoutId, Changes[I].Tag, Handle)
            || !FMassAttributeAccess::GetResolved(Layout, NewVitals, NewAttributes, Handle, Previous)
            || !FMath::IsFinite(Previous + Changes[I].Delta)
            || !FMassAttributeAccess::AddResolved(Layout, NewVitals, NewAttributes, Handle, Changes[I].Delta)) return false;
    }
    Vitals = NewVitals; Attributes = NewAttributes;
    return true;
}
