#pragma once
#include "CoreMinimal.h"

enum class EMassNavigationBoundaryStatus : uint8 { Unavailable, WaitingForPath, Ready };

/** Visible boundary segment and geometry relative to the current agent feet. */
struct FMassNavigationBoundarySegment
{
	FVector Start, End;
	double Distance = 0;
	FVector2D AwayNormal = FVector2D::ZeroVector;
};

/** Borrowed game-thread view. Consume immediately, before another service mutation. */
struct FMassLocalNavigationBoundary
{
	EMassNavigationBoundaryStatus Status = EMassNavigationBoundaryStatus::Unavailable;
	float AgentRadius = 0;
	TConstArrayView<FMassNavigationBoundarySegment> Segments;
};
