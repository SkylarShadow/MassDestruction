#include "Navigation/MassbilityNavigationProcessors.h"
#include "Navigation/MassbilityNavigationSubsystem.h"
#include "Behavior/MassBehaviorFragments.h"
#include "Agent/MassUnitAgentFragments.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassUnitDefinition.h"
#include "Entity/MassFragments.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassUnitAvoidanceFragments.h"
#include "Movement/MassUnitNavigationStateFragment.h"
#include "Movement/MassForcedMovementFragments.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Mass/EntityFragments.h"
#include "MassMovementFragments.h"
#include "MassExecutionContext.h"
#include "MassAIHelpers.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
void BuildORCAWallConstraints(const FMassLocalNavigationBoundary& Boundary, FMassUnitORCAFragment& ORCA)
{
	ORCA.NavigationWallCount = 0;
	if (Boundary.Status != EMassNavigationBoundaryStatus::Ready || !ORCA.Settings.bEnabled) return;
	const float Margin = 2.f + FMath::Max(0.f, ORCA.Settings.Radius - Boundary.AgentRadius);
	for (int32 I = 0; I < FMath::Min(Boundary.Segments.Num(), 16); ++I)
	{
		const auto& Wall = Boundary.Segments[I];
		ORCA.NavigationWalls[ORCA.NavigationWallCount++] = {
			Wall.AwayNormal, -FMath::Max(0., Wall.Distance - Margin) / ORCA.Settings.WallTimeHorizon};
	}
}
}

UMassbilityNavigationProcessor::UMassbilityNavigationProcessor() : Query(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::Standalone | EProcessorExecutionFlags::Server);
	ExecutionOrder.ExecuteInGroup = TEXT("Massbility.Navigation");
	ExecutionOrder.ExecuteBefore.Add(TEXT("Massbility.AIMovement"));
}
void UMassbilityNavigationProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>&)
{
	Query.AddRequirement<FMassMoveIntentFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassDesiredMovementFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassUnitORCAFragment>(EMassFragmentAccess::ReadWrite, EMassFragmentPresence::Optional);
	Query.AddRequirement<FMassUnitAvoidanceFragment>(EMassFragmentAccess::ReadOnly, EMassFragmentPresence::Optional);
	Query.AddRequirement<FMassUnitNavigationStateFragment>(EMassFragmentAccess::ReadWrite, EMassFragmentPresence::Optional);
	Query.AddRequirement<FMassUnitFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassVitalFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassAbilityFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassTargetFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassForcedMovementFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassUnitMovementShapeFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddTagRequirement<FMassAIControlledTag>(EMassFragmentPresence::All);
	Query.AddTagRequirement<FMassUnitGroundMovementTag>(EMassFragmentPresence::All);
	Query.AddTagRequirement<FMassOwnerDrivenAgentTag>(EMassFragmentPresence::None);
}
void UMassbilityNavigationProcessor::Execute(FMassEntityManager& Manager, FMassExecutionContext& Context)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MassNavigationFollow);
	auto* Nav = Context.GetWorld()->GetSubsystem<UMassbilityNavigationSubsystem>();
	const auto* Runtime = Context.GetWorld()->GetSubsystem<UMassRuntimeSubsystem>();
	if (!Nav || !Runtime) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (Tick != LastTick)
	{
		LastTick = Tick;
		const float Dt = 1.f / Runtime->GetSimulationClock().GetTicksPerSecond();
		Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
		{
			auto Moves = Chunk.GetMutableFragmentView<FMassMoveIntentFragment>();
			auto Inputs = Chunk.GetMutableFragmentView<FMassDesiredMovementFragment>();
			auto ORCAs = Chunk.GetMutableFragmentView<FMassUnitORCAFragment>();
			auto Navigation = Chunk.GetMutableFragmentView<FMassUnitNavigationStateFragment>();
			const auto Avoidance = Chunk.GetFragmentView<FMassUnitAvoidanceFragment>();
			const auto Units = Chunk.GetFragmentView<FMassUnitFragment>();
			const auto Vitals = Chunk.GetFragmentView<FMassVitalFragment>();
			const auto States = Chunk.GetFragmentView<FMassStateFragment>();
			const auto Abilities = Chunk.GetFragmentView<FMassAbilityFragment>();
			const auto Targets = Chunk.GetFragmentView<FMassTargetFragment>();
			const auto Forced = Chunk.GetFragmentView<FMassForcedMovementFragment>();
			const auto Shapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
			const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
			for (auto It = Chunk.CreateEntityIterator(); It; ++It)
			{
				const auto Entity = Chunk.GetEntity(It);
				auto& Move = Moves[It];
				if (!ORCAs.IsEmpty()) ORCAs[It].NavigationWallCount = 0;
				if (!Navigation.IsEmpty()) Navigation[It].bNavigationWaiting = false;
				if (!Move.bUseNavigation) { Nav->Cancel(Entity); continue; }
				Inputs[It].DesiredVelocity = FVector::ZeroVector;
				if (Move.Mode == EMassAIMoveMode::None || Move.bFailed
					|| EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead))
				{ Nav->Cancel(Entity); continue; }
				FVector Goal = Move.Destination;
				if (Move.Mode == EMassAIMoveMode::Target)
				{
					const auto Target = Targets[It].Target;
					if (!MassbilityAI::TargetValid(Manager, Entity, Target))
					{ Move.bFailed = true; Move.NavigationFailure = EMassNavigationFailure::InvalidTarget; Nav->Cancel(Entity); continue; }
					const auto& TargetTransform = Manager.GetFragmentDataChecked<FTransformFragment>(Target).GetTransform();
					Goal = TargetTransform.GetLocation();
					if (const auto* Shape = Manager.GetFragmentDataPtr<FMassUnitMovementShapeFragment>(Target))
						Goal += TargetTransform.GetRotation().RotateVector(Shape->Shape.LocalOffset) - FVector(0,0,Shape->Shape.GroundOffset());
				}
				const auto* Definition = Runtime->FindUnitDefinition(Units[It].UnitDefinitionId);
				const auto* Config = Definition ? Cast<UMassbilityNavMeshNavigationTrait>(Definition->GetNavigationTrait()) : nullptr;
				Nav->UpdateAgent(Entity, Move, Config, Shapes[It].Shape, Transforms[It].GetTransform(), Goal,
					FMath::Max(0.f, Vitals[It].MoveSpeed) * Move.SpeedScale, Dt, Forced[It].bActive, Inputs[It].DesiredVelocity,
					!ORCAs.IsEmpty() && ORCAs[It].Settings.bEnabled && (Abilities[It].ActiveInstanceId != 0 || EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::MovementBlocked)),
					!Avoidance.IsEmpty() && Avoidance[It].bAvoidanceYielding);
				if (!Navigation.IsEmpty())
					Navigation[It].bNavigationWaiting = Nav->GetBoundaryStatus(Entity) == EMassNavigationBoundaryStatus::WaitingForPath;
				if (!ORCAs.IsEmpty() && ORCAs[It].Settings.bEnabled)
					BuildORCAWallConstraints(Nav->GetLocalNavigationBoundary(Entity, ORCAs[It].Settings.NeighborDistance), ORCAs[It]);
			}
		});
	}
	Nav->DispatchRequests();
}

UMassbilityNavigationBoundaryProcessor::UMassbilityNavigationBoundaryProcessor() : Query(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::Standalone | EProcessorExecutionFlags::Server);
	ExecutionOrder.ExecuteInGroup = TEXT("Massbility.NavigationBoundary");
	ExecutionOrder.ExecuteAfter.Add(TEXT("Massbility.UnitMovement"));
	ExecutionOrder.ExecuteBefore.Add(TEXT("Massbility.SpatialBuild"));
}
void UMassbilityNavigationBoundaryProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>&)
{
	Query.AddRequirement<FMassMoveIntentFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassVelocityFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassUnitMovementShapeFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddTagRequirement<FMassAIControlledTag>(EMassFragmentPresence::All);
	Query.AddTagRequirement<FMassUnitGroundMovementTag>(EMassFragmentPresence::All);
	Query.AddTagRequirement<FMassOwnerDrivenAgentTag>(EMassFragmentPresence::None);
}
void UMassbilityNavigationBoundaryProcessor::Execute(FMassEntityManager&, FMassExecutionContext& Context)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MassNavigationBoundary);
	const auto* Runtime = Context.GetWorld()->GetSubsystem<UMassRuntimeSubsystem>();
	const auto* Nav = Context.GetWorld()->GetSubsystem<UMassbilityNavigationSubsystem>();
	if (!Nav || !Runtime) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (Tick == LastTick) return;
	LastTick = Tick;
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		const auto Moves = Chunk.GetFragmentView<FMassMoveIntentFragment>();
		auto Movements = Chunk.GetMutableFragmentView<FMassUnitMovementFragment>();
		auto Velocities = Chunk.GetMutableFragmentView<FMassVelocityFragment>();
		const auto Shapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
		auto Transforms = Chunk.GetMutableFragmentView<FTransformFragment>();
		for (auto It = Chunk.CreateEntityIterator(); It; ++It)
		{
			if (!Moves[It].bUseNavigation || Movements[It].bForcedThisTick) continue;
			auto& Transform = Transforms[It].GetMutableTransform();
			const auto& Shape = Shapes[It].Shape;
			const FVector Feet = Transform.GetLocation() + Transform.GetRotation().RotateVector(Shape.LocalOffset) - FVector(0,0,Shape.GroundOffset());
			FVector SafeOrigin;
			if (!Nav->ConstrainMovement(Chunk.GetEntity(It), Feet, SafeOrigin))
			{
				Transform.SetLocation(SafeOrigin);
				Movements[It].Velocity = FVector::ZeroVector;
				Velocities[It].Value = FVector::ZeroVector;
			}
		}
	});
}
