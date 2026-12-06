#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Behavior/MassStateTreeBehaviorTrait.h"
#include "Behavior/MassAIProcessors.h"
#include "Behavior/MassAIFragments.h"
#include "Behavior/MassBehaviorFragments.h"
#include "StateTree/MassbilityStateTreeSchema.h"
#include "StateTree/MassAIStateTreeTasks.h"
#include "StateTree/MassAIStateTreeConditions.h"
#include "MassStateTreeExecutionContext.h"
#include "Ability/MassAbilitySubsystem.h"
#include "Effect/MassEffectDefinition.h"
#include "Effect/MassEffectSubsystem.h"
#include "Output/MassOutputSubsystem.h"
#include "Targeting/MassSpatialSubsystem.h"
#include "NativeGameplayTags.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassUnitDefinition.h"
#include "Entity/MassFragments.h"
#include "Movement/MassUnitMovementTrait.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "MassEntityView.h"
#include "MassExecutionContext.h"
#include "MassMovementFragments.h"
#include "Mass/EntityFragments.h"
#include "MassStateTreeSubsystem.h"
#include "Engine/World.h"
#include "StateTree.h"
#include "StateTreeEditorData.h"
#include "StateTreeState.h"
#include "StateTreeCompiler.h"
#include "StateTreeCompilerLog.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AIRequestTestEffect, "Massbility.Tests.AI.RequestEffect");

namespace
{
UWorld* MakeAIWorld()
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	return UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
}
void SetObject(UObject* Object, FName Property, UObject* Value)
{
	CastFieldChecked<FObjectPropertyBase>(Object->GetClass()->FindPropertyByName(Property))->SetObjectPropertyValue_InContainer(Object, Value);
}
UStateTree* MakeTree(UObject* Outer, bool bMove)
{
	auto* Tree = NewObject<UStateTree>(Outer);
	auto* Data = NewObject<UStateTreeEditorData>(Tree);
	Tree->EditorData = Data;
	Data->Schema = NewObject<UMassbilityStateTreeSchema>(Data);
	auto& Root = Data->AddSubTree(TEXT("Root"));
	if (bMove)
	{
		auto& Task = Root.AddTask<FMassAIMoveTask>();
		Task.GetNode().Mode = EMassAIMoveMode::Direction;
		Task.GetInstanceData().Destination = FVector::ForwardVector;
	}
	else Root.AddTask<FMassAIWaitTask>().GetInstanceData().Duration = -1.f;
	FStateTreeCompilerLog Log;
	FStateTreeCompiler Compiler(Log);
	if (!Compiler.Compile(*Tree)) { Log.DumpToLog(LogTemp); return nullptr; }
	return Tree;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassAIBehaviorLifecycleTest, "Massbility.AI.BehaviorLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassAIBehaviorLifecycleTest::RunTest(const FString&)
{
	UWorld* World = MakeAIWorld();
	if (!TestNotNull(TEXT("World"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Runtime = World->GetSubsystem<UMassRuntimeSubsystem>();
	auto& Manager = World->GetSubsystem<UMassEntitySubsystem>()->GetMutableEntityManager();
	auto* Definition = NewObject<UMassUnitDefinition>(World);
	auto* Idle = NewObject<UMassStateTreeBehaviorTrait>(Definition);
	auto* IdleTree = MakeTree(World, false);
	if (!TestNotNull(TEXT("Idle tree compiled"), IdleTree)) return false;
	Idle->StateTreeRef.SetStateTree(IdleTree);
	Idle->Targeting.bEnableTargetAcquisition = true;
	SetObject(Definition, TEXT("BehaviorTrait"), Idle);
	const auto A = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform::Identity);
	const auto B = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform::Identity);
	if (!TestTrue(TEXT("Idle units need neither skills nor movement"), A.IsSet() && B.IsSet())) return false;
	TestTrue(TEXT("Behavior controls automatic paths"), FMassEntityView(Manager, A).HasTag<FMassAIControlledTag>());

	auto* MovingDefinition = NewObject<UMassUnitDefinition>(World);
	auto* Moving = NewObject<UMassStateTreeBehaviorTrait>(MovingDefinition);
	auto* MoveTree = MakeTree(World, true);
	if (!TestNotNull(TEXT("Movement tree compiled"), MoveTree)) return false;
	Moving->StateTreeRef.SetStateTree(MoveTree);
	SetObject(MovingDefinition, TEXT("BehaviorTrait"), Moving);
	FString Error;
	TestFalse(TEXT("Moving tree rejects missing movement capability"), Moving->Validate(*Runtime, *MovingDefinition, false, Error));
	const auto Agent = Runtime->CreateUnit(*MovingDefinition, FTransform::Identity, INDEX_NONE, false, false);
	TestTrue(TEXT("Actor agent skips unused AI validation and initialization"), Manager.IsEntityValid(Agent));
	if (Manager.IsEntityValid(Agent))
	{
		TestFalse(TEXT("Actor agent has no AI tag"), FMassEntityView(Manager, Agent).HasTag<FMassAIControlledTag>());
		TestNull(TEXT("Actor agent allocates no AI state"), Manager.GetFragmentDataPtr<FMassAIBehaviorFragment>(Agent));
		Runtime->DestroyUnit(Agent);
	}
	SetObject(MovingDefinition, TEXT("MovementTrait"), NewObject<UMassUnitFloatingMovementTrait>(MovingDefinition));
	const auto C = Runtime->CreateUnitWithoutAbilities(*MovingDefinition, FTransform::Identity);
	if (!TestTrue(TEXT("Movement-only unit spawns"), C.IsSet())) return false;
	const auto Legacy = Runtime->CreateUnitWithoutAbilities(*NewObject<UMassUnitDefinition>(World), FTransform::Identity);
	if (!TestTrue(TEXT("Legacy unit spawns"), Legacy.IsSet())) return false;
	TestFalse(TEXT("Legacy unit not taken over"), FMassEntityView(Manager, Legacy).HasTag<FMassAIControlledTag>());

	auto* Behavior = NewObject<UMassAIBehaviorProcessor>(World);
	auto* Movement = NewObject<UMassAIMoveIntentProcessor>(World);
	Behavior->CallInitialize(World, Manager.AsShared());
	Movement->CallInitialize(World, Manager.AsShared());
	FMassExecutionContext Context(Manager, .05f, false);
	Context.SetExecutionType(EMassExecutionContextType::Processor);
	Behavior->CallExecute(Manager, Context);
	Movement->CallExecute(Manager, Context);
	const auto HandleA = Manager.GetFragmentDataChecked<FMassAIBehaviorFragment>(A).InstanceHandle;
	const auto HandleB = Manager.GetFragmentDataChecked<FMassAIBehaviorFragment>(B).InstanceHandle;
	TestTrue(TEXT("Shared asset uses independent instances"), HandleA.IsValid() && HandleB.IsValid() && HandleA.GetIndex() != HandleB.GetIndex());
	TestTrue(TEXT("Idle produces no velocity"), Manager.GetFragmentDataChecked<FMassDesiredMovementFragment>(A).DesiredVelocity.IsNearlyZero());
	TestTrue(TEXT("Direction task produces movement without a skill"), Manager.GetFragmentDataChecked<FMassDesiredMovementFragment>(C).DesiredVelocity.X > 0.f);
	// Perception is independent of a loadout or weapon range.
	Manager.GetFragmentDataChecked<FMassUnitFragment>(Legacy).TeamId = 1;
	Manager.GetFragmentDataChecked<FTransformFragment>(Legacy).GetMutableTransform().SetLocation(FVector(1000, 0, 0));
	auto* Spatial = World->GetSubsystem<UMassSpatialSubsystem>();
	Spatial->BeginBuild(400.f);
	Spatial->Add(Legacy, FVector(1000, 0, 0), 1, {}, {});
	Manager.GetFragmentDataChecked<FMassTargetFragment>(B).NextRefreshTick = 0;
	World->TimeSeconds += .1;
	Behavior->CallExecute(Manager, Context);
	TestTrue(TEXT("Unarmed unit acquires target by perception radius"), Manager.GetFragmentDataChecked<FMassTargetFragment>(B).Target == Legacy);
	{
		FStateTreeInstanceData ConditionData;
		FMassStateTreeExecutionContext ConditionContext(*World, *IdleTree, ConditionData, Context);
		ConditionContext.SetEntity(B);
		FMassAITargetCondition TooClose;
		TooClose.bTestDistance = true;
		TooClose.Distance = 300.f;
		TestFalse(TEXT("Distant enemy does not trigger retreat"), TooClose.TestCondition(ConditionContext));
		TooClose.Distance = 1200.f;
		TestTrue(TEXT("Custom retreat threshold works without a skill"), TooClose.TestCondition(ConditionContext));
		TooClose.bInvert = true;
		TestFalse(TEXT("Distance condition supports inversion"), TooClose.TestCondition(ConditionContext));
	}
	Manager.GetFragmentDataChecked<FMassTargetFragment>(C).Target = Legacy;
	auto& Intent = Manager.GetFragmentDataChecked<FMassMoveIntentFragment>(C);
	Intent.Mode = EMassAIMoveMode::Target; Intent.StopDistance = 100.f;
	Movement->CallExecute(Manager, Context);
	TestTrue(TEXT("Chase follows current target"), Manager.GetFragmentDataChecked<FMassDesiredMovementFragment>(C).DesiredVelocity.X > 0.f);
	World->TimeSeconds += .1;
	Intent.Mode = EMassAIMoveMode::AwayFromTarget; Intent.StopDistance = 1500.f;
	Movement->CallExecute(Manager, Context);
	TestTrue(TEXT("Ranged retreat moves away"), Manager.GetFragmentDataChecked<FMassDesiredMovementFragment>(C).DesiredVelocity.X < 0.f);
	Manager.GetFragmentDataChecked<FMassStateFragment>(Legacy).StateFlags |= EMassStateFlags::Dead;
	Spatial->BeginBuild(400.f);
	World->TimeSeconds += .1;
	Behavior->CallExecute(Manager, Context);
	Movement->CallExecute(Manager, Context);
	TestFalse(TEXT("Dead target is cleared"), Manager.GetFragmentDataChecked<FMassTargetFragment>(B).Target.IsSet());
	TestTrue(TEXT("Invalid target stops movement"), Manager.GetFragmentDataChecked<FMassDesiredMovementFragment>(C).DesiredVelocity.IsNearlyZero());
	Manager.GetFragmentDataChecked<FMassStateFragment>(A).StateFlags |= EMassStateFlags::Dead;
	World->TimeSeconds += .1;
	Behavior->CallExecute(Manager, Context);
	auto* Pool = World->GetSubsystem<UMassStateTreeSubsystem>();
	TestNull(TEXT("Dead unit releases instance"), Pool->GetInstanceData(HandleA));
	TestNotNull(TEXT("Other unit continues"), Pool->GetInstanceData(HandleB));
	Runtime->DestroyUnit(B);
	TestNull(TEXT("Destroy observer releases instance"), Pool->GetInstanceData(HandleB));
	Runtime->DestroyUnit(A); Runtime->DestroyUnit(C); Runtime->DestroyUnit(Legacy);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassAIAbilityRequestsTest, "Massbility.AI.AbilityRequests",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassAIAbilityRequestsTest::RunTest(const FString&)
{
	UWorld* World = MakeAIWorld();
	if (!World) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Abilities = World->GetSubsystem<UMassAbilitySubsystem>();
	auto& Manager = World->GetSubsystem<UMassEntitySubsystem>()->GetMutableEntityManager();
	const UScriptStruct* Types[] = {FMassAbilityFragment::StaticStruct(), FMassStateFragment::StaticStruct(),
		FMassUnitFragment::StaticStruct(), FTransformFragment::StaticStruct()};
	const auto Entity = Manager.CreateEntity(Manager.CreateArchetype(MakeArrayView(Types)));
	FMassCompiledAbility Ability;
	auto* Effect = NewObject<UMassEffectDefinition>(World);
	*FindFProperty<FStructProperty>(Effect->GetClass(), TEXT("EffectTag"))->ContainerPtrToValuePtr<FGameplayTag>(Effect) = TAG_AIRequestTestEffect;
	FMassOutputRegistration Output;
	Output.EffectId = World->GetSubsystem<UMassEffectSubsystem>()->RegisterEffect(*Effect);
	Ability.OutputCount = 1;
	Ability.OutputIds[0] = World->GetSubsystem<UMassOutputSubsystem>()->RegisterOutput(Output);
	if (!TestTrue(TEXT("Instant test output registered"), Ability.OutputIds[0].IsValid())) return false;
	Ability.AbilityId.Value = Abilities->CompiledAbilities.Num();
	Ability.TargetPolicy = EMassAbilityTargetPolicy::Self;
	Abilities->CompiledAbilities.Add(Ability);
	FMassCompiledAbilityLoadout Loadout;
	Loadout.AbilityCount = 1; Loadout.AbilityIds[0] = Ability.AbilityId;
	Loadout.LoadoutId = Abilities->CompiledLoadouts.Num();
	Abilities->CompiledLoadouts.Add(Loadout);
	auto& State = Manager.GetFragmentDataChecked<FMassAbilityFragment>(Entity);
	State.AbilityLoadoutId = Loadout.LoadoutId;
	uint32 Request = Abilities->QueueTrackedAbility(Entity, 0);
	TestTrue(TEXT("Tracked request queued"), Request != 0);
	TestEqual(TEXT("Concurrent caller cannot replace mailbox"), Abilities->QueueTrackedAbility(Entity, 0), uint32(0));
	Abilities->FlushRequests(Manager, 1);
	TestTrue(TEXT("Instant completion remains observable"), Abilities->GetRequestStatus(Entity, Request) == EMassAbilityRequestStatus::Succeeded);
	Abilities->ReleaseTrackedRequest(Entity, Request);
	Request = Abilities->QueueTrackedAbility(Entity, 9);
	Abilities->FlushRequests(Manager, 2);
	TestTrue(TEXT("Rejected activation reported"), Abilities->GetRequestStatus(Entity, Request) == EMassAbilityRequestStatus::Failed);
	TestTrue(TEXT("Failure reason retained"), State.RequestFailure == EMassAbilityFailure::InvalidAbility);
	Abilities->ReleaseTrackedRequest(Entity, Request);
	Request = Abilities->QueueTrackedAbility(Entity, 0);
	Abilities->ReleaseTrackedRequest(Entity, Request);
	Abilities->FlushRequests(Manager, 3);
	TestEqual(TEXT("Exited task's pending request never executes"), State.LastActivatedTick, uint32(1));
	auto& Timed = Abilities->CompiledAbilities[Ability.AbilityId.Value];
	Timed.EventCount = 1; Timed.MaxDurationTicks = 10;
	Timed.Events[0].Trigger = EMassAbilityEventTrigger::WaitForEvent;
	Request = Abilities->QueueTrackedAbility(Entity, 0);
	Abilities->FlushRequests(Manager, 4);
	TestTrue(TEXT("Timed activation running"), Abilities->GetRequestStatus(Entity, Request) == EMassAbilityRequestStatus::Running);
	Manager.GetFragmentDataChecked<FMassStateFragment>(Entity).StateFlags |= EMassStateFlags::AbilityBlocked;
	Abilities->ProcessActiveAbilities(Manager, 5);
	TestTrue(TEXT("Blocked ability reports cancellation"), Abilities->GetRequestStatus(Entity, Request) == EMassAbilityRequestStatus::Cancelled);
	Abilities->ReleaseTrackedRequest(Entity, Request);
	Request = Abilities->QueueTrackedAbility(Entity, 0);
	Manager.DestroyEntity(Entity);
	Abilities->FlushRequests(Manager, 6);
	TestTrue(TEXT("Destroyed source has no stale mailbox"), Abilities->GetRequestStatus(Entity, Request) == EMassAbilityRequestStatus::None);
	return true;
}
#endif
