// Copyright MassDestruction. All Rights Reserved.

// Effect 子系统管理效果模板、运行时实例、生命周期和效果 Tag。

#include "Effect/MassEffectSubsystem.h"
#include "Agent/MassUnitAgentFragments.h"

#include "Attributes/MassAttributeAccess.h"
#include "Combat/MassCombatFragments.h"
#include "Combat/MassCombatSubsystem.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Effect/MassEffectDefinition.h"
#include "Effect/MassEffectExecution.h"
#include "Entity/MassFragments.h"
#include "Engine/Engine.h"
#include "MassCommandBuffer.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "MassEntityView.h"
#include "MassExecutionContext.h"
#include "Mass.h"

namespace
{
	uint32 MakeVariantKey(const uint16 EffectId, const uint16 LayoutId)
	{
	    //拼接
		return (static_cast<uint32>(EffectId) << 16) | LayoutId;
	}
    
    //根据 SetByCaller 参数数量生成 bit mask
	uint8 MakeSetByCallerMask(const uint8 Count)
	{
		return Count >= 8 ? MAX_uint8 : static_cast<uint8>((1u << Count) - 1u);
	}
    
    //把本次 Spec 传来的动态数值，整理到固定数组
	bool BuildSetByCallerValues(const FMassCompiledEffectTemplate& Template, const FMassEffectSpec& Spec,
		TStaticArray<float, Massbility::MaxEffectSetByCallerValues>& OutValues)
	{
		for (uint8 ParameterIndex = 0; ParameterIndex < Template.SetByCallerTagCount; ++ParameterIndex)
		{
			bool bFound = false;
			for (uint8 ValueIndex = 0; ValueIndex < Spec.SetByCallerCount; ++ValueIndex)
			{
				if (Spec.SetByCallerValues[ValueIndex].DataTag == Template.SetByCallerTags[ParameterIndex])
				{
					OutValues[ParameterIndex] = Spec.SetByCallerValues[ValueIndex].Value;
					bFound = true;
					break;
				}
			}
            if (!bFound) { OutValues[ParameterIndex] = Template.ParameterDefaults[ParameterIndex]; }
		}
		return true;
	}

}

void UMassEffectSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EntitySubsystem = Collection.InitializeDependency<UMassEntitySubsystem>();
	MassSubsystem = Collection.InitializeDependency<UMassRuntimeSubsystem>();
	CombatSubsystem = Collection.InitializeDependency<UMassCombatSubsystem>();
	PendingRequests.Reserve(256);
	PendingRemovalRequests.Reserve(64);
}

void UMassEffectSubsystem::Deinitialize()
{
	PendingRequests.Reset();
	PendingRemovalRequests.Reset();
	CompiledVariants.Reset();
	VariantIds.Reset();
	CompiledTemplates.Reset();
	EffectTagIds.Reset();
	EffectIds.Reset();
    ExecutionIds.Reset();
    RegisteredExecutionClasses.Reset();
    ExternalAttributeReader = {};
	EffectDefinitions.Reset();
	MassSubsystem = nullptr;
	CombatSubsystem = nullptr;
	EntitySubsystem = nullptr;
	Super::Deinitialize();
}

bool UMassEffectSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

UMassEffectSubsystem* UMassEffectSubsystem::Get(const UObject* WorldContextObject)
{
	if (!GEngine || !WorldContextObject)
	{
		return nullptr;
	}
	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		return World->GetSubsystem<UMassEffectSubsystem>();
	}
	return nullptr;
}

//把一个 Effect DataAsset 注册并编译成 EffectId
FMassEffectId UMassEffectSubsystem::RegisterEffect(const UMassEffectDefinition& Definition)
{
	if (const uint16* Existing = EffectIds.Find(&Definition))
	{
		return {*Existing};
	}
	if (CompiledTemplates.Num() >= Massbility::InvalidId)
	{
		UE_LOG(LogMassbility, Error, TEXT("Mass effect registry exhausted."));
		return {};
	}

	FMassCompiledEffectTemplate Compiled;
	if (!CompileTemplate(Definition, Compiled))
	{
		return {};
	}
	if (EffectTagIds.Contains(Compiled.EffectTag))
	{
		UE_LOG(LogMassbility, Error, TEXT("Effect tag '%s' is already registered by another definition."), *Compiled.EffectTag.ToString());
		return {};
	}
	Compiled.EffectId.Value = static_cast<uint16>(CompiledTemplates.Num());
	EffectIds.Add(&Definition, Compiled.EffectId.Value);
	EffectTagIds.Add(Compiled.EffectTag, Compiled.EffectId.Value);
	EffectDefinitions.Add(const_cast<UMassEffectDefinition*>(&Definition));
	CompiledTemplates.Add(MoveTemp(Compiled));
	return {static_cast<uint16>(CompiledTemplates.Num() - 1)};
}

FMassEffectId UMassEffectSubsystem::RegisterExecution(TSubclassOf<UMassEffectExecution> Execution)
{
    if (!Execution || Execution->HasAnyClassFlags(CLASS_Abstract)) return {};
    if (const auto* Id = ExecutionIds.Find(Execution.Get())) return {*Id};
    if (CompiledTemplates.Num() >= Massbility::InvalidId) return {};
    FMassCompiledEffectTemplate Template;
    Template.EffectId.Value = static_cast<uint16>(CompiledTemplates.Num());
    FMassEffectExecutionDefinition Entry;
    Entry.Execution = Execution;
    Template.Executions.Add(Entry);
    ExecutionIds.Add(Execution.Get(), Template.EffectId.Value);
    RegisteredExecutionClasses.Add(Execution);
    CompiledTemplates.Add(Template);
    return Template.EffectId;
}

bool UMassEffectSubsystem::PrewarmEffectForLayout(const UMassEffectDefinition& Definition, const uint16 LayoutId)
{
	const FMassEffectId EffectId = RegisterEffect(Definition);
	return EffectId.IsValid() && GetOrCreateVariant(EffectId, LayoutId) != nullptr;
}

bool UMassEffectSubsystem::QueueEffect(const FMassEntityHandle Target, const UMassEffectDefinition& Definition,
	const FMassEntityHandle Source, const float MagnitudeScale)
{
	const FMassEffectId EffectId = RegisterEffect(Definition);
	return QueueRegisteredEffect(Target, EffectId, Source, MagnitudeScale);
}

bool UMassEffectSubsystem::QueueEffectSpec(const FMassEffectSpec& Spec)
{
	// 只做入队前的轻量校验，实体相关校验延迟到 Effect Processor。
	if (!Spec.Target.IsSet() || !Spec.EffectId.IsValid() || !CompiledTemplates.IsValidIndex(Spec.EffectId.Value)
		|| !FMath::IsFinite(Spec.MagnitudeScale) || Spec.MagnitudeScale <= 0.0f
		|| !FMath::IsFinite(Spec.DurationOverrideSeconds) || !FMath::IsFinite(Spec.PeriodOverrideSeconds)
		|| Spec.DurationOverrideSeconds < -1.0f || Spec.PeriodOverrideSeconds < -1.0f
		|| Spec.ExecutionContext.Origin.ContainsNaN() || Spec.ExecutionContext.Direction.ContainsNaN()
		|| Spec.SetByCallerCount > Massbility::MaxEffectSetByCallerValues)
	{
		return false;
	}
	for (uint8 Index = 0; Index < Spec.SetByCallerCount; ++Index)
	{
		if (!Spec.SetByCallerValues[Index].DataTag.IsValid() || !FMath::IsFinite(Spec.SetByCallerValues[Index].Value))
		{
			return false;
		}
	}
    TSet<FGameplayTag> Seen;
    for (uint8 I = 0; I < Spec.SetByCallerCount; ++I)
    {
        if (Seen.Contains(Spec.SetByCallerValues[I].DataTag)) return false;
        Seen.Add(Spec.SetByCallerValues[I].DataTag);
    }
    for (const auto& Entry : CompiledTemplates[Spec.EffectId.Value].Executions)
    {
        FString Error;
        if (!Entry.Execution.GetDefaultObject()->ValidateParameters(
            MakeArrayView(Spec.SetByCallerValues.GetData(), Spec.SetByCallerCount), Error))
        { UE_LOG(LogMassbility, Warning, TEXT("Execution rejected: %s"), *Error); return false; }
    }
	PendingRequests.Add(Spec);
	return true;
}

bool UMassEffectSubsystem::QueueRegisteredEffect(const FMassEntityHandle Target, const FMassEffectId EffectId,
	const FMassEntityHandle Source, const float MagnitudeScale)
{
	FMassEffectSpec Spec;
	Spec.Target = Target;
	Spec.Source = Source;
	Spec.EffectId = EffectId;
	Spec.MagnitudeScale = MagnitudeScale;
	return QueueEffectSpec(Spec);
}

bool UMassEffectSubsystem::QueueRemoveEffect(const FMassEntityHandle Target, const FMassEffectId EffectId)
{
	if (!Target.IsSet() || !EffectId.IsValid())
	{
		return false;
	}
	PendingRemovalRequests.Add({Target, EffectId, EMassEffectRemovalMode::ByEffectId});
	return true;
}

bool UMassEffectSubsystem::QueueRemoveAllEffects(const FMassEntityHandle Target)
{
	if (!Target.IsSet())
	{
		return false;
	}
	PendingRemovalRequests.Add({Target, {}, EMassEffectRemovalMode::All});
	return true;
}

const FMassCompiledEffectTemplate* UMassEffectSubsystem::FindEffectTemplate(
	const FMassEffectId EffectId) const
{
	return EffectId.IsValid() && CompiledTemplates.IsValidIndex(EffectId.Value)
		? &CompiledTemplates[EffectId.Value] : nullptr;
}

bool UMassEffectSubsystem::FindEffectIdByTag(const FGameplayTag EffectTag,
	FMassEffectId& OutEffectId) const
{
	OutEffectId = {};
	if (const uint16* Existing = EffectTagIds.Find(EffectTag))
	{
		OutEffectId.Value = *Existing;
		return true;
	}
	return false;
}

//Effect Definition 的通用部分编译成 Template
bool UMassEffectSubsystem::CompileTemplate(const UMassEffectDefinition& Definition, FMassCompiledEffectTemplate& OutTemplate)
{
	FString Error;
	if (!MassSubsystem || !Definition.Validate(Error))
	{
		UE_LOG(LogMassbility, Error, TEXT("Invalid effect definition '%s': %s"), *Definition.GetPathName(), *Error);
		return false;
	}
	OutTemplate = {};
	OutTemplate.EffectTag = Definition.GetEffectTag();
	OutTemplate.DurationPolicy = Definition.GetDurationPolicy();
	OutTemplate.DurationTicks = OutTemplate.DurationPolicy == EMassEffectDurationPolicy::Duration
		? MassSubsystem->GetSimulationClock().SecondsToTicksCeil(Definition.GetDurationSeconds()) : 0;
	OutTemplate.PeriodTicks = MassSubsystem->GetSimulationClock().SecondsToTicksCeil(Definition.GetPeriodSeconds());
	OutTemplate.StackPolicy = Definition.GetStackPolicy();
	OutTemplate.StackLimit = FMath::Max<uint8>(1, Definition.GetStackLimit());
	OutTemplate.Modifiers = Definition.GetModifiers();
	OutTemplate.Executions = Definition.GetExecutions();
	if (!MassSubsystem->GetRuntimeTagCatalog().BuildMask(Definition.GetGrantedTags(), OutTemplate.GrantedTags, Error))
	{
		UE_LOG(LogMassbility, Error, TEXT("Could not compile granted tags for effect '%s': %s"), *Definition.GetPathName(), *Error);
		return false;
	}
	if (!MassSubsystem->GetRuntimeTagCatalog().BuildMask(Definition.GetBlockedAbilityTags(), OutTemplate.BlockedAbilityTags, Error))
	{
		UE_LOG(LogMassbility, Error, TEXT("Could not compile blocked ability tags for effect '%s': %s"), *Definition.GetPathName(), *Error);
		return false;
	}
    const auto AddParameter = [&OutTemplate, &Definition](FGameplayTag Tag, float Default) -> bool
    {
        if (!Tag.IsValid() || !FMath::IsFinite(Default)) return false;
        for (uint8 Index = 0; Index < OutTemplate.SetByCallerTagCount; ++Index)
        {
            if (OutTemplate.SetByCallerTags[Index] == Tag)
            {
                if (OutTemplate.ParameterDefaults[Index] != Default)
                {
                    UE_LOG(LogMassbility, Error, TEXT("Effect '%s' has conflicting defaults for '%s'."), *Definition.GetName(), *Tag.ToString());
                    return false;
                }
                return true;
            }
        }
        if (OutTemplate.SetByCallerTagCount >= Massbility::MaxEffectSetByCallerValues) return false;
        const uint8 Index = OutTemplate.SetByCallerTagCount++;
        OutTemplate.SetByCallerTags[Index] = Tag;
        OutTemplate.ParameterDefaults[Index] = Default;
        return true;
    };
    for (const auto& Modifier : OutTemplate.Modifiers)
        if (Modifier.MagnitudeSource == EMassEffectMagnitudeSource::SetByCaller
            && !AddParameter(Modifier.SetByCallerTag, Modifier.Magnitude)) return false;

	return true;
}

//根据 EffectId + LayoutId 添加/创建 RuntimeEffect
const FMassCompiledEffect* UMassEffectSubsystem::GetOrCreateVariant(const FMassEffectId EffectId, const uint16 LayoutId)
{
	// 为属性 Schema 创建或取得 Effect 的运行时变体。
	if (!MassSubsystem || !CompiledTemplates.IsValidIndex(EffectId.Value) || !MassSubsystem->FindCompiledLayout(LayoutId))
	{
		return nullptr;
	}
	const uint32 Key = MakeVariantKey(EffectId.Value, LayoutId);
	if (const uint16* Existing = VariantIds.Find(Key))
	{
		return CompiledVariants.IsValidIndex(*Existing) ? &CompiledVariants[*Existing] : nullptr;
	}
	if (CompiledVariants.Num() >= Massbility::InvalidId)
	{
		return nullptr;
	}

	const FMassCompiledEffectTemplate& Template = CompiledTemplates[EffectId.Value];
	FMassCompiledEffect Variant;
	Variant.EffectId = EffectId;
	Variant.VariantId = static_cast<uint16>(CompiledVariants.Num());
	Variant.LayoutId = LayoutId;
	Variant.DurationPolicy = Template.DurationPolicy;
	Variant.DurationTicks = Template.DurationTicks;
	Variant.PeriodTicks = Template.PeriodTicks;
	Variant.StackLimit = Template.StackLimit;
	Variant.StackPolicy = Template.StackPolicy;
	Variant.GrantedTags = Template.GrantedTags;
	Variant.BlockedAbilityTags = Template.BlockedAbilityTags;

	for (const FMassEffectModifierDefinition& SourceModifier : Template.Modifiers)
	{
		FMassAttributeHandle Handle;
		if (!MassSubsystem->ResolveAttributeHandle(LayoutId, SourceModifier.AttributeTag, Handle))
		{
			UE_LOG(LogMassbility, Error, TEXT("Effect '%s' references attribute '%s' missing from schema %u."),
				*Template.EffectTag.ToString(), *SourceModifier.AttributeTag.ToString(), LayoutId);
			return nullptr;
		}
		if (SourceModifier.Timing == EMassModifierTiming::Ongoing
			&& Handle.Storage == EMassAttributeStorage::Vital
			&& Handle.Index != static_cast<uint8>(EMassVitalAttribute::MoveSpeed))
		{
			UE_LOG(LogMassbility, Error, TEXT("Effect '%s' uses Ongoing on Health or MaxHealth, which is not reversible in Phase 2."), *Template.EffectTag.ToString());
			return nullptr;
		}
		FMassCompiledEffectModifier& Modifier = Variant.Modifiers[Variant.ModifierCount++];
		Modifier.Attribute = Handle;
		Modifier.Timing = SourceModifier.Timing;
		Modifier.Operation = SourceModifier.Operation;
		Modifier.Magnitude = SourceModifier.Magnitude;
		Modifier.MagnitudeSource = SourceModifier.MagnitudeSource;
		if (SourceModifier.MagnitudeSource == EMassEffectMagnitudeSource::SetByCaller)
		{
			for (uint8 TagIndex = 0; TagIndex < Template.SetByCallerTagCount; ++TagIndex)
			{
				if (Template.SetByCallerTags[TagIndex] == SourceModifier.SetByCallerTag)
				{
					Modifier.SetByCallerIndex = TagIndex;
					break;
				}
			}
			if (Modifier.SetByCallerIndex == MAX_uint8)
			{
				return nullptr;
			}
		}
	}

    for (const auto& Entry : Template.Executions)
    {
        auto& Binding = Variant.Executions[Variant.ExecutionCount++];
        Binding.Strategy = Entry.Execution.GetDefaultObject();
        Binding.LayoutId = LayoutId;
        Binding.Timing = Entry.Timing;
    }
	VariantIds.Add(Key, Variant.VariantId);
	CompiledVariants.Add(Variant);
	return &CompiledVariants.Last();
}

void UMassEffectSubsystem::FlushPendingRequests(FMassEntityManager& EntityManager, FMassExecutionContext& Context, const uint32 CurrentTick)
{
	// 按顺序应用待处理 Effect，确保同一 Tick 的结果稳定。
	for (const FMassEffectSpec& Spec : PendingRequests)
	{
		ApplyRequest(EntityManager, Context, Spec, CurrentTick);
	}
	PendingRequests.Reset();
}

void UMassEffectSubsystem::FlushRemovalRequests(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	for (const FMassEffectRemovalRequest& Request : PendingRemovalRequests)
	{
		RemoveMatchingEffects(EntityManager, Context, Request);
	}
	PendingRemovalRequests.Reset();
}

//把一个外部提交的 FMassEffectSpec，转化为对实体属性、生命值、活动 Effect 槽位以及运行时 Tag 的实际修改
bool UMassEffectSubsystem::ApplyRequest(FMassEntityManager& EntityManager, FMassExecutionContext& Context,
	const FMassEffectSpec& Spec, const uint32 CurrentTick)
{
	if (!EntityManager.IsEntityValid(Spec.Target))
	{
		return false;
	}
	FMassUnitFragment* Unit = EntityManager.GetFragmentDataPtr<FMassUnitFragment>(Spec.Target);
	FMassVitalFragment* Vitals = EntityManager.GetFragmentDataPtr<FMassVitalFragment>(Spec.Target);
	FMassAttributeFragment* Attributes = EntityManager.GetFragmentDataPtr<FMassAttributeFragment>(Spec.Target);
	FMassStateFragment* State = EntityManager.GetFragmentDataPtr<FMassStateFragment>(Spec.Target);
	FMassCombatFragment* Combat = EntityManager.GetFragmentDataPtr<FMassCombatFragment>(Spec.Target);
	FMassActiveEffectFragment* ActiveEffects = EntityManager.GetFragmentDataPtr<FMassActiveEffectFragment>(Spec.Target);
	if (!Unit || !Vitals || !Attributes || !State || !Combat || !ActiveEffects
		|| EnumHasAnyFlags(State->StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead))
	{
		return false;
	}
	const FMassCompiledEffect* Effect = GetOrCreateVariant(Spec.EffectId, Unit->AttributeLayoutId);
	if (!Effect)
	{
		return false;
	}
	const FMassCompiledEffectTemplate* Template = FindEffectTemplate(Spec.EffectId);
	if (!Template)
	{
		return false;
	}
	if ((Spec.DurationOverrideSeconds >= 0.0f && Effect->DurationPolicy != EMassEffectDurationPolicy::Duration)
		|| (Spec.PeriodOverrideSeconds >= 0.0f && Effect->PeriodTicks == 0))
	{
		return false;
	}
	const uint32 DurationTicks = Spec.DurationOverrideSeconds >= 0.0f
		? MassSubsystem->GetSimulationClock().SecondsToTicksCeil(Spec.DurationOverrideSeconds) : Effect->DurationTicks;
	const uint32 PeriodTicks = Spec.PeriodOverrideSeconds >= 0.0f
		? MassSubsystem->GetSimulationClock().SecondsToTicksCeil(Spec.PeriodOverrideSeconds) : Effect->PeriodTicks;
	if ((Effect->DurationPolicy == EMassEffectDurationPolicy::Duration && DurationTicks == 0)
		|| (Effect->PeriodTicks > 0 && PeriodTicks == 0))
	{
		return false;
	}
	TStaticArray<float, Massbility::MaxEffectSetByCallerValues> SetByCallerValues = {};
	BuildSetByCallerValues(*Template, Spec, SetByCallerValues);
	auto ExecutionContext = Spec.ExecutionContext;
    ExecutionContext.ParameterCount = Spec.SetByCallerCount;
    for (uint8 I = 0; I < Spec.SetByCallerCount; ++I)
    {
        ExecutionContext.ParameterTags[I] = Spec.SetByCallerValues[I].DataTag;
        ExecutionContext.ParameterValues[I] = Spec.SetByCallerValues[I].Value;
    }
    const uint8 SetByCallerValueMask = MakeSetByCallerMask(Template->SetByCallerTagCount);

	if (Effect->DurationPolicy == EMassEffectDurationPolicy::Instant)
	{
		const float PreviousMaxHealth = Vitals->MaxHealth;
		const float PreviousHealth = Vitals->Health;
		const bool bApplied = ApplyEvaluation(*Effect, EMassModifierTiming::Instant, Spec.MagnitudeScale, Spec.MagnitudeScale,
			SetByCallerValueMask, SetByCallerValues, *Unit, *Vitals, *Attributes, Spec.Source, Spec.Target, ExecutionContext, CurrentTick, &EntityManager);
		CombatSubsystem->RecordAppliedDamage(Spec.Target, *Combat, Spec.Source, Spec.EffectId,
			PreviousHealth - Vitals->Health, Vitals->Health <= 0.0f, CurrentTick, Vitals->Health, Vitals->MaxHealth, PreviousMaxHealth);
		return bApplied;
	}

	FMassActiveEffectSlot* ExistingSlot = nullptr;
	FMassActiveEffectSlot* EmptySlot = nullptr;
	for (FMassActiveEffectSlot& Slot : ActiveEffects->Slots)
	{
		if (Slot.IsActive() && Slot.EffectId == Spec.EffectId)
		{
			ExistingSlot = &Slot;
			break;
		}
		if (!Slot.IsActive() && !EmptySlot)
		{
			EmptySlot = &Slot;
		}
	}

	if (ExistingSlot)
	{
		if (Effect->StackPolicy == EMassEffectStackPolicy::Reject)
		{
			return false;
		}
		const float PreviousMaxHealth = Vitals->MaxHealth;
		const float PreviousHealth = Vitals->Health;
		if (!ApplyEvaluation(*Effect, EMassModifierTiming::Instant, Spec.MagnitudeScale, Spec.MagnitudeScale,
			SetByCallerValueMask, SetByCallerValues, *Unit, *Vitals, *Attributes, Spec.Source, Spec.Target, ExecutionContext, CurrentTick, &EntityManager)) { return false; }
		CombatSubsystem->RecordAppliedDamage(Spec.Target, *Combat, Spec.Source, Spec.EffectId,
			PreviousHealth - Vitals->Health, Vitals->Health <= 0.0f, CurrentTick, Vitals->Health, Vitals->MaxHealth, PreviousMaxHealth);
		if (Effect->StackPolicy == EMassEffectStackPolicy::AddStack && ExistingSlot->StackCount < Effect->StackLimit)
		{
			ApplyModifiers(*Effect, EMassModifierTiming::Ongoing, Spec.MagnitudeScale, Spec.MagnitudeScale,
				SetByCallerValueMask, SetByCallerValues, *Unit, *Vitals, *Attributes);
			++ExistingSlot->StackCount;
			ExistingSlot->StackMagnitudeSum += Spec.MagnitudeScale;
			for (uint8 Index = 0; Index < Template->SetByCallerTagCount; ++Index)
			{
				ExistingSlot->SetByCallerValueSums[Index] += SetByCallerValues[Index] * Spec.MagnitudeScale;
			}
		}
		ExistingSlot->ExpireTick = Effect->DurationPolicy == EMassEffectDurationPolicy::Duration
			? CurrentTick + DurationTicks : 0;
		if (Spec.PeriodOverrideSeconds >= 0.0f)
		{
			ExistingSlot->PeriodTicks = PeriodTicks;
			ExistingSlot->NextPeriodicTick = CurrentTick + PeriodTicks;
		}
		return true;
	}
	if (!EmptySlot)
	{
		return false;
	}

	const float PreviousMaxHealth = Vitals->MaxHealth;
	const float PreviousHealth = Vitals->Health;
	if (!ApplyEvaluation(*Effect, EMassModifierTiming::Instant, Spec.MagnitudeScale, Spec.MagnitudeScale,
		SetByCallerValueMask, SetByCallerValues, *Unit, *Vitals, *Attributes, Spec.Source, Spec.Target, ExecutionContext, CurrentTick, &EntityManager)) { return false; }
	CombatSubsystem->RecordAppliedDamage(Spec.Target, *Combat, Spec.Source, Spec.EffectId,
		PreviousHealth - Vitals->Health, Vitals->Health <= 0.0f, CurrentTick, Vitals->Health, Vitals->MaxHealth, PreviousMaxHealth);
	ApplyModifiers(*Effect, EMassModifierTiming::Ongoing, Spec.MagnitudeScale, Spec.MagnitudeScale,
		SetByCallerValueMask, SetByCallerValues, *Unit, *Vitals, *Attributes);
	EmptySlot->Source = Spec.Source;
	EmptySlot->ExecutionContext = ExecutionContext;
    for (uint8 I = 0; I < EmptySlot->ExecutionContext.ParameterCount; ++I)
        EmptySlot->ExecutionContext.ParameterValues[I] *= Spec.MagnitudeScale;
	EmptySlot->EffectId = Spec.EffectId;
	EmptySlot->VariantId = Effect->VariantId;
	EmptySlot->StackCount = 1;
	EmptySlot->ExpireTick = Effect->DurationPolicy == EMassEffectDurationPolicy::Duration
		? CurrentTick + DurationTicks : 0;
	EmptySlot->PeriodTicks = PeriodTicks;
	EmptySlot->NextPeriodicTick = PeriodTicks > 0 ? CurrentTick + PeriodTicks : 0;
	EmptySlot->StackMagnitudeSum = Spec.MagnitudeScale;
	EmptySlot->SetByCallerValueMask = SetByCallerValueMask;
	for (uint8 Index = 0; Index < Template->SetByCallerTagCount; ++Index)
	{
		EmptySlot->SetByCallerValueSums[Index] = SetByCallerValues[Index] * Spec.MagnitudeScale;
	}
	if (ActiveEffects->ActiveEffectCount++ == 0)
	{
		Context.Defer().AddTag<FMassHasActiveEffectsTag>(Spec.Target);
	}
	RebuildEffectTags(*State, *ActiveEffects);
	MassSubsystem->RebuildRuntimeTags(Spec.Target);
	return true;
}

bool UMassEffectSubsystem::RemoveMatchingEffects(FMassEntityManager& EntityManager, FMassExecutionContext& Context,
	const FMassEffectRemovalRequest& Request)
{
	if (!EntityManager.IsEntityValid(Request.Target))
	{
		return false;
	}
	FMassUnitFragment* Unit = EntityManager.GetFragmentDataPtr<FMassUnitFragment>(Request.Target);
	FMassVitalFragment* Vitals = EntityManager.GetFragmentDataPtr<FMassVitalFragment>(Request.Target);
	FMassAttributeFragment* Attributes = EntityManager.GetFragmentDataPtr<FMassAttributeFragment>(Request.Target);
	FMassStateFragment* State = EntityManager.GetFragmentDataPtr<FMassStateFragment>(Request.Target);
	FMassActiveEffectFragment* ActiveEffects = EntityManager.GetFragmentDataPtr<FMassActiveEffectFragment>(Request.Target);
	if (!Unit || !Vitals || !Attributes || !State || !ActiveEffects)
	{
		return false;
	}
	bool bRemoved = false;
	for (FMassActiveEffectSlot& Slot : ActiveEffects->Slots)
	{
		if (!Slot.IsActive() || (Request.Mode == EMassEffectRemovalMode::ByEffectId && !(Slot.EffectId == Request.EffectId)))
		{
			continue;
		}
		if (CompiledVariants.IsValidIndex(Slot.VariantId))
		{
			ApplyModifiers(CompiledVariants[Slot.VariantId], EMassModifierTiming::Ongoing,
				-Slot.StackMagnitudeSum, -1.0f, Slot.SetByCallerValueMask, Slot.SetByCallerValueSums,
				*Unit, *Vitals, *Attributes);
		}
		Slot.Reset();
		if (ActiveEffects->ActiveEffectCount > 0)
		{
			--ActiveEffects->ActiveEffectCount;
		}
		bRemoved = true;
	}
	if (bRemoved)
	{
		RebuildEffectTags(*State, *ActiveEffects);
		MassSubsystem->RebuildRuntimeTags(Request.Target);
		if (ActiveEffects->ActiveEffectCount == 0)
		{
			Context.Defer().RemoveTag<FMassHasActiveEffectsTag>(Request.Target);
		}
	}
	return bRemoved;
}

void UMassEffectSubsystem::TickEntity(const FMassEntityHandle Entity, FMassExecutionContext& Context, const uint32 CurrentTick,
	const FMassUnitFragment& Unit, FMassVitalFragment& Vitals, FMassAttributeFragment& Attributes,
	FMassStateFragment& State, FMassCombatFragment& Combat, FMassActiveEffectFragment& ActiveEffects)
{
	bool bEffectsChanged = false;
	for (FMassActiveEffectSlot& Slot : ActiveEffects.Slots)
	{
		if (!Slot.IsActive() || !CompiledVariants.IsValidIndex(Slot.VariantId))
		{
			continue;
		}
		const FMassCompiledEffect& Effect = CompiledVariants[Slot.VariantId];
        if (Effect.ExecutionCount > 0 && Slot.PeriodTicks > 0)
        {
            uint32 Processed = 0;
            while (FMassSimulationClock::HasReached(CurrentTick, Slot.NextPeriodicTick)
                && (Effect.DurationPolicy != EMassEffectDurationPolicy::Duration
                    || !FMassSimulationClock::HasReached(Slot.NextPeriodicTick, Slot.ExpireTick)) && Processed < 64)
            {
                const float PreviousMaxHealth = Vitals.MaxHealth;
                const float PreviousHealth = Vitals.Health;
                const bool bApplied = ApplyEvaluation(Effect, EMassModifierTiming::Periodic, Slot.StackMagnitudeSum, 1.0f,
                    Slot.SetByCallerValueMask, Slot.SetByCallerValueSums, Unit, Vitals, Attributes,
                    Slot.Source, Entity, Slot.ExecutionContext, Slot.NextPeriodicTick, &Context.GetEntityManagerChecked());
                if (!bApplied)
                    UE_LOG(LogMassbility, Warning, TEXT("Periodic execution failed for Effect %u."), Slot.EffectId.Value);
                CombatSubsystem->RecordAppliedDamage(Entity, Combat, Slot.Source, Slot.EffectId,
                    PreviousHealth - Vitals.Health, Vitals.Health <= 0, CurrentTick, Vitals.Health, Vitals.MaxHealth, PreviousMaxHealth);
                Slot.NextPeriodicTick += Slot.PeriodTicks;
                ++Processed;
            }
            if (Processed == 64 && FMassSimulationClock::HasReached(CurrentTick, Slot.NextPeriodicTick)
                && (Effect.DurationPolicy != EMassEffectDurationPolicy::Duration
                    || !FMassSimulationClock::HasReached(Slot.NextPeriodicTick, Slot.ExpireTick))) continue;
        }
		if (Effect.DurationPolicy == EMassEffectDurationPolicy::Duration
			&& FMassSimulationClock::HasReached(CurrentTick, Slot.ExpireTick))
		{
			ApplyModifiers(Effect, EMassModifierTiming::Ongoing,
				-Slot.StackMagnitudeSum, -1.0f, Slot.SetByCallerValueMask, Slot.SetByCallerValueSums,
				Unit, Vitals, Attributes);
			Slot.Reset();
			if (ActiveEffects.ActiveEffectCount > 0)
			{
				--ActiveEffects.ActiveEffectCount;
			}
			bEffectsChanged = true;
			continue;
		}
		if (Effect.ExecutionCount == 0 && Slot.PeriodTicks > 0 && FMassSimulationClock::HasReached(CurrentTick, Slot.NextPeriodicTick))
		{
			const uint32 DueCount = 1 + (CurrentTick - Slot.NextPeriodicTick) / Slot.PeriodTicks;
			const float PreviousMaxHealth = Vitals.MaxHealth;
			const float PreviousHealth = Vitals.Health;
			ApplyEvaluation(Effect, EMassModifierTiming::Periodic,
				Slot.StackMagnitudeSum * static_cast<float>(DueCount), static_cast<float>(DueCount),
				Slot.SetByCallerValueMask, Slot.SetByCallerValueSums, Unit, Vitals, Attributes,
				Slot.Source, Entity, Slot.ExecutionContext, CurrentTick, &Context.GetEntityManagerChecked());
			CombatSubsystem->RecordAppliedDamage(Entity, Combat, Slot.Source, Slot.EffectId,
				PreviousHealth - Vitals.Health, Vitals.Health <= 0.0f, CurrentTick, Vitals.Health, Vitals.MaxHealth, PreviousMaxHealth);
			Slot.NextPeriodicTick += DueCount * Slot.PeriodTicks;
		}
	}
	if (bEffectsChanged)
	{
		RebuildEffectTags(State, ActiveEffects);
		FMassTagMask StateMask;
		MassSubsystem->BuildStateMask(State.StateFlags, StateMask);
		State.RuntimeTags = State.BaseTags;
		State.RuntimeTags.Append(StateMask);
		State.RuntimeTags.Append(State.EffectTags);
		if (ActiveEffects.ActiveEffectCount == 0)
		{
			Context.Defer().RemoveTag<FMassHasActiveEffectsTag>(Entity);
		}
	}
}

void UMassEffectSubsystem::RebuildEffectTags(FMassStateFragment& State, const FMassActiveEffectFragment& ActiveEffects) const
{
	// 根据当前存活 Effect 重新计算阻塞能力和运行时效果 Tag
	State.EffectTags.Reset();
	State.EffectBlockedAbilityTags.Reset();
	for (const FMassActiveEffectSlot& Slot : ActiveEffects.Slots)
	{
		if (Slot.IsActive() && CompiledVariants.IsValidIndex(Slot.VariantId))
		{
			State.EffectTags.Append(CompiledVariants[Slot.VariantId].GrantedTags);
			State.EffectBlockedAbilityTags.Append(CompiledVariants[Slot.VariantId].BlockedAbilityTags);
		}
	}
}

bool UMassEffectSubsystem::ApplyModifiers(const FMassCompiledEffect& Effect, const EMassModifierTiming Timing,
	const float ConstantScale, const float SetByCallerScale, const uint8 SetByCallerValueMask,
	const TStaticArray<float, Massbility::MaxEffectSetByCallerValues>& SetByCallerValues,
	const FMassUnitFragment& Unit, FMassVitalFragment& Vitals,
	FMassAttributeFragment& Attributes) const
{
	const FMassCompiledAttributeLayout* Schema = MassSubsystem->FindCompiledLayout(Unit.AttributeLayoutId);
	if (!Schema)
	{
		return false;
	}
	bool bApplied = false;
	for (uint8 Index = 0; Index < Effect.ModifierCount; ++Index)
	{
		const FMassCompiledEffectModifier& Modifier = Effect.Modifiers[Index];
		if (Modifier.Timing != Timing || Modifier.Operation != EMassModifierOp::Add)
		{
			continue;
		}
		const float Delta = Modifier.MagnitudeSource == EMassEffectMagnitudeSource::SetByCaller
			&& Modifier.SetByCallerIndex < Massbility::MaxEffectSetByCallerValues
			&& (SetByCallerValueMask & (1u << Modifier.SetByCallerIndex)) != 0
			? SetByCallerValues[Modifier.SetByCallerIndex] * SetByCallerScale
			: Modifier.Magnitude * ConstantScale;
		if (Timing == EMassModifierTiming::Ongoing)
		{
			if (Modifier.Attribute.Storage == EMassAttributeStorage::Vital)
			{
				Vitals.MoveSpeed += Delta;
				bApplied = true;
			}
			else if (Modifier.Attribute.Index < Attributes.AttributeCount)
			{
				Attributes.Values[Modifier.Attribute.Index] += Delta;
				bApplied = true;
			}
		}
		else
		{
			float Previous = 0;
			if (!FMassAttributeAccess::GetResolved(*Schema, Vitals, Attributes, Modifier.Attribute, Previous)
				|| !FMath::IsFinite(Previous + Delta)
				|| !FMassAttributeAccess::AddResolved(*Schema, Vitals, Attributes, Modifier.Attribute, Delta)) return false;
			bApplied = true;
		}
	}
	return true;
}

bool UMassEffectSubsystem::ApplyEvaluation(const FMassCompiledEffect& Effect, EMassModifierTiming Timing,
    float ConstantScale, float ParameterScale, uint8 ParameterMask,
    const TStaticArray<float, Massbility::MaxEffectSetByCallerValues>& Values,
    const FMassUnitFragment& Unit, FMassVitalFragment& Vitals, FMassAttributeFragment& Attributes,
    FMassEntityHandle Source, FMassEntityHandle Target, const FMassEffectExecutionContext& ExecutionContext,
    uint32 CurrentTick, const FMassEntityManager* EntityManager) const
{
    const auto* Layout = MassSubsystem->FindCompiledLayout(Unit.AttributeLayoutId);
    if (!Layout || Effect.LayoutId != Unit.AttributeLayoutId) return false;
    auto NewVitals = Vitals;
    auto NewAttributes = Attributes;
    if (!ApplyModifiers(Effect, Timing, ConstantScale, ParameterScale, ParameterMask, Values, Unit, NewVitals, NewAttributes)) return false;
    const auto ExecutionTiming = Timing == EMassModifierTiming::Periodic ? EMassExecutionTiming::Periodic : EMassExecutionTiming::OnApplication;
    for (uint8 Index = 0; Index < Effect.ExecutionCount; ++Index)
    {
        const auto& Binding = Effect.Executions[Index];
        if (Binding.Timing != ExecutionTiming) continue;
        FMassExecutionParameters Input{Binding, *Layout, NewVitals, NewAttributes};
        Input.ExternalAttributeReader = &ExternalAttributeReader;
        Input.Runtime = MassSubsystem;
        Input.Source = Source;
        Input.Target = Target;
        Input.Context = ExecutionContext;
        Input.CurrentTick = CurrentTick;
        Input.ParameterScale = ParameterScale;
        FMassExecutionResult Result;
        if (!Binding.Strategy || !Binding.Strategy->Execute(Input, Result)
            || !Result.Commit(*MassSubsystem, *Layout, NewVitals, NewAttributes)) return false;
    }
    if (EntityManager && EntityManager->IsEntityValid(Target)
        && FMassEntityView(*EntityManager, Target).HasTag<FMassAgentHealthDisabledTag>())
    {
        NewVitals.Health = Vitals.Health;
        NewVitals.MaxHealth = Vitals.MaxHealth;
    }
    Vitals = NewVitals;
    Attributes = NewAttributes;
    return true;
}
