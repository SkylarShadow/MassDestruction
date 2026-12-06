#include "Navigation/MassbilityNavMeshNavigationTrait.h"

bool UMassbilityNavMeshNavigationTrait::Validate(FString& Error) const
{
	if (SupportedAgentIndex < -1 || ProjectionExtent.ContainsNaN() || ProjectionExtent.GetMin() <= 0
		|| !FMath::IsFinite(RepathInterval) || RepathInterval < .05f
		|| !FMath::IsFinite(TargetMoveThreshold) || TargetMoveThreshold < 1.f
		|| !FMath::IsFinite(StuckTimeout) || StuckTimeout < .1f
		|| MaxStuckRepaths < 0 || MaxStuckRepaths > 8
		|| !FMath::IsFinite(PathDeviationDistance) || PathDeviationDistance < 1.f)
	{
		Error = TEXT("Invalid NavMesh navigation settings: positive finite extents/intervals/distances and 0..8 stuck retries required.");
		return false;
	}
	return true;
}
