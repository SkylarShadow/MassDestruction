#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MassHybridPresentationSubsystem.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "NiagaraSystem.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassUnitDefinition.h"
#include "UObject/UnrealType.h"
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_VisualGatherTest, "Animation.Tests.Gather");

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassHybridPlaybackTest, "Massbility.Presentation.HybridPlayback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassHybridPlaybackTest::RunTest(const FString&)
{
    FMassVisualPlayback P;
    P.Advance(1, 0, 1, false);
    P.Advance(1, .5f, 2, false);
    TestEqual(TEXT("Speed scales animation time"), P.Time, 1.f);
    P.Advance(2, .1f, 1, false);
    TestEqual(TEXT("Transition preserves source pose"), P.PreviousTime, 1.f);
    TestEqual(TEXT("Action starts at zero"), P.Time, 0.f);
    P.Advance(2, .25f, 1, false);
    TestEqual(TEXT("Backend-independent time advances"), P.Time, .25f);
    P.Advance(2, 0, 1, true);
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
    for (FGameplayTag Tag : {FGameplayTag(MassVisualTags::Idle), FGameplayTag(MassVisualTags::Move),
        FGameplayTag(MassVisualTags::Attack), FGameplayTag(MassVisualTags::Hit), FGameplayTag(MassVisualTags::Death)})
        T->Animations.Add(Tag, FMassVisualClip());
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
    TestEqual(TEXT("Reused index starts fresh"), S->Entries.FindChecked(E).Playback.State, S->Compiled.FindChecked(T).Find(MassVisualTags::Idle));
    TestEqual(TEXT("No per-unit actor for hidden units"), S->Pool.Num(), 0);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassHybridRequestsTest, "Massbility.Presentation.HybridRequests",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMassHybridRequestsTest::RunTest(const FString&)
{
    FMassVisualClip Low, High, Equal;
    Low.Priority = 1; High.Priority = 2; Equal.Priority = 2;
    FMassAnimationRequestHandle A, B, C; A.Value = 1; B.Value = 2; C.Value = 3;
    FMassAnimationOverride O;
    TestTrue(TEXT("Initial override"), O.Request(0, High, nullptr, A, 0));
    TestFalse(TEXT("Lower priority cannot interrupt"), O.Request(1, Low, &High, B, 0));
    TestTrue(TEXT("Equal priority replaces"), O.Request(1, Equal, &High, B, 0));
    TestFalse(TEXT("Displaced owner's cancellation is harmless"), O.Cancel(A));
    Equal.bRestartOnRepeat = false;
    TestFalse(TEXT("Repeat disabled leaves owner unchanged"), O.Request(1, Equal, &Equal, C, .1));
    TestEqual(TEXT("Repeat rejection preserves handle"), O.Handle.Value, B.Value);
    Equal.bRestartOnRepeat = true;
    TestTrue(TEXT("Repeat enabled restarts with fresh ownership"), O.Request(1, Equal, &Equal, C, .2));
    TestFalse(TEXT("Previous repeat handle cannot cancel"), O.Cancel(B));
    O.Expire(&Equal, 1.2);
    TestFalse(TEXT("Nonlooping clip expires"), O.Handle.IsValid());
    High.bLoop = true;
    O.Request(0, High, nullptr, A, 0); O.Expire(&High, 100);
    TestTrue(TEXT("Loop waits for explicit cancel"), O.Handle.IsValid());
    TestTrue(TEXT("Owner cancels loop"), O.Cancel(A));

    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* S = World->GetSubsystem<UMassHybridPresentationSubsystem>();
    if (!TestNotNull(TEXT("Subsystem"), S)) return false;
    auto* T = NewObject<UMassHybridVisualTrait>(World);
    T->VATSystem = NewObject<UNiagaraSystem>(World); T->DefaultMode = EMassVisualMode::Hidden;
    for (FGameplayTag Tag : {FGameplayTag(MassVisualTags::Idle), FGameplayTag(MassVisualTags::Move), FGameplayTag(MassVisualTags::Death)})
        T->Animations.Add(Tag, FMassVisualClip());
    T->Animations.Add(TAG_VisualGatherTest, High);
    FString Error;
    TestTrue(TEXT("Attack/Hit are optional and custom tags are valid"), T->Validate(Error));
    FMassEntityHandle E(23, 1);
    S->BeginFrame(); S->Submit(E, *T, FTransform::Identity, 0, 100, false, 0, 0, 0); S->EndFrame();
    const auto* Config = S->Compile(*T);
    auto& Entry = S->Entries.FindChecked(E);
    const auto Handle = S->RequestInternal(Entry, *Config, Config->Find(TAG_VisualGatherTest), World->GetTimeSeconds());
    TestTrue(TEXT("Custom semantic accepted"), Handle.IsValid());
    S->BeginFrame(); S->Submit(E, *T, FTransform::Identity, 100, 100, false, 0, 0, .1f); S->EndFrame();
    TestEqual(TEXT("Custom action overrides locomotion"), Entry.Playback.State, Config->Find(TAG_VisualGatherTest));
    TestTrue(TEXT("Cancel through public API"), S->CancelAnimation(E, Handle));
    S->BeginFrame(); S->Submit(E, *T, FTransform::Identity, 100, 100, false, 0, 0, .1f); S->EndFrame();
    TestEqual(TEXT("Cancel resumes current movement, not old idle"), Entry.Playback.State, Config->Find(MassVisualTags::Move));
    S->BeginFrame(); S->Submit(E, *T, FTransform::Identity, 100, 0, true, 0, 1, .1f); S->EndFrame();
    TestFalse(TEXT("Death rejects ordinary overrides regardless of priority"), S->RequestInternal(Entry, *Config, Config->Find(TAG_VisualGatherTest), 0).IsValid());
    TestFalse(TEXT("Unknown ID rejected"), S->RequestInternal(Entry, *Config, INDEX_NONE, 0).IsValid());
    TestFalse(TEXT("Invalid entity rejected by public API"), S->RequestAnimation(E, TAG_VisualGatherTest).IsValid());
    auto* Runtime = World->GetSubsystem<UMassRuntimeSubsystem>();
    auto* Definition = NewObject<UMassUnitDefinition>(World);
    auto* VisualProperty = FindFProperty<FObjectPropertyBase>(UMassUnitDefinition::StaticClass(), TEXT("VisualTrait"));
    if (!TestNotNull(TEXT("Runtime"), Runtime) || !TestNotNull(TEXT("Visual property"), VisualProperty)) return false;
    VisualProperty->SetObjectPropertyValue_InContainer(Definition, T);
    const FMassEntityHandle RealEntity = Runtime->CreateUnitWithoutAbilities(*Definition, FTransform::Identity);
    if (!TestTrue(TEXT("Real unit created"), RealEntity.IsSet())) return false;
    const auto EarlyRequest = S->RequestAnimation(RealEntity, TAG_VisualGatherTest);
    TestTrue(TEXT("Public request before first presentation frame"), EarlyRequest.IsValid());
    TestFalse(TEXT("Other entity cannot cancel ownership"), S->CancelAnimation(E, EarlyRequest));
    TestTrue(TEXT("Public cancellation for owning entity"), S->CancelAnimation(RealEntity, EarlyRequest));
    TestFalse(TEXT("Unconfigured tag is rejected"), S->RequestAnimation(RealEntity, MassVisualTags::Attack).IsValid());
    Runtime->SetStateFlags(RealEntity, EMassStateFlags::Dying);
    TestFalse(TEXT("Public request rejects simulation death immediately"), S->RequestAnimation(RealEntity, TAG_VisualGatherTest).IsValid());
    Runtime->DestroyUnit(RealEntity);

    auto* Legacy = NewObject<UMassHybridVisualTrait>();
    FMassVisualClip Old; Old.VATAnimationIndex = 17;
    Legacy->Clips.Add(EMassVisualAnimation::Hit, Old);
    Legacy->BlendSeconds = .4f;
    Legacy->PostLoad();
    const auto* Migrated = Legacy->Animations.Find(MassVisualTags::Hit);
    if (TestNotNull(TEXT("Legacy enum migrates"), Migrated))
    {
        TestEqual(TEXT("Migration preserves VAT reference"), Migrated->VATAnimationIndex, 17);
        TestEqual(TEXT("Migration copies per-clip blend"), Migrated->BlendSeconds, .4f);
        TestEqual(TEXT("Migration preserves hit-over-attack ordering"), Migrated->Priority, 20);
    }
    Legacy->Clips.Add(EMassVisualAnimation::Hit, FMassVisualClip());
    Legacy->PostLoad();
    TestEqual(TEXT("Migration does not overwrite new configuration"), Legacy->Animations.FindChecked(MassVisualTags::Hit).VATAnimationIndex, 17);

    return true;
}
#endif
