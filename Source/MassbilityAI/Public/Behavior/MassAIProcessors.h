#pragma once
#include "MassProcessor.h"
#include "MassObserverProcessor.h"
#include "MassEntityQuery.h"
#include "MassAIProcessors.generated.h"

UCLASS()
class MASSBILITYAI_API UMassAIBehaviorProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UMassAIBehaviorProcessor();
protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>&) override;
	virtual void Execute(FMassEntityManager&, FMassExecutionContext&) override;
	FMassEntityQuery Query;
	uint32 LastTick = MAX_uint32;
};

UCLASS()
class MASSBILITYAI_API UMassAIMoveIntentProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UMassAIMoveIntentProcessor();
protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>&) override;
	virtual void Execute(FMassEntityManager&, FMassExecutionContext&) override;
	FMassEntityQuery Query;
	uint32 LastTick = MAX_uint32;
};

UCLASS()
class MASSBILITYAI_API UMassAIBehaviorDestructor : public UMassObserverProcessor
{
	GENERATED_BODY()
public:
	UMassAIBehaviorDestructor();
protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>&) override;
	virtual void Execute(FMassEntityManager&, FMassExecutionContext&) override;
	FMassEntityQuery Query;
};
