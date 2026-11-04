// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS

#include "CQTest.h"
#include "LightCamsLog.h"
#include "Modules/ModuleManager.h"

TEST_CLASS_WITH_FLAGS(FModuleSmokeSpec, "LightCams.Module",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(Smoke)
	{
		ASSERT_THAT(IsTrue(FModuleManager::Get().IsModuleLoaded("LightCams"), TEXT("the LightCams runtime module is not loaded")));
		// Compiles and links only if the category is exported; the line is a no-op below Verbose.
		UE_LOG(LogLightCams, Verbose, TEXT("LightCams.Module.Smoke"));
		ASSERT_THAT(IsTrue(LogLightCams.GetCategoryName() == FName(TEXT("LogLightCams")), TEXT("the log category is not usable")));
	}
};

#endif
