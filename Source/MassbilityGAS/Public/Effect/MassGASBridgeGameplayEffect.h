#pragma once
#include "GameplayEffect.h"
#include "MassGASBridgeGameplayEffect.generated.h"

UCLASS()
class MASSBILITYGAS_API UMassGASBridgeGameplayEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UMassGASBridgeGameplayEffect();
};

/** Native incoming damage GE. Abilities supply Massbility.Data.Damage. */
UCLASS()
class MASSBILITYGAS_API UMassGASDamageGameplayEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UMassGASDamageGameplayEffect();
};
