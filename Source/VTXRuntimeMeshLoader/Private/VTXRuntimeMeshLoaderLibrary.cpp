// Copyright Vertrix Studio 2026. All Rights Reserved.

#include "VTXRuntimeMeshLoaderLibrary.h"

#include "VTXRuntimeMeshImporter.h"

FVTXRuntimeMeshLoadResult UVTXRuntimeMeshLoaderLibrary::LoadMeshSync(
	const FString& FilePath,
	const EVTXRuntimeMeshPathType PathType)
{
	return FVTXRuntimeMeshImporter::LoadMesh(FilePath, PathType);
}

bool UVTXRuntimeMeshLoaderLibrary::GetSupportedFileExtensions(
	TArray<FString>& Extensions,
	EVTXRuntimeMeshLoadError& ErrorCode,
	FString& ErrorMessage)
{
	return FVTXRuntimeMeshImporter::GetSupportedFileExtensions(Extensions, ErrorCode, ErrorMessage);
}

bool UVTXRuntimeMeshLoaderLibrary::GetAssimpVersion(
	FString& Version,
	EVTXRuntimeMeshLoadError& ErrorCode,
	FString& ErrorMessage)
{
	return FVTXRuntimeMeshImporter::GetAssimpVersion(Version, ErrorCode, ErrorMessage);
}
