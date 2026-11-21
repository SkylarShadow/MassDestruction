#pragma once
#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "MassUnitGroundMovementProcessor.generated.h"

UCLASS()
class MASSBILITY_API UMassUnitGroundMovementProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UMassUnitGroundMovementProcessor();
protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;
private:
	FMassEntityQuery EntityQuery;
	uint32 LastProcessedTick = MAX_uint32;
};
