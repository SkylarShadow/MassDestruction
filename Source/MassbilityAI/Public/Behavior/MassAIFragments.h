#pragma once
#include "MassEntityTypes.h"
#include "MassStateTreeTypes.h"
#include "MassAIFragments.generated.h"

UENUM()
enum class EMassAIMoveMode : uint8 { None, Direction, Location, Target, AwayFromTarget };

UENUM(BlueprintType)
enum class EMassNavigationFailure : uint8
{
	None, InvalidConfiguration, InvalidTarget, NoNavigationData, ProjectionFailed,
	Unreachable, UnsupportedLink, QueryTimeout, Stuck, Cancelled
};

USTRUCT()
struct MASSBILITYAI_API FMassMoveIntentFragment : public FMassFragment
{
	GENERATED_BODY()
	EMassAIMoveMode Mode = EMassAIMoveMode::None;
	FVector Destination = FVector::ZeroVector;
	float StopDistance = 0.f;
	float ResumeDistanceMargin = 25.f;
	float SpeedScale = 1.f;
	bool bArrived = false;
	bool bFailed = false;
	bool bUse2DDistance = true;
	uint32 OwnerSerial = 0;
	bool bUseNavigation = false;
	EMassNavigationFailure NavigationFailure = EMassNavigationFailure::None;
};

USTRUCT()
struct MASSBILITYAI_API FMassAIBehaviorFragment : public FMassFragment
{
	GENERATED_BODY()
	int32 ConfigId = INDEX_NONE;
	uint32 NextDecisionTick = 0;
	uint32 LastDecisionTick = 0;
	uint32 LastRequestId = 0;
	uint8 LastRequestStatus = 0;
	bool bStarted = false;
	bool bStopped = false;
	FMassStateTreeInstanceHandle InstanceHandle;
};
