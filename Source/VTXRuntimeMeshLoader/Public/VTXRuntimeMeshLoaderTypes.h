// Copyright Vertrix Studio 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "VTXRuntimeMeshLoaderTypes.generated.h"

UENUM(BlueprintType)
enum class EVTXRuntimeMeshPathType : uint8
{
	Absolute UMETA(DisplayName = "Absolute Path"),
	ContentRelative UMETA(DisplayName = "Relative to Content")
};

UENUM(BlueprintType)
enum class EVTXRuntimeMeshLoadError : uint8
{
	None UMETA(DisplayName = "None"),
	EmptyFilePath UMETA(DisplayName = "Empty File Path"),
	InvalidFilePath UMETA(DisplayName = "Invalid File Path"),
	PathEscapesContentDirectory UMETA(DisplayName = "Path Escapes Content Directory"),
	FileNotFound UMETA(DisplayName = "File Not Found"),
	UnsupportedPlatform UMETA(DisplayName = "Unsupported Platform"),
	AssimpLibraryNotFound UMETA(DisplayName = "Assimp Library Not Found"),
	AssimpLibraryLoadFailed UMETA(DisplayName = "Assimp Library Load Failed"),
	AssimpApiMissing UMETA(DisplayName = "Assimp API Missing"),
	AssimpVersionMismatch UMETA(DisplayName = "Assimp Version Mismatch"),
	ImportFailed UMETA(DisplayName = "Import Failed"),
	InvalidScene UMETA(DisplayName = "Invalid Scene"),
	NoStaticMeshGeometry UMETA(DisplayName = "No Static Mesh Geometry"),
	MeshDataTooLarge UMETA(DisplayName = "Mesh Data Too Large"),
	InvalidMeshData UMETA(DisplayName = "Invalid Mesh Data"),
	Unknown UMETA(DisplayName = "Unknown"),
	EmptyDirectoryPath UMETA(DisplayName = "Empty Directory Path"),
	InvalidDirectoryPath UMETA(DisplayName = "Invalid Directory Path"),
	DirectoryNotFound UMETA(DisplayName = "Directory Not Found"),
	DirectoryEnumerationFailed UMETA(DisplayName = "Directory Enumeration Failed"),
	UnsupportedFileExtension UMETA(DisplayName = "Unsupported File Extension"),
	NoSupportedFiles UMETA(DisplayName = "No Supported Files"),
	SomeFilesFailed UMETA(DisplayName = "Some Files Failed")
};

USTRUCT(BlueprintType)
struct VTXRUNTIMEMESHLOADER_API FVTXRuntimeMeshData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FString MeshName;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FString NodeName;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	int32 SourceMeshIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	TArray<FVector> Vertices;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	TArray<int32> Triangles;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	TArray<FVector> Normals;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	TArray<FVector2D> UV0;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	TArray<FLinearColor> VertexColors;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	TArray<FProcMeshTangent> Tangents;

	/** Accumulated transform from the scene root to the node that references this mesh. */
	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FTransform NodeTransform = FTransform::Identity;
};

USTRUCT(BlueprintType)
struct VTXRUNTIMEMESHLOADER_API FVTXRuntimeMeshLoadResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	EVTXRuntimeMeshLoadError ErrorCode = EVTXRuntimeMeshLoadError::None;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FString ErrorMessage;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FString ResolvedFilePath;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	int32 NumMeshes = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	TArray<FVTXRuntimeMeshData> Meshes;
};

/** One streamed file result from a directory load. FileIndex is zero-based. */
USTRUCT(BlueprintType)
struct VTXRUNTIMEMESHLOADER_API FVTXRuntimeMeshDirectoryFileResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	int32 FileIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	int32 TotalFiles = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FString FilePath;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FVTXRuntimeMeshLoadResult LoadResult;
};

/** Final summary emitted after every discovered file result has been dispatched. */
USTRUCT(BlueprintType)
struct VTXRUNTIMEMESHLOADER_API FVTXRuntimeMeshDirectoryLoadResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	EVTXRuntimeMeshLoadError ErrorCode = EVTXRuntimeMeshLoadError::None;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FString ErrorMessage;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	FString ResolvedDirectoryPath;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	int32 NumFilesFound = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	int32 NumFilesSucceeded = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Vertrix|Runtime Mesh Loader")
	int32 NumFilesFailed = 0;
};
