#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MassHybridPresentationSubsystem.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "NiagaraSystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassHybridPlaybackTest, "Massbility.Presentation.HybridPlayback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassHybridPlaybackTest::RunTest(const FString&)
{
    FMassVisualPlayback P;
    P.Advance(EMassVisualAnimation::Move, 0, 1, false);
    P.Advance(EMassVisualAnimation::Move, .5f, 2, false);
    TestEqual(TEXT("Speed scales animation time"), P.Time, 1.f);
    P.Advance(EMassVisualAnimation::Attack, .1f, 1, false);
    TestEqual(TEXT("Transition preserves source pose"), P.PreviousTime, 1.f);
    TestEqual(TEXT("Action starts at zero"), P.Time, 0.f);
    P.Advance(EMassVisualAnimation::Attack, .25f, 1, false);
    TestEqual(TEXT("Backend-independent time advances"), P.Time, .25f);
    P.Advance(EMassVisualAnimation::Attack, 0, 1, true);
    TestEqual(TEXT("Repeated attack restarts"), P.Time, 0.f);
    TestEqual(TEXT("Death holds final frame"), FMassVisualPlayback::SampleTime(9, 2, false), 2.f);
    TestEqual(TEXT("Locomotion loops"), FMassVisualPlayback::SampleTime(5, 2, true), 1.f);
    TestEqual(TEXT("Invalid duration is safe"), FMassVisualPlayback::SampleTime(5, 0, true), 0.f);
    auto* Trait = NewObject<UMassHybridVisualTrait>(); FString Error;
    TestFalse(TEXT("Missing assets rejected"), Trait->Validate(Error));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassHybridLifecycleTest, "Massbility.Presentation.HybridLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassHybridLifecycleTest::RunTest(const FString&)
{
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* S = World->GetSubsystem<UMassHybridPresentationSubsystem>();
    if (!TestNotNull(TEXT("Subsystem"), S)) return false;
    auto* T = NewObject<UMassHybridVisualTrait>(World);
    T->VATSystem = NewObject<UNiagaraSystem>(World); T->DefaultMode = EMassVisualMode::Hidden;
    for (auto State : { EMassVisualAnimation::Idle, EMassVisualAnimation::Move, EMassVisualAnimation::Attack,
        EMassVisualAnimation::Hit, EMassVisualAnimation::Death }) T->Clips.Add(State, FMassVisualClip());
    FMassEntityHandle E; E.Index = 1; E.SerialNumber = 1;
    S->BeginFrame(); S->Submit(E, *T, FTransform::Identity, 0, 100, false, 1, 0, .1f, .4f); S->EndFrame();
    TestEqual(TEXT("Attack uses simulation age"), S->Entries.FindChecked(E).Playback.Time, .4f);
    S->SetModeOverride(true, EMassVisualMode::Hidden);
    S->BeginFrame(); S->Submit(E, *T, FTransform::Identity, 0, 0, true, 0, 1, .1f, 0, .7f); S->EndFrame();
    TestEqual(TEXT("Death uses simulation age while hidden"), S->Entries.FindChecked(E).Playback.Time, .7f);
    S->BeginFrame(); S->EndFrame();
    TestEqual(TEXT("Destroyed entity releases playback"), S->Entries.Num(), 0);
    E.SerialNumber = 2;
    S->BeginFrame(); S->Submit(E, *T, FTransform::Identity, 0, 100, false, 0, 0, 0); S->EndFrame();
    TestEqual(TEXT("Reused index starts fresh"), S->Entries.FindChecked(E).Playback.State, EMassVisualAnimation::Idle);
    TestEqual(TEXT("No per-unit actor for hidden units"), S->Pool.Num(), 0);
    return true;
}
#endif
