// Copyright MassDestruction. All Rights Reserved.

// Entity Factory 将 Unit Definition 转换为 Mass Entity 初始化数据。

#include "Entity/MassEntityFactory.h"
#include "Behavior/MassUnitBehaviorTrait.h"
#include "Behavior/MassBehaviorFragments.h"

#include "Ability/MassAbilitySubsystem.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Mass.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "MassEntityView.h"
#include "MassMovementFragments.h"
#include "Mass/EntityFragments.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Shape/MassUnitShapeTrait.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassUnitMovementTrait.h"
#include "Movement/MassUnitSeparationTrait.h"
#include "Movement/MassUnitAvoidanceFragments.h"
#include "Movement/MassUnitNavigationStateFragment.h"


//根据一个 UMassUnitDefinition，创建并初始化一个完整的 Mass Entity
FMassEntityHandle FMassEntityFactory::Create(UMassRuntimeSubsystem& Subsystem,
	const UMassUnitDefinition& UnitDefinition, const FTransform& Transform, const int16 TeamIdOverride,
	const bool bGrantAbilities, const bool bInitializeBehavior)
{
	if (!Subsystem.bSettingsValid)
	{
		UE_LOG(LogMassbility, Error, TEXT("Cannot create '%s': Massbility settings validation failed at world initialization."), *UnitDefinition.GetPathName());
		return {};
	}
	if (const auto* ORCA = Cast<UMassUnitORCAAvoidanceTrait>(UnitDefinition.GetAvoidanceTrait()))
	{
		if (!UnitDefinition.GetMovementTrait() || !UnitDefinition.GetMovementTrait()->IsA<UMassUnitGroundMovementTrait>()
			|| !FMath::IsFinite(ORCA->Radius) || ORCA->Radius < 0
			|| !FMath::IsFinite(ORCA->NeighborDistance) || ORCA->NeighborDistance <= 0
			|| !FMath::IsFinite(ORCA->TimeHorizon) || ORCA->TimeHorizon <= 0
			|| !FMath::IsFinite(ORCA->WallTimeHorizon) || ORCA->WallTimeHorizon <= 0)
		{
			UE_LOG(LogMassbility, Error, TEXT("Cannot create '%s': ORCA requires Ground Movement and finite positive neighbor distance/time horizons."), *UnitDefinition.GetPathName());
			return {};
		}
	}
	// 先注册单位相关运行时数据，再创建实体并初始化所有基础 Fragment。
	uint16 UnitDefinitionId = Massbility::InvalidId;
	uint16 LayoutId = Massbility::InvalidId;
	if (!Subsystem.RegisterUnitDefinition(UnitDefinition, UnitDefinitionId, LayoutId) || !Subsystem.EntitySubsystem)
	{
		return {};
	}
	uint16 AbilityLoadoutId = Massbility::InvalidId;
	UMassAbilitySubsystem* AbilitySubsystem = bGrantAbilities && Subsystem.GetWorld()
		? Subsystem.GetWorld()->GetSubsystem<UMassAbilitySubsystem>() : nullptr;
	if (bGrantAbilities && (!AbilitySubsystem || !AbilitySubsystem->RegisterLoadout(UnitDefinition, AbilityLoadoutId)))
	{
		UE_LOG(LogMassbility, Error, TEXT("Could not compile the ability loadout for '%s'."), *UnitDefinition.GetPathName());
		return {};
	}

	FString TagError;
	FMassTagMask BaseTags;
	if (!Subsystem.RuntimeTagCatalog.BuildMask(UnitDefinition.GetInitialRuntimeTags(), BaseTags, TagError))
	{
		UE_LOG(LogMassbility, Error, TEXT("Could not create '%s': %s"), *UnitDefinition.GetPathName(), *TagError);
		return {};
	}

	FMassEntityManager& EntityManager = Subsystem.EntitySubsystem->GetMutableEntityManager();
	const UMassUnitBehaviorTrait* Behavior = bInitializeBehavior ? UnitDefinition.GetBehaviorTrait() : nullptr;
	FString BehaviorError;
	if (Behavior && !Behavior->Validate(Subsystem, UnitDefinition, bGrantAbilities, BehaviorError))
	{
		UE_LOG(LogMassbility, Error, TEXT("Invalid behavior for '%s': %s"), *UnitDefinition.GetPathName(), *BehaviorError);
		return {};
	}
	// Archetype 决定实体拥有的 Fragment；创建失败时不继续写入实体数据。
	const FMassArchetypeHandle Archetype = Subsystem.GetOrCreateUnitArchetype();
	if (!Archetype.IsValid())
	{
		return {};
	}

	const FMassEntityHandle Entity = EntityManager.CreateEntity(Archetype);
	if (!EntityManager.IsEntityValid(Entity))
	{
		UE_LOG(LogMassbility, Error, TEXT("Mass failed to create a Mass entity."));
		return {};
	}

	{
		FMassEntityView EntityView(EntityManager, Entity);
		// 将 Definition 的初始属性、状态、能力、目标刷新时间和碰撞形状复制到实体。
		FMassUnitFragment& Unit = EntityView.GetFragmentData<FMassUnitFragment>();
		Unit.UnitDefinitionId = UnitDefinitionId;
		Unit.AttributeLayoutId = LayoutId;
		Unit.TeamId = TeamIdOverride != INDEX_NONE ? TeamIdOverride
			: static_cast<int16>(FMath::Clamp(UnitDefinition.GetTeamId(), static_cast<int32>(MIN_int16), static_cast<int32>(MAX_int16)));

		FMassVitalFragment& Vitals = EntityView.GetFragmentData<FMassVitalFragment>();
		Vitals.MaxHealth = FMath::Max(0.0f, UnitDefinition.GetInitialMaxHealth());
		Vitals.Health = FMath::Clamp(UnitDefinition.GetInitialHealth(), 0.0f, Vitals.MaxHealth);
		Vitals.MoveSpeed = FMath::Max(0.0f, UnitDefinition.GetInitialMoveSpeed());

		FMassAttributeFragment& Attributes = EntityView.GetFragmentData<FMassAttributeFragment>();
		Attributes.AttributeCount = Subsystem.CompiledLayouts[LayoutId].AttributeCount;
		for (int32 Index = 0; Index < Massbility::MaxExtendedAttributes; ++Index)
		{
			Attributes.Values[Index] = Subsystem.InitialValuesByUnit[UnitDefinitionId][Index];
		}

		FMassStateFragment& State = EntityView.GetFragmentData<FMassStateFragment>();
		State.StateFlags = EMassStateFlags::Targetable;
		State.BaseTags = BaseTags;
		State.EffectTags.Reset();
		State.RuntimeTags = BaseTags;
		FMassTagMask StateMask;
		if (Subsystem.BuildStateMask(State.StateFlags, StateMask))
		{
			State.RuntimeTags.Append(StateMask);
		}

		FMassAbilityFragment& AbilityState = EntityView.GetFragmentData<FMassAbilityFragment>();
		AbilityState.AbilityLoadoutId = AbilityLoadoutId;
		EntityView.GetFragmentData<FMassTargetFragment>().NextRefreshTick =
			Subsystem.GetSimulationClock().GetCurrentTick()
			+ static_cast<uint32>(Entity.Index) % Subsystem.GetTargetRefreshTicks();
		EntityView.GetFragmentData<FTransformFragment>().SetTransform(Transform);
		EntityView.GetFragmentData<FMassUnitHitShapeFragment>().Shape = UnitDefinition.GetHitShape()
			? UnitDefinition.GetHitShape()->CompileShape() : FMassUnitShapeData{};
		EntityView.GetFragmentData<FMassUnitMovementShapeFragment>().Shape = UnitDefinition.GetMovementShape()
			? UnitDefinition.GetMovementShape()->CompileShape() : FMassUnitShapeData{};
	}
	if (const UMassUnitMovementTrait* MovementTrait = UnitDefinition.GetMovementTrait())
	{
		FMassEntityView MovementView(EntityManager, Entity);
		FMassUnitMovementFragment& Movement = MovementView.GetFragmentData<FMassUnitMovementFragment>();
		MovementTrait->InitializeEntity(EntityManager, Entity, Movement);
	}

	if (UnitDefinition.GetNavigationTrait())
		EntityManager.AddFragmentToEntity(Entity, FMassUnitNavigationStateFragment::StaticStruct());
	if (UnitDefinition.GetAvoidanceTrait())
		EntityManager.AddFragmentToEntity(Entity, FMassUnitAvoidanceFragment::StaticStruct());
	if (const UMassUnitSeparationTrait* Separation = Cast<UMassUnitSeparationTrait>(UnitDefinition.GetAvoidanceTrait()))
	{
		FMassEntityView View(EntityManager, Entity);
		const auto& Shape = View.GetFragmentData<FMassUnitMovementShapeFragment>().Shape;
		const auto Settings = Separation->Compile(Shape.Radius, Shape.HalfHeight);
		EntityManager.AddFragmentToEntity(Entity, FMassUnitSeparationFragment::StaticStruct());
		EntityManager.GetFragmentDataChecked<FMassUnitSeparationFragment>(Entity).Settings = Settings;
	}
	else if (const auto* ORCA = Cast<UMassUnitORCAAvoidanceTrait>(UnitDefinition.GetAvoidanceTrait()))
	{
		EntityManager.AddFragmentToEntity(Entity, FMassUnitORCAFragment::StaticStruct());
		FMassEntityView View(EntityManager, Entity);
		View.GetFragmentData<FMassUnitAvoidanceFragment>().Mode = EMassUnitAvoidanceMode::ORCA;
		const auto& Shape = View.GetFragmentData<FMassUnitMovementShapeFragment>().Shape;
		auto& Settings = View.GetFragmentData<FMassUnitORCAFragment>().Settings;
		Settings.bEnabled = View.HasTag<FMassUnitGroundMovementTag>();
		Settings.Radius = FMath::Max(1.f, FMath::Max(Shape.Radius, ORCA->Radius));
		Settings.NeighborDistance = FMath::Max(Settings.Radius * 2, ORCA->NeighborDistance);
		Settings.MaxNeighbors = FMath::Clamp(ORCA->MaxNeighbors, 1, 32);
		Settings.TimeHorizon = FMath::Max(.1f, ORCA->TimeHorizon);
		Settings.WallTimeHorizon = FMath::Max(.1f, ORCA->WallTimeHorizon);
	}

	const FMassCompiledAbilityLoadout* Loadout = AbilitySubsystem
		? AbilitySubsystem->FindLoadout(AbilityLoadoutId) : nullptr;
	if (Loadout && Loadout->AbilityCount > 0)
	{
		EntityManager.AddTagToEntity(Entity, FMassHasAbilitiesTag::StaticStruct());
	}
	EntityManager.AddTagToEntity(Entity, FMassCustomMovementTag::StaticStruct());
	if (Behavior)
	{
		if (!Behavior->InitializeEntity(Subsystem, EntityManager, Entity, BehaviorError))
		{
			UE_LOG(LogMassbility, Error, TEXT("Behavior initialization failed: %s"), *BehaviorError);
			EntityManager.DestroyEntity(Entity);
			return {};
		}
		EntityManager.AddTagToEntity(Entity, FMassAIControlledTag::StaticStruct());
	}

	return Entity;
}
