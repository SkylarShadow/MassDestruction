#include "StateTree/MassAIStateTreeTasks.h"
#include "MassAIHelpers.h"
#include "Navigation/MassbilityNavigationSubsystem.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Agent/MassUnitAgentFragments.h"
#include "MassEntityView.h"

EStateTreeRunStatus FMassAIWaitTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	auto& Data = Context.GetInstanceData(*this);
	Data.Elapsed = 0.f;
	if (!FMath::IsFinite(Data.Duration)) return EStateTreeRunStatus::Failed;
	if (Data.bStopMovement) MassbilityAI::StopMovement(static_cast<FMassStateTreeExecutionContext&>(Context));
	return Data.Duration == 0.f ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}
EStateTreeRunStatus FMassAIWaitTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	auto& Data = Context.GetInstanceData(*this);
	Data.Elapsed += DeltaTime;
	return Data.Duration >= 0.f && Data.Elapsed >= Data.Duration ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}
EStateTreeRunStatus FMassAIMoveTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	auto& Data = Context.GetInstanceData(*this);
	auto& Intent = Mass.GetEntityManager().GetFragmentDataChecked<FMassMoveIntentFragment>(Mass.GetEntity());
	if (Data.Destination.ContainsNaN() || !FMath::IsFinite(Data.StopDistance) || Data.StopDistance < 0.f
		|| !FMath::IsFinite(Data.ResumeDistanceMargin) || Data.ResumeDistanceMargin < 0.f
		|| !FMath::IsFinite(Data.SpeedScale) || Data.SpeedScale < 0.f || Data.SpeedScale > 1.f
		|| !FMath::IsFinite(Data.StopRangeScale) || Data.StopRangeScale < 0.f || Data.StopRangeScale > 1.f)
		return EStateTreeRunStatus::Failed;
	float Distance = Data.StopDistance;
	bool b2D = Data.bUse2DDistance;
	if (AbilityRole.IsValid())
	{
		uint8 Slot = 0;
		const auto* Ability = MassbilityAI::ResolveAbility(Mass, AbilityRole, Slot);
		if (!Ability) return EStateTreeRunStatus::Failed;
		Distance = FMath::Sqrt(Ability->RangeSquared) * Data.StopRangeScale;
		b2D = Ability->bUse2DDistance;
	}
	MassbilityAI::StopMovement(Mass);
	Intent.bUseNavigation = false;
	Intent.NavigationFailure = EMassNavigationFailure::None;
	Intent.Mode = Mode;
	Intent.Destination = Data.Destination;
	Intent.StopDistance = Distance;
	Intent.ResumeDistanceMargin = Data.ResumeDistanceMargin;
	Intent.SpeedScale = Data.SpeedScale;
	Intent.bUse2DDistance = b2D;
	Intent.bArrived = false;
	Intent.bFailed = false;
	Data.OwnerSerial = ++Intent.OwnerSerial;
	return Mode == EMassAIMoveMode::None ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FMassAINavigateTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	const FMassEntityView View(Mass.GetEntityManager(), Mass.GetEntity());
	if ((Mode != EMassAIMoveMode::Location && Mode != EMassAIMoveMode::Target)
		|| !View.HasTag<FMassUnitGroundMovementTag>() || View.HasTag<FMassOwnerDrivenAgentTag>())
	{
		MassbilityAI::StopMovement(Mass);
		auto& Intent = Mass.GetEntityManager().GetFragmentDataChecked<FMassMoveIntentFragment>(Mass.GetEntity());
		Intent.NavigationFailure = EMassNavigationFailure::InvalidConfiguration;
		Intent.bFailed = true;
		return EStateTreeRunStatus::Failed;
	}
	const auto Result = FMassAIMoveTask::EnterState(Context, Transition);
	if (Result == EStateTreeRunStatus::Running)
		Mass.GetEntityManager().GetFragmentDataChecked<FMassMoveIntentFragment>(Mass.GetEntity()).bUseNavigation = true;
	return Result;
}
EStateTreeRunStatus FMassAIMoveTask::Tick(FStateTreeExecutionContext& Context, float) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	const auto& Intent = Mass.GetEntityManager().GetFragmentDataChecked<FMassMoveIntentFragment>(Mass.GetEntity());
	if (Intent.bFailed || Intent.OwnerSerial != Context.GetInstanceData(*this).OwnerSerial) return EStateTreeRunStatus::Failed;
	return Intent.bArrived ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}
void FMassAIMoveTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	auto& Intent = Mass.GetEntityManager().GetFragmentDataChecked<FMassMoveIntentFragment>(Mass.GetEntity());
	if (Intent.OwnerSerial == Context.GetInstanceData(*this).OwnerSerial) MassbilityAI::StopMovement(Mass);
}
EStateTreeRunStatus FMassAIAbilityTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	auto& Data = Context.GetInstanceData(*this);
	Data.RequestId = 0;
	uint8 Slot = 0;
	if (!MassbilityAI::ResolveAbility(Mass, AbilityRole, Slot)) return EStateTreeRunStatus::Failed;
	if (bStopMovement) MassbilityAI::StopMovement(Mass);
	auto* Abilities = Context.GetWorld()->GetSubsystem<UMassAbilitySubsystem>();
	const auto& Target = Mass.GetEntityManager().GetFragmentDataChecked<FMassTargetFragment>(Mass.GetEntity());
	Data.RequestId = Abilities->QueueTrackedAbility(Mass.GetEntity(), Slot, Target.Target);
	return Data.RequestId ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}
EStateTreeRunStatus FMassAIAbilityTask::Tick(FStateTreeExecutionContext& Context, float) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	const auto* Abilities = Context.GetWorld()->GetSubsystem<UMassAbilitySubsystem>();
	const auto Status = Abilities->GetRequestStatus(Mass.GetEntity(), Context.GetInstanceData(*this).RequestId);
	if (Status == EMassAbilityRequestStatus::Succeeded) return EStateTreeRunStatus::Succeeded;
	return Status == EMassAbilityRequestStatus::Pending || Status == EMassAbilityRequestStatus::Running
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}
void FMassAIAbilityTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	Context.GetWorld()->GetSubsystem<UMassAbilitySubsystem>()->ReleaseTrackedRequest(Mass.GetEntity(), Context.GetInstanceData(*this).RequestId);
}
EStateTreeRunStatus FMassAIAcquireTargetTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	Mass.GetEntityManager().GetFragmentDataChecked<FMassTargetFragment>(Mass.GetEntity()).NextRefreshTick = 0;
	return Tick(Context, 0.f);
}
EStateTreeRunStatus FMassAIAcquireTargetTask::Tick(FStateTreeExecutionContext& Context, float) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	const auto Target = Mass.GetEntityManager().GetFragmentDataChecked<FMassTargetFragment>(Mass.GetEntity()).Target;
	return MassbilityAI::TargetValid(Mass.GetEntityManager(), Mass.GetEntity(), Target) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}
EStateTreeRunStatus FMassAIClearTargetTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	auto& Target = Mass.GetEntityManager().GetFragmentDataChecked<FMassTargetFragment>(Mass.GetEntity());
	Target.Target = {}; Target.LastKnownLocation = FVector::ZeroVector;
	return EStateTreeRunStatus::Succeeded;
}
