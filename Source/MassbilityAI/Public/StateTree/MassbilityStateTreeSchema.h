#pragma once
#include "MassStateTreeSchema.h"
#include "MassbilityStateTreeSchema.generated.h"

/** Restricts tasks to the Massbility adapter, so arbitrary engine tasks cannot assume missing navigation fragments. */
UCLASS(BlueprintType, EditInlineNew, meta = (DisplayName = "Massbility Behavior", CommonSchema))
class MASSBILITYAI_API UMassbilityStateTreeSchema : public UMassStateTreeSchema
{
	GENERATED_BODY()
protected:
	virtual bool IsStructAllowed(const UScriptStruct* Struct) const override;
	virtual bool IsExternalItemAllowed(const UStruct& Struct) const override;
};
