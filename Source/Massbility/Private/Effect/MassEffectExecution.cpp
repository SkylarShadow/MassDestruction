#include "Effect/MassEffectExecution.h"
#include "Attributes/MassAttributeAccess.h"
#include "Attributes/MassAttributeSet.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

bool UMassEffectExecution::HasSameConfiguration(const UMassEffectExecution& Other) const
{
    if (GetClass() != Other.GetClass()) return false;
    for (TFieldIterator<FProperty> It(GetClass()); It; ++It)
        if (It->HasAnyPropertyFlags(CPF_Edit) && !It->Identical_InContainer(this, &Other)) return false;
    return true;
}

bool UMassEffectExecution::Validate(FString& OutError) const
{
    if (AttributeBindings.Num() > Massbility::MaxExecutionAttributes || Parameters.Num() > Massbility::MaxEffectSetByCallerValues)
    { OutError = TEXT("Execution exceeds its binding capacity."); return false; }
    TSet<FGameplayTag> Seen;
    TSet<FGameplayTag> SeenSource;
    for (const auto& Attribute : AttributeBindings)
    {
        auto& AttributeTags = Attribute.bSource ? SeenSource : Seen;
        if (!Attribute.AttributeTag.IsValid() || AttributeTags.Contains(Attribute.AttributeTag))
        { OutError = TEXT("Execution attribute tags must be valid and unique."); return false; }
        AttributeTags.Add(Attribute.AttributeTag);
    }
    Seen.Reset();
    for (const auto& Parameter : Parameters)
    {
        if (!Parameter.DataTag.IsValid() || !FMath::IsFinite(Parameter.DefaultValue) || Seen.Contains(Parameter.DataTag))
        { OutError = TEXT("Execution parameters need unique tags and finite defaults."); return false; }
        Seen.Add(Parameter.DataTag);
    }
    return true;
}

bool UMassEffectExecution::Compile(const UMassRuntimeSubsystem& Runtime, uint16 LayoutId,
    TConstArrayView<FGameplayTag> ParameterTags, FMassCompiledExecution& OutBinding, FString& OutError) const
{
    if (!Validate(OutError)) { return false; }
    OutBinding = {};
    OutBinding.Strategy = this;
    OutBinding.LayoutId = LayoutId;
    for (const auto& Attribute : AttributeBindings)
    {
        auto& Handle = OutBinding.Attributes[OutBinding.AttributeCount++];
        if (!Attribute.bSource && !Runtime.ResolveAttributeHandle(LayoutId, Attribute.AttributeTag, Handle) && !Attribute.bOptional)
        { OutError = FString::Printf(TEXT("Missing execution attribute '%s'."), *Attribute.AttributeTag.ToString()); return false; }
    }
    for (const auto& Parameter : Parameters)
    {
        const int32 Index = ParameterTags.IndexOfByKey(Parameter.DataTag);
        if (Index == INDEX_NONE) { OutError = TEXT("Execution parameter was not compiled."); return false; }
        OutBinding.ParameterIndices[OutBinding.ParameterCount++] = static_cast<uint8>(Index);
    }
    return true;
}

bool UMassEffectExecution::Execute(const FMassExecutionParameters&, FMassExecutionResult&) const { return false; }

bool FMassExecutionParameters::ReadAttribute(uint8 Index, float& OutValue) const
{
    if (Binding.Strategy && Binding.Strategy->AttributeBindings.IsValidIndex(Index)
        && Binding.Strategy->AttributeBindings[Index].bSource)
    {
        const auto Tag = Binding.Strategy->AttributeBindings[Index].AttributeTag;
        for (uint8 I = 0; I < Context.SourceAttributeCount; ++I)
            if (Context.SourceAttributeTags[I] == Tag) { OutValue = Context.SourceAttributeValues[I]; return FMath::IsFinite(OutValue); }
        if (Context.bSourceCaptured || !Runtime || !Runtime->GetWorld()) return false;
        const auto* Entities = Runtime->GetWorld()->GetSubsystem<UMassEntitySubsystem>();
        if (!Entities || !Entities->GetEntityManager().IsEntityValid(Source)) return false;
        const auto* Unit = Entities->GetEntityManager().GetFragmentDataPtr<FMassUnitFragment>(Source);
        FMassAttributeHandle Handle;
        return Unit && Runtime->ResolveAttributeHandle(Unit->AttributeLayoutId, Tag, Handle)
            && Runtime->GetAttribute(Source, Handle, OutValue) && FMath::IsFinite(OutValue);
    }
    return Binding.LayoutId == Layout.LayoutId && Index < Binding.AttributeCount
        && FMassAttributeAccess::GetResolved(Layout, Vitals, Attributes, Binding.Attributes[Index], OutValue);
}

bool FMassExecutionParameters::ReadParameter(uint8 Index, float& OutValue) const
{
    if (Index >= Binding.ParameterCount || Binding.ParameterIndices[Index] >= ParameterValues.Num()) { return false; }
    OutValue = ParameterValues[Binding.ParameterIndices[Index]] * ParameterScale;
    return FMath::IsFinite(OutValue);
}

bool FMassExecutionResult::Add(uint8 Index, float Delta)
{
    if (!bValid || Count >= Changes.Num() || !FMath::IsFinite(Delta)) { bValid = false; return false; }
    Changes[Count++] = {Index, Delta};
    return true;
}

bool FMassExecutionResult::Commit(const FMassCompiledExecution& Binding, const FMassCompiledAttributeLayout& Layout,
    FMassVitalFragment& Vitals, FMassAttributeFragment& Attributes) const
{
    if (!bValid || Binding.LayoutId != Layout.LayoutId) { return false; }
    auto NewVitals = Vitals;
    auto NewAttributes = Attributes;
    for (uint8 Index = 0; Index < Count; ++Index)
    {
        const auto& Change = Changes[Index];
        float Previous = 0;
        if ((Binding.Strategy && Binding.Strategy->AttributeBindings.IsValidIndex(Change.Index) && Binding.Strategy->AttributeBindings[Change.Index].bSource)
            || Change.Index >= Binding.AttributeCount
            || !FMassAttributeAccess::GetResolved(Layout, NewVitals, NewAttributes, Binding.Attributes[Change.Index], Previous)
            || !FMath::IsFinite(Previous + Change.Delta)
            || !FMassAttributeAccess::AddResolved(Layout, NewVitals, NewAttributes, Binding.Attributes[Change.Index], Change.Delta))
        { return false; }
    }
    Vitals = NewVitals;
    Attributes = NewAttributes;
    return true;
}
