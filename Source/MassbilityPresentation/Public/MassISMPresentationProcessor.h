#pragma once

#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "MassISMPresentationProcessor.generated.h"

UCLASS()
class MASSBILITYPRESENTATION_API UMassISMPresentationProcessor : public UMassProcessor
{
    GENERATED_BODY()

public:
    UMassISMPresentationProcessor();
    virtual bool ShouldAllowQueryBasedPruning(bool bRuntimeMode = true) const override;

protected:
    virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
    virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;

private:
    FMassEntityQuery VisualQuery;
};
