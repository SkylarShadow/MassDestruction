#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Navigation/MassbilityNavigationSubsystem.h"
#include "Navigation/MassbilityNavigationSettings.h"
#include "Navigation/MassbilityNavigationProcessors.h"
#include "Behavior/MassAIProcessors.h"
#include "Behavior/MassStateTreeBehaviorTrait.h"
#include "StateTree/MassAIStateTreeTasks.h"
#include "StateTree/MassbilityStateTreeSchema.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Movement/MassUnitMovementTrait.h"
#include "Movement/MassUnitGroundMovementProcessor.h"
#include "Movement/MassUnitMovementProcessor.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassUnitSeparationTrait.h"
#include "Movement/MassUnitAvoidanceProcessor.h"
#include "Shape/MassUnitShapeTrait.h"
#include "Mass/EntityFragments.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Core/MassRuntimeSubsystem.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "MassExecutionContext.h"
#include "MassMovementFragments.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "StateTree.h"
#include "StateTreeEditorData.h"
#include "StateTreeState.h"
#include "StateTreeCompiler.h"
#include "StateTreeCompilerLog.h"

namespace
{
UWorld* MakeNavigationWorld()
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	return UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
}
void SetNavObject(UObject* Object, FName Property, UObject* Value)
{
	CastFieldChecked<FObjectPropertyBase>(Object->GetClass()->FindPropertyByName(Property))->SetObjectPropertyValue_InContainer(Object, Value);
}
UNavigationSystemV1* BuildNavigationFixture(UWorld* World)
{
	auto AddBox = [&](FVector Location, FVector Scale)
	{
		auto* Actor = World->SpawnActor<AActor>();
		auto* Mesh = NewObject<UStaticMeshComponent>(Actor);
		Actor->SetRootComponent(Mesh);
		Mesh->SetMobility(EComponentMobility::Static);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Mesh->SetWorldLocation(Location);
		Mesh->SetWorldScale3D(Scale);
		Mesh->RegisterComponent();
	};
	AddBox(FVector(0,0,-50), FVector(40,40,1));
	AddBox(FVector(0,0,150), FVector(2,12,3)); // Wall requires a detour around Y +/-600.
	auto* Bounds = World->SpawnActor<ANavMeshBoundsVolume>();
	auto* Box = NewObject<UBoxComponent>(Bounds);
	Box->SetBoxExtent(FVector(2100,2100,500));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetCanEverAffectNavigation(false);
	Box->RegisterComponent();
	Bounds->AddInstanceComponent(Box);
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Nav) return nullptr;
	Nav->OnNavigationBoundsUpdated(Bounds);
	Nav->ReleaseInitialBuildingLock();
	Nav->Tick(.01f);
	Nav->Build();
	return Nav;
}
void PumpNavigation(UWorld* World, UNavigationSystemV1* Nav)
{
	Nav->Tick(.01f);
	FPlatformProcess::Sleep(.001f);
	FWorldDelegates::OnWorldPostActorTick.Broadcast(World, LEVELTICK_All, .01f);
	Nav->Tick(.01f);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassNavigationLifecycleTest, "Massbility.AI.Navigation.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassNavigationLifecycleTest::RunTest(const FString&)
{
	UWorld* World = MakeNavigationWorld();
	if (!TestNotNull(TEXT("World"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Service = World->GetSubsystem<UMassbilityNavigationSubsystem>();
	auto* Runtime = World->GetSubsystem<UMassRuntimeSubsystem>();
	auto& Manager = World->GetSubsystem<UMassEntitySubsystem>()->GetMutableEntityManager();
	auto* Definition = NewObject<UMassUnitDefinition>(World);
	auto* Behavior = NewObject<UMassStateTreeBehaviorTrait>(Definition);
	auto* Tree = NewObject<UStateTree>(World);
	auto* Data = NewObject<UStateTreeEditorData>(Tree);
	Tree->EditorData = Data;
	Data->Schema = NewObject<UMassbilityStateTreeSchema>(Data);
	auto& Root = Data->AddSubTree(TEXT("Root"));
	Root.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::Succeeded);
	Root.AddTransition(EStateTreeTransitionTrigger::OnStateFailed, EStateTreeTransitionType::Failed);
	auto& Task = Root.AddTask<FMassAINavigateTask>();
	Task.GetNode().Mode = EMassAIMoveMode::Location;
	Task.GetInstanceData().Destination = FVector(1000,0,0);
	FStateTreeCompilerLog Log;
	FStateTreeCompiler Compiler(Log);
	if (!TestTrue(TEXT("Navigate To compiles with inherited Move instance data"), Compiler.Compile(*Tree))) return false;
	Behavior->StateTreeRef.SetStateTree(Tree);
	SetNavObject(Definition, TEXT("BehaviorTrait"), Behavior);
	SetNavObject(Definition, TEXT("MovementTrait"), NewObject<UMassUnitGroundMovementTrait>(Definition));
	FString Error;
	TestFalse(TEXT("Missing navigation configuration rejected"), Behavior->Validate(*Runtime, *Definition, false, Error));
	auto* Config = NewObject<UMassbilityNavMeshNavigationTrait>(Definition);
	SetNavObject(Definition, TEXT("NavigationTrait"), Config);
	TestTrue(TEXT("Ground navigation configuration accepted"), Behavior->Validate(*Runtime, *Definition, false, Error));
	SetNavObject(Definition, TEXT("MovementTrait"), NewObject<UMassUnitFloatingMovementTrait>(Definition));
	TestFalse(TEXT("Floating navigation rejected"), Behavior->Validate(*Runtime, *Definition, false, Error));
	SetNavObject(Definition, TEXT("MovementTrait"), NewObject<UMassUnitGroundMovementTrait>(Definition));
	const auto Entity = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform::Identity);
	if (!TestTrue(TEXT("Navigation unit created"), Entity.IsSet())) return false;
	auto* BehaviorProcessor = NewObject<UMassAIBehaviorProcessor>(World);
	auto* NavigationProcessor = NewObject<UMassbilityNavigationProcessor>(World);
	auto* DirectProcessor = NewObject<UMassAIMoveIntentProcessor>(World);
	BehaviorProcessor->CallInitialize(World, Manager.AsShared());
	NavigationProcessor->CallInitialize(World, Manager.AsShared());
	DirectProcessor->CallInitialize(World, Manager.AsShared());
	FMassExecutionContext Context(Manager, .05f, false);
	Context.SetExecutionType(EMassExecutionContextType::Processor);
	BehaviorProcessor->CallExecute(Manager, Context);
	TestTrue(TEXT("Task opts into navigation"), Manager.GetFragmentDataChecked<FMassMoveIntentFragment>(Entity).bUseNavigation);
	NavigationProcessor->CallExecute(Manager, Context);
	World->TimeSeconds += .1;
	NavigationProcessor->CallExecute(Manager, Context);
	TestTrue(TEXT("Missing navmesh gives failure"), Manager.GetFragmentDataChecked<FMassMoveIntentFragment>(Entity).NavigationFailure == EMassNavigationFailure::NoNavigationData);
	DirectProcessor->CallExecute(Manager, Context);
	TestTrue(TEXT("Navigation never falls back to walking through walls"), Manager.GetFragmentDataChecked<FMassDesiredMovementFragment>(Entity).DesiredVelocity.IsNearlyZero());
	BehaviorProcessor->CallExecute(Manager, Context);
	TestEqual(TEXT("Task exit releases navigation state"), Service->Agents.Num(), 0);
	FMassMoveIntentFragment Intent; Intent.OwnerSerial = 1; Intent.bUseNavigation = true;
	FVector Velocity;
	Service->UpdateAgent(Entity, Intent, Config, {}, FTransform::Identity, FVector(1000,0,0), 300, .05f, false, Velocity);
	const uint64 Revision = Service->Agents[Entity].Revision;
	Service->Cancel(Entity);
	Service->OnPathResult(99, ENavigationQueryResult::Fail, {}, Entity, Revision, {});
	TestEqual(TEXT("Late callback cannot resurrect cancelled task"), Service->Agents.Num(), 0);
	TestEqual(TEXT("Stale callback observed"), Service->GetStats().StaleResults, uint64(1));
	Runtime->DestroyUnit(Entity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassNavigationScaleTest, "Massbility.AI.Navigation.NavMeshAndScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassNavigationScaleTest::RunTest(const FString&)
{
	UWorld* World = MakeNavigationWorld();
	if (!TestNotNull(TEXT("World"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Nav = BuildNavigationFixture(World);
	if (!TestNotNull(TEXT("Navigation system"), Nav)) return false;
	FNavLocation Start;
	if (!TestTrue(TEXT("Generated real NavMesh floor"), Nav->ProjectPointToNavigation(FVector(-800,0,0), Start, FVector(50,50,100)))) return false;
	auto* Service = World->GetSubsystem<UMassbilityNavigationSubsystem>();
	auto* Config = NewObject<UMassbilityNavMeshNavigationTrait>(World);
	FMassUnitShapeData Shape; Shape.Radius = 30; Shape.HalfHeight = 60;
	FMassEntityHandle Entity; Entity.Index = 1; Entity.SerialNumber = 1;
	FMassMoveIntentFragment Intent; Intent.OwnerSerial = 1; Intent.bUseNavigation = true; Intent.StopDistance = 25;
	FTransform Transform(FVector(-800,0,Start.Location.Z));
	FVector Velocity;
	const FVector Goal(800,0,Start.Location.Z);
	Service->UpdateAgent(Entity, Intent, Config, Shape, Transform, Goal, 300, .05f, false, Velocity);
	Service->DispatchRequests();
	for (int32 I = 0; I < 500 && Service->GetStats().InFlight; ++I) PumpNavigation(World, Nav);
	if (!TestTrue(TEXT("Async full path received"), Service->Agents[Entity].Path.IsValid()))
	{ AddError(FString::Printf(TEXT("Failure code: %d"), int32(Service->Agents[Entity].Failure))); return false; }
	TestTrue(TEXT("Wall creates intermediate corners"), Service->Agents[Entity].Path->GetPathPoints().Num() > 2);
	const auto Boundary = Service->GetLocalNavigationBoundary(Entity, 1000.f);
	TestTrue(TEXT("Path exposes generic boundary geometry"), Boundary.Status == EMassNavigationBoundaryStatus::Ready && !Boundary.Segments.IsEmpty());
	TestTrue(TEXT("Boundary reports mesh agent radius"), Boundary.AgentRadius > 0);
	TestTrue(TEXT("Invalid boundary radius is unavailable"), Service->GetLocalNavigationBoundary(Entity, 0).Status == EMassNavigationBoundaryStatus::Unavailable);
	FVector Safe;
	TestFalse(TEXT("Final movement cannot cross wall"), Service->ConstrainMovement(Entity, Goal, Safe));
	const auto Path = Service->Agents[Entity].Path;
	UMassbilityNavigationSubsystem::FAgent Neighbor = Service->Agents[Entity];
	Neighbor.Feet.Y += 10;
	TestTrue(TEXT("Nearby compatible start can share path"), Service->AttachPath(Neighbor, Path));
	Neighbor.Feet = FVector(800,0,Start.Location.Z);
	// Cache attachment must check traversability, even if two agents quantize into one cache cell.
	Neighbor.Feet = FVector(0,0,Start.Location.Z);
	TestFalse(TEXT("Agent inside wall cannot join cached path"), Service->AttachPath(Neighbor, Path));
	float MaxY = 0;
	bool bLoggedStop = false;
	for (int32 I = 0; I < 400 && !Intent.bArrived && !Intent.bFailed; ++I)
	{
		World->TimeSeconds += .05;
		const auto Prior = Service->Agents[Entity];
		Service->UpdateAgent(Entity, Intent, Config, Shape, Transform, Goal, 300, .05f, false, Velocity);
		Transform.AddToTranslation(Velocity * .05f);
		MaxY = FMath::Max(MaxY, float(FMath::Abs(Transform.GetLocation().Y)));
	}
	TestTrue(TEXT("Following path arrives"), Intent.bArrived);
	AddInfo(FString::Printf(TEXT("Follow end %s maxY=%.1f failure=%d"), *Transform.GetLocation().ToString(), MaxY, int32(Intent.NavigationFailure)));
	TestTrue(TEXT("Unit actually goes around wall"), MaxY > 550.f);
	Service->Cancel(Entity);
	// Full unreachable paths must not be accepted as partial success.
	Intent = {}; Intent.OwnerSerial = 2; Intent.StopDistance = 25;
	Service->UpdateAgent(Entity, Intent, Config, Shape, Transform, FVector(10000,0,0), 300, .05f, false, Velocity);
	Service->LastDispatchFrame = MAX_uint64;
	Service->DispatchRequests();
	Service->UpdateAgent(Entity, Intent, Config, Shape, Transform, FVector(10000,0,0), 300, .05f, false, Velocity);
	TestTrue(TEXT("Off-mesh target fails explicitly"), Intent.bFailed);
	Service->Cancel(Entity);
	// Thousands of requests are bounded at dispatch, independent of total entity count.
	Service->Cache.Reset();
	const int32 Count = 3000;
	const double Begin = FPlatformTime::Seconds();
	for (int32 I = 0; I < Count; ++I)
	{
		Entity.Index = I + 10;
		FMassMoveIntentFragment Move; Move.OwnerSerial = 1;
		Service->UpdateAgent(Entity, Move, Config, Shape, FTransform(FVector(-800,0,Start.Location.Z)), Goal, 300, .05f, false, Velocity);
	}
	const auto Before = Service->GetStats().Submitted;
	Service->LastDispatchFrame = MAX_uint64;
	Service->DispatchRequests();
	const auto* Settings = GetDefault<UMassbilityNavigationSettings>();
	TestTrue(TEXT("3000 requests respect frame budget"), Service->GetStats().Submitted - Before <= uint64(Settings->MaxRequestsPerFrame));
	TestTrue(TEXT("In-flight cap enforced"), Service->GetStats().InFlight <= Settings->MaxInFlightRequests);
	TestTrue(TEXT("Excess requests remain queued"), Service->GetStats().Queued >= Count - Settings->MaxRequestsPerFrame);
	AddInfo(FString::Printf(TEXT("3000-agent enqueue + first dispatch: %.3f ms; queued=%d, in-flight=%d"),
		(FPlatformTime::Seconds() - Begin) * 1000, Service->GetStats().Queued, Service->GetStats().InFlight));
	for (int32 I = 0; I < Count; ++I) { Entity.Index = I + 10; Service->Cancel(Entity); }
	for (int32 I = 0; I < 10; ++I) PumpNavigation(World, Nav);
	TestEqual(TEXT("Cancellation releases all agents"), Service->Agents.Num(), 0);
	TestEqual(TEXT("Cancellation releases all in-flight slots"), Service->GetStats().InFlight, 0);

	// Real entities exercise the complete StateTree -> navigation -> acceleration -> collision -> boundary chain.
	auto* Runtime = World->GetSubsystem<UMassRuntimeSubsystem>();
	auto& Manager = World->GetSubsystem<UMassEntitySubsystem>()->GetMutableEntityManager();
	for (const bool bORCA : {false, true})
	{
	auto* Definition = NewObject<UMassUnitDefinition>(World);
	auto* Behavior = NewObject<UMassStateTreeBehaviorTrait>(Definition);
	auto* Tree = NewObject<UStateTree>(World);
	auto* Data = NewObject<UStateTreeEditorData>(Tree);
	Tree->EditorData = Data; Data->Schema = NewObject<UMassbilityStateTreeSchema>(Data);
	auto& Root = Data->AddSubTree(TEXT("Root"));
	Root.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::Succeeded);
	Root.AddTransition(EStateTreeTransitionTrigger::OnStateFailed, EStateTreeTransitionType::Failed);
	auto& Task = Root.AddTask<FMassAINavigateTask>();
	Task.GetNode().Mode = EMassAIMoveMode::Location;
	Task.GetInstanceData().Destination = FVector(800,0,0);
	Task.GetInstanceData().StopDistance = 40;
	FStateTreeCompilerLog CompileLog;
	FStateTreeCompiler Compiler(CompileLog);
	if (!TestTrue(TEXT("Integration tree compiled"), Compiler.Compile(*Tree))) return false;
	Behavior->StateTreeRef.SetStateTree(Tree);
	SetNavObject(Definition, TEXT("BehaviorTrait"), Behavior);
	SetNavObject(Definition, TEXT("MovementTrait"), NewObject<UMassUnitGroundMovementTrait>(Definition));
	SetNavObject(Definition, TEXT("NavigationTrait"), NewObject<UMassbilityNavMeshNavigationTrait>(Definition));
	auto* Capsule = NewObject<UMassUnitCapsuleShapeTrait>(Definition);
	Capsule->Radius = 30; Capsule->HalfHeight = 60;
	SetNavObject(Definition, TEXT("MovementShape"), Capsule);
	SetNavObject(Definition, TEXT("SeparationTrait"), NewObject<UMassUnitSeparationTrait>(Definition));
	if (bORCA) SetNavObject(Definition, TEXT("AvoidanceTrait"), NewObject<UMassUnitORCAAvoidanceTrait>(Definition));
	const auto First = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform(FVector(-800,bORCA ? -75 : 0,62)));
	const auto Second = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform(FVector(-800,bORCA ? 75 : 15,62)));
	if (!TestTrue(TEXT("Two ground units spawned"), First.IsSet() && Second.IsSet())) return false;
	auto* BehaviorProcessor = NewObject<UMassAIBehaviorProcessor>(World);
	auto* NavigationProcessor = NewObject<UMassbilityNavigationProcessor>(World);
	auto* DirectProcessor = NewObject<UMassAIMoveIntentProcessor>(World);
	auto* GroundProcessor = NewObject<UMassUnitGroundMovementProcessor>(World);
	auto* MovementProcessor = NewObject<UMassUnitMovementProcessor>(World);
	auto* BoundaryProcessor = NewObject<UMassbilityNavigationBoundaryProcessor>(World);
	auto* AvoidanceProcessor = NewObject<UMassUnitAvoidanceProcessor>(World);
	UMassProcessor* Processors[] = {NavigationProcessor, DirectProcessor, GroundProcessor, AvoidanceProcessor, MovementProcessor, BoundaryProcessor, BehaviorProcessor};
	for (auto* Processor : Processors) Processor->CallInitialize(World, Manager.AsShared());
	FMassExecutionContext Context(Manager, .05f, false); Context.SetExecutionType(EMassExecutionContextType::Processor);
	float ActualMaxY = 0;
	const double SimulationStep = 1.0 / Runtime->GetSimulationClock().GetTicksPerSecond();
	for (int32 I = 0; I < 1800; ++I)
	{
		World->TimeSeconds += SimulationStep;
		Service->LastDispatchFrame = MAX_uint64; // A simulated frame in this synchronous automation test.
		PumpNavigation(World, Nav);
		for (auto* Processor : Processors) Processor->CallExecute(Manager, Context);
		ActualMaxY = FMath::Max(ActualMaxY, float(FMath::Abs(Manager.GetFragmentDataChecked<FTransformFragment>(First).GetTransform().GetLocation().Y)));
		if (Manager.GetFragmentDataChecked<FMassAIBehaviorFragment>(First).bStopped && Manager.GetFragmentDataChecked<FMassAIBehaviorFragment>(Second).bStopped) break;
	}
	const FVector Final = Manager.GetFragmentDataChecked<FTransformFragment>(First).GetTransform().GetLocation();
	TestTrue(TEXT("Ground movement + separation arrives around wall"), FVector::Dist2D(Final, FVector(800,0,0)) < 65.f && ActualMaxY > 550.f);
	TestTrue(TEXT("Second ground unit also arrives"), FVector::Dist2D(Manager.GetFragmentDataChecked<FTransformFragment>(Second).GetTransform().GetLocation(), FVector(800,0,0)) < 65.f);
	TestTrue(TEXT("Both tasks finish"), Manager.GetFragmentDataChecked<FMassAIBehaviorFragment>(First).bStopped && Manager.GetFragmentDataChecked<FMassAIBehaviorFragment>(Second).bStopped);
	AddInfo(FString::Printf(TEXT("Ground integration final=%s maxY=%.1f failure=%d"), *Final.ToString(), ActualMaxY,
		int32(Manager.GetFragmentDataChecked<FMassMoveIntentFragment>(First).NavigationFailure)));
	AddInfo(FString::Printf(TEXT("Second final=%s failure=%d"), *Manager.GetFragmentDataChecked<FTransformFragment>(Second).GetTransform().GetLocation().ToString(),
		int32(Manager.GetFragmentDataChecked<FMassMoveIntentFragment>(Second).NavigationFailure)));
	Runtime->DestroyUnit(First); Runtime->DestroyUnit(Second);
	TestEqual(TEXT("Destroyed entities release paths"), Service->Agents.Num(), 0);
	}
	return true;
}
#endif
