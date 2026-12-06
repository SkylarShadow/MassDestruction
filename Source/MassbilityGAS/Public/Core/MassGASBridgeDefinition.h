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
    UPROPERTY(EditDefaultsOnly, Category="Massbility|GAS") FGameplayTag AttributeTag;
    UPROPERTY(EditDefaultsOnly, Category="Massbility|GAS") FGameplayAttribute GASAttribute;
};

USTRUCT(BlueprintType)
struct MASSBILITYGAS_API FMassGASExecutionBinding
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly, Category="Massbility|GAS") TSubclassOf<UMassGASExecution> GASExecution;
    UPROPERTY(EditDefaultsOnly, Category="Massbility|GAS") TSubclassOf<UMassEffectExecution> MassExecution;
};

/** Only class pairs and attribute pairs. Parameters and calculations are defined by code. */
UCLASS(BlueprintType)
class MASSBILITYGAS_API UMassGASBridgeDefinition : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, Category="Massbility|GAS") TArray<FMassGASExecutionBinding> Executions;
    UPROPERTY(EditDefaultsOnly, Category="Massbility|GAS") TArray<FMassGASAttributeBinding> Attributes;
    bool Validate(FString& Error) const;
};
