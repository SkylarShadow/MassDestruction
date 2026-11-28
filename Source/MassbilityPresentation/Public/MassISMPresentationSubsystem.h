// Copyright MassDestruction. All Rights Reserved.
#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MassISMPresentationSubsystem.generated.h"

class UMassISMVisualTrait;
class UInstancedStaticMeshComponent;
class AActor;

USTRUCT()
struct FMassISMVisualBatch
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> Component;

    UPROPERTY(Transient)
    TObjectPtr<UMassISMVisualTrait> Trait;

    TArray<FTransform> Transforms;
};

/** Frame-local packed instances: no persistent entity-to-instance index can become stale. */
UCLASS()
class MASSBILITYPRESENTATION_API UMassISMPresentationSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    virtual void Deinitialize() override;

    void BeginFrame();
    void Submit(uint16 DefinitionId, const UMassISMVisualTrait& Trait, const FTransform& Transform);
    void EndFrame();

private:
    friend class FMassISMPresentationLifecycleTest;
    bool CreateBatch(FMassISMVisualBatch& Batch, const UMassISMVisualTrait& Trait);

    UPROPERTY(Transient)
    TObjectPtr<AActor> VisualOwner;

    UPROPERTY(Transient)
    TMap<uint16, FMassISMVisualBatch> Batches;
};
