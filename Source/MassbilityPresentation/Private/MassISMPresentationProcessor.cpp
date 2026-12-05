#include "MassISMPresentationProcessor.h"
#include "Agent/MassUnitAgentFragments.h"

#include "MassISMPresentationSubsystem.h"
#include "MassISMVisualTrait.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Mass/EntityFragments.h"
#include "MassExecutionContext.h"
#include "Engine/World.h"

UMassISMPresentationProcessor::UMassISMPresentationProcessor() : VisualQuery(*this)
{
    bAutoRegisterWithProcessingPhases = true;
    bRequiresGameThreadExecution = true;
    // Listen servers render too; the subsystem is absent on dedicated servers.
    ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::AllNetModes);
    ExecutionOrder.ExecuteInGroup = FName(TEXT("Massbility.Presentation"));
    ExecutionOrder.ExecuteAfter.Add(FName(TEXT("Massbility.UnitMovement")));
    ExecutionOrder.ExecuteAfter.Add(FName(TEXT("Massbility.Death")));
}

bool UMassISMPresentationProcessor::ShouldAllowQueryBasedPruning(bool bRuntimeMode) const
{
    // Even with no matching entities, EndFrame must retire the previous frame's instances.
    return false;
}

void UMassISMPresentationProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
    VisualQuery.AddRequirement<FMassUnitFragment>(EMassFragmentAccess::ReadOnly);
    VisualQuery.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
    VisualQuery.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
	VisualQuery.AddTagRequirement<FMassActorPresentationTag>(EMassFragmentPresence::None);
}

void UMassISMPresentationProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
    UWorld* World = Context.GetWorld();
    auto* Presentation = World ? World->GetSubsystem<UMassISMPresentationSubsystem>() : nullptr;
    const auto* Runtime = World ? World->GetSubsystem<UMassRuntimeSubsystem>() : nullptr;
    if (!Presentation || !Runtime) return;

    Presentation->BeginFrame();
    VisualQuery.ForEachEntityChunk(Context, [Presentation, Runtime](FMassExecutionContext& Chunk)
    {
        const auto Units = Chunk.GetFragmentView<FMassUnitFragment>();
        const auto States = Chunk.GetFragmentView<FMassStateFragment>();
        const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
        for (FMassExecutionContext::FEntityIterator It = Chunk.CreateEntityIterator(); It; ++It)
        {
            if (EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)) continue;
            const UMassUnitDefinition* Definition = Runtime->FindUnitDefinition(Units[It].UnitDefinitionId);
            const auto* Trait = Definition ? Cast<UMassISMVisualTrait>(Definition->GetVisualTrait()) : nullptr;
            if (Trait) Presentation->Submit(Units[It].UnitDefinitionId, *Trait, Transforms[It].GetTransform());
        }
    });
    Presentation->EndFrame();
}
