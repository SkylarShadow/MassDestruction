#pragma once
#include "Subsystems/WorldSubsystem.h"
#include "Mass/EntityHandle.h"
#include "MassHybridVisualTrait.h"
#include "MassHybridPresentationSubsystem.generated.h"

class USkeletalMeshComponent;
class UNiagaraComponent;

USTRUCT(BlueprintType)
struct MASSBILITYPRESENTATION_API FMassAnimationRequestHandle
{
    GENERATED_BODY()
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Animation")
    int64 Value = 0;
    bool IsValid() const { return Value != 0; }
};

/** A single override; displaced requests are discarded, never stacked. */
struct MASSBILITYPRESENTATION_API FMassAnimationOverride
{
    int32 AnimationId = INDEX_NONE;
    FMassAnimationRequestHandle Handle;
    double StartedAt = 0;
    bool Request(int32 Id, const FMassVisualClip& Clip, const FMassVisualClip* ActiveClip,
        FMassAnimationRequestHandle NewHandle, double Now);
    bool Cancel(FMassAnimationRequestHandle RequestHandle);
    void Expire(const FMassVisualClip* Clip, double Now);
};

USTRUCT()
struct FMassCompiledVisualAnimations
{
    GENERATED_BODY()
    UPROPERTY(Transient) TObjectPtr<UMassHybridVisualTrait> Trait;
    UPROPERTY(Transient) TArray<FMassVisualClip> Clips;
    TMap<FGameplayTag, int32> Ids;
    int32 Find(FGameplayTag Tag) const { const int32* Id = Ids.Find(Tag); return Id ? *Id : INDEX_NONE; }
};

/** Pure presentation time. Modes never reset it or drive gameplay events. */
// 动画时间、过渡进度
struct MASSBILITYPRESENTATION_API FMassVisualPlayback
{
    int32 State = INDEX_NONE;
    int32 PreviousState = INDEX_NONE;
    float Time = 0, PreviousTime = 0, BlendElapsed = 0;
    bool bInitialized = false;
    void Advance(int32 Desired, float Delta, float Rate, bool bRestart);
    static float SampleTime(float Time, float Duration, bool bLoop);
};

//实体的播放记录、骨骼组件、上一帧血量与ability inst、表现模式
USTRUCT()
struct FMassHybridVisualEntry
{
    GENERATED_BODY()
    UPROPERTY(Transient) TObjectPtr<UMassHybridVisualTrait> Trait;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Skeletal;
    FMassVisualPlayback Playback;
    FMassAnimationOverride Override;
    FMassAnimationRequestHandle AutomaticAbility;
    int64 PlayedRequest = 0;
    bool bTerminal = false;
    uint32 AbilityInstance = 0, DamageTick = 0;
    float LastHealth = 0;
    bool bSeen = false;
    bool bModeOverride = false;
    EMassVisualMode Mode = EMassVisualMode::NiagaraVAT;
};

//Niagara 批次需要的信息
USTRUCT()
struct FMassVATBatch
{
    GENERATED_BODY()
    UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Component;
    TArray<FVector> Positions, Scales;
    TArray<FQuat> Rotations;
    TArray<int32> Animations, PreviousAnimations;
    TArray<float> Times, PreviousTimes, Blends;
};

UCLASS()
class MASSBILITYPRESENTATION_API UMassHybridPresentationSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
    virtual void Deinitialize() override;
    /** Manual global override; no camera/distance LOD is applied. */
    UFUNCTION(BlueprintCallable, Category="Mass|Presentation")
    void SetModeOverride(bool bEnabled, EMassVisualMode Mode);
    UFUNCTION(BlueprintCallable, Category="Mass|Presentation")
    void SetSkeletalBudget(int32 MaxComponents);
    /** Unknown tag, lower priority, forbidden repeat or dead/invalid entity returns an invalid handle. Game thread only. */
    UFUNCTION(BlueprintCallable, Category="Mass|Animation")
    FMassAnimationRequestHandle RequestAnimation(FMassEntityHandle Entity, FGameplayTag AnimationTag);
    UFUNCTION(BlueprintCallable, Category="Mass|Animation")
    bool CancelAnimation(FMassEntityHandle Entity, FMassAnimationRequestHandle Handle);
    /** Returns false until the unit has been submitted by the presentation processor. */
    UFUNCTION(BlueprintCallable, Category="Mass|Presentation")
    bool SetUnitMode(FMassEntityHandle Entity, bool bEnabled, EMassVisualMode Mode);
    /** One event per position, not one component per event. Called on the game thread. */
    UFUNCTION(BlueprintCallable, Category="Mass|Presentation")
    void QueueBurst(UNiagaraSystem* System, FVector Position);
    /** False for VAT/hidden units or missing sockets; never invents a CPU bone pose. */
    UFUNCTION(BlueprintCallable, Category="Mass|Presentation")
    bool GetSocketWorldTransform(FMassEntityHandle Entity, FName Socket, FTransform& OutTransform) const;
    void BeginFrame();
    void Submit(FMassEntityHandle Entity, const UMassHybridVisualTrait& Trait, const FTransform& Transform,
        float Speed, float Health, bool bDead, uint32 AbilityInstance, uint32 DamageTick, float Delta,
        float AbilityAge = 0, float DeathAge = 0);
    void EndFrame();
private:
    friend class FMassHybridLifecycleTest;
    friend class FMassHybridRequestsTest;
    FMassCompiledVisualAnimations* Compile(const UMassHybridVisualTrait& Trait);
    FMassHybridVisualEntry* ResolveEntry(FMassEntityHandle Entity);
    FMassAnimationRequestHandle RequestInternal(FMassHybridVisualEntry& Entry, const FMassCompiledVisualAnimations& Config,
        int32 AnimationId, double Now);
    void Release(FMassHybridVisualEntry& Entry);
    AActor* GetVisualOwner();
    UPROPERTY(Transient) TObjectPtr<AActor> Owner;
    UPROPERTY(Transient) TMap<FMassEntityHandle, FMassHybridVisualEntry> Entries;
    UPROPERTY(Transient) TArray<TObjectPtr<USkeletalMeshComponent>> Pool;
    UPROPERTY(Transient) TMap<TObjectPtr<UMassHybridVisualTrait>, FMassVATBatch> Batches;
    UPROPERTY(Transient) TMap<TObjectPtr<UNiagaraSystem>, FMassVATBatch> BurstBatches;
    UPROPERTY(Transient) TMap<TObjectPtr<UMassHybridVisualTrait>, FMassCompiledVisualAnimations> Compiled;
    TSet<const UMassHybridVisualTrait*> InvalidTraits;
    TSet<const UMassHybridVisualTrait*> ValidTraits;
    bool bOverride = false;
    EMassVisualMode OverrideMode = EMassVisualMode::NiagaraVAT;
    int32 SkeletalBudget = 100;
    int32 SkeletalCount = 0;
    int64 NextRequest = 0;
};
