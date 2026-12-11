#pragma once

#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "MassHybridPresentationProcessor.generated.h"

UCLASS()
class MASSBILITYPRESENTATION_API UMassHybridPresentationProcessor : public UMassProcessor
{
    GENERATED_BODY()

public:
    UMassHybridPresentationProcessor();
    virtual bool ShouldAllowQueryBasedPruning(bool bRuntimeMode = true) const override;

protected:
    virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
    virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;

private:
    FMassEntityQuery VisualQuery;
};

