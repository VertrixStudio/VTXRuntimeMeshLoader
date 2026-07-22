# VTX Runtime Mesh Loader——蓝图使用指南

本文介绍如何在运行时加载外部静态模型文件，以及如何将插件返回的几何数组交给 Unreal Engine 的 `ProceduralMeshComponent` 创建网格。

## 使用要求

- Windows 64 位
- Unreal Engine 5.3–5.8
- 已启用引擎自带的 `ProceduralMeshComponent` 插件
- 已将 VTX Runtime Mesh Loader 安装到项目的 `Plugins` 目录
- 插件中包含 Assimp 6.0.5 运行库和头文件

本插件只加载静态几何数据，不导入材质、贴图、骨骼、蒙皮、变形目标或动画，也不会自动创建 Actor 或 `ProceduralMeshComponent`。

## 安装插件

复制或克隆插件后，确保插件描述文件位于：

```text
<项目目录>/Plugins/VTXRuntimeMeshLoader/VTXRuntimeMeshLoader.uplugin
```

打开项目。如果 Unreal Engine 提示启用插件，请启用 `VTXRuntimeMeshLoader` 和 `ProceduralMeshComponent`。源码插件会使用当前项目对应的 Unreal Engine 版本进行编译。

## 路径类型

所有加载节点都提供 `Path Type`（路径类型）参数。

### Absolute Path（绝对路径）

填写完整的 Windows 文件路径，例如：

```text
D:/RuntimeModels/Example/model.obj
```

蓝图字符串中建议使用正斜杠 `/`。经过规范化的 Windows 反斜杠路径也可以使用。

### Relative to Content（相对 Content 路径）

填写相对于当前项目 `Content` 目录的路径，例如：

```text
RuntimeModels/Example/model.obj
```

假设项目位于 `D:/MyProject`，以上路径最终会解析为：

```text
D:/MyProject/Content/RuntimeModels/Example/model.obj
```

不要填写 `/Game/RuntimeModels/model` 这类 Unreal 资产引用。本插件读取的是文件系统中的普通模型文件，而不是 Unreal 资产。使用 `..` 逃逸到项目 `Content` 目录外的相对路径会被拒绝。

## 异步加载单个文件

运行时加载模型时，推荐使用 `Load Runtime Mesh Async`。

1. 在蓝图中添加 `Load Runtime Mesh Async` 节点。
2. 设置 `File Path` 和 `Path Type`。
3. 分别处理 `On File Loaded` 和 `On File Failed`。
4. 加载成功后，拆分 `VTXRuntimeMeshLoadResult`，遍历其中的 `Meshes` 数组。
5. 为数组中的每个元素创建一个 Procedural Mesh Section。

文件读取、Assimp 解析和几何数据转换会在线程池中执行。完成事件会回到游戏线程，因此可以在事件中安全地操作 Actor 和组件。

<!-- 截图占位：Images/load-runtime-mesh-async.png -->
<!-- 后续添加：![异步加载单个模型](Images/load-runtime-mesh-async.png) -->

### 异步结果事件

- `On File Loaded`：`Result.Success` 为 true，`Result.Meshes` 中包含导入后的几何数据。
- `On File Failed`：读取 `Result.Error Code`、`Result.Error Message` 和 `Result.Resolved File Path` 排查问题。

异步节点还会输出 `Runtime Mesh Load Action` 代理对象。直接使用异步节点右侧的执行输出最简单；如果需要手动使用 `Bind Event`，必须把这个代理对象连接到 Bind 节点的 `Target`，不能连接 Actor 的 `Self`。

## 同步加载单个文件

`Load Runtime Mesh Sync` 会直接返回 `VTXRuntimeMeshLoadResult`，但在读取和转换全部完成之前会阻塞调用线程。

同步接口适用于小文件、调试工具或明确允许阻塞的流程。不要在正常游戏流程中用它加载大型模型，否则可能造成明显卡顿。

<!-- 截图占位：Images/load-runtime-mesh-sync.png -->
<!-- 后续添加：![同步加载单个模型](Images/load-runtime-mesh-sync.png) -->

## 创建 Procedural Mesh Section

插件只返回几何数组，不会自动创建 `ProceduralMeshComponent`。

如果 Actor 中已经添加了一个 `ProceduralMeshComponent`，可以按以下流程创建 Section：

1. 拆分 `VTXRuntimeMeshLoadResult`。
2. 使用 `For Each Loop` 遍历 `Meshes`。
3. 拆分每个 `VTXRuntimeMeshData`。
4. 对组件调用 `Create Mesh Section`。它的顶点色输入可以直接接收插件返回的 `LinearColor` 数组。
5. 将循环的 `Array Index` 连接到 `Section Index`。
6. 将 `Vertices`、`Triangles`、`Normals`、`UV0`、`Vertex Colors` 和 `Tangents` 分别连接到对应引脚。
7. 批量加载时建议关闭 `Create Collision`，除非确实需要立即生成运行时碰撞。
8. 插件不导入材质。需要材质时，请使用 `Set Material` 自行设置，并使用对应的 Section Index。

可选的逐顶点数组始终会补齐到顶点数量。源文件缺少数据时，插件会提供零 UV、白色顶点色和默认切线。

<!-- 截图占位：Images/create-mesh-sections.png -->
<!-- 后续添加：![创建 Procedural Mesh Section](Images/create-mesh-sections.png) -->

### 一个文件中包含多个 Mesh

即使只加载一个 OBJ、FBX 或其他格式文件，`Result.Meshes` 也可能包含多个元素。可以把每个元素创建为一个独立 Section；如果需要保留源文件节点层级中的独立变换，则应为不同 Mesh 创建独立的组件或 Actor。

## 节点变换

每个 `VTXRuntimeMeshData` 都包含引用该 Mesh 的场景节点累计变换 `Node Transform`。返回的顶点、法线和切线仍处于 Mesh 局部空间。

可以选择以下处理方式：

- 为每个 Mesh 创建独立的 Procedural Mesh Component 或 Actor，并把 `Node Transform` 应用到该对象。
- 在合并多个 Mesh 之前，将变换烘焙到几何数据中。
- 只有在源文件不存在有效节点变换，或者明确希望忽略变换时，才不使用 `Node Transform`。

同一个 `ProceduralMeshComponent` 不能为不同 Section 设置不同的组件变换。如果多个返回 Mesh 的节点变换不同，却没有先烘焙变换就全部放进同一个组件，它们的位置、旋转或缩放可能不正确。

<!-- 截图占位：Images/apply-node-transform.png -->
<!-- 后续添加：![应用节点变换](Images/apply-node-transform.png) -->

## 异步加载目录

当目录中的模型文件数量未知，或需要加载大量文件时，使用 `Load Runtime Mesh Directory Async`。

目录扫描、文件读取、Assimp 解析和几何转换会在线程池中执行。完成的文件结果会分散到多个游戏帧回调蓝图，从而避免一次性在同一帧处理所有文件。

<!-- 截图占位：Images/load-runtime-mesh-directory-async.png -->
<!-- 后续添加：![异步加载模型目录](Images/load-runtime-mesh-directory-async.png) -->

### 输入参数

- `Directory Path`：绝对目录路径或相对项目 Content 的目录路径。
- `Path Type`：决定目录路径的解析方式。
- `Recursive`：启用后会继续扫描子目录中的匹配文件。
- `File Extension Filters`：扩展名数组，例如 `obj`、`fbx`、`stl`。也可以填写 `.obj` 或 `*.obj`。匹配不区分大小写，重复项会被忽略。数组留空时，会接受当前 Assimp 运行库实际报告的全部支持格式。
- `Max Files Per Frame`：每个游戏帧最多派发多少个单文件结果回调。如果回调中会创建 Actor 或 Mesh Section，建议保持默认值 `1`。
- `Game Thread Time Budget Ms`：达到本帧游戏线程时间预算后，不再继续派发后续回调。已经开始执行的单次回调无法被中途打断。

如果界面或校验逻辑需要准确的格式列表，请调用 `Get Supported File Extensions` 查询当前 Assimp DLL 实际启用的 Importer，不要维护硬编码格式列表。

### 输出事件

- `On Directory File Loaded`：每个成功导入的文件触发一次。在这里读取 `File Result`，创建或复用 Actor，并创建该文件对应的 Mesh Section。
- `On Directory File Failed`：报告单个文件加载失败，但不会停止其他文件。详细错误位于 `File Result.Load Result`。
- `On Directory Completed`：所有单文件事件派发完毕后触发。通过 `Directory Result` 读取文件总数、成功数量和失败数量。只要有单个文件失败，汇总结果可能返回 `Some Files Failed`。
- `On Directory Failed`：目录级致命错误，例如目录路径无效、扩展名过滤条件不受支持，或没有找到匹配的受支持文件。

由于 Unreal 异步 Action 的输出需要使用相同的委托签名，四个事件都会显示 `File Result` 和 `Directory Result` 两个数据引脚：

- 两个单文件事件使用 `File Result`。
- 两个目录结束事件使用 `Directory Result`。
- 当前事件不使用的另一个结果引脚是空数据。

节点还会输出 `Runtime Mesh Directory Load Action` 代理对象。手动绑定委托时，把该代理对象连接到对应 `Bind Event` 节点的 `Target`，不要连接 Actor 的 `Self`。

### 推荐的目录加载蓝图流程

```text
Load Runtime Mesh Directory Async
  On Directory File Loaded
    -> 根据 File Result 创建或选择一个 Actor
    -> 遍历 File Result.Load Result.Meshes
    -> Create Mesh Section

  On Directory File Failed
    -> 输出 File Result.Load Result.Error Message

  On Directory Completed
    -> 读取成功数量和失败数量

  On Directory Failed
    -> 输出 Directory Result.Error Message
```

不要等到 `On Directory Completed` 后，再用一个普通的 Blueprint `For Loop` 在同一帧创建所有 Actor。这样会重新产生目录异步接口原本要避免的单帧卡顿。

## 返回数据

### VTXRuntimeMeshLoadResult

- `Success`：本次文件加载是否成功。
- `Error Code`：结构化错误码。
- `Error Message`：详细错误文本。
- `Resolved File Path`：规范化后的最终文件路径。
- `Num Meshes`：返回的 Mesh 数量。
- `Meshes`：几何数据数组。

### VTXRuntimeMeshData

- `Mesh Name`：源 Mesh 名称。
- `Node Name`：引用该 Mesh 的节点名称。
- `Source Mesh Index`：Assimp 场景中的源 Mesh 索引。
- `Vertices`：顶点位置。
- `Triangles`：三角形索引。
- `Normals`：顶点法线。
- `UV0`：第一套 UV。
- `Vertex Colors`：线性顶点色。
- `Tangents`：顶点切线。
- `Node Transform`：从场景根节点累计到当前节点的变换。

### VTXRuntimeMeshDirectoryFileResult

- `File Index`：从 0 开始的文件索引。
- `Total Files`：本次扫描得到的文件总数。
- `File Path`：当前文件路径。
- `Load Result`：当前文件的完整加载结果。

### VTXRuntimeMeshDirectoryLoadResult

- `Success`：目录加载汇总是否完全成功。
- `Error Code`：目录级或汇总错误码。
- `Error Message`：详细错误文本。
- `Resolved Directory Path`：规范化后的最终目录路径。
- `Num Files Found`：找到的文件数量。
- `Num Files Succeeded`：成功加载的文件数量。
- `Num Files Failed`：加载失败的文件数量。

## 错误处理

建议同时使用 `Error Code` 和 `Error Message`。错误码适合在蓝图中分支判断；错误文本会包含最终解析路径或 Assimp 诊断信息，更适合写入日志。

常见错误如下：

| Error Code | 常见原因 |
|---|---|
| `Empty File Path` / `Empty Directory Path` | 输入路径为空。 |
| `Invalid File Path` / `Invalid Directory Path` | 接口要求绝对路径，但实际传入了相对路径。 |
| `Path Escapes Content Directory` | 相对 Content 路径解析到了项目 `Content` 目录之外。 |
| `File Not Found` / `Directory Not Found` | 最终解析出的文件或目录不存在。 |
| `Unsupported File Extension` | 目录过滤数组包含当前 Assimp Importer 不支持的扩展名。 |
| `No Supported Files` | 目录中没有匹配的受支持模型文件。 |
| `Assimp Library Not Found` / `Assimp Library Load Failed` | 找不到 Win64 Assimp DLL，或者 DLL 无法加载。 |
| `Assimp Version Mismatch` | 实际加载的 Assimp 版本不是 6.0.5。 |
| `Import Failed` | Assimp 无法识别、解析或读取源文件。 |
| `No Static Mesh Geometry` | 场景中没有可用的三角形静态几何。 |
| `Some Files Failed` | 目录加载已经结束，但其中至少一个文件失败。 |

<!-- 截图占位：Images/error-handling.png -->
<!-- 后续添加：![蓝图错误处理](Images/error-handling.png) -->

## 性能建议

- 游戏运行时优先使用 `Load Runtime Mesh Async`。
- 文件数量未知或数量较多时，优先使用 `Load Runtime Mesh Directory Async`。
- 如果每次单文件回调都会创建 Actor 或 Procedural Mesh Section，建议将 `Max Files Per Frame` 保持为 `1`。
- 批量创建模型时关闭碰撞，确实需要时再单独生成。
- 虽然解析过程是异步的，但 Actor 创建和 `Create Mesh Section` 必须在游戏线程执行。
- `Game Thread Time Budget Ms` 可以推迟后续回调，但无法打断已经开始的 Actor 创建或 Section 创建。
- 单个超大 Mesh 在 Unreal 创建 Procedural Mesh Section 时仍可能造成单帧卡顿。必要时拆分源模型，或在加载界面期间创建。

## 后续添加截图

将截图放入 `Docs/Images`，使用占位注释中给出的文件名，然后把对应的注释图片行改为正常 Markdown 图片语法。例如：

```markdown
![异步加载单个模型](Images/load-runtime-mesh-async.png)
```

建议使用以下文件名：

```text
load-runtime-mesh-async.png
load-runtime-mesh-sync.png
create-mesh-sections.png
apply-node-transform.png
load-runtime-mesh-directory-async.png
error-handling.png
```

截图时建议只保留相关蓝图节点，确保节点名称和引脚文字清晰可读，并隐藏个人文件路径或与操作无关的编辑器面板。
