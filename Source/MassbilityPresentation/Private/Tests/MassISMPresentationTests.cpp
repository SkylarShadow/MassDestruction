#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MassISMPresentationSubsystem.h"
#include "MassISMVisualTrait.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassISMPresentationLifecycleTest, "Massbility.Presentation.ISMLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMassISMPresentationLifecycleTest::RunTest(const FString&)
{
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false)
        .CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("Test world"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Presentation = World->GetSubsystem<UMassISMPresentationSubsystem>();
    if (!TestNotNull(TEXT("Presentation subsystem"), Presentation)) return false;
    auto* Trait = NewObject<UMassISMVisualTrait>(World);
    Trait->Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!TestNotNull(TEXT("Test mesh"), Trait->Mesh.Get())) return false;
    Trait->LocalOffset.SetTranslation(FVector(0, 0, 25));

    Presentation->BeginFrame();
    Presentation->Submit(0, *Trait, FTransform(FVector(100, 0, 0)));
    Presentation->Submit(0, *Trait, FTransform(FVector(200, 0, 0)));
    Presentation->EndFrame();
    auto* Batch = Presentation->Batches.Find(0);
    if (!TestNotNull(TEXT("Visual batch"), Batch) || !TestNotNull(TEXT("ISM component"), Batch->Component.Get())) return false;
    auto* Component = Batch->Component.Get();
    TestEqual(TEXT("Initial population"), Component->GetInstanceCount(), 2);
    TestEqual(TEXT("No visual collision"), Component->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
    FTransform Actual;
    Component->GetInstanceTransform(0, Actual, true);
    TestTrue(TEXT("Local visual offset"), Actual.GetLocation().Equals(FVector(100, 0, 25)));

    // The surviving entity changes slots: old index zero must not retain its transform.
    Presentation->BeginFrame();
    Presentation->Submit(0, *Trait, FTransform(FVector(350, 0, 0)));
    Presentation->EndFrame();
    TestEqual(TEXT("Removed entity retires its slot"), Component->GetInstanceCount(), 1);
    Component->GetInstanceTransform(0, Actual, true);
    TestTrue(TEXT("Surviving entity moves into packed slot"), Actual.GetLocation().Equals(FVector(350, 0, 25)));

    Presentation->BeginFrame();
    Presentation->EndFrame();
    TestEqual(TEXT("Empty frame releases all batches"), Presentation->Batches.Num(), 0);
    TestFalse(TEXT("Old component unregistered"), Component->IsRegistered());

    Presentation->BeginFrame();
    Presentation->Submit(0, *Trait, FTransform::Identity);
    Presentation->Submit(1, *Trait, FTransform::Identity);
    Presentation->EndFrame();
    TestEqual(TEXT("Respawn and multiple definitions"), Presentation->Batches.Num(), 2);
    return true;
}
#endif
