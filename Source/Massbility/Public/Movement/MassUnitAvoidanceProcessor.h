#pragma once
#include "MassProcessor.h"
#include "MassUnitAvoidanceProcessor.generated.h"

UCLASS()
class MASSBILITY_API UMassUnitAvoidanceProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UMassUnitAvoidanceProcessor();
protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>&) override;
	virtual void Execute(FMassEntityManager&, FMassExecutionContext&) override;
	FMassEntityQuery Query;
	uint32 LastTick = MAX_uint32;
};
