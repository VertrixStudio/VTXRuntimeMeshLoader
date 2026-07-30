# VTX Runtime Mesh Loader — Blueprint Usage Guide

**English** | [简体中文](USAGE.zh-CN.md)

This guide explains how to load external static model files at runtime and pass the returned geometry arrays to Unreal Engine's `ProceduralMeshComponent`.

## Requirements

- Windows 64-bit
- Unreal Engine 5.3–5.8
- The engine `ProceduralMeshComponent` plugin enabled
- VTX Runtime Mesh Loader installed under the project's `Plugins` directory
- The Assimp 6.0.5 runtime library and headers included with the plugin

The plugin loads static geometry only. It does not import materials, textures, bones, skinning, morph targets, or animations, and it does not automatically create actors or `ProceduralMeshComponent` instances.

## Installation

Copy or clone the plugin so that its descriptor is located at:

```text
<Project>/Plugins/VTXRuntimeMeshLoader/VTXRuntimeMeshLoader.uplugin
```

Open the project. If Unreal Engine asks you to enable plugins, enable both `VTXRuntimeMeshLoader` and `ProceduralMeshComponent`. The source plugin is compiled for the Unreal Engine version used by the project.

## Path Types

Every loading node provides a `Path Type` input.

### Absolute Path

Enter a fully qualified Windows file path, for example:

```text
D:/RuntimeModels/Example/model.obj
```

Forward slashes are recommended in Blueprint strings. Normalized Windows paths using backslashes are also accepted.

### Relative to Content

Enter a path relative to the current project's `Content` directory, for example:

```text
RuntimeModels/Example/model.obj
```

For a project located at `D:/MyProject`, the example resolves to:

```text
D:/MyProject/Content/RuntimeModels/Example/model.obj
```

Do not use Unreal asset references such as `/Game/RuntimeModels/model`. The plugin reads ordinary files from the filesystem, not Unreal assets. A relative path that uses `..` to escape the project's `Content` directory is rejected.

## Load a Single File Asynchronously

`Load Runtime Mesh Async` is recommended for runtime gameplay.

1. Add `Load Runtime Mesh Async` to the Blueprint graph.
2. Set `File Path` and `Path Type`.
3. Handle both `On File Loaded` and `On File Failed`.
4. On success, break `VTXRuntimeMeshLoadResult` and iterate over its `Meshes` array.
5. Create one procedural mesh section for each array element.

File reading, Assimp parsing, and geometry conversion run on the thread pool. Completion events return to the game thread, where actors and components can be accessed safely.

![Load Runtime Mesh Async node](Images/load-runtime-mesh-async.png)

*`Load Runtime Mesh Async` provides separate success and failure execution outputs and returns the complete load result through `Result`.*

### Async Result Events

- `On File Loaded`: `Result.Success` is true and `Result.Meshes` contains the imported geometry.
- `On File Failed`: inspect `Result.Error Code`, `Result.Error Message`, and `Result.Resolved File Path` to diagnose the failure.

The async node also exposes a `Runtime Mesh Load Action` proxy object. Using the node's execution outputs directly is the simplest approach. If manual `Bind Event` nodes are required, connect this proxy object to the bind node's `Target`; an actor's `Self` is not a valid target.

## Load a Single File Synchronously

`Load Runtime Mesh Sync` returns `VTXRuntimeMeshLoadResult` directly, but blocks the calling thread until reading and conversion are complete.

The synchronous interface is suitable for small files, debugging tools, or workflows where blocking is explicitly acceptable. Avoid using it for large models during normal gameplay because it can cause a noticeable frame hitch.

![Load Runtime Mesh Sync node](Images/load-runtime-mesh-sync.png)

*`Load Runtime Mesh Sync` waits for loading to finish and returns the result directly through `Return Value`.*

## Create Procedural Mesh Sections

The plugin returns geometry arrays and deliberately does not create a `ProceduralMeshComponent`.

If an actor already contains one `ProceduralMeshComponent`, create sections as follows:

1. Break `VTXRuntimeMeshLoadResult`.
2. Use a `For Each Loop` to iterate over `Meshes`.
3. Break each `VTXRuntimeMeshData`.
4. Call `Create Mesh Section` on the component. Its vertex-color input accepts the returned `LinearColor` array.
5. Connect the loop's `Array Index` to `Section Index`.
6. Connect `Vertices`, `Triangles`, `Normals`, `UV0`, `Vertex Colors`, and `Tangents` to the matching pins.
7. During bulk loading, keep `Create Collision` disabled unless runtime collision is immediately required.
8. The plugin does not import materials. Assign them separately with `Set Material`, using the corresponding section index.

Optional per-vertex arrays are always expanded to match the vertex count. When source data is missing, the plugin supplies zero UVs, white vertex colors, and default tangents.

### One Source File Containing Multiple Meshes

`Result.Meshes` may contain multiple elements even when only one OBJ, FBX, or other source file is loaded. Each element can become an independent section. If the source node hierarchy must retain independently transformable meshes, create separate components or actors instead.

## Node Transforms

Each `VTXRuntimeMeshData` contains the accumulated `Node Transform` of the scene node that references the mesh. Returned vertices, normals, and tangents remain in mesh-local space.

Choose one of the following approaches:

- Create a separate procedural mesh component or actor for each mesh and apply `Node Transform` to that object.
- Bake the transform into the geometry before combining multiple meshes.
- Ignore `Node Transform` only when the source has no meaningful node transform or identity is intentionally desired.

A single `ProceduralMeshComponent` cannot apply a different component transform to each section. If returned meshes have different node transforms and are placed into one component without baking those transforms, their location, rotation, or scale may be incorrect.

## Load a Directory Asynchronously

Use `Load Runtime Mesh Directory Async` when the number of files is unknown or a directory contains many models.

Directory scanning, file reading, Assimp parsing, and geometry conversion run on the thread pool. Completed file results are dispatched to Blueprint over multiple game frames so that every file is not processed in the same frame.

![Load Runtime Mesh Directory Async node](Images/load-runtime-mesh-directory-async.png)

*The directory async node supports recursive scanning, multiple extension filters, a per-frame file limit, and a game-thread time budget.*

### Inputs

- `Directory Path`: an absolute directory path or a directory relative to the project's Content directory.
- `Path Type`: controls how the directory path is resolved.
- `Recursive`: when enabled, matching files in subdirectories are also scanned.
- `File Extension Filters`: an array of extensions such as `obj`, `fbx`, and `stl`. `.obj` and `*.obj` are also accepted. Matching is case-insensitive and duplicate entries are ignored. Leave the array empty to accept every format reported by the active Assimp library.
- `Max Files Per Frame`: the maximum number of per-file result callbacks dispatched in one game frame. Keep the default value of `1` when callbacks create actors or mesh sections.
- `Game Thread Time Budget Ms`: stops dispatching further callbacks after the current frame reaches its game-thread time budget. A callback already in progress cannot be interrupted.

Use `Get Supported File Extensions` when UI or validation code needs the exact formats enabled by the current Assimp DLL. Do not maintain a hard-coded format list.

### Output Events

- `On Directory File Loaded`: emitted once for every successfully imported file. Read `File Result`, create or reuse an actor, and create the file's mesh sections here.
- `On Directory File Failed`: reports an individual file failure without stopping the remaining files. Detailed errors are available in `File Result.Load Result`.
- `On Directory Completed`: emitted after all per-file events have been dispatched. Read `Directory Result` for the total, successful, and failed file counts. The summary may report `Some Files Failed` if at least one file failed.
- `On Directory Failed`: reports a fatal directory-level error, such as an invalid path, an unsupported extension filter, or no matching supported files.

Because Unreal async action outputs must use the same delegate signature, all four events expose both `File Result` and `Directory Result`:

- The two per-file events use `File Result`.
- The two terminal directory events use `Directory Result`.
- The other result pin is intentionally empty for that event.

The node also exposes a `Runtime Mesh Directory Load Action` proxy object. When binding delegates manually, connect this proxy object to the matching `Bind Event` node's `Target`; do not connect the actor's `Self`.

### Recommended Directory Blueprint Flow

```text
Load Runtime Mesh Directory Async
  On Directory File Loaded
    -> Create or select an actor for File Result
    -> Iterate over File Result.Load Result.Meshes
    -> Create Mesh Section

  On Directory File Failed
    -> Log File Result.Load Result.Error Message

  On Directory Completed
    -> Read the succeeded and failed counts

  On Directory Failed
    -> Log Directory Result.Error Message
```

Do not wait for `On Directory Completed` and then create every actor in a regular Blueprint `For Loop` during the same frame. Doing so recreates the single-frame hitch that the directory async interface is designed to avoid.

## Returned Data

### VTXRuntimeMeshLoadResult

- `Success`: whether the file load succeeded.
- `Error Code`: the structured error code.
- `Error Message`: detailed error text.
- `Resolved File Path`: the normalized final file path.
- `Num Meshes`: the number of returned meshes.
- `Meshes`: the geometry-data array.

### VTXRuntimeMeshData

- `Mesh Name`: the source mesh name.
- `Node Name`: the name of the node referencing the mesh.
- `Source Mesh Index`: the source mesh index in the Assimp scene.
- `Vertices`: vertex positions.
- `Triangles`: triangle indices.
- `Normals`: vertex normals.
- `UV0`: the first UV channel.
- `Vertex Colors`: linear vertex colors.
- `Tangents`: vertex tangents.
- `Node Transform`: the accumulated transform from the scene root to the current node.

### VTXRuntimeMeshDirectoryFileResult

- `File Index`: the zero-based file index.
- `Total Files`: the number of files found during this scan.
- `File Path`: the current file path.
- `Load Result`: the complete result for the current file.

### VTXRuntimeMeshDirectoryLoadResult

- `Success`: whether the directory operation completed without any file failures.
- `Error Code`: a directory-level or summary error code.
- `Error Message`: detailed error text.
- `Resolved Directory Path`: the normalized final directory path.
- `Num Files Found`: the number of files found.
- `Num Files Succeeded`: the number of successfully loaded files.
- `Num Files Failed`: the number of failed files.

## Error Handling

Use both `Error Code` and `Error Message`. The error code is suitable for Blueprint branching, while the message contains the resolved path or Assimp diagnostics needed for logs.

Common errors include:

| Error Code | Typical Cause |
|---|---|
| `Empty File Path` / `Empty Directory Path` | The input path is empty. |
| `Invalid File Path` / `Invalid Directory Path` | An absolute path was required, but a relative path was supplied. |
| `Path Escapes Content Directory` | A Content-relative path resolved outside the project's `Content` directory. |
| `File Not Found` / `Directory Not Found` | The resolved file or directory does not exist. |
| `Unsupported File Extension` | A directory filter contains an extension not supported by the active Assimp importers. |
| `No Supported Files` | The directory contains no matching supported model files. |
| `Assimp Library Not Found` / `Assimp Library Load Failed` | The Win64 Assimp DLL is missing or cannot be loaded. |
| `Assimp Version Mismatch` | The loaded Assimp version is not 6.0.5. |
| `Import Failed` | Assimp could not recognize, parse, or read the source file. |
| `No Static Mesh Geometry` | The scene contains no usable triangle-based static geometry. |
| `Some Files Failed` | The directory operation completed, but at least one file failed. |

![Break VTXRuntimeMeshLoadResult](Images/error-handling.png)

*Breaking the load result exposes the success state, error code, detailed error text, resolved file path, and returned mesh array.*

## Performance Guidance

- Prefer `Load Runtime Mesh Async` during gameplay.
- Prefer `Load Runtime Mesh Directory Async` when the file count is unknown or large.
- Keep `Max Files Per Frame` at `1` when each file callback creates an actor or procedural mesh section.
- Keep collision disabled during bulk creation and generate it separately only when required.
- Actor creation and `Create Mesh Section` must run on the game thread even though parsing is asynchronous.
- `Game Thread Time Budget Ms` can defer later callbacks, but it cannot interrupt actor or section creation that has already started.
- A single very large mesh can still cause a frame hitch while Unreal creates its procedural mesh section. Split the source model or create it during a loading screen when necessary.
