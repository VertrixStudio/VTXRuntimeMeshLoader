// Copyright Vertrix Studio 2026. All Rights Reserved.

#include "VTXAssimpApi.h"

#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "VTXRuntimeMeshLoaderLog.h"

#include <assimp/scene.h>
#include <assimp/types.h>

namespace
{
	constexpr uint32 RequiredAssimpMajor = 6;
	constexpr uint32 RequiredAssimpMinor = 0;
	constexpr uint32 RequiredAssimpPatch = 5;

	template <typename FunctionType>
	bool ResolveAssimpExport(
		void* DllHandle,
		const TCHAR* ExportName,
		FunctionType& OutFunction,
		FString& ErrorMessage)
	{
		OutFunction = reinterpret_cast<FunctionType>(FPlatformProcess::GetDllExport(DllHandle, ExportName));
		if (OutFunction == nullptr)
		{
			ErrorMessage = FString::Printf(TEXT("The Assimp DLL does not export '%s'."), ExportName);
			return false;
		}

		return true;
	}
}

FVTXAssimpApi& FVTXAssimpApi::Get()
{
	static FVTXAssimpApi Instance;
	return Instance;
}

bool FVTXAssimpApi::EnsureLoaded(
	EVTXRuntimeMeshLoadError& ErrorCode,
	FString& ErrorMessage)
{
	FScopeLock Lock(&StateMutex);

	ErrorCode = EVTXRuntimeMeshLoadError::None;
	ErrorMessage.Reset();

	if (bShutdownRequested)
	{
		ErrorCode = EVTXRuntimeMeshLoadError::AssimpLibraryLoadFailed;
		ErrorMessage = TEXT("The runtime mesh loader module is shutting down.");
		return false;
	}

	if (DllHandle != nullptr)
	{
		return true;
	}

#if PLATFORM_WINDOWS && PLATFORM_64BITS
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("VTXRuntimeMeshLoader"));
	if (!Plugin.IsValid())
	{
		ErrorCode = EVTXRuntimeMeshLoadError::AssimpLibraryNotFound;
		ErrorMessage = TEXT("Could not locate the VTXRuntimeMeshLoader plugin directory.");
		return false;
	}

	LoadedDllPath = FPaths::Combine(
		Plugin->GetBaseDir(),
		TEXT("Binaries"),
		TEXT("ThirdParty"),
		TEXT("Assimp"),
		TEXT("Win64"),
		TEXT("assimp-vc143-mt.dll"));
	FPaths::NormalizeFilename(LoadedDllPath);

	if (!FPaths::FileExists(LoadedDllPath))
	{
		ErrorCode = EVTXRuntimeMeshLoadError::AssimpLibraryNotFound;
		ErrorMessage = FString::Printf(TEXT("Assimp DLL was not found: %s"), *LoadedDllPath);
		return false;
	}

	DllHandle = FPlatformProcess::GetDllHandle(*LoadedDllPath);
	if (DllHandle == nullptr)
	{
		ErrorCode = EVTXRuntimeMeshLoadError::AssimpLibraryLoadFailed;
		ErrorMessage = FString::Printf(TEXT("Windows could not load the Assimp DLL: %s"), *LoadedDllPath);
		return false;
	}

	if (!ResolveExports(ErrorMessage))
	{
		ErrorCode = EVTXRuntimeMeshLoadError::AssimpApiMissing;
		FPlatformProcess::FreeDllHandle(DllHandle);
		DllHandle = nullptr;
		ResetFunctions();
		return false;
	}

	const uint32 Major = GetVersionMajorFunction();
	const uint32 Minor = GetVersionMinorFunction();
	const uint32 Patch = GetVersionPatchFunction();
	if (Major != RequiredAssimpMajor || Minor != RequiredAssimpMinor || Patch != RequiredAssimpPatch)
	{
		ErrorCode = EVTXRuntimeMeshLoadError::AssimpVersionMismatch;
		ErrorMessage = FString::Printf(
			TEXT("Assimp version mismatch. Expected 6.0.5, loaded %u.%u.%u from %s."),
			Major,
			Minor,
			Patch,
			*LoadedDllPath);
		FPlatformProcess::FreeDllHandle(DllHandle);
		DllHandle = nullptr;
		ResetFunctions();
		return false;
	}

	UE_LOG(LogVTXRuntimeMeshLoader, Log, TEXT("Loaded Assimp 6.0.5 from %s"), *LoadedDllPath);
	return true;
#else
	ErrorCode = EVTXRuntimeMeshLoadError::UnsupportedPlatform;
	ErrorMessage = TEXT("VTXRuntimeMeshLoader supports Win64 only.");
	return false;
#endif
}

void FVTXAssimpApi::Shutdown()
{
	FScopeLock UsageLock(&UsageMutex);
	FScopeLock StateLock(&StateMutex);
	bShutdownRequested = true;

	if (DllHandle != nullptr)
	{
		FPlatformProcess::FreeDllHandle(DllHandle);
		DllHandle = nullptr;
	}

	ResetFunctions();
	LoadedDllPath.Reset();
}

bool FVTXAssimpApi::QueryVersion(
	uint32& Major,
	uint32& Minor,
	uint32& Patch,
	EVTXRuntimeMeshLoadError& ErrorCode,
	FString& ErrorMessage)
{
	FScopeLock UsageLock(&UsageMutex);
	if (!EnsureLoaded(ErrorCode, ErrorMessage))
	{
		return false;
	}

	Major = GetVersionMajorFunction();
	Minor = GetVersionMinorFunction();
	Patch = GetVersionPatchFunction();
	ErrorCode = EVTXRuntimeMeshLoadError::None;
	ErrorMessage.Reset();
	return true;
}

bool FVTXAssimpApi::QueryExtensionList(
	FString& ExtensionList,
	EVTXRuntimeMeshLoadError& ErrorCode,
	FString& ErrorMessage)
{
	FScopeLock UsageLock(&UsageMutex);
	if (!EnsureLoaded(ErrorCode, ErrorMessage))
	{
		return false;
	}

	aiString AssimpExtensions;
	GetExtensionListFunction(&AssimpExtensions);
	ExtensionList = UTF8_TO_TCHAR(AssimpExtensions.C_Str());
	ErrorCode = EVTXRuntimeMeshLoadError::None;
	ErrorMessage.Reset();
	return true;
}

FCriticalSection& FVTXAssimpApi::GetUsageMutex()
{
	return UsageMutex;
}

const aiScene* FVTXAssimpApi::ImportFile(const ANSICHAR* FilePath, const uint32 PostProcessFlags) const
{
	return ImportFileFunction != nullptr ? ImportFileFunction(FilePath, PostProcessFlags) : nullptr;
}

void FVTXAssimpApi::ReleaseImport(const aiScene* Scene) const
{
	if (ReleaseImportFunction != nullptr && Scene != nullptr)
	{
		ReleaseImportFunction(Scene);
	}
}

FString FVTXAssimpApi::GetLastError() const
{
	if (GetErrorStringFunction == nullptr)
	{
		return TEXT("Assimp did not provide an error message.");
	}

	const ANSICHAR* Error = GetErrorStringFunction();
	return Error != nullptr && Error[0] != '\0'
		? FString(UTF8_TO_TCHAR(Error))
		: FString(TEXT("Assimp did not provide an error message."));
}

bool FVTXAssimpApi::ResolveExports(FString& ErrorMessage)
{
	return ResolveAssimpExport(DllHandle, TEXT("aiImportFile"), ImportFileFunction, ErrorMessage)
		&& ResolveAssimpExport(DllHandle, TEXT("aiReleaseImport"), ReleaseImportFunction, ErrorMessage)
		&& ResolveAssimpExport(DllHandle, TEXT("aiGetErrorString"), GetErrorStringFunction, ErrorMessage)
		&& ResolveAssimpExport(DllHandle, TEXT("aiGetExtensionList"), GetExtensionListFunction, ErrorMessage)
		&& ResolveAssimpExport(DllHandle, TEXT("aiGetVersionMajor"), GetVersionMajorFunction, ErrorMessage)
		&& ResolveAssimpExport(DllHandle, TEXT("aiGetVersionMinor"), GetVersionMinorFunction, ErrorMessage)
		&& ResolveAssimpExport(DllHandle, TEXT("aiGetVersionPatch"), GetVersionPatchFunction, ErrorMessage);
}

void FVTXAssimpApi::ResetFunctions()
{
	ImportFileFunction = nullptr;
	ReleaseImportFunction = nullptr;
	GetErrorStringFunction = nullptr;
	GetExtensionListFunction = nullptr;
	GetVersionMajorFunction = nullptr;
	GetVersionMinorFunction = nullptr;
	GetVersionPatchFunction = nullptr;
}
