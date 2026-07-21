// Copyright Vertrix Studio 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "VTXRuntimeMeshLoaderTypes.h"

struct aiScene;
struct aiString;

class FVTXAssimpApi
{
public:
	static FVTXAssimpApi& Get();

	bool EnsureLoaded(EVTXRuntimeMeshLoadError& ErrorCode, FString& ErrorMessage);
	void Shutdown();

	bool QueryVersion(
		uint32& Major,
		uint32& Minor,
		uint32& Patch,
		EVTXRuntimeMeshLoadError& ErrorCode,
		FString& ErrorMessage);
	bool QueryExtensionList(
		FString& ExtensionList,
		EVTXRuntimeMeshLoadError& ErrorCode,
		FString& ErrorMessage);

	FCriticalSection& GetUsageMutex();
	const aiScene* ImportFile(const ANSICHAR* FilePath, uint32 PostProcessFlags) const;
	void ReleaseImport(const aiScene* Scene) const;
	FString GetLastError() const;

private:
	using FImportFileFunction = const aiScene* (*)(const char*, unsigned int);
	using FReleaseImportFunction = void (*)(const aiScene*);
	using FGetErrorStringFunction = const char* (*)();
	using FGetExtensionListFunction = void (*)(aiString*);
	using FGetVersionFunction = unsigned int (*)();

	FVTXAssimpApi() = default;
	~FVTXAssimpApi() = default;

	FVTXAssimpApi(const FVTXAssimpApi&) = delete;
	FVTXAssimpApi& operator=(const FVTXAssimpApi&) = delete;

	bool ResolveExports(FString& ErrorMessage);
	void ResetFunctions();

	FCriticalSection StateMutex;
	FCriticalSection UsageMutex;
	void* DllHandle = nullptr;
	FString LoadedDllPath;

	FImportFileFunction ImportFileFunction = nullptr;
	FReleaseImportFunction ReleaseImportFunction = nullptr;
	FGetErrorStringFunction GetErrorStringFunction = nullptr;
	FGetExtensionListFunction GetExtensionListFunction = nullptr;
	FGetVersionFunction GetVersionMajorFunction = nullptr;
	FGetVersionFunction GetVersionMinorFunction = nullptr;
	FGetVersionFunction GetVersionPatchFunction = nullptr;
	bool bShutdownRequested = false;
};
