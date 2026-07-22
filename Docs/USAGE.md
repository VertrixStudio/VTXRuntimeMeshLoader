# VTX Runtime Mesh Loader — Blueprint Usage Guide

This guide explains how to load external static geometry at runtime and use the returned arrays with Unreal Engine's `ProceduralMeshComponent`.

## Requirements

- Windows 64-bit
- Unreal Engine 5.3–5.8
- The engine `ProceduralMeshComponent` plugin enabled
- VTX Runtime Mesh Loader installed under the project's `Plugins` directory
- Assimp 6.0.5 files included with the plugin

The plugin loads static geometry only. It does not import materials, textures, bones, skeletal skinning, morph targets, or animations, and it does not create actors or procedural mesh components automatically.

## Installation

Copy or clone the plugin so the descriptor is located at:

```text
<Project>/Plugins/VTXRuntimeMeshLoader/VTXRuntimeMeshLoader.uplugin
```

Open the project and enable both `VTXRuntimeMeshLoader` and `ProceduralMeshComponent` if Unreal Engine asks for confirmation. A source build of the plugin is compiled for the Unreal Engine version used by the project.

## Path types

Every loading node accepts a `Path Type`.

### Absolute Path

Use a fully qualified Windows path:

```text
D:/RuntimeModels/Example/model.obj
```

Forward slashes are recommended in Blueprint strings, although normalized Windows paths are also accepted.

### Relative to Content

The path is resolved beneath the current project's `Content` directory:

```text
RuntimeModels/Example/model.obj
```

For a project located at `D:/MyProject`, the example resolves to:

```text
D:/MyProject/Content/RuntimeModels/Example/model.obj
```

Do not use Unreal asset references such as `/Game/RuntimeModels/model`. These nodes load ordinary files from the filesystem, not Unreal assets. Relative paths that escape the `Content` directory with `..` are rejected.

## Load one file asynchronously

`Load Runtime Mesh Async` is the recommended node for runtime gameplay.

1. Add `Load Runtime Mesh Async` to the Blueprint graph.
2. Set `File Path` and `Path Type`.
3. Handle `On File Loaded` and `On File Failed`.
4. On success, break `VTXRuntimeMeshLoadResult` and iterate its `Meshes` array.
5. Create one procedural mesh section for every array element.

File IO, Assimp parsing, and geometry conversion run on a worker thread. The completion events return to the game thread, where it is safe to work with actors and components.

<!-- Screenshot placeholder: Images/load-runtime-mesh-async.png -->
<!-- Add later: ![Load Runtime Mesh Async](Images/load-runtime-mesh-async.png) -->

### Async result events

- `On File Loaded`: `Result.Success` is true and `Result.Meshes` contains the imported geometry.
- `On File Failed`: inspect `Result.Error Code`, `Result.Error Message`, and `Result.Resolved File Path`.

The async node also exposes `Runtime Mesh Load Action`. Directly using the node's execution outputs is simplest. When manually using `Bind Event`, connect this exposed action object to the bind node's `Target`; an actor's `Self` is not a valid target.

## Load one file synchronously

`Load Runtime Mesh Sync` returns `VTXRuntimeMeshLoadResult` directly, but blocks the calling thread until loading and conversion finish.

Use it for small files, debugging, or tools where blocking is explicitly acceptable. Avoid calling it on the gameplay thread for large models because it can freeze the frame.

<!-- Screenshot placeholder: Images/load-runtime-mesh-sync.png -->
<!-- Add later: ![Load Runtime Mesh Sync](Images/load-runtime-mesh-sync.png) -->

## Create procedural mesh sections

The loader returns arrays but deliberately does not create a `ProceduralMeshComponent`.

For an actor that already contains one `ProceduralMeshComponent`:

1. Break `VTXRuntimeMeshLoadResult`.
2. Run a `For Each Loop` over `Meshes`.
3. Break each `VTXRuntimeMeshData`.
4. Call `Create Mesh Section` on the component. Its vertex-color input accepts the returned `LinearColor` array.
5. Connect the loop `Array Index` to `Section Index`.
6. Connect `Vertices`, `Triangles`, `Normals`, `UV0`, `Vertex Colors`, and `Tangents` to the matching pins.
7. Leave `Create Collision` disabled during bulk loading unless runtime collision is required.
8. Assign materials separately with `Set Material`, using the same section index when needed.

Optional vertex arrays are expanded to the vertex count. Missing source data uses zero UVs, white vertex colors, and default tangents.

<!-- Screenshot placeholder: Images/create-mesh-sections.png -->
<!-- Add later: ![Create procedural mesh sections](Images/create-mesh-sections.png) -->

### One source file containing multiple meshes

`Result.Meshes` may contain multiple elements even when only one OBJ, FBX, or other source file was loaded. Create a separate section for each element, or create separate components when the source node hierarchy must remain independently transformable.

## Node transforms

Each `VTXRuntimeMeshData` includes the accumulated `Node Transform` for the scene node that references the mesh. Vertices, normals, and tangents remain in mesh-local space.

Choose one of these approaches:

- Create a separate procedural mesh component or actor for the mesh and apply `Node Transform` to that object.
- Bake the transform into the geometry before combining meshes.
- Ignore the transform only when the source format has no meaningful node transform or identity is intentionally desired.

A single `ProceduralMeshComponent` cannot apply a different component transform to each section. If several returned meshes have different node transforms, putting them into sections of one component without baking those transforms can place them incorrectly.

<!-- Screenshot placeholder: Images/apply-node-transform.png -->
<!-- Add later: ![Apply the returned node transform](Images/apply-node-transform.png) -->

## Load a directory asynchronously

Use `Load Runtime Mesh Directory Async` when the number of files is unknown or when many files must be loaded without parsing all of them on the game thread.

Directory scanning, file IO, Assimp parsing, and geometry conversion run on a worker thread. Completed file results are dispatched to Blueprint over multiple game frames.

<!-- Screenshot placeholder: Images/load-runtime-mesh-directory-async.png -->
<!-- Add later: ![Load Runtime Mesh Directory Async](Images/load-runtime-mesh-directory-async.png) -->

### Inputs

- `Directory Path`: absolute or Content-relative directory.
- `Path Type`: controls how the directory is resolved.
- `Recursive`: when enabled, also scans matching files in subdirectories.
- `File Extension Filters`: an array such as `obj`, `fbx`, and `stl`. `.obj` and `*.obj` are also accepted. Matching is case-insensitive and duplicate entries are ignored. Leave the array empty to accept every format reported by the loaded Assimp library.
- `Max Files Per Frame`: maximum number of per-file callbacks dispatched in one game frame. Keep the default value of `1` when callbacks create actors or mesh sections.
- `Game Thread Time Budget Ms`: stops dispatching more callbacks after the current frame's time budget is reached. A callback that has already started cannot be interrupted.

Use `Get Supported File Extensions` when UI or validation needs the exact importer extensions enabled in the current Assimp DLL. Do not rely on a hard-coded format list.

### Events

- `On Directory File Loaded`: emitted once for every successfully imported file. Read `File Result`, spawn or reuse an actor, and create its sections here.
- `On Directory File Failed`: reports an individual file failure without stopping the remaining files. Read `File Result.Load Result` for the detailed error.
- `On Directory Completed`: emitted after all per-file events. Read `Directory Result` for totals. The summary can report `Some Files Failed` when at least one file failed.
- `On Directory Failed`: a fatal directory-level failure such as an invalid path, unsupported extension filter, or no matching supported files.

All four outputs share the same two data pins because Unreal async action outputs require a common delegate signature. `File Result` is meaningful for the two per-file events; `Directory Result` is meaningful for the two terminal events.

The node exposes `Runtime Mesh Directory Load Action` for manual delegate binding. Connect that proxy object—not actor `Self`—to the `Target` of matching `Bind Event` nodes.

### Recommended directory Blueprint flow

```text
Load Runtime Mesh Directory Async
  On Directory File Loaded
    -> Spawn or select one actor for File Result
    -> For Each File Result.Load Result.Meshes
    -> Create Mesh Section

  On Directory File Failed
    -> Log File Result.Load Result.Error Message

  On Directory Completed
    -> Read succeeded and failed counts

  On Directory Failed
    -> Log Directory Result.Error Message
```

Do not wait for `On Directory Completed` and then create every actor in one Blueprint `For Loop`; that recreates the large single-frame spike that the streaming callbacks are designed to avoid.

## Returned data

### VTXRuntimeMeshLoadResult

- `Success`
- `Error Code`
- `Error Message`
- `Resolved File Path`
- `Num Meshes`
- `Meshes`

### VTXRuntimeMeshData

- `Mesh Name`
- `Node Name`
- `Source Mesh Index`
- `Vertices`
- `Triangles`
- `Normals`
- `UV0`
- `Vertex Colors`
- `Tangents`
- `Node Transform`

### VTXRuntimeMeshDirectoryFileResult

- `File Index` (zero-based)
- `Total Files`
- `File Path`
- `Load Result`

### VTXRuntimeMeshDirectoryLoadResult

- `Success`
- `Error Code`
- `Error Message`
- `Resolved Directory Path`
- `Num Files Found`
- `Num Files Succeeded`
- `Num Files Failed`

## Error handling

Always use both `Error Code` and `Error Message`. The code is suitable for Blueprint branching, while the message contains the resolved path or Assimp diagnostic details needed for logs.

Common errors include:

| Error code | Typical cause |
|---|---|
| `Empty File Path` / `Empty Directory Path` | The input path is blank. |
| `Invalid File Path` / `Invalid Directory Path` | An absolute path was required but a relative path was supplied. |
| `Path Escapes Content Directory` | A Content-relative path resolved outside the project `Content` directory. |
| `File Not Found` / `Directory Not Found` | The resolved filesystem path does not exist. |
| `Unsupported File Extension` | A directory filter is not reported by the active Assimp importers. |
| `No Supported Files` | The directory contains no matching supported files. |
| `Assimp Library Not Found` / `Assimp Library Load Failed` | The required Win64 DLL is missing or cannot be loaded. |
| `Assimp Version Mismatch` | The loaded Assimp version is not 6.0.5. |
| `Import Failed` | Assimp rejected or could not parse the source file. |
| `No Static Mesh Geometry` | The scene contains no usable triangle-based static geometry. |
| `Some Files Failed` | A directory load finished, but at least one individual file failed. |

<!-- Screenshot placeholder: Images/error-handling.png -->
<!-- Add later: ![Blueprint error handling](Images/error-handling.png) -->

## Performance guidance

- Prefer `Load Runtime Mesh Async` for gameplay.
- Prefer `Load Runtime Mesh Directory Async` for an unknown or large number of files.
- Keep `Max Files Per Frame` at `1` when each callback creates an actor or procedural section.
- Keep collision disabled during bulk creation unless it is required immediately.
- Actor spawning and `Create Mesh Section` must run on the game thread even though parsing is asynchronous.
- `Game Thread Time Budget Ms` can postpone later callbacks, but it cannot interrupt one expensive actor spawn or section creation already in progress.
- A single very large mesh can still cause a frame spike while Unreal creates its procedural section. Consider splitting source geometry or creating it over a loading screen when necessary.

## Adding the screenshots

Place screenshots under `Docs/Images` using the filenames listed in the placeholder comments, then replace each commented Markdown image line with an active line. For example:

```markdown
![Load Runtime Mesh Async](Images/load-runtime-mesh-async.png)
```

Recommended filenames:

```text
load-runtime-mesh-async.png
load-runtime-mesh-sync.png
create-mesh-sections.png
apply-node-transform.png
load-runtime-mesh-directory-async.png
error-handling.png
```

Crop screenshots to the relevant Blueprint nodes, keep pin labels readable, and avoid including private filesystem paths or unrelated Editor panels.
