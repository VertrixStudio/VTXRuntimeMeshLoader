// Copyright Vertrix Studio 2026. All Rights Reserved.

using UnrealBuildTool;
using System.IO;

public class VTXRuntimeMeshLoader : ModuleRules
{
	public VTXRuntimeMeshLoader(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		string AssimpRoot = Path.Combine(
			PluginDirectory,
			"Source",
			"ThirdParty",
			"Assimp"
		);

		PrivateIncludePaths.Add(Path.Combine(AssimpRoot, "include"));

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"ProceduralMeshComponent"
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Projects"
			}
		);

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			const string AssimpDllName = "assimp-vc143-mt.dll";

			string AssimpDllSource = Path.Combine(
				AssimpRoot,
				"bin",
				"Win64",
				AssimpDllName
			);

			string AssimpDllTarget = Path.Combine(
				"$(PluginDir)",
				"Binaries",
				"ThirdParty",
				"Assimp",
				"Win64",
				AssimpDllName
			);

			RuntimeDependencies.Add(AssimpDllTarget, AssimpDllSource);
		}
	}
}
