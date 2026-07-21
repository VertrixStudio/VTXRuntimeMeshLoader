// Copyright Vertrix Studio 2026. All Rights Reserved.

#include "VTXRuntimeMeshImporter.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "VTXAssimpApi.h"
#include "VTXRuntimeMeshLoaderLog.h"

#include <assimp/postprocess.h>
#include <assimp/scene.h>

namespace
{
	void SetFailure(
		FVTXRuntimeMeshLoadResult& Result,
		const EVTXRuntimeMeshLoadError ErrorCode,
		FString ErrorMessage)
	{
		Result.bSuccess = false;
		Result.ErrorCode = ErrorCode;
		Result.ErrorMessage = MoveTemp(ErrorMessage);
		Result.NumMeshes = Result.Meshes.Num();
	}

	bool ResolveFilePath(
		const FString& FilePath,
		const EVTXRuntimeMeshPathType PathType,
		FVTXRuntimeMeshLoadResult& Result)
	{
		if (FilePath.TrimStartAndEnd().IsEmpty())
		{
			SetFailure(Result, EVTXRuntimeMeshLoadError::EmptyFilePath, TEXT("The mesh file path is empty."));
			return false;
		}

		const FString CleanFilePath = FilePath.TrimStartAndEnd();

		if (PathType == EVTXRuntimeMeshPathType::Absolute)
		{
			if (FPaths::IsRelative(CleanFilePath))
			{
				SetFailure(
					Result,
					EVTXRuntimeMeshLoadError::InvalidFilePath,
					FString::Printf(TEXT("An absolute path was required, but a relative path was provided: %s"), *FilePath));
				return false;
			}

			Result.ResolvedFilePath = FPaths::ConvertRelativePathToFull(CleanFilePath);
		}
		else
		{
			FString ContentDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
			FPaths::NormalizeDirectoryName(ContentDirectory);

			Result.ResolvedFilePath = FPaths::ConvertRelativePathToFull(
				FPaths::Combine(ContentDirectory, CleanFilePath));
			FPaths::NormalizeFilename(Result.ResolvedFilePath);
			FPaths::CollapseRelativeDirectories(Result.ResolvedFilePath);

			const FString ContentPrefix = ContentDirectory + TEXT("/");
			if (!Result.ResolvedFilePath.StartsWith(ContentPrefix, ESearchCase::IgnoreCase))
			{
				SetFailure(
					Result,
					EVTXRuntimeMeshLoadError::PathEscapesContentDirectory,
					FString::Printf(
						TEXT("The relative path resolves outside the project's Content directory: %s"),
						*Result.ResolvedFilePath));
				return false;
			}
		}

		FPaths::NormalizeFilename(Result.ResolvedFilePath);
		FPaths::CollapseRelativeDirectories(Result.ResolvedFilePath);

		if (!IFileManager::Get().FileExists(*Result.ResolvedFilePath))
		{
			SetFailure(
				Result,
				EVTXRuntimeMeshLoadError::FileNotFound,
				FString::Printf(TEXT("The mesh file does not exist: %s"), *Result.ResolvedFilePath));
			return false;
		}

		return true;
	}

	FMatrix ConvertAssimpMatrix(const aiMatrix4x4& Matrix)
	{
		FMatrix Result = FMatrix::Identity;

		// Assimp uses column-vector transforms while Unreal uses row-vector transforms.
		// Transposing here also places Assimp translation in Unreal's final matrix row.
		Result.M[0][0] = Matrix.a1;
		Result.M[0][1] = Matrix.b1;
		Result.M[0][2] = Matrix.c1;
		Result.M[0][3] = Matrix.d1;
		Result.M[1][0] = Matrix.a2;
		Result.M[1][1] = Matrix.b2;
		Result.M[1][2] = Matrix.c2;
		Result.M[1][3] = Matrix.d2;
		Result.M[2][0] = Matrix.a3;
		Result.M[2][1] = Matrix.b3;
		Result.M[2][2] = Matrix.c3;
		Result.M[2][3] = Matrix.d3;
		Result.M[3][0] = Matrix.a4;
		Result.M[3][1] = Matrix.b4;
		Result.M[3][2] = Matrix.c4;
		Result.M[3][3] = Matrix.d4;

		return Result;
	}

	FString ConvertAssimpString(const aiString& String)
	{
		return FString(UTF8_TO_TCHAR(String.C_Str()));
	}

	bool AppendMesh(
		const aiMesh& Mesh,
		const uint32 SourceMeshIndex,
		const aiNode& Node,
		const aiMatrix4x4& GlobalTransform,
		FVTXRuntimeMeshLoadResult& Result)
	{
		if (Mesh.mNumVertices > static_cast<uint32>(MAX_int32))
		{
			SetFailure(
				Result,
				EVTXRuntimeMeshLoadError::MeshDataTooLarge,
				FString::Printf(TEXT("Mesh %u contains too many vertices for Unreal arrays."), SourceMeshIndex));
			return false;
		}

		if (Mesh.mNumVertices == 0)
		{
			return true;
		}

		if (Mesh.mVertices == nullptr)
		{
			SetFailure(
				Result,
				EVTXRuntimeMeshLoadError::InvalidMeshData,
				FString::Printf(TEXT("Mesh %u reports vertices but has no vertex array."), SourceMeshIndex));
			return false;
		}

		FVTXRuntimeMeshData MeshData;
		MeshData.SourceMeshIndex = static_cast<int32>(SourceMeshIndex);
		MeshData.MeshName = ConvertAssimpString(Mesh.mName);
		MeshData.NodeName = ConvertAssimpString(Node.mName);
		MeshData.NodeTransform = FTransform(ConvertAssimpMatrix(GlobalTransform));
		if (MeshData.NodeTransform.ContainsNaN())
		{
			SetFailure(
				Result,
				EVTXRuntimeMeshLoadError::InvalidMeshData,
				FString::Printf(TEXT("Mesh %u has an invalid accumulated node transform."), SourceMeshIndex));
			return false;
		}

		if (MeshData.MeshName.IsEmpty())
		{
			MeshData.MeshName = FString::Printf(TEXT("Mesh_%u"), SourceMeshIndex);
		}

		const int32 VertexCount = static_cast<int32>(Mesh.mNumVertices);
		MeshData.Vertices.SetNumUninitialized(VertexCount);
		MeshData.Normals.SetNumUninitialized(VertexCount);
		MeshData.UV0.SetNumUninitialized(VertexCount);
		MeshData.VertexColors.SetNumUninitialized(VertexCount);
		MeshData.Tangents.SetNumUninitialized(VertexCount);

		const bool bHasNormals = Mesh.HasNormals();
		const bool bHasUV0 = Mesh.HasTextureCoords(0);
		const bool bHasVertexColors = Mesh.HasVertexColors(0);
		const bool bHasTangents = Mesh.HasTangentsAndBitangents();

		for (int32 VertexIndex = 0; VertexIndex < VertexCount; ++VertexIndex)
		{
			const aiVector3D& SourcePosition = Mesh.mVertices[VertexIndex];
			MeshData.Vertices[VertexIndex] = FVector(SourcePosition.x, SourcePosition.y, SourcePosition.z);

			FVector Normal = FVector::ZeroVector;
			if (bHasNormals)
			{
				const aiVector3D& SourceNormal = Mesh.mNormals[VertexIndex];
				Normal = FVector(SourceNormal.x, SourceNormal.y, SourceNormal.z).GetSafeNormal();
			}
			MeshData.Normals[VertexIndex] = Normal;

			if (bHasUV0)
			{
				const aiVector3D& SourceUV = Mesh.mTextureCoords[0][VertexIndex];
				MeshData.UV0[VertexIndex] = FVector2D(SourceUV.x, SourceUV.y);
			}
			else
			{
				MeshData.UV0[VertexIndex] = FVector2D::ZeroVector;
			}

			if (bHasVertexColors)
			{
				const aiColor4D& SourceColor = Mesh.mColors[0][VertexIndex];
				MeshData.VertexColors[VertexIndex] = FLinearColor(
					SourceColor.r,
					SourceColor.g,
					SourceColor.b,
					SourceColor.a);
			}
			else
			{
				MeshData.VertexColors[VertexIndex] = FLinearColor::White;
			}

			if (bHasTangents)
			{
				const aiVector3D& SourceTangent = Mesh.mTangents[VertexIndex];
				const aiVector3D& SourceBitangent = Mesh.mBitangents[VertexIndex];
				const FVector Tangent = FVector(SourceTangent.x, SourceTangent.y, SourceTangent.z).GetSafeNormal();
				const FVector Bitangent = FVector(SourceBitangent.x, SourceBitangent.y, SourceBitangent.z).GetSafeNormal();
				const bool bFlipTangentY = FVector::DotProduct(FVector::CrossProduct(Normal, Tangent), Bitangent) < 0.0;
				MeshData.Tangents[VertexIndex] = FProcMeshTangent(Tangent, bFlipTangentY);
			}
			else
			{
				MeshData.Tangents[VertexIndex] = FProcMeshTangent();
			}
		}

		if (Mesh.mNumFaces > static_cast<uint32>(MAX_int32 / 3))
		{
			SetFailure(
				Result,
				EVTXRuntimeMeshLoadError::MeshDataTooLarge,
				FString::Printf(TEXT("Mesh %u contains too many faces for Unreal arrays."), SourceMeshIndex));
			return false;
		}

		MeshData.Triangles.Reserve(static_cast<int32>(Mesh.mNumFaces) * 3);

		if (Mesh.mNumFaces > 0 && Mesh.mFaces == nullptr)
		{
			SetFailure(
				Result,
				EVTXRuntimeMeshLoadError::InvalidMeshData,
				FString::Printf(TEXT("Mesh %u reports faces but has no face array."), SourceMeshIndex));
			return false;
		}

		for (uint32 FaceIndex = 0; FaceIndex < Mesh.mNumFaces; ++FaceIndex)
		{
			const aiFace& Face = Mesh.mFaces[FaceIndex];
			if (Face.mNumIndices != 3 || Face.mIndices == nullptr)
			{
				continue;
			}

			for (uint32 IndexOffset = 0; IndexOffset < 3; ++IndexOffset)
			{
				const uint32 SourceIndex = Face.mIndices[IndexOffset];
				if (SourceIndex >= Mesh.mNumVertices || SourceIndex > static_cast<uint32>(MAX_int32))
				{
					SetFailure(
						Result,
						EVTXRuntimeMeshLoadError::InvalidMeshData,
						FString::Printf(
							TEXT("Mesh %u face %u references invalid vertex index %u."),
							SourceMeshIndex,
							FaceIndex,
							SourceIndex));
					return false;
				}

				MeshData.Triangles.Add(static_cast<int32>(SourceIndex));
			}
		}

		if (!MeshData.Triangles.IsEmpty())
		{
			Result.Meshes.Add(MoveTemp(MeshData));
		}

		return true;
	}

	bool AppendNodeMeshes(
		const aiScene& Scene,
		const aiNode& Node,
		const aiMatrix4x4& ParentTransform,
		FVTXRuntimeMeshLoadResult& Result)
	{
		const aiMatrix4x4 GlobalTransform = ParentTransform * Node.mTransformation;

		if (Node.mNumMeshes > 0 && Node.mMeshes == nullptr)
		{
			SetFailure(Result, EVTXRuntimeMeshLoadError::InvalidScene, TEXT("A scene node has mesh references but no mesh index array."));
			return false;
		}

		for (uint32 NodeMeshIndex = 0; NodeMeshIndex < Node.mNumMeshes; ++NodeMeshIndex)
		{
			const uint32 SourceMeshIndex = Node.mMeshes[NodeMeshIndex];
			if (SourceMeshIndex >= Scene.mNumMeshes || Scene.mMeshes == nullptr || Scene.mMeshes[SourceMeshIndex] == nullptr)
			{
				SetFailure(
					Result,
					EVTXRuntimeMeshLoadError::InvalidScene,
					FString::Printf(TEXT("A scene node references invalid mesh index %u."), SourceMeshIndex));
				return false;
			}

			if (!AppendMesh(*Scene.mMeshes[SourceMeshIndex], SourceMeshIndex, Node, GlobalTransform, Result))
			{
				return false;
			}
		}

		if (Node.mNumChildren > 0 && Node.mChildren == nullptr)
		{
			SetFailure(Result, EVTXRuntimeMeshLoadError::InvalidScene, TEXT("A scene node has children but no child array."));
			return false;
		}

		for (uint32 ChildIndex = 0; ChildIndex < Node.mNumChildren; ++ChildIndex)
		{
			if (Node.mChildren[ChildIndex] == nullptr)
			{
				SetFailure(Result, EVTXRuntimeMeshLoadError::InvalidScene, TEXT("A scene node contains a null child."));
				return false;
			}

			if (!AppendNodeMeshes(Scene, *Node.mChildren[ChildIndex], GlobalTransform, Result))
			{
				return false;
			}
		}

		return true;
	}
}

FVTXRuntimeMeshLoadResult FVTXRuntimeMeshImporter::LoadMesh(
	const FString& FilePath,
	const EVTXRuntimeMeshPathType PathType)
{
	FVTXRuntimeMeshLoadResult Result;
	if (!ResolveFilePath(FilePath, PathType, Result))
	{
		return Result;
	}

	FVTXAssimpApi& AssimpApi = FVTXAssimpApi::Get();
	FScopeLock UsageLock(&AssimpApi.GetUsageMutex());

	EVTXRuntimeMeshLoadError LoadError = EVTXRuntimeMeshLoadError::None;
	FString LoadErrorMessage;
	if (!AssimpApi.EnsureLoaded(LoadError, LoadErrorMessage))
	{
		SetFailure(Result, LoadError, MoveTemp(LoadErrorMessage));
		return Result;
	}

	constexpr uint32 PostProcessFlags =
		aiProcess_Triangulate
		| aiProcess_ConvertToLeftHanded
		| aiProcess_CalcTangentSpace
		| aiProcess_GenSmoothNormals
		| aiProcess_OptimizeMeshes
		| aiProcess_SortByPType
		| aiProcess_ValidateDataStructure
		| aiProcess_FindInvalidData;

	const FTCHARToUTF8 Utf8Path(*Result.ResolvedFilePath);
	const aiScene* Scene = AssimpApi.ImportFile(Utf8Path.Get(), PostProcessFlags);
	if (Scene == nullptr)
	{
		SetFailure(
			Result,
			EVTXRuntimeMeshLoadError::ImportFailed,
			FString::Printf(TEXT("Assimp could not import '%s': %s"), *Result.ResolvedFilePath, *AssimpApi.GetLastError()));
		return Result;
	}

	if (Scene->mRootNode == nullptr || (Scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) != 0)
	{
		SetFailure(Result, EVTXRuntimeMeshLoadError::InvalidScene, TEXT("Assimp returned an incomplete scene or a scene without a root node."));
		AssimpApi.ReleaseImport(Scene);
		return Result;
	}

	const aiMatrix4x4 IdentityTransform;
	const bool bConverted = AppendNodeMeshes(*Scene, *Scene->mRootNode, IdentityTransform, Result);
	AssimpApi.ReleaseImport(Scene);

	if (!bConverted)
	{
		Result.Meshes.Reset();
		Result.NumMeshes = 0;
		return Result;
	}

	if (Result.Meshes.IsEmpty())
	{
		SetFailure(Result, EVTXRuntimeMeshLoadError::NoStaticMeshGeometry, TEXT("The file contains no triangle-based static mesh geometry."));
		return Result;
	}

	Result.bSuccess = true;
	Result.ErrorCode = EVTXRuntimeMeshLoadError::None;
	Result.ErrorMessage.Reset();
	Result.NumMeshes = Result.Meshes.Num();

	UE_LOG(
		LogVTXRuntimeMeshLoader,
		Verbose,
		TEXT("Loaded %d runtime meshes from %s"),
		Result.NumMeshes,
		*Result.ResolvedFilePath);

	return Result;
}

bool FVTXRuntimeMeshImporter::GetSupportedFileExtensions(
	TArray<FString>& Extensions,
	EVTXRuntimeMeshLoadError& ErrorCode,
	FString& ErrorMessage)
{
	Extensions.Reset();

	FString ExtensionList;
	if (!FVTXAssimpApi::Get().QueryExtensionList(ExtensionList, ErrorCode, ErrorMessage))
	{
		return false;
	}

	TArray<FString> RawExtensions;
	ExtensionList.ParseIntoArray(RawExtensions, TEXT(";"), true);
	for (FString& Extension : RawExtensions)
	{
		Extension.TrimStartAndEndInline();
		Extension.RemoveFromStart(TEXT("*."));
		Extension.RemoveFromStart(TEXT("."));
		Extension.ToLowerInline();

		if (!Extension.IsEmpty())
		{
			Extensions.AddUnique(MoveTemp(Extension));
		}
	}

	Extensions.Sort();
	ErrorCode = EVTXRuntimeMeshLoadError::None;
	ErrorMessage.Reset();
	return true;
}

bool FVTXRuntimeMeshImporter::GetAssimpVersion(
	FString& Version,
	EVTXRuntimeMeshLoadError& ErrorCode,
	FString& ErrorMessage)
{
	uint32 Major = 0;
	uint32 Minor = 0;
	uint32 Patch = 0;
	if (!FVTXAssimpApi::Get().QueryVersion(Major, Minor, Patch, ErrorCode, ErrorMessage))
	{
		Version.Reset();
		return false;
	}

	Version = FString::Printf(TEXT("%u.%u.%u"), Major, Minor, Patch);
	ErrorCode = EVTXRuntimeMeshLoadError::None;
	ErrorMessage.Reset();
	return true;
}
