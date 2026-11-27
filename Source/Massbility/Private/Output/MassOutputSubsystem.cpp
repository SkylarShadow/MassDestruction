// Copyright MassDestruction. All Rights Reserved.


#include "Output/MassOutputSubsystem.h"

#include "Core/MassRuntimeSettings.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Effect/MassEffectSubsystem.h"
#include "Effect/MassEffectExecution.h"
#include "Engine/Engine.h"
#include "Entity/MassFragments.h"
#include "External/MassExternalTargetFragments.h"
#include "External/MassExternalTargetSubsystem.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "Mass.h"

// 初始化输出依赖并预留输出请求缓冲区。
void UMassOutputSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EntitySubsystem = Collection.InitializeDependency<UMassEntitySubsystem>();
	MassSubsystem = Collection.InitializeDependency<UMassRuntimeSubsystem>();
	EffectSubsystem = Collection.InitializeDependency<UMassEffectSubsystem>();
	ExternalTargetSubsystem = Collection.InitializeDependency<UMassExternalTargetSubsystem>();
	const UMassRuntimeSettings* Settings = GetDefault<UMassRuntimeSettings>();
	MaxPendingRequests = Settings ? FMath::Max(1, Settings->MaxPendingOutputRequests) : 4096;
	PendingRequests.Reserve(FMath::Min(MaxPendingRequests, 256));
	CompiledOutputs.Reserve(32);
}

// 清理输出注册表、请求队列和统计信息。
void UMassOutputSubsystem::Deinitialize()
{
	PendingRequests.Reset();
	CompiledOutputs.Reset();
	Stats = {};
	ExternalTargetSubsystem = nullptr;
	EffectSubsystem = nullptr;
	MassSubsystem = nullptr;
	EntitySubsystem = nullptr;
	Super::Deinitialize();
}

// 判断当前 World 类型是否支持输出分发。
bool UMassOutputSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

// 根据对象所在 World 获取输出子系统。
UMassOutputSubsystem* UMassOutputSubsystem::Get(const UObject* WorldContextObject)
{
	if (!GEngine || !WorldContextObject)
	{
		return nullptr;
	}
	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		return World->GetSubsystem<UMassOutputSubsystem>();
	}
	return nullptr;
}

FMassOutputId UMassOutputSubsystem::RegisterOutput(const FMassOutputRegistration& Registration)
{
	// 注册输出描述，后续请求只携带 OutputId，避免热路径读取资产。
	const bool bPayloadValid = Registration.EffectId.IsValid();
	if (!bPayloadValid || !FMath::IsFinite(Registration.MagnitudeScale)
		|| Registration.MagnitudeScale <= 0.0f || Registration.SetByCallerCount > Massbility::MaxEffectSetByCallerValues
		|| CompiledOutputs.Num() >= Massbility::InvalidId)
	{
		UE_LOG(LogMassbility, Error, TEXT("Rejected invalid Mass output registration."));
		return {};
	}
	for (uint8 Index = 0; Index < Registration.SetByCallerCount; ++Index)
	{
		if (!Registration.SetByCallerValues[Index].DataTag.IsValid()
			|| !FMath::IsFinite(Registration.SetByCallerValues[Index].Value))
		{
			UE_LOG(LogMassbility, Error, TEXT("Rejected Mass output with invalid SetByCaller value."));
			return {};
		}
	}

	FMassCompiledOutput Compiled;
	static_cast<FMassOutputRegistration&>(Compiled) = Registration;
	const FMassCompiledEffectTemplate* Effect = EffectSubsystem
		? EffectSubsystem->FindEffectTemplate(Registration.EffectId) : nullptr;
	if (!Effect)
	{
		return {};
	}
	// Freeze all defaults at registration so Mass and external GAS targets receive the same values.
	Compiled.SetByCallerCount = Effect->SetByCallerTagCount;
	for (uint8 Index = 0; Index < Compiled.SetByCallerCount; ++Index)
	{
		Compiled.SetByCallerValues[Index].DataTag = Effect->SetByCallerTags[Index];
		Compiled.SetByCallerValues[Index].Value = Effect->ParameterDefaults[Index];
	}
	uint8 SeenParameters = 0;
	for (uint8 Index = 0; Index < Registration.SetByCallerCount; ++Index)
	{
		const auto& Value = Registration.SetByCallerValues[Index];
		bool bFound = false;
		for (uint8 ParameterIndex = 0; ParameterIndex < Compiled.SetByCallerCount; ++ParameterIndex)
		{
			if (Compiled.SetByCallerValues[ParameterIndex].DataTag == Value.DataTag)
			{
				if ((SeenParameters & (1u << ParameterIndex)) != 0) return {};
				SeenParameters |= 1u << ParameterIndex;
				Compiled.SetByCallerValues[ParameterIndex].Value = Value.Value;
				bFound = true;
				break;
			}
		}
		if (!bFound) return {};
	}
	// Execution identity is independent of the source Effect asset.
    if (Effect->DurationPolicy == EMassEffectDurationPolicy::Instant && Effect->Modifiers.IsEmpty()
        && Effect->Executions.Num() == 1 && Effect->Executions[0].Execution->ExecutionTag.IsValid())
        Compiled.SemanticTag = Effect->Executions[0].Execution->ExecutionTag;
    Compiled.OutputId.Value = static_cast<uint16>(CompiledOutputs.Num());
	CompiledOutputs.Add(Compiled);
	++Stats.DefinitionsRegistered;
	return Compiled.OutputId;
}

// 根据紧凑 OutputId 查找已经编译的输出描述。
const FMassCompiledOutput* UMassOutputSubsystem::FindOutput(const FMassOutputId OutputId) const
{
	return OutputId.IsValid() && CompiledOutputs.IsValidIndex(OutputId.Value)
		? &CompiledOutputs[OutputId.Value] : nullptr;
}

bool UMassOutputSubsystem::CanRouteExternalOutput(const FMassOutputId OutputId) const
{
	const FMassCompiledOutput* Output = FindOutput(OutputId);
	return Output && ExternalTargetSubsystem
		&& ExternalTargetSubsystem->CanRouteExternalOutput(Output->SemanticTag);
}

// 校验并提交单个输出请求。
bool UMassOutputSubsystem::QueueOutput(const FMassOutputRequest& Request)
{
	return QueueOutputs(MakeArrayView(&Request, 1));
}

bool UMassOutputSubsystem::QueueOutputs(const TConstArrayView<FMassOutputRequest> Requests)
{
	// 批量校验全部请求后再提交，避免多输出能力只成功一部分。
	if (!IsInGameThread())
	{
		RecordFailure(EMassOutputFailure::WrongThread);
		return false;
	}
	if (Requests.IsEmpty())
	{
		return false;
	}
	if (Requests.Num() > MaxPendingRequests - PendingRequests.Num())
	{
		RecordFailure(EMassOutputFailure::Capacity);
		return false;
	}
	for (const FMassOutputRequest& Request : Requests)
	{
		const FMassCompiledOutput* Output = FindOutput(Request.OutputId);
		if (!Output)
		{
			RecordFailure(EMassOutputFailure::InvalidOutput);
			return false;
		}
        if (Request.SetByCallerCount > Massbility::MaxEffectSetByCallerValues) return false;
        TSet<FGameplayTag> Seen;
        for (uint8 I = 0; I < Request.SetByCallerCount; ++I)
        {
            const auto& Value = Request.SetByCallerValues[I];
            bool bKnown = false;
            for (uint8 J = 0; J < Output->SetByCallerCount; ++J)
                bKnown |= Output->SetByCallerValues[J].DataTag == Value.DataTag;
            if (!bKnown || !FMath::IsFinite(Value.Value) || Seen.Contains(Value.DataTag)) return false;
            Seen.Add(Value.DataTag);
        }
		if (!Request.Target.IsSet())
		{
			RecordFailure(EMassOutputFailure::InvalidTarget);
			return false;
		}
		if (!Request.Source.IsSet() && !Output->bAllowInvalidSource)
		{
			RecordFailure(EMassOutputFailure::InvalidSource);
			return false;
		}
		if (!FMath::IsFinite(Request.MagnitudeScale) || Request.MagnitudeScale <= 0.0f)
		{
			RecordFailure(EMassOutputFailure::DownstreamRejected);
			return false;
		}
	}

	PendingRequests.Append(Requests.GetData(), Requests.Num());
	Stats.RequestsQueued += static_cast<uint64>(Requests.Num());
	Stats.QueueHighWaterMark = FMath::Max(Stats.QueueHighWaterMark, static_cast<uint64>(PendingRequests.Num()));
	return true;
}

void UMassOutputSubsystem::FlushRequests(FMassEntityManager& EntityManager, const uint32 CurrentTick)
{
	// 按输出类型分发到 Effect 或 ExternalTarget 子系统。
	for (const FMassOutputRequest& Request : PendingRequests)
	{
		const EMassOutputFailure Failure = Dispatch(EntityManager, Request, CurrentTick);
		if (Failure == EMassOutputFailure::None)
		{
			++Stats.RequestsDispatched;
		}
		else
		{
			RecordFailure(Failure);
		}
	}
	PendingRequests.Reset();
}

EMassOutputFailure UMassOutputSubsystem::Dispatch(FMassEntityManager& EntityManager,
	const FMassOutputRequest& Request, const uint32 CurrentTick)
{
	const FMassCompiledOutput* Output = FindOutput(Request.OutputId);
	if (!Output)
	{
		return EMassOutputFailure::InvalidOutput;
	}
	if (!EntityManager.IsEntityValid(Request.Target))
	{
		return EMassOutputFailure::InvalidTarget;
	}

	const bool bSourceValid = EntityManager.IsEntityValid(Request.Source);
	if (!bSourceValid && !Output->bAllowInvalidSource)
	{
		return EMassOutputFailure::InvalidSource;
	}
	const FMassStateFragment* TargetState =
		EntityManager.GetFragmentDataPtr<FMassStateFragment>(Request.Target);
	const FMassUnitFragment* TargetUnit =
		EntityManager.GetFragmentDataPtr<FMassUnitFragment>(Request.Target);
	if (!TargetState || !TargetUnit)
	{
		return EMassOutputFailure::InvalidTarget;
	}
	if ((!Output->bAllowDeadTarget && EnumHasAnyFlags(TargetState->StateFlags,
		EMassStateFlags::Dying | EMassStateFlags::Dead))
		|| (Output->bRequireTargetable && Request.Source != Request.Target
			&& !EnumHasAnyFlags(TargetState->StateFlags, EMassStateFlags::Targetable)))
	{
		return EMassOutputFailure::TargetState;
	}
	if (!TargetState->RuntimeTags.ContainsAll(Output->RequiredTargetTags)
		|| TargetState->RuntimeTags.ContainsAny(Output->BlockedTargetTags))
	{
		return EMassOutputFailure::TargetTags;
	}

	if (Output->RelationPolicy == EMassOutputRelationPolicy::Self)
	{
		if (!bSourceValid || Request.Source != Request.Target)
		{
			return EMassOutputFailure::Relation;
		}
	}
	else if (Output->RelationPolicy != EMassOutputRelationPolicy::Any)
	{
		const FMassUnitFragment* SourceUnit = bSourceValid
			? EntityManager.GetFragmentDataPtr<FMassUnitFragment>(Request.Source) : nullptr;
		if (!SourceUnit)
		{
			return EMassOutputFailure::InvalidSource;
		}
		const bool bFriendly = SourceUnit->TeamId == TargetUnit->TeamId;
		if ((Output->RelationPolicy == EMassOutputRelationPolicy::SelfOrHostile
				&& Request.Source != Request.Target && bFriendly)
			|| (Output->RelationPolicy == EMassOutputRelationPolicy::Friendly && !bFriendly)
			|| (Output->RelationPolicy == EMassOutputRelationPolicy::Hostile
				&& (bFriendly || Request.Source == Request.Target)))
		{
			return EMassOutputFailure::Relation;
		}
	}

    auto Values = Output->SetByCallerValues;
    for (uint8 I = 0; I < Request.SetByCallerCount; ++I)
        for (uint8 J = 0; J < Output->SetByCallerCount; ++J)
            if (Values[J].DataTag == Request.SetByCallerValues[I].DataTag)
                Values[J].Value = Request.SetByCallerValues[I].Value;

	if (const FMassExternalTargetFragment* External =
		EntityManager.GetFragmentDataPtr<FMassExternalTargetFragment>(Request.Target))
	{
		if (!ExternalTargetSubsystem || !ExternalTargetSubsystem->IsExternalTargetValid(External->Handle))
		{
			return EMassOutputFailure::InvalidTarget;
		}
		if (!ExternalTargetSubsystem->CanRouteExternalOutput(Output->SemanticTag))
		{
			return EMassOutputFailure::NoExternalRoute;
		}
		FMassExternalOutputRequest ExternalRequest;
		ExternalRequest.Source = bSourceValid ? Request.Source : FMassEntityHandle();
		ExternalRequest.Target = External->Handle;
		ExternalRequest.OutputId = Request.OutputId;
		ExternalRequest.MagnitudeScale = Request.MagnitudeScale;
		ExternalRequest.SetByCallerCount = Output->SetByCallerCount;
		ExternalRequest.SetByCallerValues = Values;
		ExternalRequest.Origin = Request.Origin;
		ExternalRequest.Direction = Request.Direction.GetSafeNormal();
		ExternalRequest.SimulationTick = Request.SimulationTick != 0 ? Request.SimulationTick : CurrentTick;
		if (!ExternalTargetSubsystem->QueueExternalOutput(ExternalRequest, Output->SemanticTag))
		{
			return EMassOutputFailure::DownstreamRejected;
		}
		++Stats.RoutedToExternal;
		return EMassOutputFailure::None;
	}

	const float FinalScale = Output->MagnitudeScale * Request.MagnitudeScale;
	const FMassEntityHandle ResolvedSource = bSourceValid ? Request.Source : FMassEntityHandle();
	bool bAccepted = false;
	{
		FMassEffectSpec Spec;
		Spec.Target = Request.Target;
		Spec.Source = ResolvedSource;
		Spec.EffectId = Output->EffectId;
		Spec.MagnitudeScale = FinalScale;
		Spec.ExecutionContext = {Request.Origin, Request.Direction.GetSafeNormal(), Request.SimulationTick != 0 ? Request.SimulationTick : CurrentTick};
		for (uint8 Index = 0; Index < Output->SetByCallerCount; ++Index)
		{
			Spec.SetSetByCallerMagnitude(Values[Index].DataTag, Values[Index].Value);
		}
		bAccepted = EffectSubsystem && EffectSubsystem->QueueEffectSpec(Spec);
	}
	if (!bAccepted)
	{
		return EMassOutputFailure::DownstreamRejected;
	}
	++Stats.RoutedToMass;
	return EMassOutputFailure::None;
}

// 记录输出处理失败原因，供调试和运行统计使用。
void UMassOutputSubsystem::RecordFailure(const EMassOutputFailure Failure)
{
	const uint8 Index = static_cast<uint8>(Failure);
	if (Failure != EMassOutputFailure::None && Index < Stats.Failures.Num())
	{
		++Stats.Failures[Index];
	}
}
