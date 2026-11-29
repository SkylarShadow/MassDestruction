// Copyright MassDestruction. All Rights Reserved.

#include "Ability/MassAbilitySubsystem.h"

#include "Ability/MassAbilityDefinition.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Effect/MassEffectDefinition.h"
#include "Effect/MassEffectSubsystem.h"
#include "Engine/Engine.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "External/MassExternalTargetFragments.h"
#include "External/MassExternalTargetSubsystem.h"
#include "Mass/EntityFragments.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "Mass.h"
#include "Output/MassOutputSubsystem.h"
#include "Targeting/MassSpatialSubsystem.h"

EMassOutputRelationPolicy UMassAbilitySubsystem::ResolveOutputRelation(EMassAbilityHitTargetPolicy HitPolicy, EMassAbilityTargetPolicy ActivationPolicy)
{
	if (HitPolicy == EMassAbilityHitTargetPolicy::Self)
	{
		return EMassOutputRelationPolicy::Self;
	}
	if (HitPolicy == EMassAbilityHitTargetPolicy::LockedTarget)
	{
		if (ActivationPolicy == EMassAbilityTargetPolicy::Self)
		{
			return EMassOutputRelationPolicy::Self;
		}
		if (ActivationPolicy == EMassAbilityTargetPolicy::ExplicitTarget)
		{
			return EMassOutputRelationPolicy::SelfOrHostile;
		}
	}
	return EMassOutputRelationPolicy::Hostile;
}

/** Returns whether the same activation should remain active. The deadline is exclusive. */
bool UMassAbilitySubsystem::AdvanceTimedEvents(FMassAbilityFragment& State, const FMassCompiledAbility& Ability,
	uint32 CurrentTick, TFunctionRef<bool(uint8)> FireEvent)
{
	const uint32 InstanceId = State.ActiveInstanceId;
	if (InstanceId == 0 || FMassSimulationClock::HasReached(CurrentTick, State.ActiveEndTick))
	{
		return false;
	}
	for (uint8 Index = 0; Index < Ability.EventCount; ++Index)
	{
		const FMassCompiledAbilityEvent& Event = Ability.Events[Index];
		if (Event.Trigger == EMassAbilityEventTrigger::AfterSimulationTime
			&& FMassSimulationClock::HasReached(CurrentTick, State.ActiveStartTick + Event.DelayTicks))
		{
			if (!FireEvent(Index) || State.ActiveInstanceId != InstanceId)
			{
				return false;
			}
		}
	}
	return Ability.EndEventTag.IsValid() || State.FiredEventMask != ((1u << Ability.EventCount) - 1u);
}

void UMassAbilitySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EntitySubsystem = Collection.InitializeDependency<UMassEntitySubsystem>();
	MassSubsystem = Collection.InitializeDependency<UMassRuntimeSubsystem>(); //模拟 Tick、运行时 Tag Catalog
	EffectSubsystem = Collection.InitializeDependency<UMassEffectSubsystem>();  //把 Effect DataAsset 编译/注册为 EffectId
	ExternalTargetSubsystem = Collection.InitializeDependency<UMassExternalTargetSubsystem>(); //验证外部 Actor/GAS 代理目标
	OutputSubsystem = Collection.InitializeDependency<UMassOutputSubsystem>();//能力最终输出的统一投递端
	PendingRequests.Reserve(256);
	PendingEvents.Reserve(64);
	ActiveEntities.Reserve(256);
}

void UMassAbilitySubsystem::Deinitialize()
{
	PendingRequests.Reset();
	PendingEvents.Reset();
	ActiveEntities.Reset();
	NextInstanceId = 1;
	LastProcessedActiveTick = MAX_uint32;
	CompiledLoadouts.Reset();
	LoadoutIds.Reset();
	CompiledAbilities.Reset();
	AbilityTagIds.Reset();
	AbilityIds.Reset();
	AbilityDefinitions.Reset();
	Stats = {};
	OutputSubsystem = nullptr;
	ExternalTargetSubsystem = nullptr;
	EffectSubsystem = nullptr;
	MassSubsystem = nullptr;
	EntitySubsystem = nullptr;
	Super::Deinitialize();
}

bool UMassAbilitySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

UMassAbilitySubsystem* UMassAbilitySubsystem::Get(const UObject* WorldContextObject)
{
	if (!GEngine || !WorldContextObject)
	{
		return nullptr;
	}
	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		return World->GetSubsystem<UMassAbilitySubsystem>();
	}
	return nullptr;
}

//把一个 UMassAbilityDefinition 编译并登记为轻量运行时能力。
FMassAbilityId UMassAbilitySubsystem::RegisterAbility(const UMassAbilityDefinition& Definition)
{
	// 将资产编译成紧凑运行时数据，并用 Definition 指针避免重复注册。
	// Ability 只编译一次；后续通过 Definition 指针复用已有 ID。
	if (const uint16* Existing = AbilityIds.Find(&Definition)) //如果Definition已注册,复用原来的 AbilityId
	{
		return {*Existing}; 
	}
	if (CompiledAbilities.Num() >= Massbility::InvalidId) //iD表是否耗尽
	{
		UE_LOG(LogMassbility, Error, TEXT("Mass ability registry exhausted."));
		return {};
	}

	FMassCompiledAbility Compiled;
	if (!CompileAbility(Definition, Compiled)) //把 DataAsset 转为紧凑结构
	{
		return {};
	}
	if (AbilityTagIds.Contains(Compiled.AbilityTag))    //AbilityTag全局唯一；两个不同能力不能有同一个主 Tag
	{
		UE_LOG(LogMassbility, Error, TEXT("Ability tag '%s' is already registered by another definition."), *Compiled.AbilityTag.ToString());
		return {};
	}
	Compiled.AbilityId.Value = static_cast<uint16>(CompiledAbilities.Num());
    // 写入下面四张表
	AbilityIds.Add(&Definition, Compiled.AbilityId.Value);
	AbilityTagIds.Add(Compiled.AbilityTag, Compiled.AbilityId.Value);
	AbilityDefinitions.Add(const_cast<UMassAbilityDefinition*>(&Definition));
	CompiledAbilities.Add(Compiled);
	return Compiled.AbilityId;
}
//把UnitDefinition 中的能力数组编译成“能力栏”
bool UMassAbilitySubsystem::RegisterLoadout(const UMassUnitDefinition& UnitDefinition, uint16& OutLoadoutId)
{
	if (const uint16* Existing = LoadoutIds.Find(&UnitDefinition))//同registerAbility 处理，注册了直接复用
	{
		OutLoadoutId = *Existing;
		return true;
	}
	// Loadout 是 Unit Definition 的能力列表快照，实体运行时只保存 LoadoutId。
	const TArray<TObjectPtr<UMassAbilityDefinition>>& Definitions = UnitDefinition.GetAbilities();
	if (Definitions.Num() > Massbility::MaxAbilitiesPerUnit || CompiledLoadouts.Num() >= Massbility::InvalidId)//校验数量 同上
	{
		UE_LOG(LogMassbility, Error, TEXT("Unit '%s' has too many abilities or the loadout registry is exhausted."), *UnitDefinition.GetPathName());
		return false;
	}

	FMassCompiledAbilityLoadout Loadout;
	Loadout.LoadoutId = static_cast<uint16>(CompiledLoadouts.Num());
	for (UMassAbilityDefinition* Definition : Definitions)  //遍历AbilityDefinition
	{
		if (!Definition)
		{
			UE_LOG(LogMassbility, Error, TEXT("Unit '%s' contains a null ability."), *UnitDefinition.GetPathName());
			return false;
		}
		const FMassAbilityId AbilityId = RegisterAbility(*Definition);// 注册或复用能力
		const FMassCompiledAbility* Ability = FindAbility(AbilityId);
		if (!Ability)
		{
			return false;
		}
		Loadout.AbilityIds[Loadout.AbilityCount++] = AbilityId;
		// 对所有 CurrentTarget 能力计算最大射程，存入 MaxTargetRange，用于记录单位最远能打到多远，可避免目标查询找得过近(Self 和特定目标不参与这个统计)
		if (Ability->TargetPolicy == EMassAbilityTargetPolicy::CurrentTarget)
		{
			Loadout.MaxTargetRange = FMath::Max(Loadout.MaxTargetRange, FMath::Sqrt(Ability->RangeSquared));
		}
	}
	OutLoadoutId = Loadout.LoadoutId;
	CompiledLoadouts.Add(Loadout);
	LoadoutIds.Add(&UnitDefinition, OutLoadoutId);
	return true;
}

bool UMassAbilitySubsystem::QueueAbility(const FMassEntityHandle Source, const uint8 AbilitySlot,
	const FMassEntityHandle ExplicitTarget, const float MagnitudeScale)
{
    // 只做轻量参数检查
    // Source Handle 已设置
    // MagnitudeScale 为有限正数 TODO: 是否允许为负数？
	if (!Source.IsSet() || !FMath::IsFinite(MagnitudeScale) || MagnitudeScale <= 0.0f)
	{
		return false;
	}
	// ；实体、槽位、状态、目标和队伍检查延迟到 FlushRequests。
	PendingRequests.Add({Source, ExplicitTarget, AbilitySlot, MagnitudeScale});
	return true;
}

uint32 UMassAbilitySubsystem::QueueTrackedAbility(FMassEntityHandle Source, uint8 AbilitySlot, FMassEntityHandle ExplicitTarget)
{
	if (!IsInGameThread() || !EntitySubsystem) return 0;
	FMassEntityManager& Manager = EntitySubsystem->GetMutableEntityManager();
	FMassAbilityFragment* State = Manager.IsEntityValid(Source) ? Manager.GetFragmentDataPtr<FMassAbilityFragment>(Source) : nullptr;
	if (!State || State->TrackedRequestId != 0) return 0;
	uint32 Id = NextRequestId++;
	if (Id == 0) Id = NextRequestId++;
	State->TrackedRequestId = Id;
	State->TrackedInstanceId = 0;
	State->RequestStatus = EMassAbilityRequestStatus::Pending;
	State->RequestFailure = EMassAbilityFailure::None;
	PendingRequests.Add({Source, ExplicitTarget, AbilitySlot, 1.0f, Id});
	return Id;
}

EMassAbilityRequestStatus UMassAbilitySubsystem::GetRequestStatus(FMassEntityHandle Source, uint32 RequestId) const
{
	if (!EntitySubsystem || RequestId == 0) return EMassAbilityRequestStatus::None;
	const FMassEntityManager& Manager = EntitySubsystem->GetEntityManager();
	const FMassAbilityFragment* State = Manager.IsEntityValid(Source) ? Manager.GetFragmentDataPtr<FMassAbilityFragment>(Source) : nullptr;
	return State && State->TrackedRequestId == RequestId ? State->RequestStatus : EMassAbilityRequestStatus::None;
}

void UMassAbilitySubsystem::ReleaseTrackedRequest(FMassEntityHandle Source, uint32 RequestId)
{
	if (!EntitySubsystem || RequestId == 0) return;
	FMassEntityManager& Manager = EntitySubsystem->GetMutableEntityManager();
	FMassAbilityFragment* State = Manager.IsEntityValid(Source) ? Manager.GetFragmentDataPtr<FMassAbilityFragment>(Source) : nullptr;
	if (State && State->TrackedRequestId == RequestId)
	{
		State->TrackedRequestId = 0;
		State->TrackedInstanceId = 0;
		State->RequestStatus = EMassAbilityRequestStatus::None;
	}
}

bool UMassAbilitySubsystem::QueueAbilityEvent(const FMassEntityHandle Source, const uint32 InstanceId, const FGameplayTag EventTag)
{
	if (!IsInGameThread() || !Source.IsSet() || InstanceId == 0 || !EventTag.IsValid() || !EntitySubsystem)
	{
		return false;
	}
	FMassEntityManager& Manager = EntitySubsystem->GetMutableEntityManager();
	const FMassAbilityFragment* State = Manager.IsEntityValid(Source)
		? Manager.GetFragmentDataPtr<FMassAbilityFragment>(Source) : nullptr;
	if (!State || State->ActiveInstanceId != InstanceId
		|| PendingEvents.Num() >= Massbility::MaxPendingAbilityEvents)
	{
		return false;
	}
	PendingEvents.Add({Source, InstanceId, EventTag});
	return true;
}

uint32 UMassAbilitySubsystem::GetActiveInstanceId(const FMassEntityHandle Source) const
{
	if (!EntitySubsystem)
	{
		return 0;
	}
	FMassEntityManager& Manager = EntitySubsystem->GetMutableEntityManager();
	const FMassAbilityFragment* State = Manager.IsEntityValid(Source)
		? Manager.GetFragmentDataPtr<FMassAbilityFragment>(Source) : nullptr;
	return State ? State->ActiveInstanceId : 0;
}

//按 ID从 CompiledAbilities 中取能力
const FMassCompiledAbility* UMassAbilitySubsystem::FindAbility(const FMassAbilityId AbilityId) const
{
	return AbilityId.IsValid() && CompiledAbilities.IsValidIndex(AbilityId.Value) ? &CompiledAbilities[AbilityId.Value] : nullptr;
}

//安全地按 ID 取单位能力栏
const FMassCompiledAbilityLoadout* UMassAbilitySubsystem::FindLoadout(const uint16 LoadoutId) const
{
	return CompiledLoadouts.IsValidIndex(LoadoutId) ? &CompiledLoadouts[LoadoutId] : nullptr;
}

// 把秒数、GameplayTag 和输出定义转换为 Tick、TagMask 与 OutputId。
bool UMassAbilitySubsystem::CompileAbility(const UMassAbilityDefinition& Definition, FMassCompiledAbility& OutAbility)
{
	FString Error;
	if (!MassSubsystem || !EffectSubsystem || !OutputSubsystem || !Definition.Validate(Error))
	{
		UE_LOG(LogMassbility, Error, TEXT("Invalid ability definition '%s': %s"), *Definition.GetPathName(), *Error);
		return false;
	}
	OutAbility = {};
	OutAbility.AbilityTag = Definition.GetAbilityTag();
	FGameplayTagContainer EffectiveAbilityTags = Definition.GetAbilityTags();
	EffectiveAbilityTags.AddTag(Definition.GetAbilityTag());
    
	OutAbility.CooldownTicks = MassSubsystem->GetSimulationClock().SecondsToTicksCeil(Definition.GetCooldownSeconds());//Tick转换
	OutAbility.MaxDurationTicks = MassSubsystem->GetSimulationClock().SecondsToTicksCeil(Definition.GetMaxDurationSeconds());
	OutAbility.EndEventTag = Definition.GetEndEventTag();
	OutAbility.bAllowAutomaticActivation = Definition.AllowsAutomaticActivation();
	OutAbility.TargetPolicy = Definition.GetTargetPolicy();
	OutAbility.RangeSquared = FMath::Square(Definition.GetRange());
	OutAbility.bUse2DDistance = Definition.Uses2DDistance();
    
	const FMassCompiledRuntimeTagCatalog& Catalog = MassSubsystem->GetRuntimeTagCatalog();
	if (!Catalog.BuildMask(EffectiveAbilityTags, OutAbility.AbilityTags, Error)
		|| !Catalog.BuildMask(Definition.GetRequiredOwnerTags(), OutAbility.RequiredOwnerTags, Error)
		|| !Catalog.BuildMask(Definition.GetBlockedOwnerTags(), OutAbility.BlockedOwnerTags, Error)
		|| !Catalog.BuildMask(Definition.GetRequiredTargetTags(), OutAbility.RequiredTargetTags, Error)
		|| !Catalog.BuildMask(Definition.GetBlockedTargetTags(), OutAbility.BlockedTargetTags, Error))
	{
		UE_LOG(LogMassbility, Error, TEXT("Could not compile tags for ability '%s': %s"), *Definition.GetPathName(), *Error);
		return false;
	}
	const EMassOutputRelationPolicy LegacyRelation = OutAbility.TargetPolicy == EMassAbilityTargetPolicy::Self
		? EMassOutputRelationPolicy::Self
		: (OutAbility.TargetPolicy == EMassAbilityTargetPolicy::ExplicitTarget
			? EMassOutputRelationPolicy::SelfOrHostile : EMassOutputRelationPolicy::Hostile);
	if (!CompileOutputs(Definition.GetOutputs(), OutAbility, LegacyRelation,
		OutAbility.OutputIds, OutAbility.OutputCount))
	{
		return false;
	}
	for (const FMassAbilityEventDefinition& SourceEvent : Definition.GetEvents())
	{
		FMassCompiledAbilityEvent& Event = OutAbility.Events[OutAbility.EventCount++];
		Event.EventTag = SourceEvent.EventTag;
		Event.Trigger = SourceEvent.Trigger;
		Event.DelayTicks = MassSubsystem->GetSimulationClock().SecondsToTicksCeil(SourceEvent.DelaySeconds);
		if (Event.Trigger == EMassAbilityEventTrigger::AfterSimulationTime && Event.DelayTicks >= OutAbility.MaxDurationTicks)
		{
			UE_LOG(LogMassbility, Error, TEXT("Ability '%s' has an event at or beyond its deadline after tick quantization."), *Definition.GetPathName());
			return false;
		}
		const UMassAbilityAction_ApplyOutputs* Action = CastChecked<UMassAbilityAction_ApplyOutputs>(SourceEvent.Action);
		Event.HitTargetPolicy = Action->GetHitTargetPolicy();
		const EMassOutputRelationPolicy Relation = ResolveOutputRelation(
			Event.HitTargetPolicy, OutAbility.TargetPolicy);
		if (!CompileOutputs(Action->GetOutputs(), OutAbility, Relation, Event.OutputIds, Event.OutputCount))
		{
			return false;
		}
	}
	return true;
}

bool UMassAbilitySubsystem::CompileOutputs(const TArray<FMassAbilityOutputDefinition>& SourceOutputs,
	const FMassCompiledAbility& Ability, const EMassOutputRelationPolicy RelationPolicy,
	TStaticArray<FMassOutputId, Massbility::MaxAbilityOutputs>& OutIds, uint8& OutCount)
{
	// Output definitions are registered once; entities retain only compact IDs.
	for (const FMassAbilityOutputDefinition& SourceOutput : SourceOutputs)
	{
		FMassOutputRegistration Output;
		Output.MagnitudeScale = SourceOutput.MagnitudeScale;
		Output.SetByCallerCount = static_cast<uint8>(SourceOutput.SetByCallerValues.Num());
		for (uint8 ValueIndex = 0; ValueIndex < Output.SetByCallerCount; ++ValueIndex)
		{
			Output.SetByCallerValues[ValueIndex] = SourceOutput.SetByCallerValues[ValueIndex];
		}
		Output.SemanticTag = SourceOutput.SemanticTag;
		Output.RequiredTargetTags = Ability.RequiredTargetTags;
		Output.BlockedTargetTags = Ability.BlockedTargetTags;
		Output.RelationPolicy = RelationPolicy;
		Output.bRequireTargetable = RelationPolicy != EMassOutputRelationPolicy::Self;
		{
			Output.EffectId = EffectSubsystem->RegisterEffect(*SourceOutput.Effect);
			if (!Output.EffectId.IsValid())
			{
				return false;
			}
			if (!Output.SemanticTag.IsValid())
			{
				Output.SemanticTag = SourceOutput.Effect->GetEffectTag();
			}
		}
		const FMassOutputId OutputId = OutputSubsystem->RegisterOutput(Output);
		if (!OutputId.IsValid())
		{
			return false;
		}
		OutIds[OutCount++] = OutputId;
	}
	return true;
}

void UMassAbilitySubsystem::FlushRequests(FMassEntityManager& EntityManager, const uint32 CurrentTick)
{
	// 按入队顺序执行，保证同一 Tick 的手动请求结果可预测。
	for (const FMassAbilityRequest& Request : PendingRequests)
	{
		FMassAbilityFragment* State = EntityManager.IsEntityValid(Request.Source)
			? EntityManager.GetFragmentDataPtr<FMassAbilityFragment>(Request.Source) : nullptr;
		if (Request.RequestId && (!State || State->TrackedRequestId != Request.RequestId)) continue;
		const EMassAbilityFailure Failure = TryActivate(EntityManager, Request.Source, Request.AbilitySlot,
			Request.ExplicitTarget, Request.MagnitudeScale, CurrentTick);
		RecordResult(Failure);
		if (Request.RequestId && State)
		{
			State->RequestFailure = Failure;
			State->TrackedInstanceId = Failure == EMassAbilityFailure::None ? State->ActiveInstanceId : 0;
			State->RequestStatus = Failure != EMassAbilityFailure::None ? EMassAbilityRequestStatus::Failed
				: (State->ActiveInstanceId ? EMassAbilityRequestStatus::Running : EMassAbilityRequestStatus::Succeeded);
		}
	}
	PendingRequests.Reset();
}

EMassAbilityFailure UMassAbilitySubsystem::TryActivate(FMassEntityManager& EntityManager,
	const FMassEntityHandle Source, const uint8 AbilitySlot, const FMassEntityHandle ExplicitTarget,
	const float MagnitudeScale, const uint32 CurrentTick)
{
	// 失败检查按固定优先级执行；只有所有检查和输出入队成功才进入冷却。
	// 以下检查顺序也是能力失败原因的优先级顺序：来源、能力、状态、冷却、Tag、目标、范围、输出。
	if (!EntityManager.IsEntityValid(Source) || !FMath::IsFinite(MagnitudeScale) || MagnitudeScale <= 0.0f)
	{
		return EMassAbilityFailure::InvalidSource;
	}
	FMassAbilityFragment* AbilityState = EntityManager.GetFragmentDataPtr<FMassAbilityFragment>(Source);
	const FMassCompiledAbilityLoadout* Loadout = AbilityState ? FindLoadout(AbilityState->AbilityLoadoutId) : nullptr;
	if (!Loadout || AbilitySlot >= Loadout->AbilityCount)
	{
		return EMassAbilityFailure::InvalidAbility;
	}
	const FMassCompiledAbility* Ability = FindAbility(Loadout->AbilityIds[AbilitySlot]);
	const FMassStateFragment* SourceState = EntityManager.GetFragmentDataPtr<FMassStateFragment>(Source);
	const FMassUnitFragment* SourceUnit = EntityManager.GetFragmentDataPtr<FMassUnitFragment>(Source);
	const FTransformFragment* SourceTransform = EntityManager.GetFragmentDataPtr<FTransformFragment>(Source);
	if (!Ability || !SourceState || !SourceUnit || !SourceTransform)
	{
		return EMassAbilityFailure::InvalidAbility;
	}
	if (EnumHasAnyFlags(SourceState->StateFlags,
		EMassStateFlags::AbilityBlocked | EMassStateFlags::Dying | EMassStateFlags::Dead))
	{
		return EMassAbilityFailure::BlockedState;
	}
	if (SourceState->EffectBlockedAbilityTags.ContainsAny(Ability->AbilityTags))
	{
		return EMassAbilityFailure::BlockedAbilityTags;
	}
	if (AbilityState->ActiveInstanceId != 0 || AbilityState->LastActivatedTick == CurrentTick)
	{
		return EMassAbilityFailure::AlreadyActive;
	}
	if (!FMassSimulationClock::HasReached(CurrentTick, AbilityState->NextReadyTicks[AbilitySlot]))
	{
		return EMassAbilityFailure::Cooldown;
	}
	if (!SourceState->RuntimeTags.ContainsAll(Ability->RequiredOwnerTags)
		|| SourceState->RuntimeTags.ContainsAny(Ability->BlockedOwnerTags))
	{
		return EMassAbilityFailure::OwnerTags;
	}

	// 根据编译后的目标策略确定目标；CurrentTarget 读取 Target Fragment 的缓存结果。
	FMassEntityHandle Target;
	if (Ability->TargetPolicy == EMassAbilityTargetPolicy::Self)
	{
		Target = Source;
	}
	else if (Ability->TargetPolicy == EMassAbilityTargetPolicy::ExplicitTarget)
	{
		Target = ExplicitTarget;
	}
	else if (const FMassTargetFragment* TargetState = EntityManager.GetFragmentDataPtr<FMassTargetFragment>(Source))
	{
		Target = TargetState->Target;
	}
	if (!EntityManager.IsEntityValid(Target))
	{
		return EMassAbilityFailure::InvalidTarget;
	}

	const FMassStateFragment* TargetState = EntityManager.GetFragmentDataPtr<FMassStateFragment>(Target);
	const FMassUnitFragment* TargetUnit = EntityManager.GetFragmentDataPtr<FMassUnitFragment>(Target);
	const FTransformFragment* TargetTransform = EntityManager.GetFragmentDataPtr<FTransformFragment>(Target);
	if (!TargetState || !TargetUnit || !TargetTransform
		|| (Target != Source && !EnumHasAnyFlags(TargetState->StateFlags, EMassStateFlags::Targetable))
		|| EnumHasAnyFlags(TargetState->StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead))
	{
		return EMassAbilityFailure::InvalidTarget;
	}
	if (Target != Source && SourceUnit->TeamId == TargetUnit->TeamId)
	{
		return EMassAbilityFailure::Team;
	}
	const bool bTargetsAtEvent = Ability->EventCount > 0
		&& Ability->TargetPolicy == EMassAbilityTargetPolicy::Self;
	if (!bTargetsAtEvent && (!TargetState->RuntimeTags.ContainsAll(Ability->RequiredTargetTags)
		|| TargetState->RuntimeTags.ContainsAny(Ability->BlockedTargetTags)))
	{
		return EMassAbilityFailure::TargetTags;
	}
	const FVector SourceLocation = SourceTransform->GetTransform().GetLocation();
	const FVector TargetLocation = TargetTransform->GetTransform().GetLocation();
	// 使用平方距离避免平方根；二维距离适合当前 Mass 空间索引语义。
	const float DistanceSquared = Ability->bUse2DDistance
		? FVector::DistSquared2D(SourceLocation, TargetLocation)
		: FVector::DistSquared(SourceLocation, TargetLocation);
	if (DistanceSquared > Ability->RangeSquared)
	{
		return EMassAbilityFailure::Range;
	}

	const FMassExternalTargetFragment* ExternalTarget =
		EntityManager.GetFragmentDataPtr<FMassExternalTargetFragment>(Target);
	// External Proxy 需要额外验证外部句柄和每个 Output 的 GAS 路由能力。
	if (ExternalTarget)
	{
		if (!ExternalTargetSubsystem || !ExternalTargetSubsystem->IsExternalTargetValid(ExternalTarget->Handle))
		{
			return EMassAbilityFailure::InvalidTarget;
		}
		for (uint8 Index = 0; Index < Ability->OutputCount; ++Index)
		{
			if (!OutputSubsystem || !OutputSubsystem->CanRouteExternalOutput(Ability->OutputIds[Index]))
			{
				return EMassAbilityFailure::ExternalRoute;
			}
		}
	}

	if (Ability->EventCount == 0)
	{
		if (!QueueCompiledOutputs(EntityManager, Source, Target, Ability->OutputIds.GetData(),
			Ability->OutputCount, MagnitudeScale, CurrentTick))
		{
			return EMassAbilityFailure::OutputRejected;
		}
	}
	else
	{
		uint32 InstanceId = NextInstanceId++;
		if (InstanceId == 0)
		{
			InstanceId = NextInstanceId++;
		}
		AbilityState->ActiveInstanceId = InstanceId;
		AbilityState->ActiveSlot = AbilitySlot;
		AbilityState->ActiveStartTick = CurrentTick;
		AbilityState->ActiveEndTick = CurrentTick + Ability->MaxDurationTicks;
		AbilityState->ActiveLockedTarget = Target;
		AbilityState->ActiveMagnitudeScale = MagnitudeScale;
		AbilityState->FiredEventMask = 0;
		for (uint8 Index = 0; Index < Ability->EventCount; ++Index)
		{
			if (Ability->Events[Index].Trigger == EMassAbilityEventTrigger::OnBegin
				&& !FireEvent(EntityManager, Source, *AbilityState, *Ability, Index, CurrentTick))
			{
				EndAbility(*AbilityState, true);
			return EMassAbilityFailure::OutputRejected;
			}
		}
		if (AbilityState->ActiveInstanceId != 0 && !AbilityState->bInActiveAbilityList)
		{
			ActiveEntities.Add(Source);
			AbilityState->bInActiveAbilityList = true;
		}
	}
	AbilityState->NextReadyTicks[AbilitySlot] = CurrentTick + Ability->CooldownTicks;
	AbilityState->LastActivatedTick = CurrentTick;
	return EMassAbilityFailure::None;
}

bool UMassAbilitySubsystem::QueueCompiledOutputs(FMassEntityManager& EntityManager, const FMassEntityHandle Source,
	const FMassEntityHandle Target, const FMassOutputId* OutputIds, const uint8 OutputCount,
	const float MagnitudeScale, const uint32 CurrentTick)
{
	if (!OutputSubsystem || !EntityManager.IsEntityValid(Source) || !EntityManager.IsEntityValid(Target))
	{
		return false;
	}
	const FTransformFragment* SourceTransform = EntityManager.GetFragmentDataPtr<FTransformFragment>(Source);
	const FTransformFragment* TargetTransform = EntityManager.GetFragmentDataPtr<FTransformFragment>(Target);
	if (!SourceTransform || !TargetTransform)
	{
		return false;
	}
	if (const FMassExternalTargetFragment* External = EntityManager.GetFragmentDataPtr<FMassExternalTargetFragment>(Target))
	{
		if (!ExternalTargetSubsystem || !ExternalTargetSubsystem->IsExternalTargetValid(External->Handle))
		{
			return false;
		}
		for (uint8 Index = 0; Index < OutputCount; ++Index)
		{
			if (!OutputSubsystem->CanRouteExternalOutput(OutputIds[Index]))
			{
				return false;
			}
		}
	}
	TStaticArray<FMassOutputRequest, Massbility::MaxAbilityOutputs> Requests;
	const FVector Origin = SourceTransform->GetTransform().GetLocation();
	const FVector Direction = (TargetTransform->GetTransform().GetLocation() - Origin).GetSafeNormal();
	for (uint8 Index = 0; Index < OutputCount; ++Index)
	{
		FMassOutputRequest& Request = Requests[Index];
		Request.Source = Source;
		Request.Target = Target;
		Request.OutputId = OutputIds[Index];
		Request.MagnitudeScale = MagnitudeScale;
		Request.Origin = Origin;
		Request.Direction = Direction;
		Request.SimulationTick = CurrentTick;
	}
	return OutputSubsystem->QueueOutputs(MakeArrayView(Requests.GetData(), OutputCount));
}

void UMassAbilitySubsystem::EndAbility(FMassAbilityFragment& State, const bool bCancelled)
{
	if (State.RequestStatus == EMassAbilityRequestStatus::Running && State.TrackedInstanceId == State.ActiveInstanceId)
	{
		State.RequestStatus = bCancelled ? EMassAbilityRequestStatus::Cancelled : EMassAbilityRequestStatus::Succeeded;
	}
	State.ActiveInstanceId = 0;
	State.ActiveStartTick = 0;
	State.ActiveEndTick = 0;
	State.ActiveSlot = 0;
	State.ActiveLockedTarget = {};
	State.ActiveMagnitudeScale = 1.0f;
	State.FiredEventMask = 0;
}

bool UMassAbilitySubsystem::FireEvent(FMassEntityManager& EntityManager, const FMassEntityHandle Source,
	FMassAbilityFragment& State, const FMassCompiledAbility& Ability, const uint8 EventIndex, const uint32 CurrentTick)
{
	const uint32 Bit = 1u << EventIndex;
	if (State.FiredEventMask & Bit)
	{
		return true;
	}
	const FMassCompiledAbilityEvent& Event = Ability.Events[EventIndex];
	const FMassStateFragment* SourceState = EntityManager.GetFragmentDataPtr<FMassStateFragment>(Source);
	if (!SourceState || EnumHasAnyFlags(SourceState->StateFlags,
		EMassStateFlags::AbilityBlocked | EMassStateFlags::Dying | EMassStateFlags::Dead)
		|| SourceState->EffectBlockedAbilityTags.ContainsAny(Ability.AbilityTags))
	{
		EndAbility(State, true);
		return false;
	}
	const FTransformFragment* SourceTransform = EntityManager.GetFragmentDataPtr<FTransformFragment>(Source);
	const FMassUnitFragment* SourceUnit = EntityManager.GetFragmentDataPtr<FMassUnitFragment>(Source);
	if (!SourceTransform || !SourceUnit)
	{
		return false;
	}
	FMassEntityHandle Target;
	if (Event.HitTargetPolicy == EMassAbilityHitTargetPolicy::Self)
	{
		Target = Source;
	}
	else if (Event.HitTargetPolicy == EMassAbilityHitTargetPolicy::LockedTarget)
	{
		Target = State.ActiveLockedTarget;
	}
	else if (UMassSpatialSubsystem* Spatial = GetWorld()->GetSubsystem<UMassSpatialSubsystem>())
	{
		FVector UnusedLocation;
		Spatial->FindNearestHostile(Source, SourceTransform->GetTransform().GetLocation(), SourceUnit->TeamId,
			FMath::Sqrt(Ability.RangeSquared), Ability.RequiredTargetTags, Ability.BlockedTargetTags,
			Target, UnusedLocation);
	}
	const FMassStateFragment* TargetState = EntityManager.IsEntityValid(Target)
		? EntityManager.GetFragmentDataPtr<FMassStateFragment>(Target) : nullptr;
	const FMassUnitFragment* TargetUnit = TargetState ? EntityManager.GetFragmentDataPtr<FMassUnitFragment>(Target) : nullptr;
	const FTransformFragment* TargetTransform = TargetState ? EntityManager.GetFragmentDataPtr<FTransformFragment>(Target) : nullptr;
	if (!TargetState || !TargetUnit || !TargetTransform
		|| EnumHasAnyFlags(TargetState->StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)
		|| (Target != Source && (!EnumHasAnyFlags(TargetState->StateFlags, EMassStateFlags::Targetable)
			|| TargetUnit->TeamId == SourceUnit->TeamId))
		|| !TargetState->RuntimeTags.ContainsAll(Ability.RequiredTargetTags)
		|| TargetState->RuntimeTags.ContainsAny(Ability.BlockedTargetTags))
	{
		State.FiredEventMask |= Bit; // A miss is still a consumed animation event.
		return true;
	}
	const FVector SourceLocation = SourceTransform->GetTransform().GetLocation();
	const FVector TargetLocation = TargetTransform->GetTransform().GetLocation();
	const float DistanceSquared = Ability.bUse2DDistance
		? FVector::DistSquared2D(SourceLocation, TargetLocation) : FVector::DistSquared(SourceLocation, TargetLocation);
	if (DistanceSquared > Ability.RangeSquared)
	{
		State.FiredEventMask |= Bit;
		return true;
	}
	if (!QueueCompiledOutputs(EntityManager, Source, Target, Event.OutputIds.GetData(),
		Event.OutputCount, State.ActiveMagnitudeScale, CurrentTick))
	{
		EndAbility(State, true);
		return false;
	}
	State.FiredEventMask |= Bit;
	return true;
}

void UMassAbilitySubsystem::ProcessActiveAbilities(FMassEntityManager& EntityManager, const uint32 CurrentTick)
{
	for (const FMassAbilityEventRequest& Request : PendingEvents)
	{
		FMassAbilityFragment* State = EntityManager.IsEntityValid(Request.Source)
			? EntityManager.GetFragmentDataPtr<FMassAbilityFragment>(Request.Source) : nullptr;
		if (!State || State->ActiveInstanceId != Request.InstanceId)
		{
			continue;
		}
		if (FMassSimulationClock::HasReached(CurrentTick, State->ActiveEndTick))
		{
			EndAbility(*State);
			continue;
		}
		const FMassCompiledAbilityLoadout* Loadout = FindLoadout(State->AbilityLoadoutId);
		const FMassCompiledAbility* Ability = Loadout && State->ActiveSlot < Loadout->AbilityCount
			? FindAbility(Loadout->AbilityIds[State->ActiveSlot]) : nullptr;
		if (!Ability)
		{
			EndAbility(*State, true);
			continue;
		}
		if (Ability->EndEventTag.IsValid() && Request.EventTag == Ability->EndEventTag)
		{
			EndAbility(*State);
			continue;
		}
		for (uint8 Index = 0; Index < Ability->EventCount; ++Index)
		{
			const FMassCompiledAbilityEvent& Event = Ability->Events[Index];
			if (Event.Trigger == EMassAbilityEventTrigger::WaitForEvent && Event.EventTag == Request.EventTag)
			{
			FireEvent(EntityManager, Request.Source, *State, *Ability, Index, CurrentTick);
			break;
			}
		}
	}
	PendingEvents.Reset();
	if (LastProcessedActiveTick == CurrentTick)
	{
		return;
	}
	LastProcessedActiveTick = CurrentTick;
	int32 WriteIndex = 0;
	for (int32 Index = 0; Index < ActiveEntities.Num(); ++Index)
	{
		const FMassEntityHandle Source = ActiveEntities[Index];
		FMassAbilityFragment* State = EntityManager.IsEntityValid(Source)
			? EntityManager.GetFragmentDataPtr<FMassAbilityFragment>(Source) : nullptr;
		if (State && State->ActiveInstanceId != 0)
		{
			const FMassStateFragment* SourceState = EntityManager.GetFragmentDataPtr<FMassStateFragment>(Source);
			const FMassCompiledAbilityLoadout* Loadout = FindLoadout(State->AbilityLoadoutId);
			const FMassCompiledAbility* Ability = Loadout && State->ActiveSlot < Loadout->AbilityCount
				? FindAbility(Loadout->AbilityIds[State->ActiveSlot]) : nullptr;
			if (!SourceState || !Ability || EnumHasAnyFlags(SourceState->StateFlags,
				EMassStateFlags::AbilityBlocked | EMassStateFlags::Dying | EMassStateFlags::Dead)
				|| SourceState->EffectBlockedAbilityTags.ContainsAny(Ability->AbilityTags))
			{
				EndAbility(*State, true);
			}
			else
			{
				if (!AdvanceTimedEvents(*State, *Ability, CurrentTick,
					[&](uint8 EventIndex)
					{
						return FireEvent(EntityManager, Source, *State, *Ability, EventIndex, CurrentTick);
					}))
				{
					EndAbility(*State);
				}
			}
		}
		if (!State || State->ActiveInstanceId == 0)
		{
			if (State)
			{
				State->bInActiveAbilityList = false;
			}
			continue;
		}
		ActiveEntities[WriteIndex++] = Source;
	}
	ActiveEntities.SetNum(WriteIndex, EAllowShrinking::No);
}

void UMassAbilitySubsystem::RecordResult(const EMassAbilityFailure Failure)
{
	// 统计按失败枚举直接索引，便于性能统计和调试面板展示。
	++Stats.Attempts;
	if (Failure == EMassAbilityFailure::None)
	{
		++Stats.Succeeded;
		return;
	}
	const uint8 Index = static_cast<uint8>(Failure);
	if (Index < Stats.Failures.Num())
	{
		++Stats.Failures[Index];
	}
}
