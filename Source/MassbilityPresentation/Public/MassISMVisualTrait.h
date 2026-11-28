// Copyright MassDestruction. All Rights Reserved.
#pragma once

#include "Visual/MassUnitVisualTrait.h"
#include "MassISMVisualTrait.generated.h"

class UStaticMesh;
class UMaterialInterface;

/** Static instanced presentation. Collision remains owned by the Mass simulation. */
UCLASS(DisplayName = "ISM Visual")
class MASSBILITYPRESENTATION_API UMassISMVisualTrait : public UMassUnitVisualTrait
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
    TObjectPtr<UStaticMesh> Mesh;

    /** Null entries retain the mesh's default material. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
    TArray<TObjectPtr<UMaterialInterface>> Materials;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
    FTransform LocalOffset = FTransform::Identity;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
    bool bCastShadow = true;
};
