// Copyright Vertrix Studio 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VTXRuntimeMeshLoaderTypes.h"
#include "VTXRuntimeMeshLoaderLibrary.generated.h"

UCLASS()
class VTXRUNTIMEMESHLOADER_API UVTXRuntimeMeshLoaderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Vertrix|Runtime Mesh Loader", meta = (DisplayName = "Load Runtime Mesh Sync"))
	static FVTXRuntimeMeshLoadResult LoadMeshSync(
		const FString& FilePath,
		EVTXRuntimeMeshPathType PathType = EVTXRuntimeMeshPathType::Absolute);

	UFUNCTION(BlueprintCallable, Category = "Vertrix|Runtime Mesh Loader")
	static bool GetSupportedFileExtensions(
		TArray<FString>& Extensions,
		EVTXRuntimeMeshLoadError& ErrorCode,
		FString& ErrorMessage);

	UFUNCTION(BlueprintCallable, Category = "Vertrix|Runtime Mesh Loader")
	static bool GetAssimpVersion(
		FString& Version,
		EVTXRuntimeMeshLoadError& ErrorCode,
		FString& ErrorMessage);
};
