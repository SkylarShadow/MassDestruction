#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Core/MassRuntimeSettings.h"
#include "Entity/MassUnitDefinition.h"
#include "UObject/CoreRedirects.h"
#include "MassRuntimeTagCatalogGenerator.h"
#include "Tags/MassRuntimeTagCatalog.h"

#define TAG_CatalogTestParent FGameplayTag::RequestGameplayTag(TEXT("Massbility.Tests.Catalog.State"))
#define TAG_CatalogTestChild FGameplayTag::RequestGameplayTag(TEXT("Massbility.Tests.Catalog.State.Burning"))
#define TAG_CatalogTestSibling FGameplayTag::RequestGameplayTag(TEXT("Massbility.Tests.Catalog.State.Frozen"))

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassRuntimeCatalogTest, "Massbility.RuntimeTags.StrictMapping",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMassRuntimeCatalogTest::RunTest(const FString&)
{
    const FGameplayTag Parent = TAG_CatalogTestParent;
    const FGameplayTag Child = TAG_CatalogTestChild;
    const FGameplayTag Sibling = TAG_CatalogTestSibling;
    FMassCompiledRuntimeTagCatalog Catalog;
    FString Error;
    FMassTagMask Mask;
    TestTrue(TEXT("Compile parent"), Catalog.Compile({Parent}, Error));
    TestFalse(TEXT("Parent alone cannot silently stand in for child"), Catalog.BuildMask(TArray<FGameplayTag>{Child}, Mask, Error));
    TMap<FGameplayTag, FGameplayTag> Overrides;
    Overrides.Add(Child, Parent);
    TestTrue(TEXT("Explicit child -> parent accepted"), Catalog.Compile({Parent}, Error, Overrides));
    TestTrue(TEXT("Explicit child builds"), Catalog.BuildMask(TArray<FGameplayTag>{Child}, Mask, Error));
    FMassTagMask ParentMask;
    TestTrue(TEXT("Parent builds"), Catalog.BuildMask(TArray<FGameplayTag>{Parent}, ParentMask, Error));
    TestTrue(TEXT("Override yields same bits"), Mask.ContainsAll(ParentMask) && ParentMask.ContainsAll(Mask));
    TestFalse(TEXT("Override does not allow sibling"), Catalog.BuildMask(TArray<FGameplayTag>{Sibling}, Mask, Error));
    TestFalse(TEXT("Present child conflicts with override"), Catalog.Compile({Parent, Child}, Error, Overrides));
    TestFalse(TEXT("Failed compilation is unusable"), Catalog.IsCompiled());
    TestFalse(TEXT("Duplicates rejected"), Catalog.Compile({Parent, Parent}, Error));
    TestFalse(TEXT("Invalid tag rejected"), Catalog.Compile({FGameplayTag()}, Error));
    TestTrue(TEXT("Compile both children"), Catalog.Compile({Sibling, Child}, Error));
    const TArray<FGameplayTag> FirstOrder = Catalog.GetTagsByIndex();
    TestTrue(TEXT("Recompile reverse order"), Catalog.Compile({Child, Sibling}, Error));
    TestTrue(TEXT("Input order does not affect bits"), FirstOrder == Catalog.GetTagsByIndex());
    TestFalse(TEXT("Unused parents are not allocated"), Catalog.GetTagsByIndex().Contains(Parent));
    TestEqual(TEXT("Only supplied tags consume bits"), Catalog.GetTagsByIndex().Num(), 2);
    TestTrue(TEXT("Compile parent and child when both are explicitly used"), Catalog.Compile({Parent, Child}, Error));
    TestTrue(TEXT("Child builds with explicitly used parent"), Catalog.BuildMask(TArray<FGameplayTag>{Child}, Mask, Error));
    TestTrue(TEXT("Explicit parent condition builds"), Catalog.BuildMask(TArray<FGameplayTag>{Parent}, ParentMask, Error));
    TestTrue(TEXT("Child still satisfies an explicitly used parent condition"), Mask.ContainsAll(ParentMask));
    TestFalse(TEXT("Parent does not satisfy child condition"), ParentMask.ContainsAll(Mask));
    FGameplayTagContainer ExternalTags;
    ExternalTags.AddTag(Child);
    FMassTagMask FilteredMask;
    Catalog.BuildMaskFiltered(ExternalTags, FilteredMask);
    TestTrue(TEXT("GAS projection preserves the same explicit parent bits"), FilteredMask.ContainsAll(Mask) && Mask.ContainsAll(FilteredMask));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassRuntimeGeneratorTest, "Massbility.RuntimeTags.GenerateAndValidate",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMassRuntimeGeneratorTest::RunTest(const FString&)
{
    UMassRuntimeSettings* Settings = NewObject<UMassRuntimeSettings>();
    Settings->RuntimeTags.Reset();
    Settings->RuntimeTagParentOverrides.Reset();
    FMassRuntimeTagScan Scan;
    Scan.AssetCount = 1;
    Scan.Usages.Add({TAG_CatalogTestChild, TEXT("/Game/Test.InitialRuntimeTags")});
    FString Report;
    TArray<FGameplayTag> Proposal;
    TestFalse(TEXT("Missing settings tag fails validation"), FMassRuntimeTagCatalogGenerator::Validate(*Settings, Scan, Report));
    TestTrue(TEXT("Report names source field"), Report.Contains(TEXT("/Game/Test.InitialRuntimeTags")));
    TestTrue(TEXT("Generate succeeds"), FMassRuntimeTagCatalogGenerator::Generate(*Settings, Scan, Proposal, Report));
    TestEqual(TEXT("Child-only asset generates one bit"), Proposal.Num(), 1);
    TestTrue(TEXT("Generated tag is the exact asset tag"), Proposal.Contains(TAG_CatalogTestChild));
    TestFalse(TEXT("Generate does not introduce unused parent"), Proposal.Contains(TAG_CatalogTestParent));
    TestTrue(TEXT("Preview does not modify settings"), Settings->RuntimeTags.IsEmpty());
    Settings->RuntimeTags = Proposal;
    TestTrue(TEXT("Accepted proposal validates"), FMassRuntimeTagCatalogGenerator::Validate(*Settings, Scan, Report));
    Scan.Usages.Add({TAG_CatalogTestParent, TEXT("/Game/Other.RequiredTargetTags")});
    TestTrue(TEXT("Explicit parent usage is collected"), FMassRuntimeTagCatalogGenerator::Generate(*Settings, Scan, Proposal, Report));
    TestEqual(TEXT("Two actual usages produce two bits"), Proposal.Num(), 2);
    TestTrue(TEXT("Used parent is retained"), Proposal.Contains(TAG_CatalogTestParent));
    Scan.Usages.Pop();
    Settings->RuntimeTagParentOverrides.Add(TAG_CatalogTestChild, TAG_CatalogTestParent);
    TestTrue(TEXT("Generate respects explicit override"), FMassRuntimeTagCatalogGenerator::Generate(*Settings, Scan, Proposal, Report));
    TestFalse(TEXT("Overridden child does not consume bit"), Proposal.Contains(TAG_CatalogTestChild));
    Settings->RuntimeTags = Proposal;
    TestTrue(TEXT("Override proposal validates"), FMassRuntimeTagCatalogGenerator::Validate(*Settings, Scan, Report));
    Scan.Errors.Add(TEXT("/Game/Broken: could not load asset"));
    TestFalse(TEXT("Scan error blocks generation"), FMassRuntimeTagCatalogGenerator::Generate(*Settings, Scan, Proposal, Report));
    TestFalse(TEXT("Scan error blocks validation"), FMassRuntimeTagCatalogGenerator::Validate(*Settings, Scan, Report));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassRuntimeProjectScanTest, "Massbility.RuntimeTags.ProjectScan",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMassRuntimeProjectScanTest::RunTest(const FString&)
{
    const FMassRuntimeTagScan Scan = FMassRuntimeTagCatalogGenerator::Scan();
    UMassRuntimeSettings* Preview = NewObject<UMassRuntimeSettings>();
    FString Report;
    TArray<FGameplayTag> Proposal;
    const bool bGenerated = FMassRuntimeTagCatalogGenerator::Generate(*Preview, Scan, Proposal, Report);
    AddInfo(Report);
    TestTrue(TEXT("All project assets produce a valid proposal"), bGenerated);
    if (bGenerated)
    {
        Preview->RuntimeTags = Proposal;
        TestTrue(TEXT("Proposal covers every scanned usage"), FMassRuntimeTagCatalogGenerator::Validate(*Preview, Scan, Report));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassRuntimeClassDiscoveryTest, "Massbility.RuntimeTags.ClassRedirectDiscovery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMassRuntimeClassDiscoveryTest::RunTest(const FString&)
{
    const FTopLevelAssetPath CurrentClass = UMassUnitDefinition::StaticClass()->GetClassPathName();
    const TSet<FTopLevelAssetPath> Supported{CurrentClass};
    // Synthetic metadata/redirects, independent of any asset shipped by the host project.
    const FString TestPackage = TEXT("/Script/MassTagDiscovery_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FTopLevelAssetPath OldClass(FName(*TestPackage), TEXT("OldDefinition"));
    const FTopLevelAssetPath OlderClass(FName(*TestPackage), TEXT("OlderDefinition"));
    const FTopLevelAssetPath UnrelatedClass(FName(*TestPackage), TEXT("UnrelatedDefinition"));
    const FTopLevelAssetPath CycleA(FName(*TestPackage), TEXT("CycleA"));
    const FTopLevelAssetPath CycleB(FName(*TestPackage), TEXT("CycleB"));
    const FTopLevelAssetPath GrowingClass(FName(*TestPackage), TEXT("Growing"));
    const TArray<FCoreRedirect> Redirects{
        FCoreRedirect(ECoreRedirectFlags::Type_Class, OldClass.ToString(), CurrentClass.ToString()),
        FCoreRedirect(ECoreRedirectFlags::Type_Class, OlderClass.ToString(), OldClass.ToString()),
        FCoreRedirect(ECoreRedirectFlags::Type_Class, CycleA.ToString(), CycleB.ToString()),
        FCoreRedirect(ECoreRedirectFlags::Type_Class, CycleB.ToString(), CycleA.ToString()),
        FCoreRedirect(ECoreRedirectFlags::Type_Class | ECoreRedirectFlags::Option_MatchPrefix,
            GrowingClass.ToString(), GrowingClass.ToString() + TEXT("Again"))};
    FCoreRedirects::AddRedirectList(Redirects, TestPackage);
    TestTrue(TEXT("Current supported class is accepted"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(CurrentClass, Supported));
    TestTrue(TEXT("Renamed class is accepted without loading an asset"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(OldClass, Supported));
    TestTrue(TEXT("Chained class rename is accepted"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(OlderClass, Supported));
    TestFalse(TEXT("Unrelated class is rejected"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(UnrelatedClass, Supported));
    TestFalse(TEXT("Empty class is rejected"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(FTopLevelAssetPath(), Supported));
    TestFalse(TEXT("Empty supported set accepts nothing"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(OldClass, {}));
    TestFalse(TEXT("Cyclic renames terminate without matching"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(CycleA, Supported));
    TestFalse(TEXT("Growing wildcard redirect terminates without matching"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(GrowingClass, Supported));
    FCoreRedirects::RemoveRedirectList(Redirects, TestPackage);
    TestFalse(TEXT("Test redirects are removed"), FMassRuntimeTagCatalogGenerator::IsSupportedAssetClass(OldClass, Supported));
    return true;
}

#undef TAG_CatalogTestParent
#undef TAG_CatalogTestChild
#undef TAG_CatalogTestSibling
#endif
