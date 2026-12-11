#include "MassHybridVisualTrait.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"

bool UMassHybridVisualTrait::Validate(FString& Error) const
{
    if (!SkeletalMesh && !VATSystem) { Error = TEXT("Configure a skeletal mesh or VAT Niagara system."); return false; }
    if (!FMath::IsFinite(ReferenceMoveSpeed) || ReferenceMoveSpeed <= 0 ||
        !FMath::IsFinite(BlendSeconds) || BlendSeconds < 0 || !FMath::IsFinite(MoveThreshold) || MoveThreshold < 0)
    { Error = TEXT("Invalid animation speed/blend settings."); return false; }
    for (EMassVisualAnimation State : {EMassVisualAnimation::Idle, EMassVisualAnimation::Move,
        EMassVisualAnimation::Attack, EMassVisualAnimation::Hit, EMassVisualAnimation::Death})
    {
        const FMassVisualClip* Clip = Clips.Find(State);
        if (!Clip || !FMath::IsFinite(Clip->Duration) || Clip->Duration <= 0 ||
            !FMath::IsFinite(Clip->PlayRate) || Clip->PlayRate <= 0 || Clip->VATAnimationIndex < 0)
        { Error = TEXT("All five states require valid clip duration, rate and VAT index."); return false; }
        if (SkeletalMesh && (!Clip->Sequence || Clip->Sequence->GetSkeleton() != SkeletalMesh->GetSkeleton()))
        { Error = TEXT("Every skeletal clip must use the configured mesh skeleton."); return false; }
        if ((State == EMassVisualAnimation::Death || State == EMassVisualAnimation::Hit) && Clip->bLoop)
        { Error = TEXT("Hit and death clips must not loop."); return false; }
    }
    return true;
}
