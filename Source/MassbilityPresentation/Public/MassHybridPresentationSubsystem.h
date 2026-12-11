#pragma once
#include "Subsystems/WorldSubsystem.h"
#include "Mass/EntityHandle.h"
#include "MassHybridVisualTrait.h"
#include "MassHybridPresentationSubsystem.generated.h"

class USkeletalMeshComponent;
class UNiagaraComponent;

/** Pure presentation time. Modes never reset it or drive gameplay events. */
// 动画时间、过渡进度
struct MASSBILITYPRESENTATION_API FMassVisualPlayback
{
    EMassVisualAnimation State = EMassVisualAnimation::Idle;
    EMassVisualAnimation PreviousState = EMassVisualAnimation::Idle;
    float Time = 0, PreviousTime = 0, BlendElapsed = 0;
    bool bInitialized = false;
    void Advance(EMassVisualAnimation Desired, float Delta, float Rate, bool bRestart);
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
    void Release(FMassHybridVisualEntry& Entry);
    AActor* GetVisualOwner();
    UPROPERTY(Transient) TObjectPtr<AActor> Owner;
    UPROPERTY(Transient) TMap<FMassEntityHandle, FMassHybridVisualEntry> Entries;
    UPROPERTY(Transient) TArray<TObjectPtr<USkeletalMeshComponent>> Pool;
    UPROPERTY(Transient) TMap<TObjectPtr<UMassHybridVisualTrait>, FMassVATBatch> Batches;
    UPROPERTY(Transient) TMap<TObjectPtr<UNiagaraSystem>, FMassVATBatch> BurstBatches;
    TSet<const UMassHybridVisualTrait*> InvalidTraits;
    TSet<const UMassHybridVisualTrait*> ValidTraits;
    bool bOverride = false;
    EMassVisualMode OverrideMode = EMassVisualMode::NiagaraVAT;
    int32 SkeletalBudget = 100;
    int32 SkeletalCount = 0;
};
