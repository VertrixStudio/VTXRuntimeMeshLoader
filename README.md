# VTX Runtime Mesh Loader

VTX Runtime Mesh Loader imports triangle-based static mesh geometry from external files at runtime on Win64. It targets Unreal Engine 5.3 through 5.8 and uses the official Assimp 6.0.5 Win64 DLL.

## Requirements

- Windows 64-bit
- Unreal Engine 5.3–5.8
- The engine `ProceduralMeshComponent` plugin enabled

## Installation

Copy or clone this repository to:

```text
<Project>/Plugins/VTXRuntimeMeshLoader
```

The final descriptor path must be `<Project>/Plugins/VTXRuntimeMeshLoader/VTXRuntimeMeshLoader.uplugin`. Open the project and compile the source plugin for the Unreal Engine version used by that project.

## Documentation

- [Blueprint Usage Guide (English)](Docs/USAGE.md)
- [蓝图使用指南（简体中文）](Docs/USAGE.zh-CN.md)

The guides include path examples, Blueprint flows, directory-loading settings, error handling, performance guidance, and annotated Blueprint screenshots.

## Blueprint API

- `Load Runtime Mesh Async` performs file IO, Assimp import, and geometry conversion on the thread pool. `On File Loaded` and `On File Failed` execute on the game thread.
- `Load Runtime Mesh Directory Async` scans and imports a directory on the thread pool, then streams completed files to Blueprint over multiple game frames. `File Extension Filters` is an array: use values such as `obj`, `fbx`, and `stl`; leave the array empty to accept every importer currently reported by Assimp. Entries may also use `.obj` or `*.obj`, matching is case-insensitive, and duplicate entries are ignored.
- `Load Runtime Mesh Sync` exposes the same loader for callers that explicitly want blocking behavior.
- `Get Supported File Extensions` asks the loaded Assimp DLL for its enabled importers. The plugin does not maintain a hard-coded format list.
- `Get Assimp Version` returns the dynamically loaded Assimp version. The plugin rejects any version other than 6.0.5.

## Paths

- `Absolute Path` requires a fully qualified file path.
- `Relative to Content` resolves beneath the current project's `Content` directory and rejects paths that escape that directory.

## Returned geometry

Each `FVTXRuntimeMeshData` contains vertices, triangle indices, normals, UV0, vertex colors, tangents, and the accumulated transform of the scene node that references the mesh.

Vertices, normals, and tangents remain in mesh-local space. Apply `NodeTransform` to the component that represents that mesh, or bake it into the geometry before combining several returned meshes into one component. Optional per-vertex arrays are always expanded to match the vertex count, using zero UVs, white vertex colors, and default tangents where source data is absent.

The plugin does not create a `UProceduralMeshComponent`. Blueprint code can pass the returned arrays to `Create Mesh Section` and decide whether collision should be generated.

## Loading a directory without a large single-frame spike

Use `Load Runtime Mesh Directory Async` instead of synchronously enumerating files and loading them in a Blueprint `For Loop`.

- `On Directory File Loaded` is emitted once for each successful file. Spawn one actor and create its mesh sections from this event.
- `On Directory File Failed` reports an individual file error and does not stop the rest of the directory.
- `On Directory Completed` fires after all per-file events have been dispatched. Its summary reports successful and failed file counts.
- `On Directory Failed` is reserved for a directory-level failure such as an invalid directory, unsupported extension filter, or no matching files.
- `File Extension Filters` accepts any number of extensions. Every non-empty entry must be reported as supported by the loaded Assimp DLL; an empty array loads all supported mesh formats found in the directory.
- `Max Files Per Frame` defaults to `1`. Keep this value at `1` when Blueprint creates actors or procedural mesh sections in the callback.
- `Game Thread Time Budget Ms` stops further callbacks for the current frame after the budget is reached. A callback already in progress cannot be interrupted.

Directory scanning, file IO, Assimp parsing, and geometry conversion stay off the game thread. Actor spawning and `Create Mesh Section` are Unreal object/render operations and must still execute on the game thread; pacing the callbacks prevents every file from doing that work in the same frame. A single exceptionally large mesh can still cause a frame spike while its procedural section is created. Runtime collision generation is especially expensive, so leave collision disabled during bulk loading unless it is required.

All four execution outputs share the same data-pin signature because Unreal async Blueprint nodes require matching delegate signatures. Read `File Result` from `On Directory File Loaded` and `On Directory File Failed`; read `Directory Result` from `On Directory Completed` and `On Directory Failed`. The other result pin is intentionally empty for that event.

The async nodes expose their proxy objects as `Runtime Mesh Load Action` and `Runtime Mesh Directory Load Action`. Directly using the node's execution outputs remains the simplest approach. If manual `Bind Event` nodes are needed, connect their `Target` pins to the matching exposed action object; an actor `Self` is not a valid target.

Core Redirects preserve existing Blueprint references created with the earlier synchronous function, delegate-property, and delegate-signature names. After opening an older Blueprint, compile and save it once so Unreal stores the current names.

## Excluded data

Materials, textures, skeletal skinning, animations, morph targets, and runtime Unreal asset creation are intentionally outside the plugin's scope.

## Third-party layout

The Assimp SDK is stored under `Source/ThirdParty/Assimp`. Unreal Build Tool copies the Win64 DLL from `Source/ThirdParty/Assimp/bin/Win64` to `Binaries/ThirdParty/Assimp/Win64`, which is the path used by the runtime loader.

Assimp is licensed under its modified 3-clause BSD license. The required notice is retained in `Source/ThirdParty/Assimp/LICENSE`.
