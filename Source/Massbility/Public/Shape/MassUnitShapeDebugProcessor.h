#pragma once

#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "MassUnitShapeDebugProcessor.generated.h"

/** Draws compiled movement and hit shapes after the simulation updates their transforms. */
UCLASS()
class MASSBILITY_API UMassUnitShapeDebugProcessor : public UMassProcessor
{
	GENERATED_BODY()

public:
	UMassUnitShapeDebugProcessor();
	virtual bool ShouldAllowQueryBasedPruning(bool bRuntimeMode = true) const override;

protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;

private:
	FMassEntityQuery EntityQuery;
	uint32 LastDrawTick = MAX_uint32;
};
