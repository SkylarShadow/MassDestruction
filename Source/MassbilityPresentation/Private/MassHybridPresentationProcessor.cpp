#include "MassHybridPresentationProcessor.h"
#include "Agent/MassUnitAgentFragments.h"

#include "MassHybridPresentationSubsystem.h"
#include "MassHybridVisualTrait.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Mass/EntityFragments.h"
#include "MassExecutionContext.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Engine/World.h"

UMassHybridPresentationProcessor::UMassHybridPresentationProcessor() : VisualQuery(*this)
{
    bAutoRegisterWithProcessingPhases = true;
    bRequiresGameThreadExecution = true;
    // Listen servers render too; the subsystem is absent on dedicated servers.
    ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::AllNetModes);
    ExecutionOrder.ExecuteInGroup = FName(TEXT("Massbility.Presentation"));
    ExecutionOrder.ExecuteAfter.Add(FName(TEXT("Massbility.UnitMovement")));
    ExecutionOrder.ExecuteAfter.Add(FName(TEXT("Massbility.Death")));
    ExecutionOrder.ExecuteAfter.Add(FName(TEXT("Massbility.Ability")));
}

bool UMassHybridPresentationProcessor::ShouldAllowQueryBasedPruning(bool bRuntimeMode) const
{
    // Even with no matching entities, EndFrame must retire the previous frame's instances.
    return false;
}

void UMassHybridPresentationProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
    VisualQuery.AddRequirement<FMassUnitFragment>(EMassFragmentAccess::ReadOnly);
    VisualQuery.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
    VisualQuery.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
    VisualQuery.AddRequirement<FMassCombatFragment>(EMassFragmentAccess::ReadOnly);
    VisualQuery.AddRequirement<FMassVitalFragment>(EMassFragmentAccess::ReadOnly);
    VisualQuery.AddRequirement<FMassAbilityFragment>(EMassFragmentAccess::ReadOnly);
    VisualQuery.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadOnly);
	VisualQuery.AddTagRequirement<FMassActorPresentationTag>(EMassFragmentPresence::None);
}

void UMassHybridPresentationProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
    UWorld* World = Context.GetWorld();
    auto* Presentation = World ? World->GetSubsystem<UMassHybridPresentationSubsystem>() : nullptr;
    const auto* Runtime = World ? World->GetSubsystem<UMassRuntimeSubsystem>() : nullptr;
    if (!Presentation || !Runtime) return;

    Presentation->BeginFrame();
    VisualQuery.ForEachEntityChunk(Context, [Presentation, Runtime](FMassExecutionContext& Chunk)
    {
        const auto Units = Chunk.GetFragmentView<FMassUnitFragment>();
        const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
        const auto States = Chunk.GetFragmentView<FMassStateFragment>();
        const auto Combat = Chunk.GetFragmentView<FMassCombatFragment>();
        const auto Vitals = Chunk.GetFragmentView<FMassVitalFragment>();
        const auto Abilities = Chunk.GetFragmentView<FMassAbilityFragment>();
        const auto Movement = Chunk.GetFragmentView<FMassUnitMovementFragment>();
        for (FMassExecutionContext::FEntityIterator It = Chunk.CreateEntityIterator(); It; ++It)
        {
            const UMassUnitDefinition* Definition = Runtime->FindUnitDefinition(Units[It].UnitDefinitionId);
            const auto* Trait = Definition ? Cast<UMassHybridVisualTrait>(Definition->GetVisualTrait()) : nullptr;
            if (Trait) Presentation->Submit(Chunk.GetEntity(It), *Trait, Transforms[It].GetTransform(),
                Movement[It].Velocity.Size(), Vitals[It].Health,
                EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead),
                Abilities[It].ActiveInstanceId, Combat[It].LastDamageTick, Chunk.GetDeltaTimeSeconds(),
                float(Runtime->GetSimulationClock().GetCurrentTick() - Abilities[It].ActiveStartTick) / Runtime->GetSimulationClock().GetTicksPerSecond(),
                float(Runtime->GetSimulationClock().GetCurrentTick() - Combat[It].DeathStartedTick) / Runtime->GetSimulationClock().GetTicksPerSecond());
        }
    });
    Presentation->EndFrame();
}

