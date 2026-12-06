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
	PendingHits.Reset();
	PendingHealthChanges.Reset();
	DeathEventsTick = MAX_uint32;
	DispatchedDeathCount = 0;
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
		DispatchedDeathCount = 0;
		DeathEventsTick = CurrentTick;
	}
}

void UMassCombatSubsystem::RecordAppliedDamage(const FMassEntityHandle Target, FMassCombatFragment& Combat,
	const FMassEntityHandle Source, const FMassEffectId EffectId, const float AppliedDamage,
	const bool bTargetHasNoHealth, const uint32 CurrentTick, const float CurrentHealth, const float MaxHealth, const float PreviousMaxHealth)
{
	if (AppliedDamage == 0.0f && (PreviousMaxHealth < 0.0f || PreviousMaxHealth == MaxHealth))
	{
		return;
	}
	FMassHealthEvent Event;
	Event.EntityIndex = Target.Index;
	Event.EntitySerial = Target.SerialNumber;
	Event.PreviousHealth = CurrentHealth + AppliedDamage;
	Event.CurrentHealth = CurrentHealth;
	Event.MaxHealth = MaxHealth;
	Event.Damage = FMath::Max(0.0f, AppliedDamage);
	PendingHealthChanges.Add(Event);
	if (AppliedDamage <= 0.0f)
	{
		return;
	}
	PendingHits.Add(Event);
    //伤害记录
	Combat.LastDamageSource = Source;
	Combat.LastDamageEffect = EffectId;
	Combat.LastDamageTick = CurrentTick;
	if (bTargetHasNoHealth)
	{
		PendingDeathCandidates.Add(Target);
	}
}

void UMassCombatSubsystem::RecordOwnerVitals(const FMassEntityHandle Target, const float PreviousHealth,
	const float PreviousMaxHealth, const float CurrentHealth, const float MaxHealth)
{
	if (PreviousHealth != CurrentHealth || PreviousMaxHealth != MaxHealth)
	{
		FMassHealthEvent Event;
		Event.EntityIndex = Target.Index;
		Event.EntitySerial = Target.SerialNumber;
		Event.PreviousHealth = PreviousHealth;
		Event.CurrentHealth = CurrentHealth;
		Event.MaxHealth = MaxHealth;
		PendingHealthChanges.Add(Event);
	}
	if (CurrentHealth <= 0.0f) PendingDeathCandidates.AddUnique(Target);
}

void UMassCombatSubsystem::DispatchHealthEvents()
{
	if (!PendingHealthChanges.IsEmpty())
	{
		TArray<FMassHealthEvent> Batch = MoveTemp(PendingHealthChanges);
		PendingHealthChanges.Reset();
		OnUnitsHealthChangedBatch.Broadcast(Batch);
	}
	if (!PendingHits.IsEmpty())
	{
		TArray<FMassHealthEvent> Batch = MoveTemp(PendingHits);
		PendingHits.Reset();
		OnUnitsHitBatch.Broadcast(Batch);
	}
	if (DispatchedDeathCount < DeathEvents.Num())
	{
		TArray<FMassHealthEvent> Batch;
		Batch.Reserve(DeathEvents.Num() - DispatchedDeathCount);
		for (int32 Index = DispatchedDeathCount; Index < DeathEvents.Num(); ++Index)
		{
			const FMassDeathEvent& Death = DeathEvents[Index];
			FMassHealthEvent& Event = Batch.AddDefaulted_GetRef();
			Event.EntityIndex = Death.Victim.Index;
			Event.EntitySerial = Death.Victim.SerialNumber;
		}
		DispatchedDeathCount = DeathEvents.Num();
		OnUnitsDeathBatch.Broadcast(Batch);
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
