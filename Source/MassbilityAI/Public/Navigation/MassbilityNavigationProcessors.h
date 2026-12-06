#pragma once
#include "MassProcessor.h"
#include "MassbilityNavigationProcessors.generated.h"

UCLASS()
class MASSBILITYAI_API UMassbilityNavigationProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UMassbilityNavigationProcessor();
protected:
	virtual bool ShouldAllowQueryBasedPruning(const bool bRuntimeMode) const override { return false; }
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>&) override;
	virtual void Execute(FMassEntityManager&, FMassExecutionContext&) override;
	FMassEntityQuery Query;
	uint32 LastTick = MAX_uint32;
};

UCLASS()
class MASSBILITYAI_API UMassbilityNavigationBoundaryProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UMassbilityNavigationBoundaryProcessor();
protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>&) override;
	virtual void Execute(FMassEntityManager&, FMassExecutionContext&) override;
	FMassEntityQuery Query;
	uint32 LastTick = MAX_uint32;
};
