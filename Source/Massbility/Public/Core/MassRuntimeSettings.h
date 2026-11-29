// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/MassTypes.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"

#include "MassRuntimeSettings.generated.h"

USTRUCT(BlueprintType)
struct MASSBILITY_API FMassStateTagBinding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Massbility|State")
	EMassStateFlags StateFlag = EMassStateFlags::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Massbility|State")
	TArray<FGameplayTag> GrantedTags;
};

UCLASS(Config = Massbility, DefaultConfig, meta = (DisplayName = "Massbility"))
class MASSBILITY_API UMassRuntimeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override;

#if WITH_EDITOR
	/** Set by the editor's whole-project pre-PIE validation; never serialized. */
	static bool bEditorRuntimeTagValidationFailed;
#endif

	/** Final tag list. Generate previews changes; Validate shows compiled bit indices and source assets. */
	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Tags")
	TArray<FGameplayTag> RuntimeTags;

	/** Explicit exact child -> parent substitutions. Children must be absent from the compiled catalog. */
	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Tags")
	TMap<FGameplayTag, FGameplayTag> RuntimeTagParentOverrides;

	/** Project-wide state flag to gameplay tag bindings. */
	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Tags")
	TArray<FMassStateTagBinding> StateTagBindings;

	/** Author tags that identify the three direct fields in FMassVitalFragment. */
    //把项目自己的 GameplayTag 映射到三个固定字段
	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Attributes")
	FGameplayTag HealthAttributeTag;

	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Attributes")
	FGameplayTag MaxHealthAttributeTag;

	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Attributes")
	FGameplayTag MoveSpeedAttributeTag;

	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Simulation", meta = (ClampMin = "1", ClampMax = "120"))
	int32 SimulationTicksPerSecond = 20; //每秒推进多少个固定 simulation tick

	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Targeting", meta = (ClampMin = "1", ClampMax = "60"))
	int32 TargetingTicksPerSecond = 10; //目标刷新频率，每秒更新目标选择的次数

	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Targeting", meta = (ClampMin = "50.0", Units = "cm"))
	float SpatialCellSize = 400.0f; //2D Spatial Hash 的网格边长

	/** Hard cap for queued generic outputs. Requests are never silently dropped. */
	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Output", meta = (ClampMin = "1"))
	int32 MaxPendingOutputRequests = 4096;  //Output 队列上限。能力或外部 Mass 系统提交的伤害/效果输出会先进入该队列，再由 Dispatcher 路由到 Mass Combat/Effect

	/** Hard cap for forced movement requests waiting for the next simulation tick. */
	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Movement", meta = (ClampMin = "1"))
	int32 MaxPendingForcedMovementRequests = 2048;  //等待下一个模拟 tick 消费的强制位移请求上限。用于击退、拉拽、位移到目标点等通用位移请求。满了时新请求应被明确拒绝

	/** 通用 Spawn 队列可暂存的最大请求数；满时整批请求会明确被拒绝。 */
	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Spawn", meta = (ClampMin = "1"))
	int32 MaxPendingSpawnRequests = 2048;

	/** 单个 Simulation Tick 最多创建多少实体；超出的已接受请求会保留到后续 Tick。 */
	UPROPERTY(Config, EditAnywhere, Category = "Massbility|Spawn", meta = (ClampMin = "1"))
	int32 MaxSpawnsPerSimulationTick = 256;
};
