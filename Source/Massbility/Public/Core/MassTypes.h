// Copyright MassDestruction. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"

#include "MassTypes.generated.h"

namespace Massbility
{
	constexpr uint16 InvalidId = MAX_uint16; //Definition、Schema 等尚未注册或找不到时使用
	constexpr int32 MaxExtendedAttributes = 16; //最多 16 个扩展属性槽位，例如护甲魔抗之类
	constexpr int32 RuntimeTagWordCount = 2; //使用两个 uint64
	constexpr int32 MaxRuntimeTags = RuntimeTagWordCount * 64; // 最多支持多少个高频Tag
	constexpr int32 MaxActiveEffects = 4; //每个 Mass 实体最多同时保存 4 种ge
	constexpr int32 MaxEffectExecutions = 4;
	constexpr int32 MaxExecutionAttributes = 8;
	constexpr int32 MaxExecutionOutputs = 8;
	constexpr int32 MaxEffectModifiers = 8; //一个效果最多包含 8 个 Modifier
	constexpr int32 MaxEffectSetByCallerValues = 4; //单次 Effect Spec 最多携带 4 个动态数值
	constexpr int32 MaxAbilitiesPerUnit = 4;
	constexpr int32 MaxAbilityOutputs = 4;
	constexpr int32 MaxAbilityEvents = 4;
	constexpr int32 MaxPendingAbilityEvents = 8192;
}

//属性保存位置
UENUM(BlueprintType)
enum class EMassAttributeStorage : uint8
{
	Invalid, //未解析成功
	Vital,
	Extended, //Attribute Schema 编译出来的扩展属性
};

//TODO:也改为可配置？
UENUM()
enum class EMassVitalAttribute : uint8
{
	Health,
	MaxHealth,
	MoveSpeed,
};

/*
*
* Attribute.Health
  -> Storage = Vital
  -> Index = Health

Attribute.Armor
  -> Storage = Extended
  -> Index = 2
 */

USTRUCT()
struct MASSBILITY_API FMassAttributeHandle
{
	GENERATED_BODY()

	EMassAttributeStorage Storage = EMassAttributeStorage::Invalid;
	uint8 Index = MAX_uint8;

	bool IsValid() const { return Storage != EMassAttributeStorage::Invalid && Index != MAX_uint8; }
};

UENUM(BlueprintType, meta = (Bitflags))
enum class EMassStateFlags : uint8
{
	None = 0,
	Dying = 1 << 0,
	Dead = 1 << 1,
	AbilityBlocked = 1 << 2,
	MovementBlocked = 1 << 3,
	Targetable = 1 << 4,
};
ENUM_CLASS_FLAGS(EMassStateFlags);

/** Fixed-size runtime representation of gameplay tags used by Mass hot paths. */
USTRUCT()
struct MASSBILITY_API FMassTagMask
{
	GENERATED_BODY()

	uint64 Words[Massbility::RuntimeTagWordCount] = {};
    
    // 清空Tag位
	void Reset() 
	{
		FMemory::Memzero(Words, sizeof(Words));
	}
    //将某个编译后的 Tag 标记为拥有，范围0~127
	void Set(const uint16 BitIndex)
	{
		if (BitIndex < Massbility::MaxRuntimeTags)
		{
			Words[BitIndex / 64] |= (uint64{1} << (BitIndex % 64));
		}
	}
    //位或 合并 基础 tag、状态 tag 扩充tag等
	void Append(const FMassTagMask& Other)
	{
		for (int32 Index = 0; Index < Massbility::RuntimeTagWordCount; ++Index)
		{
			Words[Index] |= Other.Words[Index];
		}
	}
    //判断当前实体是否包含 Required Mask 的全部 Tag, 后续能力激活条件会使用到
	bool ContainsAll(const FMassTagMask& Required) const
	{
		for (int32 Index = 0; Index < Massbility::RuntimeTagWordCount; ++Index)
		{
			if ((Words[Index] & Required.Words[Index]) != Required.Words[Index])
			{
				return false;
			}
		}
		return true;
	}
    //判断是否命中任意 Tag 后续用于 Blocked Tag 条件 和GAS差不多的
	bool ContainsAny(const FMassTagMask& Other) const
	{
		for (int32 Index = 0; Index < Massbility::RuntimeTagWordCount; ++Index)
		{
			if ((Words[Index] & Other.Words[Index]) != 0)
			{
				return true;
			}
		}
		return false;
	}
};
