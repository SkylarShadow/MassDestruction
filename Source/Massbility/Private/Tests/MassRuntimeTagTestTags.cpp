#if WITH_DEV_AUTOMATION_TESTS
#include "NativeGameplayTags.h"

// Native tags must be registered by a Runtime module, including tags used by editor tests.
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CatalogTestParent, "Massbility.Tests.Catalog.State");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CatalogTestChild, "Massbility.Tests.Catalog.State.Burning");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CatalogTestSibling, "Massbility.Tests.Catalog.State.Frozen");
#endif
