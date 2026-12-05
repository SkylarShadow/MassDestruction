// Copyright MassDestruction. All Rights Reserved.

// Spawn 子系统负责请求校验、批量消费、工厂调用和失败统计。

#include "Spawn/MassSpawnSubsystem.h"

#include "Core/MassRuntimeSettings.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Engine/Engine.h"
#include "Entity/MassUnitDefinition.h"
#include "Shape/MassUnitShapeTrait.h"
#include "Engine/World.h"

namespace
{
	EMassSpawnFailure ResolvePlacement(UWorld& World, const FMassSpawnRequest& Request, FTransform& OutTransform)
	{
		OutTransform = Request.Transform;
		const auto& Options = Request.Placement;
		if (Options.Mode == EMassSpawnMode::AlwaysSpawn) return EMassSpawnFailure::None;
		if (Options.Mode != EMassSpawnMode::ProjectToGround && Options.Mode != EMassSpawnMode::DontSpawnIfColliding)
			return EMassSpawnFailure::InvalidOptions;
		if (Options.TraceChannel.GetValue() >= ECC_MAX || !Request.Transform.GetRotation().IsNormalized())
			return EMassSpawnFailure::InvalidOptions;
		const FMassUnitShapeData Shape = Request.UnitDefinition->GetMovementShape()
			? Request.UnitDefinition->GetMovementShape()->CompileShape() : FMassUnitShapeData{};
		if (Shape.LocalOffset.ContainsNaN() || !FMath::IsFinite(Shape.Radius) || !FMath::IsFinite(Shape.HalfHeight))
			return EMassSpawnFailure::InvalidOptions;
		const FVector Offset = Request.Transform.GetRotation().RotateVector(Shape.LocalOffset);
		const FVector Center = Request.Transform.GetLocation() + Offset;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(MassSpawnPlacement), false);
		if (Options.Mode == EMassSpawnMode::DontSpawnIfColliding)
		{
			if (Shape.Kind != EMassUnitShapeKind::Capsule) return EMassSpawnFailure::InvalidOptions;
			return World.OverlapBlockingTestByChannel(Center, Request.Transform.GetRotation(),
				Options.TraceChannel, FCollisionShape::MakeCapsule(Shape.Radius, Shape.HalfHeight), Query)
				? EMassSpawnFailure::Blocked : EMassSpawnFailure::None;
		}
		if (!FMath::IsFinite(Options.TraceStartHeight) || Options.TraceStartHeight < 0.f
			|| !FMath::IsFinite(Options.TraceDepth) || Options.TraceDepth <= 0.f
			|| !FMath::IsFinite(Options.GroundClearance) || Options.GroundClearance < 0.f)
			return EMassSpawnFailure::InvalidOptions;
		if (Shape.Kind == EMassUnitShapeKind::Capsule
			&& FMath::Abs(Request.Transform.GetRotation().GetAxisZ().Z) < 0.9999f)
			return EMassSpawnFailure::InvalidOptions;
		FHitResult Hit;
		if (!World.LineTraceSingleByChannel(Hit, Center + FVector(0, 0, Options.TraceStartHeight),
			Center - FVector(0, 0, Options.TraceDepth), Options.TraceChannel, Query)
			|| !Hit.bBlockingHit || Hit.bStartPenetrating || Hit.ImpactNormal.Z <= UE_SMALL_NUMBER)
			return EMassSpawnFailure::NoGround;
		FVector Location = Request.Transform.GetLocation();
		Location.Z = Hit.ImpactPoint.Z + Shape.GroundOffset() - Offset.Z + Options.GroundClearance;
		OutTransform.SetLocation(Location);
		return EMassSpawnFailure::None;
	}
}

void UMassSpawnSubsystem::CancelRequestsForOwner(const UObject* Owner)
{
	check(IsInGameThread());
	if (!Owner) return;
	CompactConsumedRequests();
	for (int32 Index = PendingRequests.Num() - 1; Index >= PendingRequestHead; --Index)
	{
		if (PendingRequests[Index].RequestOwner.Get() == Owner)
			PendingRequests.RemoveAt(Index, 1, EAllowShrinking::No);
	}
}

// 初始化生成依赖和请求队列容量。
void UMassSpawnSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	MassSubsystem = Collection.InitializeDependency<UMassRuntimeSubsystem>();
	const UMassRuntimeSettings* Settings = GetDefault<UMassRuntimeSettings>();
	MaxPendingRequests = Settings ? FMath::Max(1, Settings->MaxPendingSpawnRequests) : 2048;
	MaxSpawnsPerTick = Settings ? FMath::Max(1, Settings->MaxSpawnsPerSimulationTick) : 256;
	PendingRequests.Reserve(FMath::Min(MaxPendingRequests, 256));
	CompletedResults.Reserve(FMath::Min(MaxSpawnsPerTick, 256));
}

// 清空未消费的生成请求和统计数据。
void UMassSpawnSubsystem::Deinitialize()
{
	PendingRequests.Reset();
	CompletedResults.Reset();
	PendingRequestHead = 0;
	Stats = {};
	MassSubsystem = nullptr;
	Super::Deinitialize();
}

// 判断当前 World 是否支持 Mass Spawn。
bool UMassSpawnSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

// 根据上下文对象取得对应 World 的 Spawn Subsystem。
UMassSpawnSubsystem* UMassSpawnSubsystem::Get(const UObject* WorldContextObject)
{
	if (!GEngine || !WorldContextObject)
	{
		return nullptr;
	}
	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		return World->GetSubsystem<UMassSpawnSubsystem>();
	}
	return nullptr;
}

bool UMassSpawnSubsystem::QueueSpawn(const FMassSpawnRequest& Request)
{
	// 校验单个生成请求后入队，不在调用方立即创建实体。
	return QueueSpawns(MakeArrayView(&Request, 1));
}

bool UMassSpawnSubsystem::QueueSpawns(const TConstArrayView<FMassSpawnRequest> Requests)
{
	// 批量入队接口；任一请求非法时拒绝整批，保持调用方可预测。
	if (!IsInGameThread())
	{
		RecordFailure(EMassSpawnFailure::WrongThread, FMath::Max(1, Requests.Num()));
		return false;
	}
	if (Requests.IsEmpty())
	{
		RecordFailure(EMassSpawnFailure::InvalidRequest);
		return false;
	}
	if (Requests.Num() > MaxPendingRequests - GetPendingRequestCount())
	{
		RecordFailure(EMassSpawnFailure::Capacity, Requests.Num());
		return false;
	}
	for (const FMassSpawnRequest& Request : Requests)
	{
		if (!Request.UnitDefinition || Request.Transform.ContainsNaN())
		{
			RecordFailure(EMassSpawnFailure::InvalidRequest, Requests.Num());
			return false;
		}
	}

	const uint32 CurrentTick = MassSubsystem
		? MassSubsystem->GetSimulationClock().GetCurrentTick() : 0;
	for (const FMassSpawnRequest& Request : Requests)
	{
		FMassSpawnRequest& Queued = PendingRequests.Add_GetRef(Request);
		Queued.QueuedSimulationTick = CurrentTick;
	}
	Stats.RequestsQueued += static_cast<uint64>(Requests.Num());
	Stats.QueueHighWaterMark = FMath::Max(Stats.QueueHighWaterMark,
		static_cast<uint64>(GetPendingRequestCount()));
	return true;
}

void UMassSpawnSubsystem::FlushRequests(const uint32 CurrentTick)
{
	// 消费本 Tick 请求并通过 Entity Factory 创建实体。
	CompletedResults.Reset();
	if (!MassSubsystem)
	{
		return;
	}

	int32 RequestsToProcess = 0;
	const int32 PendingCount = GetPendingRequestCount();
	while (RequestsToProcess < MaxSpawnsPerTick && RequestsToProcess < PendingCount
		&& PendingRequests[PendingRequestHead + RequestsToProcess].QueuedSimulationTick < CurrentTick)
	{
		++RequestsToProcess;
	}
	CompletedResults.Reserve(RequestsToProcess);
	TArray<TFunction<void(const FMassSpawnResult&)>> Completions;
	Completions.Reserve(RequestsToProcess);
	for (int32 Index = 0; Index < RequestsToProcess; ++Index)
	{
		const FMassSpawnRequest& Request = PendingRequests[PendingRequestHead++];
		Completions.Add(Request.OnCompleted);
		FMassSpawnResult& Result = CompletedResults.AddDefaulted_GetRef();
		Result.RequestId = Request.RequestId;
		Result.SimulationTick = CurrentTick;
		Result.Transform = Request.Transform;
		if (!Request.UnitDefinition || Request.RequestOwner.IsStale())
		{
			Result.Failure = EMassSpawnFailure::InvalidRequest;
			RecordFailure(Result.Failure);
			continue;
		}

		Result.Failure = ResolvePlacement(*GetWorld(), Request, Result.Transform);
		if (Result.Failure != EMassSpawnFailure::None)
		{
			RecordFailure(Result.Failure);
			continue;
		}
		Result.Entity = MassSubsystem->CreateUnit(*Request.UnitDefinition, Result.Transform,
			Request.TeamIdOverride, Request.bGrantAbilities);
		if (!Result.Entity.IsSet())
		{
			Result.Transform = Request.Transform;
			Result.Failure = EMassSpawnFailure::CreateFailed;
			RecordFailure(Result.Failure);
			continue;
		}
		++Stats.RequestsCreated;
	}

	const int32 DeferredCount = GetPendingRequestCount();
	Stats.RequestsDeferred += static_cast<uint64>(DeferredCount);
	CompactConsumedRequests();
	// Invoke after queue mutation; callbacks may enqueue or cancel requests safely.
	const TArray<FMassSpawnResult> Results = CompletedResults;
	for (int32 Index = 0; Index < Completions.Num(); ++Index)
		if (Completions[Index]) Completions[Index](Results[Index]);
}

// 累加指定生成失败原因的统计数量。
void UMassSpawnSubsystem::RecordFailure(const EMassSpawnFailure Failure, const uint64 Count)
{
	const uint8 Index = static_cast<uint8>(Failure);
	if (Failure != EMassSpawnFailure::None && Index < Stats.Failures.Num())
	{
		Stats.RequestsRejected += Count;
		Stats.Failures[Index] += Count;
	}
}

// 移除已经消费的请求，压缩队列以便后续继续使用。
void UMassSpawnSubsystem::CompactConsumedRequests()
{
	if (PendingRequestHead == PendingRequests.Num())
	{
		PendingRequests.Reset();
		PendingRequestHead = 0;
	}
	else if (PendingRequestHead > 0 && PendingRequestHead >= PendingRequests.Num() / 2)
	{
		PendingRequests.RemoveAt(0, PendingRequestHead, EAllowShrinking::No);
		PendingRequestHead = 0;
	}
}
