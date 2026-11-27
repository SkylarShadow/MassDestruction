// Copyright MassDestruction. All Rights Reserved.

#include "Combat/MassCombatSubsystem.h"

#include "Combat/MassCombatFragments.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Effect/MassEffectSubsystem.h"
#include "Engine/Engine.h"
#include "Entity/MassFragments.h"
#include "MassCommandBuffer.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "MassExecutionContext.h"
#include "Movement/MassForcedMovementFragments.h"

void UMassCombatSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EntitySubsystem = Collection.InitializeDependency<UMassEntitySubsystem>();
	MassSubsystem = Collection.InitializeDependency<UMassRuntimeSubsystem>();
	PendingDeathCandidates.Reserve(64);
	DeathEvents.Reserve(64);
}

void UMassCombatSubsystem::Deinitialize()
{
	DeathEvents.Reset();
	DeathEventsTick = MAX_uint32;
	PendingDeathCandidates.Reset();
	MassSubsystem = nullptr;
	EntitySubsystem = nullptr;
	Super::Deinitialize();
}

bool UMassCombatSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

UMassCombatSubsystem* UMassCombatSubsystem::Get(const UObject* WorldContextObject)
{
	if (!GEngine || !WorldContextObject)
	{
		return nullptr;
	}
	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		return World->GetSubsystem<UMassCombatSubsystem>();
	}
	return nullptr;
}

// 转移并清空待消费的死亡事件。
void UMassCombatSubsystem::ConsumeDeathEvents(TArray<FMassDeathEvent>& OutEvents)
{
	OutEvents.Append(DeathEvents);
}

// 复制当前 Tick 的死亡事件
void UMassCombatSubsystem::CopyDeathEventsForCurrentTick(TArray<FMassDeathEvent>& OutEvents) const
{
	OutEvents.Append(DeathEvents);
}

// 开始新的死亡事件 Tick，清理上一 Tick 的临时事件
void UMassCombatSubsystem::BeginDeathEventTick(const uint32 CurrentTick)
{
	if (DeathEventsTick != CurrentTick)
	{
		DeathEvents.Reset();
		DeathEventsTick = CurrentTick;
	}
}

void UMassCombatSubsystem::RecordAppliedDamage(const FMassEntityHandle Target, FMassCombatFragment& Combat,
	const FMassEntityHandle Source, const FMassEffectId EffectId, const float AppliedDamage,
	const bool bTargetHasNoHealth, const uint32 CurrentTick)
{
	if (AppliedDamage <= 0.0f)
	{
		return;
	}
    //伤害记录
	Combat.LastDamageSource = Source;
	Combat.LastDamageEffect = EffectId;
	Combat.LastDamageTick = CurrentTick;
	if (bTargetHasNoHealth)
	{
		PendingDeathCandidates.Add(Target);
	}
}

//死亡确认
void UMassCombatSubsystem::ResolveDeathCandidates(FMassEntityManager& EntityManager, FMassExecutionContext& Context, const uint32 CurrentTick)
{
	// 将本 Tick 被判定为死亡的实体转换为一次性死亡事件。
	UMassEffectSubsystem* EffectSubsystem = GetWorld() ? GetWorld()->GetSubsystem<UMassEffectSubsystem>() : nullptr;
	for (const FMassEntityHandle Entity : PendingDeathCandidates)
	{
		if (!EntityManager.IsEntityValid(Entity))
		{
			continue;
		}
		FMassVitalFragment* Vitals = EntityManager.GetFragmentDataPtr<FMassVitalFragment>(Entity);
		FMassStateFragment* State = EntityManager.GetFragmentDataPtr<FMassStateFragment>(Entity);
		FMassCombatFragment* Combat = EntityManager.GetFragmentDataPtr<FMassCombatFragment>(Entity);
		if (!Vitals || !State || !Combat || Vitals->Health > 0.0f
			|| EnumHasAnyFlags(State->StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead))
		{
			continue;
		}
		State->StateFlags &= ~EMassStateFlags::Targetable;
		State->StateFlags |= EMassStateFlags::Dying | EMassStateFlags::AbilityBlocked | EMassStateFlags::MovementBlocked;
		Combat->DeathStartedTick = CurrentTick;
		if (FMassForcedMovementFragment* Movement =
			EntityManager.GetFragmentDataPtr<FMassForcedMovementFragment>(Entity))
		{
			Movement->Reset();
		}
		MassSubsystem->RebuildRuntimeTags(Entity);
		DeathEvents.Add({Entity, Combat->LastDamageSource, Combat->LastDamageEffect, CurrentTick});
		Context.Defer().AddTag<FMassDyingTag>(Entity);
		if (EffectSubsystem)
		{
			EffectSubsystem->QueueRemoveAllEffects(Entity);
		}
	}
	PendingDeathCandidates.Reset();
}
