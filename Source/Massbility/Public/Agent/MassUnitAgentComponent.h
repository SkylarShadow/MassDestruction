#pragma once

#include "Combat/MassCombatTypes.h"

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Mass/EntityHandle.h"
#include "MassUnitAgentComponent.generated.h"

class UMassUnitDefinition;

UENUM(BlueprintType)
enum class EMassAgentMovementMode : uint8
{
	Disabled,
	OwnerDriven,
	MassDriven
};

UENUM(BlueprintType)
enum class EMassAgentHealthMode : uint8
{
	Disabled,
	OwnerAuthority,
	MassAuthority
};

UENUM(BlueprintType)
enum class EMassAgentAbilityMode : uint8
{
	Disabled,
	OwnerAbilities,
	MassAbilities
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMassAgentVitalsChanged, float, Health, float, MaxHealth);

/** Binds one Definition-backed Mass unit to an Actor. The owner retains its own collision and presentation. */
UCLASS(ClassGroup=(Massbility), meta=(BlueprintSpawnableComponent))
class MASSBILITY_API UMassUnitAgentComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UMassUnitAgentComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mass Agent")
	TObjectPtr<UMassUnitDefinition> UnitDefinition;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mass Agent")
	EMassAgentMovementMode MovementMode = EMassAgentMovementMode::OwnerDriven;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mass Agent")
	EMassAgentHealthMode HealthMode = EMassAgentHealthMode::OwnerAuthority;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mass Agent")
	EMassAgentAbilityMode AbilityMode = EMassAgentAbilityMode::OwnerAbilities;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mass Agent")
	bool bTargetable = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mass Agent|Separation", meta=(EditCondition="MovementMode == EMassAgentMovementMode::OwnerDriven"))
	bool bApplyMassSeparationToOwner = true;

	/** Owner-authoritative games call this when their health changes. */
	UFUNCTION(BlueprintCallable, Category="Mass Agent|Health")
	void SetOwnerVitals(float Health, float MaxHealth);
	UPROPERTY(BlueprintAssignable, Category="Mass Agent|Health")
	FMassAgentVitalsChanged OnMassVitalsChanged;
	FMassEntityHandle GetEntity() const { return Entity; }

private:
	friend class FMassAgentLifecycleIntegrationTest;
	UFUNCTION()
	void HandleHealthEvents(const TArray<FMassHealthEvent>& Events);

	FMassEntityHandle Entity;
	float OwnerHealth = 0;
	float OwnerMaxHealth = 0;
	float LastMassHealth = 0;
	float LastMassMaxHealth = 0;
	uint32 LastSeparationTick = MAX_uint32;
	bool bOwnerVitalsDirty = false;
};
