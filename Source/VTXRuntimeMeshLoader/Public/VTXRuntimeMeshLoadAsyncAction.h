// Copyright Vertrix Studio 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "VTXRuntimeMeshLoaderTypes.h"
#include "VTXRuntimeMeshLoadAsyncAction.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FVTXRuntimeMeshFileLoadEvent,
	FVTXRuntimeMeshLoadResult,
	Result);

UCLASS(BlueprintType, meta = (ExposedAsyncProxy = "Runtime Mesh Load Action"))
class VTXRUNTIMEMESHLOADER_API UVTXRuntimeMeshLoadAsyncAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Vertrix|Runtime Mesh Loader")
	FVTXRuntimeMeshFileLoadEvent OnFileLoaded;

	UPROPERTY(BlueprintAssignable, Category = "Vertrix|Runtime Mesh Loader")
	FVTXRuntimeMeshFileLoadEvent OnFileFailed;

	UFUNCTION(
		BlueprintCallable,
		Category = "Vertrix|Runtime Mesh Loader",
		meta = (
			BlueprintInternalUseOnly = "true",
			WorldContext = "WorldContextObject",
			DisplayName = "Load Runtime Mesh Async"))
	static UVTXRuntimeMeshLoadAsyncAction* LoadMeshAsync(
		UObject* WorldContextObject,
		const FString& FilePath,
		EVTXRuntimeMeshPathType PathType = EVTXRuntimeMeshPathType::Absolute);

	virtual void Activate() override;

private:
	void Complete(FVTXRuntimeMeshLoadResult&& Result);

	FString RequestedFilePath;
	EVTXRuntimeMeshPathType RequestedPathType = EVTXRuntimeMeshPathType::Absolute;
	bool bManuallyRooted = false;
};
