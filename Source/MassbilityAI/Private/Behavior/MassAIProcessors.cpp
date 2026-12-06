#include "Behavior/MassAIProcessors.h"
#include "MassAIHelpers.h"
#include "Behavior/MassBehaviorFragments.h"
#include "Core/MassRuntimeSubsystem.h"
#include "MassMovementFragments.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Targeting/MassSpatialSubsystem.h"
#include "MassSignalSubsystem.h"
#include "MassStateTreeSubsystem.h"
#include "StateTree.h"
#include "Misc/ScopeExit.h"

UMassAIBehaviorProcessor::UMassAIBehaviorProcessor() : Query(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::Standalone | EProcessorExecutionFlags::Server);
	ExecutionOrder.ExecuteInGroup = TEXT("Massbility.AI");
	ExecutionOrder.ExecuteAfter.Add(TEXT("Massbility.Targeting"));
	ExecutionOrder.ExecuteBefore.Add(TEXT("Massbility.Ability"));
}
void UMassAIBehaviorProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>&)
{
	Query.AddRequirement<FMassAIBehaviorFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassMoveIntentFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassDesiredMovementFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassVelocityFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassTargetFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassAbilityFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassUnitFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddTagRequirement<FMassAIControlledTag>(EMassFragmentPresence::All);
	Query.AddSubsystemRequirement<UMassSignalSubsystem>(EMassFragmentAccess::ReadWrite);
	Query.AddSubsystemRequirement<UMassStateTreeSubsystem>(EMassFragmentAccess::ReadWrite);
}
void UMassAIBehaviorProcessor::Execute(FMassEntityManager& Manager, FMassExecutionContext& Context)
{
	auto* Runtime = Context.GetWorld()->GetSubsystem<UMassRuntimeSubsystem>();
	auto* AI = Context.GetWorld()->GetSubsystem<UMassAIBehaviorSubsystem>();
	auto* Spatial = Context.GetWorld()->GetSubsystem<UMassSpatialSubsystem>();
	if (!Runtime || !AI || !Spatial) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (LastTick == Tick) return;
	LastTick = Tick;
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		auto States = Chunk.GetMutableFragmentView<FMassAIBehaviorFragment>();
		auto Targets = Chunk.GetMutableFragmentView<FMassTargetFragment>();
		auto Moves = Chunk.GetMutableFragmentView<FMassMoveIntentFragment>();
		const auto Units = Chunk.GetFragmentView<FMassUnitFragment>();
		const auto Flags = Chunk.GetFragmentView<FMassStateFragment>();
		const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
		const auto Abilities = Chunk.GetFragmentView<FMassAbilityFragment>();
		for (FMassExecutionContext::FEntityIterator It = Chunk.CreateEntityIterator(); It; ++It)
		{
			auto& State = States[It];
			const auto* Config = AI->Find(State.ConfigId);
			if (!Config || State.bStopped) continue;
			const auto Entity = Chunk.GetEntity(It);
			const auto* Trait = Config->Trait;
			auto& Pool = Chunk.GetMutableSubsystemChecked<UMassStateTreeSubsystem>();
			if (!State.InstanceHandle.IsValid()) State.InstanceHandle = Pool.AllocateInstanceData(Trait->StateTreeRef.GetStateTree());
			auto* Instance = Pool.GetInstanceData(State.InstanceHandle);
			if (!Instance) { State.bStopped = true; continue; }
			bool bReleaseInstance = false;
			ON_SCOPE_EXIT
			{
				if (bReleaseInstance) { Pool.FreeInstanceData(State.InstanceHandle); State.InstanceHandle = {}; }
			};
			FMassStateTreeExecutionContext TreeContext(*AI, *Trait->StateTreeRef.GetStateTree(), *Instance, Chunk);
			TreeContext.SetEntity(Entity);
			if (EnumHasAnyFlags(Flags[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead))
			{
				if (State.bStarted) TreeContext.Stop();
				State.bStopped = true;
				Moves[It].Mode = EMassAIMoveMode::None;
				Targets[It].Target = {};
				bReleaseInstance = true;
				continue;
			}
			auto& Target = Targets[It];
			const auto OldTarget = Target.Target;
			const FVector Location = Transforms[It].GetTransform().GetLocation();
			bool bValid = MassbilityAI::TargetValid(Manager, Entity, Target.Target);
			if (bValid)
			{
				const auto& TargetState = Manager.GetFragmentDataChecked<FMassStateFragment>(Target.Target);
				Target.LastKnownLocation = Manager.GetFragmentDataChecked<FTransformFragment>(Target.Target).GetTransform().GetLocation();
				bValid = FVector::DistSquared(Location, Target.LastKnownLocation) <= FMath::Square(Trait->Targeting.LoseTargetRadius)
					&& TargetState.RuntimeTags.ContainsAll(Config->RequiredTags) && !TargetState.RuntimeTags.ContainsAny(Config->BlockedTags);
			}
			if (!bValid) { Target.Target = {}; Target.LastKnownLocation = FVector::ZeroVector; }
			if (Trait->Targeting.bEnableTargetAcquisition && FMassSimulationClock::HasReached(Tick, Target.NextRefreshTick))
			{
				Target.NextRefreshTick = Tick + Config->RefreshTicks;
				if (!bValid || !Trait->Targeting.bKeepCurrentTarget)
				{
					FMassEntityHandle Candidate;
					FVector CandidateLocation;
					if (Spatial->FindNearestHostile(Entity, Location, Units[It].TeamId, Trait->Targeting.SenseRadius,
						Config->RequiredTags, Config->BlockedTags, Candidate, CandidateLocation))
					{ Target.Target = Candidate; Target.LastKnownLocation = CandidateLocation; }
				}
			}
			const auto& Ability = Abilities[It];
			const bool bChanged = OldTarget != Target.Target || Moves[It].bArrived || Moves[It].bFailed
				|| State.LastRequestId != Ability.TrackedRequestId || State.LastRequestStatus != static_cast<uint8>(Ability.RequestStatus);
			if (State.bStarted && !bChanged && !FMassSimulationClock::HasReached(Tick, State.NextDecisionTick)) continue;
			State.LastRequestId = Ability.TrackedRequestId;
			State.LastRequestStatus = static_cast<uint8>(Ability.RequestStatus);
			const float Delta = static_cast<float>(Tick - State.LastDecisionTick) / Runtime->GetSimulationClock().GetTicksPerSecond();
			State.LastDecisionTick = Tick;
			State.NextDecisionTick = Tick + Config->DecisionTicks;
			EStateTreeRunStatus Status;
			if (!State.bStarted)
			{
				State.bStarted = true;
				State.NextDecisionTick += static_cast<uint32>(Entity.Index) % Config->DecisionTicks;
				Status = TreeContext.Start(&Trait->StateTreeRef.GetParameters());
			}
			else Status = TreeContext.Tick(Delta);
			if (Status != EStateTreeRunStatus::Running)
			{
				TreeContext.Stop();
				State.bStopped = true;
				Moves[It].Mode = EMassAIMoveMode::None;
				bReleaseInstance = true;
			}
		}
	});
}

UMassAIMoveIntentProcessor::UMassAIMoveIntentProcessor() : Query(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::Standalone | EProcessorExecutionFlags::Server);
	ExecutionOrder.ExecuteInGroup = TEXT("Massbility.AIMovement");
	ExecutionOrder.ExecuteBefore.Add(TEXT("Massbility.GroundMovement"));
	ExecutionOrder.ExecuteBefore.Add(TEXT("Massbility.FloatingMovement"));
}
void UMassAIMoveIntentProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>&)
{
	Query.AddRequirement<FMassMoveIntentFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassDesiredMovementFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassTargetFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassVitalFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddTagRequirement<FMassAIControlledTag>(EMassFragmentPresence::All);
}
void UMassAIMoveIntentProcessor::Execute(FMassEntityManager& Manager, FMassExecutionContext& Context)
{
	const auto* Runtime = Context.GetWorld()->GetSubsystem<UMassRuntimeSubsystem>();
	if (!Runtime) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (Tick == LastTick) return;
	LastTick = Tick;
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		auto Moves = Chunk.GetMutableFragmentView<FMassMoveIntentFragment>();
		auto Inputs = Chunk.GetMutableFragmentView<FMassDesiredMovementFragment>();
		const auto Targets = Chunk.GetFragmentView<FMassTargetFragment>();
		const auto Vitals = Chunk.GetFragmentView<FMassVitalFragment>();
		const auto Flags = Chunk.GetFragmentView<FMassStateFragment>();
		const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
		for (FMassExecutionContext::FEntityIterator It = Chunk.CreateEntityIterator(); It; ++It)
		{
			auto& Move = Moves[It];
			if (Move.bUseNavigation) continue;
			Inputs[It].DesiredVelocity = FVector::ZeroVector;
			if (Move.Mode == EMassAIMoveMode::None || EnumHasAnyFlags(Flags[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)) continue;
			FVector Destination = Move.Destination;
			if (Move.Mode == EMassAIMoveMode::Target || Move.Mode == EMassAIMoveMode::AwayFromTarget)
			{
				if (!MassbilityAI::TargetValid(Manager, Chunk.GetEntity(It), Targets[It].Target))
				{ Move.bFailed = true; continue; }
				Destination = Manager.GetFragmentDataChecked<FTransformFragment>(Targets[It].Target).GetTransform().GetLocation();
			}
			FVector Delta = Move.Mode == EMassAIMoveMode::Direction ? Destination : Destination - Transforms[It].GetTransform().GetLocation();
			if (Move.bUse2DDistance) Delta.Z = 0.f;
			const float Distance = Delta.Size();
			if (Move.Mode != EMassAIMoveMode::Direction)
			{
				if (Move.Mode == EMassAIMoveMode::AwayFromTarget)
				{
					Move.bArrived = Distance >= Move.StopDistance;
					Delta = Distance > UE_SMALL_NUMBER ? -Delta : FVector::ForwardVector;
				}
				else Move.bArrived = Distance <= Move.StopDistance + (Move.bArrived ? Move.ResumeDistanceMargin : 0.f);
				if (Move.bArrived) continue;
			}
			Inputs[It].DesiredVelocity = Delta.GetSafeNormal() * FMath::Max(0.f, Vitals[It].MoveSpeed) * Move.SpeedScale;
		}
	});
}

UMassAIBehaviorDestructor::UMassAIBehaviorDestructor() : Query(*this)
{
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::AllNetModes);
	ObservedTypes.Add(FMassAIBehaviorFragment::StaticStruct());
	ObservedOperations = EMassObservedOperationFlags::Remove;
}
void UMassAIBehaviorDestructor::ConfigureQueries(const TSharedRef<FMassEntityManager>&)
{
	Query.AddRequirement<FMassAIBehaviorFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassMoveIntentFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassDesiredMovementFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassVelocityFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddSubsystemRequirement<UMassSignalSubsystem>(EMassFragmentAccess::ReadWrite);
	Query.AddSubsystemRequirement<UMassStateTreeSubsystem>(EMassFragmentAccess::ReadWrite);
}
void UMassAIBehaviorDestructor::Execute(FMassEntityManager&, FMassExecutionContext& Context)
{
	auto* AI = Context.GetWorld()->GetSubsystem<UMassAIBehaviorSubsystem>();
	if (!AI) return;
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		auto States = Chunk.GetMutableFragmentView<FMassAIBehaviorFragment>();
		for (FMassExecutionContext::FEntityIterator It = Chunk.CreateEntityIterator(); It; ++It)
		{
			auto& State = States[It];
			const auto* Config = AI->Find(State.ConfigId);
			auto& Pool = Chunk.GetMutableSubsystemChecked<UMassStateTreeSubsystem>();
			auto* Instance = State.InstanceHandle.IsValid() ? Pool.GetInstanceData(State.InstanceHandle) : nullptr;
			if (Config && Instance && State.bStarted && !State.bStopped)
			{
				FMassStateTreeExecutionContext Tree(*AI, *Config->Trait->StateTreeRef.GetStateTree(), *Instance, Chunk);
				Tree.SetEntity(Chunk.GetEntity(It));
				Tree.Stop();
			}
			if (State.InstanceHandle.IsValid()) Pool.FreeInstanceData(State.InstanceHandle);
			if (auto* Nav = Context.GetWorld()->GetSubsystem<UMassbilityNavigationSubsystem>()) Nav->Cancel(Chunk.GetEntity(It));
			State.InstanceHandle = {};
		}
	});
}
