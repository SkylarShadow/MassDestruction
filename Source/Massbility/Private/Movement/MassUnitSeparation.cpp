#include "Movement/MassUnitSeparation.h"

FIntPoint FMassSeparationGrid::Cell(const FVector& Position) const
{
	return FIntPoint(FMath::FloorToInt(Position.X / CellSize), FMath::FloorToInt(Position.Y / CellSize));
}

void FMassSeparationGrid::Build(TArray<FMassSeparationSample>&& InSamples)
{
	Samples = MoveTemp(InSamples);
	Cells.Reset();
	CellSize = 1;
	for (const auto& Sample : Samples) CellSize = FMath::Max(CellSize, Sample.Settings.Radius * 2);
	for (int32 I = 0; I < Samples.Num(); ++I) Cells.FindOrAdd(Cell(Samples[I].Center)).Add(I);
}

FVector FMassSeparationGrid::Solve(int32 Index, uint32 Tick, int32 CandidateBudget, int32 NeighborBudget) const
{
	const auto& Self = Samples[Index];
	if (Self.Settings.PushWeight <= 0) return FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	const FIntPoint Origin = Cell(Self.Center);
	int32 Candidates = 0, Neighbors = 0;
	// Rotate both cell order and dense-bucket sampling to avoid permanently starving neighbors.
	const uint32 Seed = static_cast<uint32>(Self.Entity.Index) * 747796405u + Tick * 2891336453u;
	for (int32 C = 0; C < 9 && Candidates < CandidateBudget && Neighbors < NeighborBudget; ++C)
	{
		const int32 Offset = (C + Seed % 9) % 9;
		const auto* Bucket = Cells.Find(Origin + FIntPoint(Offset % 3 - 1, Offset / 3 - 1));
		if (!Bucket) continue;
		for (int32 B = 0; B < Bucket->Num() && Candidates < CandidateBudget && Neighbors < NeighborBudget; ++B)
		{
			++Candidates;
			const int32 OtherIndex = (*Bucket)[(Seed % Bucket->Num() + B) % Bucket->Num()];
			if (OtherIndex == Index) continue;
			const auto& Other = Samples[OtherIndex];
			if (FMath::Abs(Self.Center.Z - Other.Center.Z) >= Self.Settings.HalfHeight + Other.Settings.HalfHeight) continue;
			FVector Away = Self.Center - Other.Center;
			Away.Z = 0;
			const float Distance = Away.Size();
			const float Limit = (Self.Settings.Radius + Other.Settings.Radius)
				* (1 - FMath::Max(Self.Settings.Tolerance, Other.Settings.Tolerance));
			if (Distance >= Limit) continue;
			++Neighbors;
			if (Distance > UE_SMALL_NUMBER) Away /= Distance;
			else
			{
				// Opposite, stable directions for a coincident pair (independent of iteration order).
				const uint32 Pair = static_cast<uint32>(FMath::Min(Self.Entity.Index, Other.Entity.Index)) * 1664525u
					+ static_cast<uint32>(FMath::Max(Self.Entity.Index, Other.Entity.Index)) * 1013904223u;
				const float Angle = (Pair % 1024) * (2.f * PI / 1024.f);
				Away = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (Self.Entity.Index < Other.Entity.Index ? 1 : -1);
			}
			const float Share = Self.Settings.PushWeight / (Self.Settings.PushWeight + Other.Settings.PushWeight);
			Velocity += Away * ((Limit - Distance) * Self.Settings.Strength * Share);
		}
	}
	return Velocity.GetClampedToMaxSize(Self.Settings.MaxSpeed);
}
