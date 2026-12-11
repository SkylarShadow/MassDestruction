#pragma once

#include "Visual/MassUnitVisualTrait.h"
#include "NativeGameplayTags.h"
#include "MassHybridVisualTrait.generated.h"

class USkeletalMesh;
class UAnimSequence;
class UNiagaraSystem;

namespace MassVisualTags
{
    MASSBILITYPRESENTATION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Idle);
    MASSBILITYPRESENTATION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Move);
    MASSBILITYPRESENTATION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Attack);
    MASSBILITYPRESENTATION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Hit);
    MASSBILITYPRESENTATION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Death);
}

UENUM(BlueprintType)
enum class EMassVisualMode : uint8 { NiagaraVAT, Skeletal, Hidden };

UENUM(BlueprintType)
enum class EMassVisualAnimation : uint8 { Idle, Move, Attack, Hit, Death };

/** One semantic clip maps to the same authored animation in both backends. */
USTRUCT(BlueprintType)
struct MASSBILITYPRESENTATION_API FMassVisualClip
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation")
    TObjectPtr<UAnimSequence> Sequence;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="0"))
    int32 VATAnimationIndex = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="0.001"))
    float Duration = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="0.001"))
    float PlayRate = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation")
    bool bLoop = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation")
    int32 Priority = 10;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="0"))
    float BlendSeconds = .15f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation")
    bool bRestartOnRepeat = true;
};

UCLASS(DisplayName="Hybrid Skeletal / Niagara VAT")
class MASSBILITYPRESENTATION_API UMassHybridVisualTrait : public UMassUnitVisualTrait
{
    GENERATED_BODY()
public:
    virtual void PostLoad() override;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual")
    EMassVisualMode DefaultMode = EMassVisualMode::NiagaraVAT;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual")
    FTransform LocalOffset = FTransform::Identity;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Skeletal")
    TObjectPtr<USkeletalMesh> SkeletalMesh;
    /** Must implement the array contract documented in MassHybridPresentation.md. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VAT")
    TObjectPtr<UNiagaraSystem> VATSystem;
    /** Batched event systems consume User.Positions / User.Count each frame. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FX")
    TObjectPtr<UNiagaraSystem> HitFX;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FX")
    TObjectPtr<UNiagaraSystem> DeathFX;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation")
    TMap<FGameplayTag, FMassVisualClip> Animations;
    /** Serialized only to migrate existing enum-based assets. */
    UPROPERTY()
    TMap<EMassVisualAnimation, FMassVisualClip> Clips;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="1"))
    float ReferenceMoveSpeed = 300.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="0"))
    float MoveThreshold = 3.f;
    UPROPERTY()
    float BlendSeconds = .15f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Skeletal")
    bool bCastShadow = true;
    bool Validate(FString& Error) const;
};
