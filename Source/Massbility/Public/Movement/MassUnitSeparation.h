#pragma once

#include "CoreMinimal.h"
#include "Mass/EntityHandle.h"
#include "Movement/MassUnitSeparationData.h"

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
