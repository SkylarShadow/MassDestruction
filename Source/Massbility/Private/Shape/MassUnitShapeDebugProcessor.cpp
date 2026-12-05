#include "Shape/MassUnitShapeDebugProcessor.h"

#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Mass/EntityFragments.h"
#include "MassExecutionContext.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> ShapeDebugMode(TEXT("mass.Debug.Shapes"), 1,
		TEXT("0: off; 1 (default): draw shapes selected by UnitDefinition; 2: draw all shapes."));
	TAutoConsoleVariable<int32> ShapeDebugMaxUnits(TEXT("mass.Debug.Shapes.MaxUnits"), 0,
		TEXT("Maximum number of Mass units to draw per simulation tick. 0 (default): unlimited."));

#if ENABLE_DRAW_DEBUG
	void DrawCompiledShape(UWorld& World, const FTransform& Transform,
		const FMassUnitShapeData& Shape, const FColor Color)
	{
		const FVector Origin = Transform.GetLocation();
		const FVector Center = Origin + Transform.GetRotation().RotateVector(Shape.LocalOffset);
		if (Shape.Kind == EMassUnitShapeKind::Capsule)
		{
			DrawDebugCapsule(&World, Center, Shape.HalfHeight, Shape.Radius,
				Transform.GetRotation(), Color, false, 0.0f, 0, 1.0f);
		}
		else
		{
			DrawDebugPoint(&World, Center, 8.0f, Color, false, 0.0f);
			DrawDebugSphere(&World, Center, FMath::Max(1.0f, Shape.HitTolerance),
				8, Color, false, 0.0f, 0, 1.0f);
		}
		if (!Shape.LocalOffset.IsNearlyZero())
		{
			DrawDebugLine(&World, Origin, Center, Color, false, 0.0f, 0, 1.0f);
			DrawDebugPoint(&World, Origin, 6.0f, FColor::White, false, 0.0f);
		}
	}
#endif
}

UMassUnitShapeDebugProcessor::UMassUnitShapeDebugProcessor() : EntityQuery(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::AllNetModes);
	ExecutionOrder.ExecuteInGroup = TEXT("Massbility.ShapeDebug");
	ExecutionOrder.ExecuteAfter.Add(TEXT("Massbility.UnitMovement"));
	ExecutionOrder.ExecuteAfter.Add(TEXT("Massbility.Death"));
}

bool UMassUnitShapeDebugProcessor::ShouldAllowQueryBasedPruning(const bool bRuntimeMode) const
{
	return false;
}

void UMassUnitShapeDebugProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
	EntityQuery.AddRequirement<FMassUnitFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddRequirement<FMassUnitMovementShapeFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddRequirement<FMassUnitHitShapeFragment>(EMassFragmentAccess::ReadOnly);
}

void UMassUnitShapeDebugProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
#if ENABLE_DRAW_DEBUG
	const int32 Mode = ShapeDebugMode.GetValueOnGameThread();
	const int32 MaxUnits = FMath::Max(0, ShapeDebugMaxUnits.GetValueOnGameThread());
	if (Mode <= 0) return;
	UWorld* World = Context.GetWorld();
	UMassRuntimeSubsystem* Runtime = World ? World->GetSubsystem<UMassRuntimeSubsystem>() : nullptr;
	if (!Runtime) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (Tick == LastDrawTick) return;
	LastDrawTick = Tick;
	int32 Drawn = 0;
	EntityQuery.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		const auto Units = Chunk.GetFragmentView<FMassUnitFragment>();
		const auto States = Chunk.GetFragmentView<FMassStateFragment>();
		const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
		const auto MovementShapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
		const auto HitShapes = Chunk.GetFragmentView<FMassUnitHitShapeFragment>();
		for (auto It = Chunk.CreateEntityIterator(); It && (MaxUnits == 0 || Drawn < MaxUnits); ++It)
		{
			if (EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)) continue;
			const UMassUnitDefinition* Definition = Runtime->FindUnitDefinition(Units[It].UnitDefinitionId);
			if (!Definition) continue;
			const bool bMovement = Mode >= 2 || Definition->ShouldDebugMovementShape();
			const bool bHit = Mode >= 2 || Definition->ShouldDebugHitShape();
			if (!bMovement && !bHit) continue;
			const FTransform& Transform = Transforms[It].GetTransform();
			if (bMovement)
				DrawCompiledShape(*World, Transform, MovementShapes[It].Shape, Definition->GetMovementShapeDebugColor());
			if (bHit)
				DrawCompiledShape(*World, Transform, HitShapes[It].Shape, Definition->GetHitShapeDebugColor());
			++Drawn;
		}
	});
#endif
}
