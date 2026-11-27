// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Effect/MassEffectTypes.h"
#include "Mass/EntityHandle.h"


struct MASSBILITY_API FMassDeathEvent
{
	FMassEntityHandle Victim;
	FMassEntityHandle Source;
	FMassEffectId EffectId;
	uint32 DeathTick = 0;
};

