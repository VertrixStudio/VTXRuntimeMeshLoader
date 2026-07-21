// Copyright Vertrix Studio 2026. All Rights Reserved.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "VTXRuntimeMeshLoaderTypes.h"
#include "VTXRuntimeMeshLoadDirectoryAsyncAction.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FVTXRuntimeMeshDirectoryLoadEvent,
	const FVTXRuntimeMeshDirectoryFileResult&,
	FileResult,
	const FVTXRuntimeMeshDirectoryLoadResult&,
	DirectoryResult);

struct FVTXRuntimeMeshDirectorySharedState;

/**
 * Imports supported files on a worker thread and streams completed files to Blueprint over
 * multiple game frames. The node deliberately does not create actors or mesh components.
 */
UCLASS(BlueprintType, meta = (ExposedAsyncProxy = "Runtime Mesh Directory Load Action"))
class VTXRUNTIMEMESHLOADER_API UVTXRuntimeMeshLoadDirectoryAsyncAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Vertrix|Runtime Mesh Loader")
	FVTXRuntimeMeshDirectoryLoadEvent OnDirectoryFileLoaded;

	UPROPERTY(BlueprintAssignable, Category = "Vertrix|Runtime Mesh Loader")
	FVTXRuntimeMeshDirectoryLoadEvent OnDirectoryFileFailed;

	UPROPERTY(BlueprintAssignable, Category = "Vertrix|Runtime Mesh Loader")
	FVTXRuntimeMeshDirectoryLoadEvent OnDirectoryCompleted;

	UPROPERTY(BlueprintAssignable, Category = "Vertrix|Runtime Mesh Loader")
	FVTXRuntimeMeshDirectoryLoadEvent OnDirectoryFailed;

	UFUNCTION(
		BlueprintCallable,
		Category = "Vertrix|Runtime Mesh Loader",
		meta = (
			BlueprintInternalUseOnly = "true",
			WorldContext = "WorldContextObject",
			AutoCreateRefTerm = "FileExtensionFilters",
			AdvancedDisplay = "bRecursive,FileExtensionFilters,MaxFilesPerFrame,GameThreadTimeBudgetMs",
			DisplayName = "Load Runtime Mesh Directory Async"))
	static UVTXRuntimeMeshLoadDirectoryAsyncAction* LoadDirectoryAsync(
		UObject* WorldContextObject,
		const FString& DirectoryPath,
		const TArray<FString>& FileExtensionFilters,
		EVTXRuntimeMeshPathType PathType = EVTXRuntimeMeshPathType::Absolute,
		bool bRecursive = false,
		int32 MaxFilesPerFrame = 1,
		float GameThreadTimeBudgetMs = 2.0f);

	virtual void Activate() override;
	virtual void BeginDestroy() override;

private:
	bool TickDispatch(float DeltaTime);
	void Finish();

	FString RequestedDirectoryPath;
	TArray<FString> RequestedFileExtensionFilters;
	EVTXRuntimeMeshPathType RequestedPathType = EVTXRuntimeMeshPathType::Absolute;
	bool bRequestedRecursive = false;
	int32 RequestedMaxFilesPerFrame = 1;
	float RequestedGameThreadTimeBudgetMs = 2.0f;
	bool bManuallyRooted = false;
	FTSTicker::FDelegateHandle TickHandle;
	TSharedPtr<FVTXRuntimeMeshDirectorySharedState, ESPMode::ThreadSafe> SharedState;
};
