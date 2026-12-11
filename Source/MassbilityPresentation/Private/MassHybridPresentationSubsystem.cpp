#include "MassHybridPresentationSubsystem.h"
#include "Animation/AnimSequence.h"
#include "MassVisualAnimInstance.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Agent/MassUnitAgentFragments.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"

//推进动画
void FMassVisualPlayback::Advance(int32 Desired, float Delta, float Rate, bool bRestart)
{
    Delta = FMath::Max(0.f, Delta);
    if (!bInitialized || Desired != State || bRestart)
    {
        PreviousState = bInitialized ? State : Desired;
        PreviousTime = Time;
        State = Desired; Time = 0; BlendElapsed = 0; bInitialized = true;
    }
    else { Time += Delta * Rate; BlendElapsed += Delta; }
}
// 累计时间转为采样时间
float FMassVisualPlayback::SampleTime(float Value, float Duration, bool bLoop)
{
    if (!FMath::IsFinite(Value) || !FMath::IsFinite(Duration) || Duration <= 0) return 0;
    Value = FMath::Max(0.f, Value);
    return bLoop ? FMath::Fmod(Value, Duration) : FMath::Min(Value, Duration);
}

bool UMassHybridPresentationSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* World = Cast<UWorld>(Outer);
    return Super::ShouldCreateSubsystem(Outer) && World && World->GetNetMode() != NM_DedicatedServer;
}
bool UMassHybridPresentationSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{ return Type == EWorldType::Game || Type == EWorldType::PIE || Type == EWorldType::GamePreview; }

void UMassHybridPresentationSubsystem::SetModeOverride(bool Enabled, EMassVisualMode Mode)
{ bOverride = Enabled; OverrideMode = Mode; }

void UMassHybridPresentationSubsystem::SetSkeletalBudget(int32 MaxComponents)
{ SkeletalBudget = FMath::Max(0, MaxComponents); }

//	单独指定某个已进入表现系统的实体使用哪种模式 优先级比 SetModeOverride 高
bool UMassHybridPresentationSubsystem::SetUnitMode(FMassEntityHandle Entity, bool Enabled, EMassVisualMode Mode)
{
    if (auto* E = Entries.Find(Entity)) { E->bModeOverride = Enabled; E->Mode = Mode; return true; }
    return false;
}
AActor* UMassHybridPresentationSubsystem::GetVisualOwner()
{
    if (!IsValid(Owner))
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Owner = GetWorld()->SpawnActor<AActor>(Params); //TODO:分帧预热和创建预算
        if (Owner) Owner->SetActorTickEnabled(false);
    }
    return Owner;
}
void UMassHybridPresentationSubsystem::Release(FMassHybridVisualEntry& Entry)
{
    if (!IsValid(Entry.Skeletal)) { Entry.Skeletal = nullptr; return; }
    Entry.Skeletal->SetVisibility(false);
    Entry.Skeletal->SetComponentTickEnabled(false);
    Pool.Add(Entry.Skeletal);
    Entry.Skeletal = nullptr;
}
//	清空本帧提交数组，将实体记录标记为 bSeen =false
void UMassHybridPresentationSubsystem::BeginFrame()
{
    check(IsInGameThread()); SkeletalCount = 0;
    for (auto& Pair : Entries) Pair.Value.bSeen = false;
    for (auto& Pair : Batches)
    {
        auto& B = Pair.Value;
        B.Positions.Reset(); B.Scales.Reset(); B.Rotations.Reset(); B.Animations.Reset();
        B.PreviousAnimations.Reset(); B.Times.Reset(); B.PreviousTimes.Reset(); B.Blends.Reset();
    }
}

//	处理一个单位
void UMassHybridPresentationSubsystem::Submit(FMassEntityHandle Entity, const UMassHybridVisualTrait& Trait,
    const FTransform& Transform, float Speed, float Health, bool bDead, uint32 AbilityInstance, uint32 DamageTick, float Delta,
    float AbilityAge, float DeathAge)
{
    check(IsInGameThread());
    const auto* Config = Compile(Trait);
    if (!Config) return;
    auto& Entry = Entries.FindOrAdd(Entity);
    if (Entry.Trait != &Trait)
    { Release(Entry); Entry = FMassHybridVisualEntry(); Entry.Trait = const_cast<UMassHybridVisualTrait*>(&Trait); }
    Entry.bSeen = true;
    const double Now = GetWorld()->GetTimeSeconds();
    const int32 DeathId = Config->Find(MassVisualTags::Death);
    const int32 MoveId = Config->Find(MassVisualTags::Move);
    const int32 IdleId = Config->Find(MassVisualTags::Idle);
    if (bDead && !Entry.bTerminal) QueueBurst(Trait.DeathFX, Transform.GetLocation());
    Entry.bTerminal |= bDead;
    const bool bNewHit = Entry.Playback.bInitialized && Health < Entry.LastHealth && DamageTick != Entry.DamageTick;
    if (bNewHit) QueueBurst(Trait.HitFX, Transform.GetLocation());

    const FMassVisualClip* Active = Config->Clips.IsValidIndex(Entry.Override.AnimationId)
        ? &Config->Clips[Entry.Override.AnimationId] : nullptr;
    Entry.Override.Expire(Active, Now);
    if (Entry.bTerminal) Entry.Override = {};
    else
    {
        if (AbilityInstance != Entry.AbilityInstance)
        {
            Entry.Override.Cancel(Entry.AutomaticAbility);
            Entry.AutomaticAbility = {};
            // Explicit requests take precedence over the optional legacy ability fallback.
            if (AbilityInstance && !Entry.Override.Handle.IsValid())
            {
                Entry.AutomaticAbility = RequestInternal(Entry, *Config, Config->Find(MassVisualTags::Attack), Now);
                if (Entry.AutomaticAbility.IsValid()) Entry.Override.StartedAt = Now - AbilityAge;
            }
        }
        if (bNewHit) RequestInternal(Entry, *Config, Config->Find(MassVisualTags::Hit), Now);
    }
    int32 Desired = Speed > Trait.MoveThreshold ? MoveId : IdleId;
    if (Entry.Override.Handle.IsValid()) Desired = Entry.Override.AnimationId;
    if (Entry.bTerminal) Desired = DeathId;
    const auto& Clip = Config->Clips[Desired];
    const int64 RequestId = Entry.Override.Handle.Value;
    const float Rate = Clip.PlayRate * (Desired == MoveId && !RequestId
        ? FMath::Clamp(Speed / Trait.ReferenceMoveSpeed, .1f, 4.f) : 1.f);
    Entry.Playback.Advance(Desired, Delta, Rate, RequestId != Entry.PlayedRequest && RequestId != 0);
    if (RequestId) Entry.Playback.Time = float(FMath::Max(0.0, Now - Entry.Override.StartedAt)) * Clip.PlayRate;
    if (Entry.bTerminal) Entry.Playback.Time = DeathAge * Clip.PlayRate;
    Entry.PlayedRequest = RequestId;
    Entry.AbilityInstance = AbilityInstance; Entry.DamageTick = DamageTick; Entry.LastHealth = Health;
    const float Time = FMassVisualPlayback::SampleTime(Entry.Playback.Time, Clip.Duration, Clip.bLoop);

    // 选择模式
    EMassVisualMode Mode = bOverride ? OverrideMode : Trait.DefaultMode;
    if (Entry.bModeOverride) Mode = Entry.Mode;
    if (Mode == EMassVisualMode::Skeletal && (!Trait.SkeletalMesh || SkeletalCount >= SkeletalBudget))
        Mode = Trait.VATSystem ? EMassVisualMode::NiagaraVAT : EMassVisualMode::Hidden;
    const FTransform VisualTransform = Trait.LocalOffset * Transform;
    if (Mode == EMassVisualMode::Skeletal)
    {
        ++SkeletalCount;
        if (!Entry.Skeletal)
        {
            if (!Pool.IsEmpty()) Entry.Skeletal = Pool.Pop();
            else if (AActor* VisualOwner = GetVisualOwner())
            {
                Entry.Skeletal = NewObject<USkeletalMeshComponent>(VisualOwner);
                VisualOwner->AddInstanceComponent(Entry.Skeletal);
                Entry.Skeletal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Entry.Skeletal->SetGenerateOverlapEvents(false);
                Entry.Skeletal->SetCanEverAffectNavigation(false);
                Entry.Skeletal->SetTickGroup(TG_PostPhysics);
                Entry.Skeletal->RegisterComponent();
            }
            if (Entry.Skeletal)
            {
                Entry.Skeletal->SetSkeletalMesh(Trait.SkeletalMesh);
                Entry.Skeletal->SetAnimInstanceClass(UMassVisualAnimInstance::StaticClass());
            }
        }
        if (Entry.Skeletal)
        {
            auto* C = Entry.Skeletal.Get();
            C->SetComponentTickEnabled(true); C->SetVisibility(true); C->SetCastShadow(Trait.bCastShadow);
            C->SetWorldTransform(VisualTransform);
            if (auto* Anim = Cast<UMassVisualAnimInstance>(C->GetAnimInstance()))
            {
                const auto& Prev = Config->Clips[Entry.Playback.PreviousState];
                Anim->Current = Clip.Sequence; Anim->Previous = Prev.Sequence;
                Anim->CurrentTime = Time / Clip.Duration * Clip.Sequence->GetPlayLength();
                Anim->PreviousTime = FMassVisualPlayback::SampleTime(Entry.Playback.PreviousTime, Prev.Duration, Prev.bLoop)
                    / Prev.Duration * Prev.Sequence->GetPlayLength();
                Anim->Weight = Clip.BlendSeconds > 0 ? FMath::Clamp(Entry.Playback.BlendElapsed / Clip.BlendSeconds, 0.f, 1.f) : 1.f;
            }
        }
    }
    else
    {
        Release(Entry);
        if (Mode != EMassVisualMode::NiagaraVAT || !Trait.VATSystem) return;
        auto& B = Batches.FindOrAdd(const_cast<UMassHybridVisualTrait*>(&Trait));
        if (!IsValid(B.Component))
        {
            AActor* VisualOwner = GetVisualOwner(); if (!VisualOwner) return;
            B.Component = NewObject<UNiagaraComponent>(VisualOwner);
            VisualOwner->AddInstanceComponent(B.Component);
            B.Component->SetAutoActivate(false); B.Component->SetAsset(Trait.VATSystem);
            B.Component->SetTickGroup(TG_PostPhysics);
            B.Component->RegisterComponent();
        }
        const auto& Previous = Config->Clips[Entry.Playback.PreviousState];
        B.Positions.Add(VisualTransform.GetLocation()); B.Scales.Add(VisualTransform.GetScale3D());
        B.Rotations.Add(VisualTransform.GetRotation()); B.Animations.Add(Clip.VATAnimationIndex);
        B.PreviousAnimations.Add(Previous.VATAnimationIndex); B.Times.Add(Time);
        B.PreviousTimes.Add(FMassVisualPlayback::SampleTime(Entry.Playback.PreviousTime, Previous.Duration, Previous.bLoop));
        B.Blends.Add(Clip.BlendSeconds > 0 ? FMath::Clamp(Entry.Playback.BlendElapsed / Clip.BlendSeconds, 0.f, 1.f) : 1.f);
    }
}
void UMassHybridPresentationSubsystem::EndFrame()
{
    for (auto It = Entries.CreateIterator(); It; ++It)
        if (!It.Value().bSeen) { Release(It.Value()); It.RemoveCurrent(); }
    while (Pool.Num() > FMath::Max(0, SkeletalBudget - SkeletalCount))
    { if (auto* C = Pool.Pop().Get()) C->DestroyComponent(); }
    using Arrays = UNiagaraDataInterfaceArrayFunctionLibrary;
    for (auto It = Batches.CreateIterator(); It; ++It)
    {
        auto& B = It.Value(); auto* C = B.Component.Get();
        if (B.Positions.IsEmpty()) { if (IsValid(C)) C->DestroyComponent(); It.RemoveCurrent(); continue; }
        Arrays::SetNiagaraArrayPosition(C, TEXT("User.Positions"), B.Positions);
        Arrays::SetNiagaraArrayVector(C, TEXT("User.Scales"), B.Scales);
        Arrays::SetNiagaraArrayQuat(C, TEXT("User.Rotations"), B.Rotations);
        Arrays::SetNiagaraArrayInt32(C, TEXT("User.AnimationIndices"), B.Animations);
        Arrays::SetNiagaraArrayInt32(C, TEXT("User.PreviousAnimationIndices"), B.PreviousAnimations);
        Arrays::SetNiagaraArrayFloat(C, TEXT("User.AnimationTimes"), B.Times);
        Arrays::SetNiagaraArrayFloat(C, TEXT("User.PreviousAnimationTimes"), B.PreviousTimes);
        Arrays::SetNiagaraArrayFloat(C, TEXT("User.BlendWeights"), B.Blends);
        C->SetVariableInt(TEXT("User.Count"), B.Positions.Num());
        if (!C->IsActive()) C->Activate(true);
    }
    for (auto It = BurstBatches.CreateIterator(); It; ++It)
    {
        auto& B = It.Value(); auto* C = B.Component.Get();
        if (!IsValid(C)) { It.RemoveCurrent(); continue; }
        Arrays::SetNiagaraArrayPosition(C, TEXT("User.Positions"), B.Positions);
        C->SetVariableInt(TEXT("User.Count"), B.Positions.Num());
        if (!B.Positions.IsEmpty() && !C->IsActive()) C->Activate(true);
        B.Positions.Reset();
        if (C->IsComplete()) { C->DestroyComponent(); It.RemoveCurrent(); }
    }
}
void UMassHybridPresentationSubsystem::QueueBurst(UNiagaraSystem* System, FVector Position)
{
    check(IsInGameThread());
    if (!System || Position.ContainsNaN()) return;
    auto& B = BurstBatches.FindOrAdd(System);
    if (!IsValid(B.Component))
    {
        AActor* VisualOwner = GetVisualOwner(); if (!VisualOwner) return;
        B.Component = NewObject<UNiagaraComponent>(VisualOwner);
        VisualOwner->AddInstanceComponent(B.Component);
        B.Component->SetAutoActivate(false); B.Component->SetAsset(System); B.Component->RegisterComponent();
        B.Component->SetTickGroup(TG_PostPhysics);
    }
    B.Positions.Add(Position);
}
bool UMassHybridPresentationSubsystem::GetSocketWorldTransform(FMassEntityHandle Entity, FName Socket, FTransform& OutTransform) const
{
    const auto* Entry = Entries.Find(Entity);
    if (!Entry || !IsValid(Entry->Skeletal) || !Entry->Skeletal->DoesSocketExist(Socket)) return false;
    OutTransform = Entry->Skeletal->GetSocketTransform(Socket, RTS_World);
    return true;
}
void UMassHybridPresentationSubsystem::Deinitialize()
{
    for (auto& Pair : Entries) if (IsValid(Pair.Value.Skeletal)) Pair.Value.Skeletal->DestroyComponent();
    for (auto& C : Pool) if (IsValid(C)) C->DestroyComponent();
    for (auto& Pair : Batches) if (IsValid(Pair.Value.Component)) Pair.Value.Component->DestroyComponent();
    for (auto& Pair : BurstBatches) if (IsValid(Pair.Value.Component)) Pair.Value.Component->DestroyComponent();
    BurstBatches.Reset();
    Entries.Reset(); Pool.Reset(); Batches.Reset(); Compiled.Reset(); InvalidTraits.Reset(); ValidTraits.Reset();
    if (IsValid(Owner)) Owner->Destroy(); Owner = nullptr;
    Super::Deinitialize();
}
