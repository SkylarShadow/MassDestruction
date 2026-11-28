// Copyright MassDestruction. All Rights Reserved.

#include "Core/MassGASSubsystem.h"

#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Context/MassGASGameplayEffectContext.h"
#include "Core/MassGASBridgeActor.h"
#include "Core/MassGASSettings.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Effect/MassEffectDefinition.h"
#include "Effect/MassEffectSubsystem.h"
#include "Engine/Engine.h"
#include "Entity/MassFragments.h"
#include "External/MassExternalTargetSubsystem.h"
#include "GameplayEffect.h"
#include "Execution/MassGASExecution.h"
#include "Effect/MassGASBridgeGameplayEffect.h"
#include "UObject/UnrealType.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "MassGAS.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "Output/MassOutputSubsystem.h"

void UMassGASSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EntitySubsystem = Collection.InitializeDependency<UMassEntitySubsystem>();
	MassSubsystem = Collection.InitializeDependency<UMassRuntimeSubsystem>();
	EffectSubsystem = Collection.InitializeDependency<UMassEffectSubsystem>();
	OutputSubsystem = Collection.InitializeDependency<UMassOutputSubsystem>();
	ExternalTargetSubsystem = Collection.InitializeDependency<UMassExternalTargetSubsystem>();
	Endpoints.Reserve(8);
	OutboundScratch.Reserve(64);
	CompileBridge();
}

void UMassGASSubsystem::Deinitialize()
{
	ReleaseRoutes();
	for (int32 Index = Endpoints.Num() - 1; Index >= 0; --Index)
	{
		RemoveEndpointAt(Index);
	}
	if (BridgeActor)
	{
		BridgeActor->Destroy();
	}
	BridgeActor = nullptr;
	OutboundScratch.Reset();
	RegisteredRoutes.Reset();
	InboundEffectIds.Reset();
	InboundMappingIndices.Reset();
	OutboundMappingIndices.Reset();
	BridgeDefinition = nullptr;
    AttributeBindings.Reset();
    
	ExternalTargetSubsystem = nullptr;
	OutputSubsystem = nullptr;
	if (EffectSubsystem) EffectSubsystem->ExternalAttributeReader = {};
	EffectSubsystem = nullptr;
	MassSubsystem = nullptr;
	EntitySubsystem = nullptr;
	Stats = {};
	Super::Deinitialize();
}

bool UMassGASSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

UMassGASSubsystem* UMassGASSubsystem::Get(const UObject* WorldContextObject)
{
	if (!GEngine || !WorldContextObject)
	{
		return nullptr;
	}
	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		return World->GetSubsystem<UMassGASSubsystem>();
	}
	return nullptr;
}

FMassExternalTargetHandle UMassGASSubsystem::RegisterAbilitySystemTarget(
	UAbilitySystemComponent* AbilitySystem, const int16 TeamId, const bool bTargetable)
{
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || !AbilitySystem
		|| AbilitySystem->GetWorld() != GetWorld() || !ExternalTargetSubsystem)
	{
		return {};
	}
	if (const int32 ExistingIndex = FindEndpointIndex(AbilitySystem); ExistingIndex != INDEX_NONE)
	{
		FEndpoint& Existing = Endpoints[ExistingIndex];
		Existing.TeamId = TeamId;
		Existing.bTargetable = bTargetable;
		FMassExternalTargetSnapshot Snapshot;
		if (BuildSnapshot(Existing, Snapshot))
		{
			ExternalTargetSubsystem->UpdateExternalTarget(Existing.Handle, Snapshot);
		}
		return Existing.Handle;
	}

	FEndpoint Endpoint;
	Endpoint.AbilitySystem = AbilitySystem;
	Endpoint.AvatarActor = AbilitySystem->GetAvatarActor_Direct();
	Endpoint.TeamId = TeamId;
	Endpoint.bTargetable = bTargetable;
	FMassExternalTargetSnapshot Snapshot;
	if (!BuildSnapshot(Endpoint, Snapshot)
		|| !ExternalTargetSubsystem->RegisterExternalTarget(Snapshot, Endpoint.Handle, Endpoint.ProxyEntity))
	{
		return {};
	}
	Endpoints.Add(Endpoint);
	++Stats.EndpointsRegistered;
	return Endpoint.Handle;
}

bool UMassGASSubsystem::UpdateAbilitySystemTargetTeam(
	const FMassExternalTargetHandle Handle, const int16 TeamId)
{
	const int32 Index = FindEndpointIndex(Handle);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Endpoints[Index].TeamId = TeamId;
	FMassExternalTargetSnapshot Snapshot;
	return BuildSnapshot(Endpoints[Index], Snapshot)
		&& ExternalTargetSubsystem->UpdateExternalTarget(Handle, Snapshot);
}

bool UMassGASSubsystem::SetAbilitySystemTargetable(
	const FMassExternalTargetHandle Handle, const bool bTargetable)
{
	const int32 Index = FindEndpointIndex(Handle);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Endpoints[Index].bTargetable = bTargetable;
	FMassExternalTargetSnapshot Snapshot;
	return BuildSnapshot(Endpoints[Index], Snapshot)
		&& ExternalTargetSubsystem->UpdateExternalTarget(Handle, Snapshot);
}

bool UMassGASSubsystem::UnregisterAbilitySystemTarget(const FMassExternalTargetHandle Handle)
{
	const int32 Index = FindEndpointIndex(Handle);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	RemoveEndpointAt(Index);
	return true;
}

UAbilitySystemComponent* UMassGASSubsystem::ResolveAbilitySystem(
	const FMassExternalTargetHandle Handle) const
{
	const int32 Index = FindEndpointIndex(Handle);
	return Index != INDEX_NONE ? Endpoints[Index].AbilitySystem.Get() : nullptr;
}

FMassEntityHandle UMassGASSubsystem::ResolveProxyEntity(const UAbilitySystemComponent* AbilitySystem) const
{
	const int32 Index = FindEndpointIndex(AbilitySystem);
	return Index != INDEX_NONE ? Endpoints[Index].ProxyEntity : FMassEntityHandle{};
}

bool UMassGASSubsystem::CompileBridge()
{
    ReleaseRoutes();
    InboundEffectIds.Reset(); InboundMappingIndices.Reset(); OutboundMappingIndices.Reset();
    AttributeBindings.Reset();  
    const auto* Settings = GetDefault<UMassGASSettings>();
    BridgeDefinition = Settings ? Settings->BridgeDefinition.LoadSynchronous() : nullptr;
    FString Error;
    if (!BridgeDefinition || !BridgeDefinition->Validate(Error))
    {
        UE_LOG(LogMassbilityGAS, Warning, TEXT("Execution bridge disabled: %s"), *Error);
        BridgeDefinition = nullptr;
        return false;
    }
    for (const auto& Attribute : BridgeDefinition->Attributes)
        AttributeBindings.Add(Attribute.AttributeTag, Attribute.GASAttribute);
    for (int32 Index = 0; Index < BridgeDefinition->Executions.Num(); ++Index)
    {
        const auto& Entry = BridgeDefinition->Executions[Index];
        const auto Id = EffectSubsystem->RegisterExecution(Entry.MassExecution);
        if (!Id.IsValid())
        {
            BridgeDefinition = nullptr;
            return false;
        }
        InboundEffectIds.Add(Id);
        InboundMappingIndices.Add(Entry.GASExecution.Get(), Index);
        OutboundMappingIndices.Add(Entry.MassExecution.Get(), Index);
    }
    for (const auto& Entry : BridgeDefinition->Executions)
    {
        if (!ExternalTargetSubsystem->RegisterExternalOutputRoute(Entry.MassExecution.Get()))
        {
            ReleaseRoutes(); BridgeDefinition = nullptr; return false;
        }
        RegisteredRoutes.Add(Entry.MassExecution.Get());
    }
    EffectSubsystem->ExternalAttributeReader = [WeakThis = TWeakObjectPtr<UMassGASSubsystem>(this)]
        (FMassEntityHandle Entity, FGameplayTag Tag, float& Value)
    {
        const auto* Bridge = WeakThis.Get();
        if (!Bridge) return false;
        for (const auto& Endpoint : Bridge->Endpoints)
            if (Endpoint.ProxyEntity == Entity)
                return Bridge->ReadGASAttribute(Endpoint.AbilitySystem.Get(), Tag, Value);
        return false;
    };
    return true;
}

FGameplayAttribute UMassGASSubsystem::FindGASAttribute(FGameplayTag Tag) const
{
    const auto* Attribute = AttributeBindings.Find(Tag);
    return Attribute ? *Attribute : FGameplayAttribute{};
}

const UMassGASExecution* UMassGASSubsystem::FindExecution(int32 Index) const
{
    return BridgeDefinition && BridgeDefinition->Executions.IsValidIndex(Index)
        ? BridgeDefinition->Executions[Index].GASExecution.GetDefaultObject() : nullptr;
}

bool UMassGASSubsystem::ReadGASAttribute(UAbilitySystemComponent* ASC, FGameplayTag Tag, float& Value) const
{
    const auto Attribute = FindGASAttribute(Tag);
    if (!ASC || !Attribute.IsValid() || !ASC->HasAttributeSetForAttribute(Attribute)) return false;
    Value = ASC->GetNumericAttribute(Attribute);
    return FMath::IsFinite(Value);
}

bool UMassGASSubsystem::ReadMassAttribute(FMassEntityHandle Entity, FGameplayTag Tag, float& Value) const
{
    if (!EntitySubsystem || !MassSubsystem || !EntitySubsystem->GetEntityManager().IsEntityValid(Entity)) return false;
    for (const auto& Endpoint : Endpoints)
        if (Endpoint.ProxyEntity == Entity) return ReadGASAttribute(Endpoint.AbilitySystem.Get(), Tag, Value);
    const auto* Unit = EntitySubsystem->GetEntityManager().GetFragmentDataPtr<FMassUnitFragment>(Entity);
    FMassAttributeHandle Handle;
    return Unit && MassSubsystem->ResolveExecutionAttribute(Unit->AttributeLayoutId, Tag, Handle)
        && MassSubsystem->GetAttribute(Entity, Handle, Value) && FMath::IsFinite(Value);
}

void UMassGASSubsystem::ReleaseRoutes()
{
	if (ExternalTargetSubsystem)
	{
		for (UClass* Class : RegisteredRoutes)
		{
			ExternalTargetSubsystem->UnregisterExternalOutputRoute(Class);
		}
	}
	RegisteredRoutes.Reset();
}

bool UMassGASSubsystem::BuildSnapshot(const FEndpoint& Endpoint,
	FMassExternalTargetSnapshot& OutSnapshot) const
{
	UAbilitySystemComponent* AbilitySystem = Endpoint.AbilitySystem.Get();
	AActor* Avatar = AbilitySystem ? AbilitySystem->GetAvatarActor_Direct() : nullptr;
	if (!AbilitySystem || !Avatar || !MassSubsystem)
	{
		return false;
	}
	OutSnapshot = {};
	OutSnapshot.Transform = Avatar->GetActorTransform();
	if (const UCapsuleComponent* Capsule = Avatar->FindComponentByClass<UCapsuleComponent>())
	{
		if (Capsule->IsQueryCollisionEnabled())
		{
			OutSnapshot.Transform.SetLocation(Capsule->GetComponentLocation());
			OutSnapshot.HitRadius = Capsule->GetScaledCapsuleRadius();
			OutSnapshot.HitHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
	}
	OutSnapshot.TeamId = Endpoint.TeamId;
	OutSnapshot.bTargetable = Endpoint.bTargetable;
	FGameplayTagContainer OwnedTags;
	AbilitySystem->GetOwnedGameplayTags(OwnedTags);
	MassSubsystem->GetRuntimeTagCatalog().BuildMaskFiltered(OwnedTags, OutSnapshot.RuntimeTags);
	return true;
}

void UMassGASSubsystem::SyncEndpoints()
{
	if (!ExternalTargetSubsystem)
	{
		return;
	}
	for (int32 Index = Endpoints.Num() - 1; Index >= 0; --Index)
	{
		// 当 ASC 或 Avatar 已失效时在这里移除 Endpoint，避免过期代理进入 SpatialBuild。
		FEndpoint& Endpoint = Endpoints[Index];
		UAbilitySystemComponent* AbilitySystem = Endpoint.AbilitySystem.Get();
		AActor* Avatar = AbilitySystem ? AbilitySystem->GetAvatarActor_Direct() : nullptr;
		if (!AbilitySystem || !Avatar)
		{
			RemoveEndpointAt(Index);
			continue;
		}
		Endpoint.AvatarActor = Avatar;
		FMassExternalTargetSnapshot Snapshot;
		if (BuildSnapshot(Endpoint, Snapshot)
			&& ExternalTargetSubsystem->UpdateExternalTarget(Endpoint.Handle, Snapshot))
		{
			++Stats.ProxyUpdates;
		}
	}
}

void UMassGASSubsystem::FlushOutboundRequests()
{
	if (!ExternalTargetSubsystem)
	{
		return;
	}
	OutboundScratch.Reset();
	ExternalTargetSubsystem->ConsumeExternalOutputRequests(OutboundScratch);
	for (const FMassExternalOutputRequest& Request : OutboundScratch)
	{
		++Stats.OutboundRequestsReceived;
		ApplyOutboundRequest(Request);
	}
	OutboundScratch.Reset();
}

bool UMassGASSubsystem::ApplyOutboundRequest(const FMassExternalOutputRequest& Request)
{
    auto* Target = ResolveAbilitySystem(Request.Target);
    const auto* Output = OutputSubsystem ? OutputSubsystem->FindOutput(Request.OutputId) : nullptr;
    const auto* Effect = Output && EffectSubsystem ? EffectSubsystem->FindEffectTemplate(Output->EffectId) : nullptr;
    const int32* Index = Effect && Effect->Executions.Num() == 1
        ? OutboundMappingIndices.Find(Effect->Executions[0].Execution.Get()) : nullptr;
    if (!Target || !Effect || !BridgeDefinition || !Index || Request.SetByCallerCount > Massbility::MaxEffectSetByCallerValues)
        return false;
    const auto& Entry = BridgeDefinition->Executions[*Index];
    // No hidden scale semantics, partial modifier conversion or lifecycle conversion.
    if (Effect->DurationPolicy != EMassEffectDurationPolicy::Instant || Effect->PeriodTicks != 0
        || !Effect->Modifiers.IsEmpty() || Effect->Executions.Num() != 1
        || Effect->Executions[0].Timing != EMassExecutionTiming::OnApplication
        || Effect->Executions[0].Execution != Entry.MassExecution
        || Output->MagnitudeScale != 1.0f || Request.MagnitudeScale != 1.0f)
    { ++Stats.OutboundRejectedNoMapping; return false; }
    auto* Actor = GetOrCreateBridgeActor();
    auto* SourceASC = Actor ? Actor->GetAbilitySystemComponent() : nullptr;
    if (!SourceASC) return false;
    auto* Context = new FMassGASGameplayEffectContext();
    FGameplayEffectContextHandle ContextHandle(Context);
    Context->SourceMassEntity = Request.Source;
    Context->SemanticTag = Output->SemanticTag;
    Context->ExecutionIndex = *Index;
    Context->Origin = Request.Origin; Context->Direction = Request.Direction;
    Context->SimulationTick = Request.SimulationTick;
    Context->AddInstigator(Actor, Actor);
    auto Spec = SourceASC->MakeOutgoingSpec(UMassGASBridgeGameplayEffect::StaticClass(), 1.0f, ContextHandle);
    if (!Spec.IsValid()) return false;
    TSet<FGameplayTag> Seen;
    for (uint8 I = 0; I < Request.SetByCallerCount; ++I)
    {
        const auto& Value = Request.SetByCallerValues[I];
        if (!Value.DataTag.IsValid() || !FMath::IsFinite(Value.Value) || Seen.Contains(Value.DataTag)) return false;
        Seen.Add(Value.DataTag);
        Spec.Data->SetSetByCallerMagnitude(Value.DataTag, Value.Value);
    }
    FString Error;
    if (!Entry.GASExecution.GetDefaultObject()->ValidateParameters(*Spec.Data, Error))
    { UE_LOG(LogMassbilityGAS, Warning, TEXT("Execution rejected: %s"), *Error); return false; }
    SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, Target);
    ++Stats.OutboundSpecsApplied;
    return true;
}

AMassGASBridgeActor* UMassGASSubsystem::GetOrCreateBridgeActor()
{
	if (BridgeActor)
	{
		return BridgeActor;
	}
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.Name = MakeUniqueObjectName(World, AMassGASBridgeActor::StaticClass(), TEXT("MassGASBridge"));
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	BridgeActor = World->SpawnActor<AMassGASBridgeActor>(Params);
	if (BridgeActor && BridgeActor->GetAbilitySystemComponent())
	{
		BridgeActor->GetAbilitySystemComponent()->InitAbilityActorInfo(BridgeActor, BridgeActor);
	}
	return BridgeActor;
}

int32 UMassGASSubsystem::FindEndpointIndex(const FMassExternalTargetHandle Handle) const
{
	return Endpoints.IndexOfByPredicate([Handle](const FEndpoint& Endpoint) { return Endpoint.Handle == Handle; });
}

int32 UMassGASSubsystem::FindEndpointIndex(const UAbilitySystemComponent* AbilitySystem) const
{
	return Endpoints.IndexOfByPredicate([AbilitySystem](const FEndpoint& Endpoint)
	{
		return Endpoint.AbilitySystem.Get() == AbilitySystem;
	});
}

void UMassGASSubsystem::RemoveEndpointAt(const int32 Index)
{
	if (!Endpoints.IsValidIndex(Index))
	{
		return;
	}
	if (ExternalTargetSubsystem)
	{
		ExternalTargetSubsystem->UnregisterExternalTarget(Endpoints[Index].Handle);
	}
	Endpoints.RemoveAtSwap(Index, 1, EAllowShrinking::No);
	++Stats.EndpointsUnregistered;
}

bool UMassGASSubsystem::ApplyGameplayEffectSpecToMassTarget(const FGameplayEffectSpec& Spec,
    const FMassEntityHandle Target, const FHitResult* Hit)
{
    ++Stats.InboundSpecsReceived;
    if (!IsInGameThread() || !GetWorld() || GetWorld()->GetNetMode() == NM_Client || !Spec.Def
        || !EntitySubsystem || !EntitySubsystem->GetEntityManager().IsEntityValid(Target)
        || !BridgeDefinition || !EffectSubsystem) return false;
    const auto* State = EntitySubsystem->GetEntityManager().GetFragmentDataPtr<FMassStateFragment>(Target);
    if (!State || !EnumHasAnyFlags(State->StateFlags, EMassStateFlags::Targetable)
        || EnumHasAnyFlags(State->StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)) return false;
    // Components can add requirements, immunity, extra effects or cues which Mass cannot translate.
    const auto* Components = FindFProperty<FArrayProperty>(UGameplayEffect::StaticClass(), TEXT("GEComponents"));
    if (!Components) return false;
    FScriptArrayHelper ComponentArray(Components, Components->ContainerPtrToValuePtr<void>(Spec.Def));
    const auto* ObjectProperty = CastFieldChecked<FObjectPropertyBase>(Components->Inner);
    for (int32 I = 0; I < ComponentArray.Num(); ++I)
    {
        const UObject* Component = ObjectProperty->GetObjectPropertyValue(ComponentArray.GetRawPtr(I));
        if (Component && !Component->IsA<UAssetTagsGameplayEffectComponent>()) return false;
    }
    if (Spec.Def->DurationPolicy != EGameplayEffectDurationType::Instant || Spec.GetPeriod() != 0
        || !Spec.Def->Modifiers.IsEmpty() || !Spec.Def->GameplayCues.IsEmpty() || Spec.Def->Executions.Num() != 1
        || !Spec.Def->Executions[0].PassedInTags.IsEmpty()
        || !Spec.Def->Executions[0].CalculationModifiers.IsEmpty()
        || !Spec.Def->Executions[0].ConditionalGameplayEffects.IsEmpty())
    { ++Stats.InboundRejectedNoMapping; return false; }
    const auto* Index = InboundMappingIndices.Find(Spec.Def->Executions[0].CalculationClass.Get());
    if (!Index) { ++Stats.InboundRejectedNoMapping; return false; }
    const auto& Entry = BridgeDefinition->Executions[*Index];
    FMassEffectSpec Request;
    Request.Target = Target;
    Request.EffectId = InboundEffectIds[*Index];
    auto* SourceASC = Spec.GetContext().GetInstigatorAbilitySystemComponent();
    Request.Source = ResolveProxyEntity(SourceASC);
    if (SourceASC && !Request.Source.IsSet()) return false;
    Request.ExecutionContext.Origin = Hit ? Hit->TraceStart : Spec.GetContext().GetOrigin();
    Request.ExecutionContext.Direction = Hit ? (Hit->ImpactPoint - Hit->TraceStart).GetSafeNormal() : FVector::ZeroVector;
    Request.ExecutionContext.RequestTick = MassSubsystem->GetSimulationClock().GetCurrentTick();
    if (!Spec.SetByCallerNameMagnitudes.IsEmpty() || Spec.SetByCallerTagMagnitudes.Num() > Massbility::MaxEffectSetByCallerValues) return false;
    FString Error;
    if (!Entry.GASExecution.GetDefaultObject()->ValidateParameters(Spec, Error))
    { UE_LOG(LogMassbilityGAS, Warning, TEXT("Execution rejected: %s"), *Error); return false; }
    for (const auto& Value : Spec.SetByCallerTagMagnitudes)
        if (!Value.Key.IsValid() || !FMath::IsFinite(Value.Value)
            || !Request.SetSetByCallerMagnitude(Value.Key, Value.Value)) return false;
    if (!EffectSubsystem->QueueEffectSpec(Request)) return false;
    ++Stats.InboundAppliedAsEffect;
    return true;
}
