#include "Agent/MassUnitAgentComponent.h"
#include "Agent/MassUnitAgentFragments.h"
#include "Behavior/MassBehaviorFragments.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Mass/EntityFragments.h"
#include "MassMovementFragments.h"
#include "Movement/MassUnitMovementFragments.h"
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
		AbilityMode == EMassAgentAbilityMode::MassAbilities);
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
		OwnerHealth = LastMassHealth = Vitals->Health;
		OwnerMaxHealth = LastMassMaxHealth = Vitals->MaxHealth;
	}
}

void UMassUnitAgentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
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

	if (MovementMode == EMassAgentMovementMode::MassDriven)
	{
		Owner->SetActorTransform(Transform->GetTransform(), false);
	}
	else
	{
		const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
		if (MovementMode == EMassAgentMovementMode::OwnerDriven && bApplyMassSeparationToOwner
			&& LastSeparationTick != Tick && !Movement->SeparationVelocity.IsNearlyZero())
		{
			FHitResult Hit;
			const FVector Delta = Movement->SeparationVelocity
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

	if (HealthMode == EMassAgentHealthMode::OwnerAuthority)
	{
		if (bOwnerVitalsDirty)
		{
			Vitals->MaxHealth = OwnerMaxHealth;
			Vitals->Health = OwnerHealth;
			bOwnerVitalsDirty = false;
		}
		else if (!FMath::IsNearlyEqual(LastMassHealth, Vitals->Health)
			|| !FMath::IsNearlyEqual(LastMassMaxHealth, Vitals->MaxHealth))
		{
			OwnerHealth = Vitals->Health;
			OwnerMaxHealth = Vitals->MaxHealth;
			OnMassVitalsChanged.Broadcast(Vitals->Health, Vitals->MaxHealth);
		}
	}
	else if (HealthMode == EMassAgentHealthMode::MassAuthority
		&& (!FMath::IsNearlyEqual(LastMassHealth, Vitals->Health)
			|| !FMath::IsNearlyEqual(LastMassMaxHealth, Vitals->MaxHealth)))
	{
		OnMassVitalsChanged.Broadcast(Vitals->Health, Vitals->MaxHealth);
	}
	LastMassHealth = Vitals->Health;
	LastMassMaxHealth = Vitals->MaxHealth;
}
