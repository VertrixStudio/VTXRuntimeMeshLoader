// Copyright Vertrix Studio 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "VTXRuntimeMeshLoaderTypes.h"

class FVTXRuntimeMeshImporter
{
public:
	static FVTXRuntimeMeshLoadResult LoadMesh(
		const FString& FilePath,
		EVTXRuntimeMeshPathType PathType);

	static bool GetSupportedFileExtensions(
		TArray<FString>& Extensions,
		EVTXRuntimeMeshLoadError& ErrorCode,
		FString& ErrorMessage);
	static bool GetAssimpVersion(
		FString& Version,
		EVTXRuntimeMeshLoadError& ErrorCode,
		FString& ErrorMessage);
};
