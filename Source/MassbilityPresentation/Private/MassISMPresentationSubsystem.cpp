#include "MassISMPresentationSubsystem.h"

#include "MassISMVisualTrait.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

bool UMassISMPresentationSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* World = Cast<UWorld>(Outer);
    return Super::ShouldCreateSubsystem(Outer) && World && World->GetNetMode() != NM_DedicatedServer;
}

bool UMassISMPresentationSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

bool UMassISMPresentationSubsystem::CreateBatch(FMassISMVisualBatch& Batch, const UMassISMVisualTrait& Trait)
{
    if (!Trait.Mesh || !GetWorld()) return false;
    if (!IsValid(VisualOwner))
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        VisualOwner = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
        if (!VisualOwner) return false;
        VisualOwner->SetActorTickEnabled(false);
    }

    auto* Component = NewObject<UInstancedStaticMeshComponent>(VisualOwner, NAME_None, RF_Transient);
    VisualOwner->AddInstanceComponent(Component);
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetGenerateOverlapEvents(false);
    Component->SetCanEverAffectNavigation(false);
    Component->SetCastShadow(Trait.bCastShadow);
    Component->SetStaticMesh(Trait.Mesh);
    for (int32 Index = 0; Index < Trait.Materials.Num(); ++Index)
    {
        if (Trait.Materials[Index]) Component->SetMaterial(Index, Trait.Materials[Index]);
    }
    Component->RegisterComponent();
    Batch.Component = Component;
    Batch.Trait = const_cast<UMassISMVisualTrait*>(&Trait);
    return true;
}

void UMassISMPresentationSubsystem::BeginFrame()
{
    check(IsInGameThread());
    for (auto& Pair : Batches) Pair.Value.Transforms.Reset();
}

void UMassISMPresentationSubsystem::Submit(uint16 DefinitionId, const UMassISMVisualTrait& Trait, const FTransform& Transform)
{
    check(IsInGameThread());
    if (!Trait.Mesh) return;
    FMassISMVisualBatch& Batch = Batches.FindOrAdd(DefinitionId);
    if (Batch.Trait != &Trait || !IsValid(Batch.Component))
    {
        if (IsValid(Batch.Component)) Batch.Component->DestroyComponent();
        Batch.Component = nullptr;
        if (!CreateBatch(Batch, Trait)) return;
    }
    Batch.Transforms.Add(Trait.LocalOffset * Transform);
}

void UMassISMPresentationSubsystem::EndFrame()
{
    check(IsInGameThread());
    for (auto It = Batches.CreateIterator(); It; ++It)
    {
        FMassISMVisualBatch& Batch = It.Value();
        UInstancedStaticMeshComponent* Component = Batch.Component;
        const int32 DesiredCount = Batch.Transforms.Num();
        if (!IsValid(Component) || DesiredCount == 0)
        {
            if (IsValid(Component)) Component->DestroyComponent();
            It.RemoveCurrent();
            continue;
        }

        // Slots are render-only. Repack all live transforms each frame, removing only the tail.
        // This also handles destruction outside DestroyUnit and Mass entity index reuse.
        const int32 OldCount = Component->GetInstanceCount();
        if (OldCount > DesiredCount)
        {
            TArray<int32> Removed;
            Removed.Reserve(OldCount - DesiredCount);
            for (int32 Index = OldCount - 1; Index >= DesiredCount; --Index) Removed.Add(Index);
            Component->RemoveInstances(Removed, true);
        }
        else if (OldCount < DesiredCount)
        {
            TArray<FTransform> Added;
            Added.Append(Batch.Transforms.GetData() + OldCount, DesiredCount - OldCount);
            Component->AddInstances(Added, false, true, false);
        }
        Component->BatchUpdateInstancesTransforms(0, Batch.Transforms, true, true, true);
    }
}

void UMassISMPresentationSubsystem::Deinitialize()
{
    for (auto& Pair : Batches)
    {
        if (IsValid(Pair.Value.Component)) Pair.Value.Component->DestroyComponent();
    }
    Batches.Reset();
    if (IsValid(VisualOwner)) VisualOwner->Destroy();
    VisualOwner = nullptr;
    Super::Deinitialize();
}
