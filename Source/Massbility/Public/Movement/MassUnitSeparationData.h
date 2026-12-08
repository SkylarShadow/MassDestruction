#pragma once
#include "CoreMinimal.h"

/** Compiled per-unit settings. Disabled unless a separation trait is supplied. */
struct FMassUnitSeparationData
{
	float Radius = 0;
	float HalfHeight = 0;
	float Strength = 6;
	float MaxSpeed = 120;
	float PushWeight = 1;
	float Tolerance = 0.1f;
	bool bEnabled = false;
	/** Runtime override for abilities; disabling also removes this unit as an obstacle. */
	bool bSuppressed = false;
};
