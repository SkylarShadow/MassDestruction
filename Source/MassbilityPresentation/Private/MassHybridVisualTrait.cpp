#include "MassHybridVisualTrait.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"

namespace MassVisualTags
{
    UE_DEFINE_GAMEPLAY_TAG(Idle, "Animation.Idle");
    UE_DEFINE_GAMEPLAY_TAG(Move, "Animation.Move");
    UE_DEFINE_GAMEPLAY_TAG(Attack, "Animation.Attack");
    UE_DEFINE_GAMEPLAY_TAG(Hit, "Animation.Hit");
    UE_DEFINE_GAMEPLAY_TAG(Death, "Animation.Death");
}

void UMassHybridVisualTrait::PostLoad()
{
    Super::PostLoad();
    const FGameplayTag Tags[] = {MassVisualTags::Idle, MassVisualTags::Move, MassVisualTags::Attack,
        MassVisualTags::Hit, MassVisualTags::Death};
    for (const auto& Pair : Clips)
    {
        const int32 Index = static_cast<int32>(Pair.Key);
        if (Index < 0 || Index >= UE_ARRAY_COUNT(Tags) || Animations.Contains(Tags[Index])) continue;
        FMassVisualClip Clip = Pair.Value;
        Clip.BlendSeconds = BlendSeconds;
        Clip.Priority = Index == 3 ? 20 : (Index >= 2 ? 10 : 0);
        Animations.Add(Tags[Index], Clip);
    }
    Clips.Reset();
}

bool UMassHybridVisualTrait::Validate(FString& Error) const
{
    if (!SkeletalMesh && !VATSystem) { Error = TEXT("Configure a skeletal mesh or VAT Niagara system."); return false; }
    if (!FMath::IsFinite(ReferenceMoveSpeed) || ReferenceMoveSpeed <= 0 ||
        !FMath::IsFinite(MoveThreshold) || MoveThreshold < 0)
    { Error = TEXT("Invalid animation speed settings."); return false; }
    for (FGameplayTag Tag : {FGameplayTag(MassVisualTags::Idle), FGameplayTag(MassVisualTags::Move), FGameplayTag(MassVisualTags::Death)})
        if (!Animations.Contains(Tag)) { Error = FString::Printf(TEXT("Required animation missing: %s"), *Tag.ToString()); return false; }
    for (const auto& Pair : Animations)
    {
        const auto& Clip = Pair.Value;
        if (!Pair.Key.IsValid() || !FMath::IsFinite(Clip.Duration) || Clip.Duration <= 0 ||
            !FMath::IsFinite(Clip.PlayRate) || Clip.PlayRate <= 0 || Clip.VATAnimationIndex < 0 ||
            !FMath::IsFinite(Clip.BlendSeconds) || Clip.BlendSeconds < 0)
        { Error = FString::Printf(TEXT("Invalid animation configuration: %s"), *Pair.Key.ToString()); return false; }
        if (SkeletalMesh && (!Clip.Sequence || Clip.Sequence->GetSkeleton() != SkeletalMesh->GetSkeleton()))
        { Error = TEXT("Every skeletal clip must use the configured mesh skeleton."); return false; }
        if (Pair.Key == MassVisualTags::Death && Clip.bLoop)
        { Error = TEXT("Death must not loop."); return false; }
    }
    return true;
}
