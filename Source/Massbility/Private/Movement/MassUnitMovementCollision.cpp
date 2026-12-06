#include "Movement/MassUnitMovementCollision.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Engine/World.h"

namespace
{
	bool TraceMovement(UWorld& World, const FVector& Start, const FVector& End,
		const FQuat& Rotation, const FMassUnitShapeData& Shape, ECollisionChannel Channel,
		const FCollisionQueryParams& Query, FHitResult& OutHit)
	{
		if (Shape.Kind == EMassUnitShapeKind::Point)
		{
			return World.LineTraceSingleByChannel(OutHit, Start, End, Channel, Query);
		}
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(
			FMath::Max(1.0f, Shape.Radius), FMath::Max(1.0f, Shape.Radius, Shape.HalfHeight));
		return World.SweepSingleByChannel(OutHit, Start, End, Rotation, Channel, Capsule, Query);
	}
}

FMassMovementResolveResult MassUnitMovementCollision::Resolve(UWorld& World,
	const FMassMovementResolveParams& Params, const FMassUnitMovementFragment& Movement,
	const FMassUnitShapeData& Shape)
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
	const FVector ShapeOffset = Params.CurrentRotation.RotateVector(Shape.LocalOffset);
	const FVector Start = Params.CurrentLocation + ShapeOffset;
	const FVector End = Start + Params.DesiredDelta;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(MassUnitMovement), false);
	if (AActor* Owner = Movement.OwnerActor.Get()) Query.AddIgnoredActor(Owner);
	FHitResult Hit;
	if (!TraceMovement(World, Start, End, Params.CurrentRotation, Shape,
		Movement.WorldCollisionChannel.GetValue(), Query, Hit) || !Hit.bBlockingHit)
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
		if (TraceMovement(World, SlideStart, SlideStart + Slide, Params.CurrentRotation,
			Shape, Movement.WorldCollisionChannel.GetValue(), Query, SlideHit) && SlideHit.bBlockingHit)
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

bool MassUnitMovementCollision::FindGround(UWorld& World, const FTransform& Transform,
	const FMassUnitMovementFragment& Movement, const FMassUnitShapeData& Shape,
	FVector& OutGroundLocation)
{
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(MassUnitGround), false);
	if (AActor* Owner = Movement.OwnerActor.Get()) Query.AddIgnoredActor(Owner);
	const FVector ShapeCenter = Transform.GetLocation() + Transform.GetRotation().RotateVector(Shape.LocalOffset);
	const float GroundOffset = Shape.GroundOffset();
	// Start slightly above a point resting exactly on the surface so the trace can still find it.
	const FVector Start = ShapeCenter + FVector(0, 0, GroundOffset + 2.0f);
	const FVector End = ShapeCenter - FVector(0, 0, Movement.GroundTraceDepth + GroundOffset);
	if (!World.LineTraceSingleByChannel(Hit, Start, End,
		Movement.WorldCollisionChannel.GetValue(), Query) || !Hit.bBlockingHit)
	{
		return false;
	}
	// Keep swept capsules slightly above the floor. Exact contact can become an initial
	// overlap after float conversion in Chaos, blocking even a horizontal slide at t=0.
	const float FloorClearance = Shape.Kind == EMassUnitShapeKind::Point ? 0.f : 2.f;
	OutGroundLocation = FVector(Transform.GetLocation().X, Transform.GetLocation().Y,
		Hit.ImpactPoint.Z + GroundOffset + FloorClearance - Transform.GetRotation().RotateVector(Shape.LocalOffset).Z);
	return true;
}
