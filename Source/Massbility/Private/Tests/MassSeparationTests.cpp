#include "Movement/MassUnitSeparation.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassSeparationTest, "Massbility.Movement.SoftSeparation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMassSeparationTest::RunTest(const FString&)
{
	FMassSeparationSample A, B;
	A.Entity.Index = 1;
	B.Entity.Index = 2;
	A.Settings.Radius = 50;
	A.Settings.HalfHeight = 80;
	B.Settings = A.Settings;
	FMassSeparationGrid Grid;
	Grid.Build({A, B});
	const FVector First = Grid.Solve(0, 0, 64, 12);
	TestTrue(TEXT("Coincident pair separates"), !First.IsNearlyZero());
	TestTrue(TEXT("Coincident directions are opposite"), First.Equals(-Grid.Solve(1, 0, 64, 12)));
	TestTrue(TEXT("Speed is capped"), First.Size() <= A.Settings.MaxSpeed + .001);
	TestTrue(TEXT("Zero budget performs no correction"), Grid.Solve(0, 0, 0, 12).IsNearlyZero());
	B.Center = FVector(40, 0, 0);
	B.Settings.PushWeight = 0;
	Grid.Build({A, B});
	TestTrue(TEXT("Movable unit moves away from immovable unit"), Grid.Solve(0, 0, 64, 12).X < 0);
	TestTrue(TEXT("Immovable unit stays put"), Grid.Solve(1, 0, 64, 12).IsNearlyZero());
	B.Center.Z = 200;
	Grid.Build({A, B});
	TestTrue(TEXT("Separate floors do not repel"), Grid.Solve(0, 0, 64, 12).IsNearlyZero());
	B.Center = FVector(95, 0, 0);
	Grid.Build({A, B});
	TestTrue(TEXT("Small overlap is tolerated"), Grid.Solve(0, 0, 64, 12).IsNearlyZero());
	return true;
}
#endif
