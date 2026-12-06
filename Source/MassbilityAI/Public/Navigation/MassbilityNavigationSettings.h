#pragma once
#include "Engine/DeveloperSettings.h"
#include "MassbilityNavigationSettings.generated.h"

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Massbility Navigation"))
class MASSBILITYAI_API UMassbilityNavigationSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	UPROPERTY(Config, EditAnywhere, Category = Scheduling, meta = (ClampMin = "1"))
	int32 MaxRequestsPerFrame = 32;
	UPROPERTY(Config, EditAnywhere, Category = Scheduling, meta = (ClampMin = "1"))
	int32 MaxInFlightRequests = 64;
	UPROPERTY(Config, EditAnywhere, Category = Scheduling, meta = (ClampMin = "0.1", Units = "s"))
	float QueryTimeout = 10.f;
	UPROPERTY(Config, EditAnywhere, Category = Cache, meta = (ClampMin = "0"))
	int32 MaxCachedPaths = 1024;
	UPROPERTY(Config, EditAnywhere, Category = Cache, meta = (ClampMin = "0.1", Units = "s"))
	float CacheLifetime = 2.f;
	UPROPERTY(Config, EditAnywhere, Category = Cache, meta = (ClampMin = "1", Units = "cm"))
	float CacheCellSize = 300.f;
	UPROPERTY(Config, EditAnywhere, Category = Debug)
	bool bDrawPaths = false;
	UPROPERTY(Config, EditAnywhere, Category = Debug, meta = (ClampMin = "1"))
	int32 MaxDebugPaths = 64;
};
