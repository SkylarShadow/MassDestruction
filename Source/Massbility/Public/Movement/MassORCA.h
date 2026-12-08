#pragma once
#include "CoreMinimal.h"
#include "Mass/EntityHandle.h"
#include "Movement/MassORCAData.h"

struct FMassORCASample
{
	FMassEntityHandle Entity;
	FVector Center = FVector::ZeroVector;
	FVector2D Velocity = FVector2D::ZeroVector, Preferred = FVector2D::ZeroVector;
	float Radius = 1, HalfHeight = 1, MaxSpeed = 0;
	bool bReciprocal = false;
	FMassORCASettings Settings;
};

namespace MassORCA
{
	/** Small consistent passing preference for neighborhoods; breaks head-on symmetry. */
	inline FVector2D PassingPreference(FVector2D Preferred)
	{ return Preferred + FVector2D(-Preferred.Y, Preferred.X) * .05; }
	MASSBILITY_API FMassORCAPlane AgentPlane(const FMassORCASample& Self, const FMassORCASample& Other, float Dt);
	/** Solves the 2D half-plane constraints inside the speed circle; reports infeasibility. */
	MASSBILITY_API bool Solve(TConstArrayView<FMassORCAPlane> Planes, FVector2D Preferred, float MaxSpeed, FVector2D& Result);
}
