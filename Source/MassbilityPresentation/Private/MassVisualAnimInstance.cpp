#include "MassVisualAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "AnimNodes/AnimNode_SequenceEvaluator.h"
#include "AnimNodes/AnimNode_TwoWayBlend.h"

// Common playback already wraps locomotion and clamps one-shot clips.
struct FMassVisualSequenceEvaluator : FAnimNode_SequenceEvaluator_Standalone
{
    virtual bool IsLooping() const override { return false; }
};

struct FMassVisualAnimProxy : FAnimInstanceProxy
{
    FMassVisualSequenceEvaluator Current, Previous;
    FAnimNode_TwoWayBlend Blend;
    explicit FMassVisualAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
    virtual void Initialize(UAnimInstance* Instance) override
    {
        FAnimInstanceProxy::Initialize(Instance);
        Blend.A.SetLinkNode(&Previous); Blend.B.SetLinkNode(&Current);
        Blend.Initialize_AnyThread(FAnimationInitializeContext(this));
    }
    virtual void PreUpdate(UAnimInstance* Instance, float Delta) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, Delta);
        const auto* Visual = CastChecked<UMassVisualAnimInstance>(Instance);
        Current.SetSequence(Visual->Current); Current.SetExplicitTime(Visual->CurrentTime);
        Previous.SetSequence(Visual->Previous); Previous.SetExplicitTime(Visual->PreviousTime);
        Blend.Alpha = Visual->Weight;
    }
    virtual void CacheBones() override { Blend.CacheBones_AnyThread(FAnimationCacheBonesContext(this)); }
    virtual void UpdateAnimationNode(const FAnimationUpdateContext& Context) override { Blend.Update_AnyThread(Context); }
    virtual bool Evaluate(FPoseContext& Output) override { Blend.Evaluate_AnyThread(Output); return true; }
};
FAnimInstanceProxy* UMassVisualAnimInstance::CreateAnimInstanceProxy() { return new FMassVisualAnimProxy(this); }
void UMassVisualAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete Proxy; }
