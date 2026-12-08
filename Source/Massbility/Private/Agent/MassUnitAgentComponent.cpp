#include "Agent/MassUnitAgentComponent.h"
#include "Agent/MassUnitAgentFragments.h"
#include "Combat/MassCombatSubsystem.h"
#include "Behavior/MassBehaviorFragments.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Mass/EntityFragments.h"
#include "MassMovementFragments.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassUnitAvoidanceFragments.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UMassUnitAgentComponent::UMassUnitAgentComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UMassUnitAgentComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!UnitDefinition || !GetOwner()) return;
	UMassRuntimeSubsystem* Runtime = GetWorld()->GetSubsystem<UMassRuntimeSubsystem>();
	UMassEntitySubsystem* Entities = GetWorld()->GetSubsystem<UMassEntitySubsystem>();
	if (!Runtime || !Entities) return;
	Entity = Runtime->CreateUnit(*UnitDefinition, GetOwner()->GetActorTransform(), INDEX_NONE,
		AbilityMode == EMassAgentAbilityMode::MassAbilities, false);
	if (!Entities->GetEntityManager().IsEntityValid(Entity)) return;
	FMassEntityManager& Manager = Entities->GetMutableEntityManager();
	Manager.AddTagToEntity(Entity, FMassActorPresentationTag::StaticStruct());
	Manager.RemoveTagFromEntity(Entity, FMassAIControlledTag::StaticStruct());
	if (FMassUnitMovementFragment* Movement = Manager.GetFragmentDataPtr<FMassUnitMovementFragment>(Entity))
		Movement->OwnerActor = GetOwner();
	if (HealthMode == EMassAgentHealthMode::Disabled)
		Manager.AddTagToEntity(Entity, FMassAgentHealthDisabledTag::StaticStruct());
	if (MovementMode != EMassAgentMovementMode::MassDriven)
	{
		Manager.RemoveTagFromEntity(Entity, FMassCustomMovementTag::StaticStruct());
		Manager.AddTagToEntity(Entity, FMassOwnerDrivenAgentTag::StaticStruct());
	}
	if (!bTargetable)
	{
		if (FMassStateFragment* State = Manager.GetFragmentDataPtr<FMassStateFragment>(Entity))
			Runtime->SetStateFlags(Entity, State->StateFlags & ~EMassStateFlags::Targetable);
	}
	if (FMassVitalFragment* Vitals = Manager.GetFragmentDataPtr<FMassVitalFragment>(Entity))
	{
		LastMassHealth = Vitals->Health;
		LastMassMaxHealth = Vitals->MaxHealth;
		if (!bOwnerVitalsDirty)
		{
			OwnerHealth = Vitals->Health;
			OwnerMaxHealth = Vitals->MaxHealth;
		}
	}
	if (UMassCombatSubsystem* Combat = GetWorld()->GetSubsystem<UMassCombatSubsystem>())
		Combat->OnUnitsHealthChangedBatch.AddDynamic(this, &UMassUnitAgentComponent::HandleHealthEvents);
}

void UMassUnitAgentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMassCombatSubsystem* Combat = GetWorld() ? GetWorld()->GetSubsystem<UMassCombatSubsystem>() : nullptr)
		Combat->OnUnitsHealthChangedBatch.RemoveDynamic(this, &UMassUnitAgentComponent::HandleHealthEvents);
	if (UMassRuntimeSubsystem* Runtime = GetWorld() ? GetWorld()->GetSubsystem<UMassRuntimeSubsystem>() : nullptr)
		Runtime->DestroyUnit(Entity);
	Entity = {};
	Super::EndPlay(EndPlayReason);
}

void UMassUnitAgentComponent::SetOwnerVitals(float Health, float MaxHealth)
{
	OwnerMaxHealth = FMath::Max(0.f, MaxHealth);
	OwnerHealth = FMath::Clamp(Health, 0.f, OwnerMaxHealth);
	bOwnerVitalsDirty = true;
}

void UMassUnitAgentComponent::HandleHealthEvents(const TArray<FMassHealthEvent>& Events)
{
	if (HealthMode == EMassAgentHealthMode::Disabled) return;
	for (const FMassHealthEvent& Event : Events)
	{
		if (Event.EntityIndex != Entity.Index || Event.EntitySerial != Entity.SerialNumber) continue;
		if (FMath::IsNearlyEqual(LastMassHealth, Event.CurrentHealth)
			&& FMath::IsNearlyEqual(LastMassMaxHealth, Event.MaxHealth)) continue;
		LastMassHealth = Event.CurrentHealth;
		LastMassMaxHealth = Event.MaxHealth;
		if (!bOwnerVitalsDirty)
		{
			OwnerHealth = Event.CurrentHealth;
			OwnerMaxHealth = Event.MaxHealth;
		}
		OnMassVitalsChanged.Broadcast(Event.CurrentHealth, Event.MaxHealth);
	}
}

void UMassUnitAgentComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UMassEntitySubsystem* Entities = GetWorld() ? GetWorld()->GetSubsystem<UMassEntitySubsystem>() : nullptr;
	UMassRuntimeSubsystem* Runtime = GetWorld() ? GetWorld()->GetSubsystem<UMassRuntimeSubsystem>() : nullptr;
	AActor* Owner = GetOwner();
	if (!Entities || !Runtime || !Owner || !Entities->GetEntityManager().IsEntityValid(Entity)) return;
	FMassEntityManager& Manager = Entities->GetMutableEntityManager();
	FTransformFragment* Transform = Manager.GetFragmentDataPtr<FTransformFragment>(Entity);
	FMassVitalFragment* Vitals = Manager.GetFragmentDataPtr<FMassVitalFragment>(Entity);
	FMassUnitMovementFragment* Movement = Manager.GetFragmentDataPtr<FMassUnitMovementFragment>(Entity);
	if (!Transform || !Vitals || !Movement) return;
	const auto* Separation = Manager.GetFragmentDataPtr<FMassUnitSeparationFragment>(Entity);

	if (MovementMode == EMassAgentMovementMode::MassDriven)
	{
		Owner->SetActorTransform(Transform->GetTransform(), false);
	}
	else
	{
		const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
		if (MovementMode == EMassAgentMovementMode::OwnerDriven && bApplyMassSeparationToOwner
			&& Separation && LastSeparationTick != Tick && !Separation->SeparationVelocity.IsNearlyZero())
		{
			FHitResult Hit;
			const FVector Delta = Separation->SeparationVelocity
				/ Runtime->GetSimulationClock().GetTicksPerSecond();
			if (ACharacter* Character = Cast<ACharacter>(Owner))
			{
				if (UCharacterMovementComponent* CharacterMovement = Character->GetCharacterMovement())
					CharacterMovement->SafeMoveUpdatedComponent(Delta, Character->GetActorQuat(), true, Hit);
			}
			else Owner->AddActorWorldOffset(Delta, true, &Hit);
		}
		LastSeparationTick = Tick;
		Transform->SetTransform(Owner->GetActorTransform());
	}

	bool bNotifyVitals = false;
	if (HealthMode == EMassAgentHealthMode::OwnerAuthority)
	{
		if (bOwnerVitalsDirty)
		{
			const FMassStateFragment* State = Manager.GetFragmentDataPtr<FMassStateFragment>(Entity);
			if (State && !EnumHasAnyFlags(State->StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead))
			{
				if (UMassCombatSubsystem* Combat = GetWorld()->GetSubsystem<UMassCombatSubsystem>())
					Combat->RecordOwnerVitals(Entity, Vitals->Health, Vitals->MaxHealth, OwnerHealth, OwnerMaxHealth);
				Vitals->MaxHealth = OwnerMaxHealth;
				Vitals->Health = OwnerHealth;
			}
			bOwnerVitalsDirty = false;
		}
		else if (!FMath::IsNearlyEqual(LastMassHealth, Vitals->Health)
			|| !FMath::IsNearlyEqual(LastMassMaxHealth, Vitals->MaxHealth))
		{
			OwnerHealth = Vitals->Health;
			OwnerMaxHealth = Vitals->MaxHealth;
			bNotifyVitals = true;
		}
	}
	else if (HealthMode == EMassAgentHealthMode::MassAuthority
		&& (!FMath::IsNearlyEqual(LastMassHealth, Vitals->Health)
			|| !FMath::IsNearlyEqual(LastMassMaxHealth, Vitals->MaxHealth)))
	{
		bNotifyVitals = true;
	}
	LastMassHealth = Vitals->Health;
	LastMassMaxHealth = Vitals->MaxHealth;
	// Callbacks may destroy the owner and its entity. Do not retain fragment references across them.
	if (bNotifyVitals) OnMassVitalsChanged.Broadcast(LastMassHealth, LastMassMaxHealth);
}
