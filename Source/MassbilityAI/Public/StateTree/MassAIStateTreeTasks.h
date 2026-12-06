#pragma once
#include "MassStateTreeTypes.h"
#include "Behavior/MassAIFragments.h"
#include "GameplayTagContainer.h"
#include "MassAIStateTreeTasks.generated.h"

USTRUCT(meta = (Hidden))
struct MASSBILITYAI_API FMassbilityTaskBase : public FMassStateTreeTaskBase
{
	GENERATED_BODY()
};

USTRUCT()
struct FMassAIWaitInstanceData
{
	GENERATED_BODY()
	/** Negative waits indefinitely; zero completes immediately. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	float Duration = -1.f;
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bStopMovement = true;
	UPROPERTY()
	float Elapsed = 0.f;
};

USTRUCT(meta = (DisplayName = "Massbility Wait / Idle"))
struct MASSBILITYAI_API FMassAIWaitTask : public FMassbilityTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FMassAIWaitInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext&, const FStateTreeTransitionResult&) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext&, float DeltaTime) const override;
};

USTRUCT()
struct FMassAIMoveInstanceData
{
	GENERATED_BODY()
	/** Direction vector or world destination, depending on Mode. */
	UPROPERTY(EditAnywhere, Category = Input, meta = (Optional))
	FVector Destination = FVector::ForwardVector;
	UPROPERTY(EditAnywhere, Category = Parameter, meta = (ClampMin = "0"))
	float StopDistance = 50.f;
	UPROPERTY(EditAnywhere, Category = Parameter, meta = (ClampMin = "0"))
	float ResumeDistanceMargin = 25.f;
	UPROPERTY(EditAnywhere, Category = Parameter, meta = (ClampMin = "0", ClampMax = "1"))
	float SpeedScale = 1.f;
	UPROPERTY(EditAnywhere, Category = Parameter, meta = (ClampMin = "0", ClampMax = "1"))
	float StopRangeScale = 0.9f;
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bUse2DDistance = true;
	UPROPERTY()
	uint32 OwnerSerial = 0;
};

USTRUCT(meta = (DisplayName = "Massbility Move"))
struct MASSBILITYAI_API FMassAIMoveTask : public FMassbilityTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FMassAIMoveInstanceData;
	UPROPERTY(EditAnywhere, Category = Parameter)
	EMassAIMoveMode Mode = EMassAIMoveMode::Target;
	/** Optional: derive stopping distance and distance metric from a bound ability. */
	UPROPERTY(EditAnywhere, Category = Parameter)
	FGameplayTag AbilityRole;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext&, const FStateTreeTransitionResult&) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext&, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext&, const FStateTreeTransitionResult&) const override;
};

/** Ground MassDriven navigation. Location and Target are the supported modes. */
USTRUCT(meta = (DisplayName = "Massbility Navigate To"))
struct MASSBILITYAI_API FMassAINavigateTask : public FMassAIMoveTask
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext&, const FStateTreeTransitionResult&) const override;
};

USTRUCT()
struct FMassAIAbilityInstanceData
{
	GENERATED_BODY()
	UPROPERTY()
	uint32 RequestId = 0;
};

USTRUCT(meta = (DisplayName = "Massbility Activate Ability"))
struct MASSBILITYAI_API FMassAIAbilityTask : public FMassbilityTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FMassAIAbilityInstanceData;
	UPROPERTY(EditAnywhere, Category = Parameter)
	FGameplayTag AbilityRole;
	UPROPERTY(EditAnywhere, Category = Parameter)
	bool bStopMovement = true;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext&, const FStateTreeTransitionResult&) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext&, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext&, const FStateTreeTransitionResult&) const override;
};

USTRUCT(meta = (DisplayName = "Massbility Acquire Target"))
struct MASSBILITYAI_API FMassAIAcquireTargetTask : public FMassbilityTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext&, const FStateTreeTransitionResult&) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext&, float DeltaTime) const override;
};

USTRUCT(meta = (DisplayName = "Massbility Clear Target"))
struct MASSBILITYAI_API FMassAIClearTargetTask : public FMassbilityTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext&, const FStateTreeTransitionResult&) const override;
};
