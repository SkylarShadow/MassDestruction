// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"
#include "Core/MassTypes.h"
#include "GameplayTagContainer.h"
#include "Mass/EntityHandle.h"
#include "Output/MassOutputTypes.h"
#include "Ability/MassAbilityAction.h"

#include "MassAbilityTypes.generated.h"

USTRUCT(BlueprintType)
struct MASSBILITY_API FMassAbilityId
{
	GENERATED_BODY()

	/** 运行时 Ability 注册表中的紧凑索引；InvalidId 表示无效能力。 */
	uint16 Value = Massbility::InvalidId;
	bool IsValid() const { return Value != Massbility::InvalidId; }
};

UENUM(BlueprintType)
enum class EMassAbilityTargetPolicy : uint8
{
	Self,           // 目标固定为能力拥有者自身。
	CurrentTarget,  // 使用实体当前缓存的目标。
	ExplicitTarget, // 使用请求中提供的 ExplicitTarget。
};

UENUM(BlueprintType)
enum class EMassAbilityEventTrigger : uint8
{
	OnBegin,
	AfterSimulationTime,
	WaitForEvent,
};

USTRUCT(BlueprintType)
struct MASSBILITY_API FMassAbilityEventDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Ability")
	FGameplayTag EventTag;
	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Ability")
	EMassAbilityEventTrigger Trigger = EMassAbilityEventTrigger::WaitForEvent;
	UPROPERTY(EditDefaultsOnly, Category = "Massbility|Ability", meta = (ClampMin = "0.0", Units = "s", EditCondition = "Trigger == EMassAbilityEventTrigger::AfterSimulationTime", EditConditionHides))
	float DelaySeconds = 0.0f;
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Massbility|Ability")
	TObjectPtr<UMassAbilityAction> Action;
};

struct MASSBILITY_API FMassCompiledAbilityEvent
{
	FGameplayTag EventTag;
	EMassAbilityEventTrigger Trigger = EMassAbilityEventTrigger::WaitForEvent;
	uint32 DelayTicks = 0;
	EMassAbilityHitTargetPolicy HitTargetPolicy = EMassAbilityHitTargetPolicy::LockedTarget;
	uint8 OutputCount = 0;
	TStaticArray<FMassOutputId, Massbility::MaxAbilityOutputs> OutputIds;
};

/**
 * 已编译的单个 Ability 数据。
 * 作者资产中的秒数、GameplayTag 和输出定义会在编译阶段转换为 Tick、Tag Mask 和 OutputId。
 */
struct MASSBILITY_API FMassCompiledAbility
{
	/** 能力在全局注册表中的 ID。 */
	FMassAbilityId AbilityId;
	/** 用于调试、查找和外部映射的能力 GameplayTag。 */
	FGameplayTag AbilityTag;
	/** 该能力所属类别；包含 AbilityTag 本身，供 Effect 的 BlockedAbilityTags 匹配。 */
	FMassTagMask AbilityTags;
	/** 冷却持续的模拟 Tick 数。 */
	uint32 CooldownTicks = 0;
	/** 激活者必须具备的运行时 Tag。 */
	FMassTagMask RequiredOwnerTags;
	/** 激活者不能具备的运行时 Tag。 */
	FMassTagMask BlockedOwnerTags;
	/** 目标必须具备的运行时 Tag。 */
	FMassTagMask RequiredTargetTags;
	/** 目标不能具备的运行时 Tag。 */
	FMassTagMask BlockedTargetTags;
	/** 最大施法距离的平方，避免运行时进行平方根计算。 */
	float RangeSquared = 0.0f;
	/** OutputIds 中实际有效的输出数量。 */
	uint8 OutputCount = 0;
	uint8 EventCount = 0;
	uint32 MaxDurationTicks = 0;
	FGameplayTag EndEventTag;
	bool bAllowAutomaticActivation = true;
	/** 决定激活时目标从哪里取得。 */
	EMassAbilityTargetPolicy TargetPolicy = EMassAbilityTargetPolicy::CurrentTarget;
	/** 为 true 时使用二维平面距离判断范围。 */
	bool bUse2DDistance = true;
	/** 能力激活后提交给统一 Output Dispatcher 的输出 ID。 */
	TStaticArray<FMassOutputId, Massbility::MaxAbilityOutputs> OutputIds;
	TStaticArray<FMassCompiledAbilityEvent, Massbility::MaxAbilityEvents> Events;
};

/**
 * 已编译的单位 Ability Loadout。
 * 实体通过 LoadoutId 和固定容量 AbilityIds 使用能力，不在热路径遍历资产数组。
 * 
 * //TODO: 这个范围要去除吗？
 */
struct MASSBILITY_API FMassCompiledAbilityLoadout
{
	/** Loadout 注册表中的 ID。 */
	uint16 LoadoutId = Massbility::InvalidId;
	/** AbilityIds 中实际有效的能力数量。 */
	uint8 AbilityCount = 0;
	/** Loadout 内所有能力的最大目标范围，用于快速预筛选。 */
	float MaxTargetRange = 0.0f;
	/** 单位可使用的能力 ID 列表。 */
	TStaticArray<FMassAbilityId, Massbility::MaxAbilitiesPerUnit> AbilityIds;
};

struct MASSBILITY_API FMassAbilityRequest
{
	/** 发起能力激活的 Mass Entity。 */
	FMassEntityHandle Source;
	/** TargetPolicy 为 ExplicitTarget 时使用的目标。 */
	FMassEntityHandle ExplicitTarget;
	/** Source Loadout 中的能力槽位索引。 */
	uint8 AbilitySlot = 0;
	/** 对该次能力输出统一施加的倍率。 */
	float MagnitudeScale = 1.0f;
	uint32 RequestId = 0;
};

enum class EMassAbilityRequestStatus : uint8
{
	None, Pending, Running, Succeeded, Failed, Cancelled
};

struct MASSBILITY_API FMassAbilityEventRequest
{
	FMassEntityHandle Source;
	uint32 InstanceId = 0;
	FGameplayTag EventTag;
};

UENUM()
enum class EMassAbilityFailure : uint8
{
	None,             // 激活成功或没有失败原因。
	InvalidSource,    // Source Handle 无效或实体不存在。
	InvalidAbility,  // 能力槽位、AbilityId 或编译数据无效。
	BlockedState,    // 拥有者当前状态禁止能力激活。
	BlockedAbilityTags, // 实体上活动 Effect 阻止了该能力的 AbilityTags。
	Cooldown,        // 能力仍处于冷却中。
	AlreadyActive,   // 实体已有活动能力。
	OwnerTags,       // 拥有者不满足 Required/Blocked Owner Tags。
	InvalidTarget,   // 目标 Handle 无效或目标不可用。
	Team,            // 目标与拥有者的队伍关系不允许命中。
	TargetTags,      // 目标不满足 Required/Blocked Target Tags。
	Range,           // 目标超出编译后的最大范围。
	ExternalRoute,   // External Proxy 路由不存在或不可用。
	OutputRejected,  // 输出进入 Dispatcher 前或进入 Dispatcher 时被拒绝。
	Count UMETA(Hidden),
};

struct MASSBILITY_API FMassAbilityStats
{
	/** 尝试激活能力的总次数。 */
	uint64 Attempts = 0;
	/** 成功激活并提交输出的次数。 */
	uint64 Succeeded = 0;
	/** 按失败枚举索引记录的失败次数。 */
	TStaticArray<uint64, static_cast<int32>(EMassAbilityFailure::Count)> Failures = {};
};
