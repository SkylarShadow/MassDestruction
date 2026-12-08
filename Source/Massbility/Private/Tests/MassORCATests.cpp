#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Movement/MassORCA.h"
#include "Movement/MassUnitAvoidanceProcessor.h"
#include "Movement/MassUnitAvoidanceTrait.h"
#include "Movement/MassUnitMovementTrait.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassUnitAvoidanceFragments.h"
#include "Movement/MassUnitSeparationTrait.h"
#include "Movement/MassForcedMovementFragments.h"
#include "Shape/MassUnitShapeTrait.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassUnitDefinition.h"
#include "Entity/MassFragments.h"
#include "MassMovementFragments.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "MassExecutionContext.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassORCASolverTest, "Massbility.Movement.ORCA.Solver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassORCASolverTest::RunTest(const FString&)
{
	FMassORCASample A, B;
	A.Entity.Index = 1; B.Entity.Index = 2;
	A.Center.X = -200; B.Center.X = 200;
	A.Radius = B.Radius = 30; A.bReciprocal = B.bReciprocal = true;
	A.MaxSpeed = B.MaxSpeed = 100;
	A.Velocity = FVector2D(100,0); B.Velocity = -A.Velocity;
	double Closest = 10000;
	for (int32 Step = 0; Step < 140; ++Step)
	{
		FVector2D VA, VB;
		TArray<FMassORCAPlane> PA{MassORCA::AgentPlane(A, B, .05f)}, PB{MassORCA::AgentPlane(B, A, .05f)};
		TestTrue(TEXT("Head-on A feasible"), MassORCA::Solve(PA, MassORCA::PassingPreference(FVector2D(100,0)), 100, VA));
		TestTrue(TEXT("Head-on B feasible"), MassORCA::Solve(PB, MassORCA::PassingPreference(FVector2D(-100,0)), 100, VB));
		A.Velocity = VA; B.Velocity = VB;
		A.Center += FVector(VA.X, VA.Y, 0) * .05;
		B.Center += FVector(VB.X, VB.Y, 0) * .05;
		Closest = FMath::Min(Closest, FVector::Dist2D(A.Center, B.Center));
	}
	TestTrue(TEXT("Head-on agents pass"), A.Center.X > B.Center.X);
	TestTrue(TEXT("Head-on agents retain physical clearance"), Closest >= 59.9);
	FVector2D Result;
	TArray<FMassORCAPlane> Wall{{FVector2D(-1,0), -20}};
	TestTrue(TEXT("Wall-constrained motion feasible"), MassORCA::Solve(Wall, FVector2D(100,30), 100, Result));
	TestTrue(TEXT("Wall caps closing speed and preserves tangential movement"), Result.X <= 20.001 && Result.Y > 0);
	Wall.Add({FVector2D(1,0), 30});
	TestFalse(TEXT("Inconsistent constraints report failure"), MassORCA::Solve(Wall, FVector2D(100,0), 100, Result));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassORCAHoldTest, "Massbility.Movement.ORCA.HoldAndForced",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassORCAHoldTest::RunTest(const FString&)
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!World) return false;
	auto* Runtime = World->GetSubsystem<UMassRuntimeSubsystem>();
	auto& Manager = World->GetSubsystem<UMassEntitySubsystem>()->GetMutableEntityManager();
	auto* Definition = NewObject<UMassUnitDefinition>(World);
	const auto Set = [Definition](FName Name, UObject* Value)
	{ CastFieldChecked<FObjectPropertyBase>(Definition->GetClass()->FindPropertyByName(Name))->SetObjectPropertyValue_InContainer(Definition, Value); };
	Set(TEXT("SeparationTrait"), NewObject<UMassUnitSeparationTrait>(Definition));
	Definition->PostLoad();
	TestTrue(TEXT("Legacy separation migrates into Avoidance"), Definition->GetAvoidanceTrait()->IsA<UMassUnitSeparationTrait>() && Definition->GetSeparationTrait() == nullptr);
	Set(TEXT("AvoidanceTrait"), NewObject<UMassUnitORCAAvoidanceTrait>(Definition));
	Set(TEXT("MovementTrait"), NewObject<UMassUnitGroundMovementTrait>(Definition));
	Set(TEXT("MovementShape"), NewObject<UMassUnitCapsuleShapeTrait>(Definition));
	const auto Entity = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform(FVector(0,0,90)));
	if (!Entity.IsSet()) { World->DestroyWorld(false); return false; }
	auto& M = Manager.GetFragmentDataChecked<FMassUnitMovementFragment>(Entity);
	auto& Input = Manager.GetFragmentDataChecked<FMassDesiredMovementFragment>(Entity);
	auto& Ability = Manager.GetFragmentDataChecked<FMassAbilityFragment>(Entity);
	auto& Forced = Manager.GetFragmentDataChecked<FMassForcedMovementFragment>(Entity);
	TestTrue(TEXT("ORCA replaces Separation"), Manager.GetFragmentDataPtr<FMassUnitORCAFragment>(Entity) != nullptr && Manager.GetFragmentDataPtr<FMassUnitSeparationFragment>(Entity) == nullptr);
	auto* Processor = NewObject<UMassUnitAvoidanceProcessor>(World);
	Processor->CallInitialize(World, Manager.AsShared());
	FMassExecutionContext Context(Manager, .05f, false); Context.SetExecutionType(EMassExecutionContextType::Processor);
	Input.DesiredVelocity = FVector(100,0,0); M.DesiredDelta = FVector(5,0,0); Ability.ActiveInstanceId = 1;
	World->TimeSeconds += .1; Processor->CallExecute(Manager, Context);
	TestTrue(TEXT("Active ability holds horizontal position"), FMath::Abs(M.DesiredDelta.X) < .001 && FMath::Abs(M.DesiredDelta.Y) < .001);
	Forced.bActive = true; M.DesiredDelta = FVector(7,3,1);
	World->TimeSeconds += .1; Processor->CallExecute(Manager, Context);
	TestTrue(TEXT("Forced movement is not rewritten"), M.DesiredDelta.Equals(FVector(7,3,1)));
	Runtime->DestroyUnit(Entity);
	Set(TEXT("AvoidanceTrait"), nullptr);
	const auto Plain = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform::Identity);
	TestTrue(TEXT("None has no avoidance fragments"), Plain.IsSet()
		&& !Manager.GetFragmentDataPtr<FMassUnitAvoidanceFragment>(Plain)
		&& !Manager.GetFragmentDataPtr<FMassUnitORCAFragment>(Plain)
		&& !Manager.GetFragmentDataPtr<FMassUnitSeparationFragment>(Plain));
	if (Plain.IsSet()) Runtime->DestroyUnit(Plain);
	Set(TEXT("AvoidanceTrait"), NewObject<UMassUnitSeparationTrait>(Definition));
	const auto Separated = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform::Identity);
	TestTrue(TEXT("Separation has only its own algorithm fragment"), Separated.IsSet()
		&& Manager.GetFragmentDataPtr<FMassUnitAvoidanceFragment>(Separated)
		&& Manager.GetFragmentDataPtr<FMassUnitSeparationFragment>(Separated)
		&& !Manager.GetFragmentDataPtr<FMassUnitORCAFragment>(Separated));
	if (Separated.IsSet()) Runtime->DestroyUnit(Separated);
	World->DestroyWorld(false);
	return true;
}
#endif
