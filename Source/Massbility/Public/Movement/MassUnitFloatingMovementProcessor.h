#pragma once
#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "MassUnitFloatingMovementProcessor.generated.h"

UCLASS()
class MASSBILITY_API UMassUnitFloatingMovementProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UMassUnitFloatingMovementProcessor();
protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;
private:
	FMassEntityQuery EntityQuery;
	uint32 LastProcessedTick = MAX_uint32;
};
