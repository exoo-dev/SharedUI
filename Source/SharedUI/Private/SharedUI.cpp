// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedUI.h"

#include "SharedUILog.h"

DEFINE_LOG_CATEGORY(LogSharedUI);

#define LOCTEXT_NAMESPACE "FSharedUIModule"

void FSharedUIModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uplugin file per-module
}

void FSharedUIModule::ShutdownModule()
{
	// This function may be called during shutdown to clean up your module.  For modules that support dynamic reloading,
	// we call this function before unloading the module.
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FSharedUIModule, SharedUI)