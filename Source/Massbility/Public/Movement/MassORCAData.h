#pragma once
#include "CoreMinimal.h"

struct FMassORCASettings
{
	bool bEnabled = false;
	float Radius = 0, NeighborDistance = 400, TimeHorizon = 1.5f, WallTimeHorizon = .5f;
	int32 MaxNeighbors = 12;
};

/** Allowed velocity satisfies dot(Normal, Velocity) >= Offset. */
struct FMassORCAPlane
{
	FVector2D Normal = FVector2D::ZeroVector;
	double Offset = 0;
};
