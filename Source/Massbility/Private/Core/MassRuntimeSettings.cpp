// Copyright MassDestruction. All Rights Reserved.

#include "Core/MassRuntimeSettings.h"

#if WITH_EDITOR
bool UMassRuntimeSettings::bEditorRuntimeTagValidationFailed = false;
#endif

FName UMassRuntimeSettings::GetCategoryName() const
{
	return TEXT("Plugins");
}
