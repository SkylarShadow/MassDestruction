#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Agent/MassUnitAgentComponent.h"
#include "Agent/MassUnitAgentFragments.h"
#include "Movement/MassForcedMovementSubsystem.h"
#include "Movement/MassForcedMovementFragments.h"
#include "Combat/MassCombatSubsystem.h"
#include "Combat/MassDeathProcessor.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassUnitDefinition.h"
#include "Entity/MassFragments.h"
#include "Engine/World.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "MassCommandBuffer.h"
#include "MassExecutionContext.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassAgentLifecycleIntegrationTest, "Massbility.Agent.HealthLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMassAgentLifecycleIntegrationTest::RunTest(const FString&)
{
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Runtime = World->GetSubsystem<UMassRuntimeSubsystem>();
    auto* Combat = World->GetSubsystem<UMassCombatSubsystem>();
    auto& Manager = World->GetSubsystem<UMassEntitySubsystem>()->GetMutableEntityManager();
    auto* Definition = NewObject<UMassUnitDefinition>(World);
    for (FName Name : {FName(TEXT("DyingDuration")), FName(TEXT("DeadDuration"))})
        CastFieldChecked<FFloatProperty>(Definition->GetClass()->FindPropertyByName(Name))->SetPropertyValue_InContainer(Definition, 0.f);
    const auto Entity = Runtime->CreateUnit(*Definition, FTransform::Identity, INDEX_NONE, false, false);
    if (!TestTrue(TEXT("Entity created"), Manager.IsEntityValid(Entity))) return false;
    auto* Agent = NewObject<UMassUnitAgentComponent>(World);
    Agent->Entity = Entity;
    Agent->LastMassHealth = 100.f;
    Agent->LastMassMaxHealth = 100.f;
    Manager.AddTagToEntity(Entity, FMassOwnerDrivenAgentTag::StaticStruct());
    auto* Forced = World->GetSubsystem<UMassForcedMovementSubsystem>();
    FMassForcedMovementRequest Request;
    Request.Target = Entity;
    FMassExecutionContext MoveContext(Manager, .05f, false);
    TestTrue(TEXT("Owner movement rejects unconsumed forced movement"),
        Forced->ApplyRequest(Manager, MoveContext, Request, 0) == EMassForcedMovementFailure::OwnerDrivenTargetUnsupported);
    TestFalse(TEXT("Rejected movement cannot remain active forever"),
        Manager.GetFragmentDataChecked<FMassForcedMovementFragment>(Entity).bActive);
    Combat->OnUnitsHealthChangedBatch.AddDynamic(Agent, &UMassUnitAgentComponent::HandleHealthEvents);
    auto& Vitals = Manager.GetFragmentDataChecked<FMassVitalFragment>(Entity);
    Vitals.Health = 0.f;
    Vitals.MaxHealth = 100.f;
    Combat->RecordOwnerVitals(Entity, 100.f, 100.f, 0.f, 100.f);
    TestEqual(TEXT("Owner sync queues health event"), Combat->PendingHealthChanges.Num(), 1);
    TestEqual(TEXT("Owner sync does not invent a Mass hit"), Combat->PendingHits.Num(), 0);
    auto* Death = NewObject<UMassDeathProcessor>(World);
    Death->CallInitialize(World, Manager.AsShared());
    FMassExecutionContext Context(Manager, .05f, false);
    const auto Commands = MakeShared<FMassCommandBuffer>();
    Context.SetDeferredCommandBuffer(Commands);
    Context.SetExecutionType(EMassExecutionContextType::Processor);
    Death->CallExecute(Manager, Context);
    TestEqual(TEXT("Final health reaches actor before despawn"), Agent->LastMassHealth, 0.f);
    TestEqual(TEXT("Owner zero health confirms death once"), Combat->GetDeathEventsForCurrentTick().Num(), 1);
    Manager.FlushCommands(Commands);
    TestFalse(TEXT("Zero lifecycle durations remove entity"), Manager.IsEntityValid(Entity));
    Combat->OnUnitsHealthChangedBatch.RemoveDynamic(Agent, &UMassUnitAgentComponent::HandleHealthEvents);
    return true;
}
#endif
