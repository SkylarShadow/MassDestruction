#pragma once

#include "Visual/MassUnitVisualTrait.h"
#include "MassHybridVisualTrait.generated.h"

class USkeletalMesh;
class UAnimSequence;
class UNiagaraSystem;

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
};

UCLASS(DisplayName="Hybrid Skeletal / Niagara VAT")
class MASSBILITYPRESENTATION_API UMassHybridVisualTrait : public UMassUnitVisualTrait
{
    GENERATED_BODY()
public:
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
    TMap<EMassVisualAnimation, FMassVisualClip> Clips;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="1"))
    float ReferenceMoveSpeed = 300.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="0"))
    float MoveThreshold = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation", meta=(ClampMin="0"))
    float BlendSeconds = .15f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Skeletal")
    bool bCastShadow = true;
    bool Validate(FString& Error) const;
};
