#pragma once

#include "CoreMinimal.h"
#include "Mass/EntityHandle.h"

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

struct FMassSeparationSample
{
	FMassEntityHandle Entity;
	FVector Center = FVector::ZeroVector;
	FMassUnitSeparationData Settings;
};

/** Immutable during Solve; cell and candidate work is bounded even in dense crowds. */
class MASSBILITY_API FMassSeparationGrid
{
public:
	void Build(TArray<FMassSeparationSample>&& InSamples);
	FVector Solve(int32 Index, uint32 Tick, int32 CandidateBudget, int32 NeighborBudget) const;
	TArray<FMassSeparationSample> Samples;
private:
	TMap<FIntPoint, TArray<int32>> Cells;
	float CellSize = 1;
	FIntPoint Cell(const FVector& Position) const;
};
