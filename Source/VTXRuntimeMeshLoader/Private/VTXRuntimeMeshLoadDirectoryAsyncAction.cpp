// Copyright Vertrix Studio 2026. All Rights Reserved.

#include "VTXRuntimeMeshLoadDirectoryAsyncAction.h"

#include "Async/Async.h"
#include "Containers/Queue.h"
#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/ThreadSafeBool.h"
#include "HAL/ThreadSafeCounter.h"
#include "Misc/Paths.h"
#include "VTXRuntimeMeshImporter.h"

namespace
{
	enum class EVTXRuntimeMeshDirectoryQueueItemType : uint8
	{
		File,
		Completed,
		Failure
	};

	struct FVTXRuntimeMeshDirectoryQueueItem
	{
		EVTXRuntimeMeshDirectoryQueueItemType Type = EVTXRuntimeMeshDirectoryQueueItemType::File;
		FVTXRuntimeMeshDirectoryFileResult FileResult;
		FVTXRuntimeMeshDirectoryLoadResult DirectoryResult;
	};

	void SetDirectoryFailure(
		FVTXRuntimeMeshDirectoryLoadResult& Result,
		const EVTXRuntimeMeshLoadError ErrorCode,
		FString ErrorMessage)
	{
		Result.bSuccess = false;
		Result.ErrorCode = ErrorCode;
		Result.ErrorMessage = MoveTemp(ErrorMessage);
	}

	bool ResolveDirectoryPath(
		const FString& DirectoryPath,
		const EVTXRuntimeMeshPathType PathType,
		FVTXRuntimeMeshDirectoryLoadResult& Result)
	{
		const FString CleanDirectoryPath = DirectoryPath.TrimStartAndEnd();
		if (CleanDirectoryPath.IsEmpty())
		{
			SetDirectoryFailure(
				Result,
				EVTXRuntimeMeshLoadError::EmptyDirectoryPath,
				TEXT("The mesh directory path is empty."));
			return false;
		}

		if (PathType == EVTXRuntimeMeshPathType::Absolute)
		{
			if (FPaths::IsRelative(CleanDirectoryPath))
			{
				SetDirectoryFailure(
					Result,
					EVTXRuntimeMeshLoadError::InvalidDirectoryPath,
					FString::Printf(
						TEXT("An absolute directory path was required, but a relative path was provided: %s"),
						*DirectoryPath));
				return false;
			}

			Result.ResolvedDirectoryPath = FPaths::ConvertRelativePathToFull(CleanDirectoryPath);
		}
		else
		{
			FString ContentDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
			FPaths::NormalizeDirectoryName(ContentDirectory);
			FPaths::CollapseRelativeDirectories(ContentDirectory);

			Result.ResolvedDirectoryPath = FPaths::ConvertRelativePathToFull(
				FPaths::Combine(ContentDirectory, CleanDirectoryPath));
			FPaths::NormalizeDirectoryName(Result.ResolvedDirectoryPath);
			FPaths::CollapseRelativeDirectories(Result.ResolvedDirectoryPath);

			const FString ContentPrefix = ContentDirectory + TEXT("/");
			const bool bIsContentDirectory = Result.ResolvedDirectoryPath.Equals(
				ContentDirectory,
				ESearchCase::IgnoreCase);
			if (!bIsContentDirectory
				&& !Result.ResolvedDirectoryPath.StartsWith(ContentPrefix, ESearchCase::IgnoreCase))
			{
				SetDirectoryFailure(
					Result,
					EVTXRuntimeMeshLoadError::PathEscapesContentDirectory,
					FString::Printf(
						TEXT("The relative directory resolves outside the project's Content directory: %s"),
						*Result.ResolvedDirectoryPath));
				return false;
			}
		}

		FPaths::NormalizeDirectoryName(Result.ResolvedDirectoryPath);
		FPaths::CollapseRelativeDirectories(Result.ResolvedDirectoryPath);

		if (!IFileManager::Get().DirectoryExists(*Result.ResolvedDirectoryPath))
		{
			SetDirectoryFailure(
				Result,
				EVTXRuntimeMeshLoadError::DirectoryNotFound,
				FString::Printf(
					TEXT("The mesh directory does not exist: %s"),
					*Result.ResolvedDirectoryPath));
			return false;
		}

		return true;
	}

	FString CleanExtensionFilter(FString ExtensionFilter)
	{
		ExtensionFilter.TrimStartAndEndInline();
		ExtensionFilter.RemoveFromStart(TEXT("*."));
		ExtensionFilter.RemoveFromStart(TEXT("."));
		ExtensionFilter.ToLowerInline();
		return ExtensionFilter;
	}
}

struct FVTXRuntimeMeshDirectorySharedState
{
	TQueue<FVTXRuntimeMeshDirectoryQueueItem, EQueueMode::Spsc> Queue;
	FThreadSafeCounter PendingFileCount;
	FThreadSafeBool bCancelled = false;
	int32 MaxPendingFiles = 2;
};

UVTXRuntimeMeshLoadDirectoryAsyncAction* UVTXRuntimeMeshLoadDirectoryAsyncAction::LoadDirectoryAsync(
	UObject* WorldContextObject,
	const FString& DirectoryPath,
	const TArray<FString>& FileExtensionFilters,
	const EVTXRuntimeMeshPathType PathType,
	const bool bRecursive,
	const int32 MaxFilesPerFrame,
	const float GameThreadTimeBudgetMs)
{
	UVTXRuntimeMeshLoadDirectoryAsyncAction* Action = NewObject<UVTXRuntimeMeshLoadDirectoryAsyncAction>();
	Action->RequestedDirectoryPath = DirectoryPath;
	Action->RequestedFileExtensionFilters = FileExtensionFilters;
	Action->RequestedPathType = PathType;
	Action->bRequestedRecursive = bRecursive;
	Action->RequestedMaxFilesPerFrame = FMath::Clamp(MaxFilesPerFrame, 1, 64);
	Action->RequestedGameThreadTimeBudgetMs = FMath::Clamp(GameThreadTimeBudgetMs, 0.1f, 16.0f);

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

void UVTXRuntimeMeshLoadDirectoryAsyncAction::Activate()
{
	SharedState = MakeShared<FVTXRuntimeMeshDirectorySharedState, ESPMode::ThreadSafe>();
	SharedState->MaxPendingFiles = FMath::Clamp(RequestedMaxFilesPerFrame * 2, 2, 8);

	TickHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UVTXRuntimeMeshLoadDirectoryAsyncAction::TickDispatch));

	const TSharedRef<FVTXRuntimeMeshDirectorySharedState, ESPMode::ThreadSafe> WorkerState = SharedState.ToSharedRef();
	FString DirectoryPath = MoveTemp(RequestedDirectoryPath);
	TArray<FString> ExtensionFilters = MoveTemp(RequestedFileExtensionFilters);
	const EVTXRuntimeMeshPathType PathType = RequestedPathType;
	const bool bRecursive = bRequestedRecursive;

	Async(
		EAsyncExecution::ThreadPool,
		[WorkerState,
		 DirectoryPath = MoveTemp(DirectoryPath),
		 ExtensionFilters = MoveTemp(ExtensionFilters),
		 PathType,
		 bRecursive]() mutable
		{
			FVTXRuntimeMeshDirectoryLoadResult DirectoryResult;

			auto EnqueueTerminal = [&WorkerState](
				const EVTXRuntimeMeshDirectoryQueueItemType Type,
				FVTXRuntimeMeshDirectoryLoadResult&& Result)
			{
				if (WorkerState->bCancelled)
				{
					return;
				}

				FVTXRuntimeMeshDirectoryQueueItem Item;
				Item.Type = Type;
				Item.DirectoryResult = MoveTemp(Result);
				WorkerState->Queue.Enqueue(MoveTemp(Item));
			};

			if (!ResolveDirectoryPath(DirectoryPath, PathType, DirectoryResult))
			{
				EnqueueTerminal(
					EVTXRuntimeMeshDirectoryQueueItemType::Failure,
					MoveTemp(DirectoryResult));
				return;
			}

			TArray<FString> SupportedExtensions;
			EVTXRuntimeMeshLoadError ExtensionError = EVTXRuntimeMeshLoadError::None;
			FString ExtensionErrorMessage;
			if (!FVTXRuntimeMeshImporter::GetSupportedFileExtensions(
				SupportedExtensions,
				ExtensionError,
				ExtensionErrorMessage))
			{
				SetDirectoryFailure(DirectoryResult, ExtensionError, MoveTemp(ExtensionErrorMessage));
				EnqueueTerminal(
					EVTXRuntimeMeshDirectoryQueueItemType::Failure,
					MoveTemp(DirectoryResult));
				return;
			}

			TSet<FString> SupportedExtensionSet;
			SupportedExtensionSet.Reserve(SupportedExtensions.Num());
			for (FString& Extension : SupportedExtensions)
			{
				SupportedExtensionSet.Add(MoveTemp(Extension));
			}

			TArray<FString> NormalizedExtensionFilters;
			NormalizedExtensionFilters.Reserve(ExtensionFilters.Num());
			for (FString& ExtensionFilter : ExtensionFilters)
			{
				FString NormalizedExtension = CleanExtensionFilter(MoveTemp(ExtensionFilter));
				if (NormalizedExtension.IsEmpty())
				{
					continue;
				}

				if (!SupportedExtensionSet.Contains(NormalizedExtension))
				{
					SetDirectoryFailure(
						DirectoryResult,
						EVTXRuntimeMeshLoadError::UnsupportedFileExtension,
						FString::Printf(
							TEXT("Assimp 6.0.5 does not report an enabled importer for '.%s'."),
							*NormalizedExtension));
					EnqueueTerminal(
						EVTXRuntimeMeshDirectoryQueueItemType::Failure,
						MoveTemp(DirectoryResult));
					return;
				}

				NormalizedExtensionFilters.AddUnique(MoveTemp(NormalizedExtension));
			}
			NormalizedExtensionFilters.Sort();

			TArray<FString> Files;
			auto Visitor = [&Files, &SupportedExtensionSet, &NormalizedExtensionFilters](
				const TCHAR* FilenameOrDirectory,
				const bool bIsDirectory)
			{
				if (bIsDirectory)
				{
					return true;
				}

				FString Extension = FPaths::GetExtension(FilenameOrDirectory, false).ToLower();
				if (SupportedExtensionSet.Contains(Extension)
					&& (NormalizedExtensionFilters.IsEmpty() || NormalizedExtensionFilters.Contains(Extension)))
				{
					FString FilePath(FilenameOrDirectory);
					FPaths::NormalizeFilename(FilePath);
					Files.Add(MoveTemp(FilePath));
				}

				return true;
			};

			const bool bEnumerated = bRecursive
				? IFileManager::Get().IterateDirectoryRecursively(*DirectoryResult.ResolvedDirectoryPath, Visitor)
				: IFileManager::Get().IterateDirectory(*DirectoryResult.ResolvedDirectoryPath, Visitor);

			if (!bEnumerated)
			{
				SetDirectoryFailure(
					DirectoryResult,
					EVTXRuntimeMeshLoadError::DirectoryEnumerationFailed,
					FString::Printf(
						TEXT("The mesh directory could not be enumerated: %s"),
						*DirectoryResult.ResolvedDirectoryPath));
				EnqueueTerminal(
					EVTXRuntimeMeshDirectoryQueueItemType::Failure,
					MoveTemp(DirectoryResult));
				return;
			}

			Files.Sort([](const FString& Left, const FString& Right)
			{
				return Left.Compare(Right, ESearchCase::IgnoreCase) < 0;
			});

			DirectoryResult.NumFilesFound = Files.Num();
			if (Files.IsEmpty())
			{
				const FString FilterDescription = NormalizedExtensionFilters.IsEmpty()
					? TEXT("supported mesh files")
					: FString::Printf(
						TEXT("files matching .%s"),
						*FString::Join(NormalizedExtensionFilters, TEXT(", .")));
				SetDirectoryFailure(
					DirectoryResult,
					EVTXRuntimeMeshLoadError::NoSupportedFiles,
					FString::Printf(
						TEXT("The directory contains no %s: %s"),
						*FilterDescription,
						*DirectoryResult.ResolvedDirectoryPath));
				EnqueueTerminal(
					EVTXRuntimeMeshDirectoryQueueItemType::Failure,
					MoveTemp(DirectoryResult));
				return;
			}

			for (int32 FileIndex = 0; FileIndex < Files.Num(); ++FileIndex)
			{
				while (!WorkerState->bCancelled
					&& WorkerState->PendingFileCount.GetValue() >= WorkerState->MaxPendingFiles)
				{
					FPlatformProcess::SleepNoStats(0.001f);
				}

				if (WorkerState->bCancelled)
				{
					return;
				}

				FVTXRuntimeMeshDirectoryFileResult FileResult;
				FileResult.FileIndex = FileIndex;
				FileResult.TotalFiles = Files.Num();
				FileResult.FilePath = Files[FileIndex];
				FileResult.LoadResult = FVTXRuntimeMeshImporter::LoadMesh(
					FileResult.FilePath,
					EVTXRuntimeMeshPathType::Absolute);

				if (FileResult.LoadResult.bSuccess)
				{
					++DirectoryResult.NumFilesSucceeded;
				}
				else
				{
					++DirectoryResult.NumFilesFailed;
				}

				FVTXRuntimeMeshDirectoryQueueItem Item;
				Item.Type = EVTXRuntimeMeshDirectoryQueueItemType::File;
				Item.FileResult = MoveTemp(FileResult);
				WorkerState->PendingFileCount.Increment();
				WorkerState->Queue.Enqueue(MoveTemp(Item));
			}

			if (DirectoryResult.NumFilesFailed == 0)
			{
				DirectoryResult.bSuccess = true;
				DirectoryResult.ErrorCode = EVTXRuntimeMeshLoadError::None;
				DirectoryResult.ErrorMessage.Reset();
			}
			else
			{
				SetDirectoryFailure(
					DirectoryResult,
					EVTXRuntimeMeshLoadError::SomeFilesFailed,
					FString::Printf(
						TEXT("%d of %d mesh files failed to load."),
						DirectoryResult.NumFilesFailed,
						DirectoryResult.NumFilesFound));
			}

			EnqueueTerminal(
				EVTXRuntimeMeshDirectoryQueueItemType::Completed,
				MoveTemp(DirectoryResult));
		});
}

bool UVTXRuntimeMeshLoadDirectoryAsyncAction::TickDispatch(const float DeltaTime)
{
	(void)DeltaTime;

	if (!SharedState.IsValid())
	{
		return false;
	}

	const double DispatchStartTime = FPlatformTime::Seconds();
	int32 FilesDispatched = 0;
	FVTXRuntimeMeshDirectoryQueueItem Item;
	const FVTXRuntimeMeshDirectoryFileResult EmptyFileResult;
	const FVTXRuntimeMeshDirectoryLoadResult EmptyDirectoryResult;

	while (SharedState->Queue.Dequeue(Item))
	{
		if (Item.Type == EVTXRuntimeMeshDirectoryQueueItemType::File)
		{
			SharedState->PendingFileCount.Decrement();
			if (Item.FileResult.LoadResult.bSuccess)
			{
				OnDirectoryFileLoaded.Broadcast(Item.FileResult, EmptyDirectoryResult);
			}
			else
			{
				OnDirectoryFileFailed.Broadcast(Item.FileResult, EmptyDirectoryResult);
			}

			++FilesDispatched;
			const double ElapsedMilliseconds = (FPlatformTime::Seconds() - DispatchStartTime) * 1000.0;
			if (FilesDispatched >= RequestedMaxFilesPerFrame
				|| ElapsedMilliseconds >= RequestedGameThreadTimeBudgetMs)
			{
				return true;
			}

			continue;
		}

		if (Item.Type == EVTXRuntimeMeshDirectoryQueueItemType::Completed)
		{
			OnDirectoryCompleted.Broadcast(EmptyFileResult, Item.DirectoryResult);
		}
		else
		{
			OnDirectoryFailed.Broadcast(EmptyFileResult, Item.DirectoryResult);
		}

		Finish();
		return false;
	}

	return true;
}

void UVTXRuntimeMeshLoadDirectoryAsyncAction::Finish()
{
	TickHandle.Reset();
	SharedState.Reset();

	if (bManuallyRooted)
	{
		RemoveFromRoot();
		bManuallyRooted = false;
	}

	SetReadyToDestroy();
}

void UVTXRuntimeMeshLoadDirectoryAsyncAction::BeginDestroy()
{
	if (SharedState.IsValid())
	{
		SharedState->bCancelled = true;
	}

	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}

	Super::BeginDestroy();
}
