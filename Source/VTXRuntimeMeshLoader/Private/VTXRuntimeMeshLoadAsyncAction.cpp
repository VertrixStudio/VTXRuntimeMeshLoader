// Copyright Vertrix Studio 2026. All Rights Reserved.

#include "VTXRuntimeMeshLoadAsyncAction.h"

#include "Async/Async.h"
#include "VTXRuntimeMeshImporter.h"

UVTXRuntimeMeshLoadAsyncAction* UVTXRuntimeMeshLoadAsyncAction::LoadMeshAsync(
	UObject* WorldContextObject,
	const FString& FilePath,
	const EVTXRuntimeMeshPathType PathType)
{
	UVTXRuntimeMeshLoadAsyncAction* Action = NewObject<UVTXRuntimeMeshLoadAsyncAction>();
	Action->RequestedFilePath = FilePath;
	Action->RequestedPathType = PathType;

	if (WorldContextObject != nullptr)
	{
		Action->RegisterWithGameInstance(WorldContextObject);
	}
	else
	{
		Action->AddToRoot();
		Action->bManuallyRooted = true;
	}

	return Action;
}

void UVTXRuntimeMeshLoadAsyncAction::Activate()
{
	const TWeakObjectPtr<UVTXRuntimeMeshLoadAsyncAction> WeakThis(this);
	FString FilePath = MoveTemp(RequestedFilePath);
	const EVTXRuntimeMeshPathType PathType = RequestedPathType;

	Async(EAsyncExecution::ThreadPool, [WeakThis, FilePath = MoveTemp(FilePath), PathType]() mutable
	{
		FVTXRuntimeMeshLoadResult Result = FVTXRuntimeMeshImporter::LoadMesh(FilePath, PathType);

		AsyncTask(ENamedThreads::GameThread, [WeakThis, Result = MoveTemp(Result)]() mutable
		{
			if (UVTXRuntimeMeshLoadAsyncAction* Action = WeakThis.Get())
			{
				Action->Complete(MoveTemp(Result));
			}
		});
	});
}

void UVTXRuntimeMeshLoadAsyncAction::Complete(FVTXRuntimeMeshLoadResult&& Result)
{
	if (Result.bSuccess)
	{
		OnFileLoaded.Broadcast(Result);
	}
	else
	{
		OnFileFailed.Broadcast(Result);
	}

	if (bManuallyRooted)
	{
		RemoveFromRoot();
		bManuallyRooted = false;
	}

	SetReadyToDestroy();
}
