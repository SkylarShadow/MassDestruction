#pragma once
#include "Animation/AnimInstance.h"
#include "MassVisualAnimInstance.generated.h"
class UAnimSequence;

/** Explicit pose sampling: no root motion or animation-notify gameplay dependency. */
UCLASS(Transient)
class MASSBILITYPRESENTATION_API UMassVisualAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> Current;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> Previous;
    float CurrentTime = 0, PreviousTime = 0, Weight = 1;
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
