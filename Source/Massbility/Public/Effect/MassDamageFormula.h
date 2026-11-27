#pragma once
#include "CoreMinimal.h"

/** Shared by the two runtime adapters; no ASC or entity access. */
inline bool EvaluateMassBasicDamage(float Damage, float& HealthDelta)
{
    if (!FMath::IsFinite(Damage) || Damage < 0.0f) return false;
    HealthDelta = -Damage;
    return true;
}
