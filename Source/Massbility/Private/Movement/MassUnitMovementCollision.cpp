#include "Movement/MassUnitMovementCollision.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Engine/World.h"

FMassMovementResolveResult MassUnitMovementCollision::Resolve(UWorld& World,
	const FMassMovementResolveParams& Params, const FMassUnitMovementFragment& Movement)
{
	FMassMovementResolveResult Result;
	if (Params.DesiredDelta.ContainsNaN())
	{
		Result.bBlocked = true;
		Result.bFinished = true;
		return Result;
	}
	if (Params.CollisionPolicy == EMassForcedMovementCollisionPolicy::Ignore
		|| Params.DesiredDelta.IsNearlyZero())
	{
		Result.AppliedDelta = Params.DesiredDelta;
		return Result;
	}
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		FMath::Max(1.0f, Movement.Radius), FMath::Max(1.0f, Movement.Radius, Movement.HalfHeight));
	const FVector Start = Params.CurrentLocation;
	const FVector End = Start + Params.DesiredDelta;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(MassUnitMovement), false);
	FHitResult Hit;
	if (!World.SweepSingleByChannel(Hit, Start, End, FQuat::Identity,
		Movement.WorldCollisionChannel.GetValue(), Shape, Query) || !Hit.bBlockingHit)
	{
		Result.AppliedDelta = Params.DesiredDelta;
		return Result;
	}
	Result.bBlocked = true;
	Result.AppliedDelta = Params.DesiredDelta * FMath::Clamp(Hit.Time - 0.001f, 0.0f, 1.0f);
	if (Params.CollisionPolicy == EMassForcedMovementCollisionPolicy::Stop)
	{
		Result.bFinished = true;
		return Result;
	}
	const FVector Remaining = Params.DesiredDelta * (1.0f - Hit.Time);
	const FVector Slide = FVector::VectorPlaneProject(Remaining, Hit.Normal);
	if (!Slide.IsNearlyZero())
	{
		FHitResult SlideHit;
		const FVector SlideStart = Start + Result.AppliedDelta;
		if (World.SweepSingleByChannel(SlideHit, SlideStart, SlideStart + Slide,
			FQuat::Identity, Movement.WorldCollisionChannel.GetValue(), Shape, Query) && SlideHit.bBlockingHit)
		{
			Result.AppliedDelta += Slide * FMath::Clamp(SlideHit.Time - 0.001f, 0.0f, 1.0f);
		}
		else
		{
			Result.AppliedDelta += Slide;
		}
	}
	if (Result.AppliedDelta.IsNearlyZero())
	{
		Result.bFinished = true;
	}
	return Result;
}

bool MassUnitMovementCollision::FindGround(UWorld& World, const FVector& Location,
	const FMassUnitMovementFragment& Movement, FVector& OutGroundLocation)
{
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(MassUnitGround), false);
	const FVector Start = Location + FVector(0, 0, Movement.HalfHeight);
	const FVector End = Location - FVector(0, 0, Movement.GroundTraceDepth + Movement.HalfHeight);
	if (!World.LineTraceSingleByChannel(Hit, Start, End,
		Movement.WorldCollisionChannel.GetValue(), Query) || !Hit.bBlockingHit)
	{
		return false;
	}
	OutGroundLocation = FVector(Location.X, Location.Y, Hit.ImpactPoint.Z + Movement.HalfHeight);
	return true;
}
