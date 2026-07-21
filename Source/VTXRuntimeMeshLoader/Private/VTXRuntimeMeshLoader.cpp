// Copyright Vertrix Studio 2026. All Rights Reserved.

#include "VTXRuntimeMeshLoader.h"

#include "VTXAssimpApi.h"
#include "VTXRuntimeMeshLoaderLog.h"

#define LOCTEXT_NAMESPACE "FVTXRuntimeMeshLoaderModule"

void FVTXRuntimeMeshLoaderModule::StartupModule()
{
	EVTXRuntimeMeshLoadError ErrorCode = EVTXRuntimeMeshLoadError::None;
	FString ErrorMessage;
	if (!FVTXAssimpApi::Get().EnsureLoaded(ErrorCode, ErrorMessage))
	{
		UE_LOG(LogVTXRuntimeMeshLoader, Warning, TEXT("Assimp is not available during module startup: %s"), *ErrorMessage);
	}
}

void FVTXRuntimeMeshLoaderModule::ShutdownModule()
{
	FVTXAssimpApi::Get().Shutdown();
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FVTXRuntimeMeshLoaderModule, VTXRuntimeMeshLoader)
