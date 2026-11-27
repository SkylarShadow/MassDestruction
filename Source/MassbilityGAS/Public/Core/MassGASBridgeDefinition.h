#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AttributeSet.h"
#include "Effect/MassEffectExecution.h"
#include "MassGASBridgeDefinition.generated.h"

class UMassGASExecution;

USTRUCT(BlueprintType)
struct MASSBILITYGAS_API FMassGASAttributeBinding
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly) FGameplayTag AttributeTag;
    UPROPERTY(EditDefaultsOnly) FGameplayAttribute GASAttribute;
};

USTRUCT(BlueprintType)
struct MASSBILITYGAS_API FMassGASExecutionBinding
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly) FGameplayTag ExecutionTag;
    UPROPERTY(EditDefaultsOnly) TSubclassOf<UMassGASExecution> GASExecution;
    UPROPERTY(EditDefaultsOnly, Instanced) TObjectPtr<UMassEffectExecution> MassExecution;
};

/** Project-wide execution/attribute dictionary. No source or destination GE assets. */
UCLASS(BlueprintType)
class MASSBILITYGAS_API UMassGASBridgeDefinition : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly) TArray<FMassGASExecutionBinding> Executions;
    UPROPERTY(EditDefaultsOnly) TArray<FMassGASAttributeBinding> Attributes;
    bool Validate(FString& Error) const;
};
