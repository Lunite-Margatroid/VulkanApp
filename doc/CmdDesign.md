# 路线选择

`Lua` `sol2`

渲染器对外提供两套操作入口，均在 `sandbox` 层实现，底层统一调用 `LT::Engine`：

- **cmd**（`sandbox/Shell.cpp`）：控制台命令行，解析后入队，由主线程每帧执行
- **lua**（`sandbox/LuaScriptEngine.cpp`）：sol2 绑定的 Lua 脚本，在 `lua.file` / `lua.run` 命令执行时运行

两套入口各自记录自己创建的对象，析构时统一删除（`Shell::~Shell` / `LuaScriptEngine::ClearUpObjects`）。所有对象 ID 均为 `int64`，`-1` 表示无效（`INVALID_NODE_ID` / `INVALID_MATERIAL_ID` / `INVALID_IMAGE_ID`）。

## 执行模型

- `Shell` 在独立线程中用 `std::getline(std::cin, ...)` 读取命令行；`Shell::Command()` 只负责解析并把命令压入队列（`m_qCmd`，加锁）。
- 主线程在 `App::Run()` 中每帧调用 `Shell::Flush()` 取出并执行命令，因此所有 Engine 调用都发生在主线程上。变量引用 `$var` 在**执行时**才解析，所以同一批命令中可以先创建、后引用。
- `lua.file` / `lua.run` 本身也是入队命令，因此 Lua 脚本同样在主线程执行。
- 命令回调返回 `LT::EngineResult`（`eSuccess` / `eFailed` / `eInvalidParam` / `eNoComponent` / `eNoSceneNode` / `eNoMaterial`）。当前 `Flush()` 不打印返回值；Lua 绑定通过 `EngineCallCheck` 在返回值非 `eSuccess` 时输出 `LOG_WARNING`（`Lua. Engine Call Failed. error code: eXXX`）。

## 已实现命令一览

| cmd | lua | 说明 |
|---|---|---|
| `lua.file <path>` | — | 运行 Lua 脚本文件 |
| `lua.run <script>` | — | 运行 Lua 脚本字符串 |
| `img.file <path>` | `engine.img.file(path)->int` | 从文件加载图像 |
| `mtl.create <type>`（兼容 `mtl <type>`） | `engine.mtl.create(type)->int` | 创建材质 |
| `mtl.prop <id> <prop> <value>` | `engine.mtl.prop(id, prop, value)` | 设置材质属性 |
| `node.create` | `engine.node.create()->int` | 创建空节点 |
| `node.rebase <parent> <child>` | `engine.node.rebase(parent, child)` | 设置父节点 |
| `node.mtl <node> <mtl>` | `engine.node.mtl(node, mtl)` | 给节点挂材质 |
| `node.position <node> vec(...)` | `engine.node.position(node, vec3(...))` | 设置位置 |
| `node.eulerXYZ <node> vec(...)` | `engine.node.eulerXYZ(node, vec3(...))` | 设置欧拉旋转 |
| `node.scale <node> vec(...)` | `engine.node.scale(node, vec3(...))` | 设置缩放 |
| `node.list` | — | 打印 Shell 创建的节点 |
| `node.mesh.cube <side_len>` | `engine.node.mesh.cube(side_len[, parent])->int` | 创建立方体节点 |
| `node.mesh.sphere <radius> <long_sub> <lat_sub>` | `engine.node.mesh.sphere(radius, long_sub, lat_sub[, parent])->int` | 创建球体节点 |
| `node.mesh.plane <side_len>` | `engine.node.mesh.plane(side_len[, parent])->int` | 创建面片节点 |
| `node.light.create <type>`（兼容 `node.light <type>`） | `engine.light.create(type[, parent])->int` / `engine.node.light.create(...)` | 创建灯光节点 |
| `node.light.color <node> vec(...)` | `engine.light.color(node, vec3(...))` | 灯光颜色 |
| `node.light.range <node> <range>` | `engine.light.range(node, range)` | 点光/聚光灯照亮范围 |
| `node.light.radius <node> <radius>` | `engine.light.radius(node, radius)` | 球形光半径 |
| `node.light.rectSize <node> <u> <v>` | `engine.light.rectSize(node, u, v)` | 矩形光尺寸 |
| `node.light.spotRadian <node> <inner> <outer>` | `engine.light.spotRadian(node, inner, outer)` | 聚光灯内/外锥角 |
| `quit` / `exit` / `terminate` | — | 退出控制台 |

# built-in Var

内建变量只在 cmd 侧存在；Lua 没有 `SELECTED_*`，创建函数直接返回 id（见各条）。

`SELECTED_S` 当前选中的场景ID。`App` 启动时取 `GetRootSceneNodes()[0]`（调试场景主场景根节点）写入。**只读**，命令中赋值会报 `SELECTED_S is read-only`。cmd 中 `node.mesh.*` / `node.light.create` 默认把新节点挂到它下面（`SELECTED_S` 缺失时不挂载）。

`SELECTED_N` 当前选中的节点ID。`node.create` / `node.mesh.*` / `node.light.create` 成功后更新。

`SELECTED_MTL` 当前选中的材质ID。`mtl.create` 成功后更新。

`SELECTED_MESH` 当前选中的Mesh的ID (未实现)

`SELECTED_V` 当前选中的视图ID (未实现)

`SELECTED_D` 当前选中的显示设备ID (未实现)

`SELECTED_IMG` 当前选中的图像ID。`img.file` 成功后更新。

## 变量赋值与引用

```cmd
x = vec(1, 2, 3)
node.position $SELECTED_N $x
```

- 变量可保存字符串、整数（`int64`）、浮点、`Float2/3/4`。
- `$name` 是变量引用，把变量名与类型打包进参数，执行命令时再取出实际值；引用的变量不存在时该条命令被跳过并输出警告（`Shell command skipped: undefined variable "..."`）。
- 赋值右侧若是已定义的变量引用会立即取实际值；引用链在执行时解析。
- `=` 与命令名、值之间都需要空白，例如 `x = 1`（`x=1`、`x =1` 都会被当作普通命令解析而报 `unknown command`）。

# cmd 通用语法

命令名按 `.` 拆成多级 key，在命令树中查找（如 `node.mesh.cube` → `node` / `mesh` / `cube`）。命令名对应节点没有回调时报 `unknown command`。

参数（`Shell::Command` 解析）支持以下形态：

| 形态 | 示例 | 解析结果 |
|---|---|---|
| 字符串 | `"hello world"` | `eString`；支持 `\"` 转义 |
| 整数 | `1`、`-2`、`+3` | `eInt64`；整数字面量超出 int64 范围直接报错，不退化到浮点 |
| 浮点数 | `1.5`、`1e-3` | `eFloat` |
| 浮点向量 | `vec(1, 2, 3)`、`vec2(...)`、`vec3(...)`、`vec4(...)` | `eFloat2/3/4`；`vec` 不限分量数（2~4），`vecN` 强制 N 个分量，分量以 `,` 分隔 |
| 变量引用 | `$SELECTED_N` | `eCustomedType0`，执行时解析 |

注意：

- 数字 token 必须被空白分隔，不支持 `1,2` 这种裸列表（向量请写 `vec(...)`）。
- cmd 的向量字面量只有浮点形式，因此 `Int2/Int3/Int4` 类型的属性没有对应的 cmd 写法。
- 解析失败只输出 `LOG_WARNING`（`Command "xxx" failed: ...`），不会中断后续输入。

# lua 通用约定

- 打开的库：`base`、`coroutine`、`table`、`string`、`math`（没有 `io` / `os` / `package`）。
- `vec3(x, y, z)->Vec3` 构造浮点向量（另有 usertype `Vec3`，字段 `x/y/z`，支持 `Vec3()` 与 `Vec3(x, y, z)` 构造）。
- `log(str)` 输出 `LOG_INFO`。
- 入口表：`engine.img`、`engine.mtl`、`engine.node`（含 `engine.node.mesh`、`engine.node.light`）、`engine.light`。
- 脚本出错时 `safe_script` 捕获错误并输出 `LOG_ERROR`，`lua.file` / `lua.run` 命令返回 `eFailed`，脚本剩余部分不执行。
- 默认父节点：`LuaScriptEngine` 构造时取 `GetRootSceneNodes()[0]` 作为主场景；`node.mesh.*` / `light.create` 的可选 `parent` 参数缺省时挂到主场景下。`parent` 传 `-1` 表示不挂载。

# 类型词表

材质类型（`mtl.create` / `engine.mtl.create`）：

| 名称 | 枚举 |
|---|---|
| `MainTexture` | `MaterialType::eMainTexture` |
| `Example` | `MaterialType::eExample` |
| `Phong` | `MaterialType::ePhong` |
| `Error` | `MaterialType::eError` |

灯光类型（`light.create`）：

| 名称 | 枚举 |
|---|---|
| `LightPoint` | `LightType::eLightPoint` |
| `LightSphere` | `LightType::eLightSphere` |
| `LightSpot` | `LightType::eLightSpot` |
| `LightRect` | `LightType::eLightRect` |
| `LightDirectional` | `LightType::eLightDirectional` |
| `LightAmbient` | `LightType::eLightAmbient` |

材质属性（`mtl.prop` 的属性名与类型）：

| 属性名 | 数据类型 |
|---|---|
| `ColorDiffuse` | Float3 |
| `TexDiffuse` | Image |
| `ColorSpecular` | Float3 |
| `TexSpecular` | Image |
| `IOR` | Float |
| `TexIOR` | Image |
| `Metalness` | Float |
| `TexMeltalness` | Image |
| `Roughness` | Float |
| `TexRoughness` | Image |
| `Alpha` | Float |
| `TexAlpha` | Image |

属性的值类型必须匹配：

- **cmd**：Bool/Int/Image 接受整数；Float 接受浮点，也接受整数（整体转 float）；Float2/3/4 接受 `vec2/vec3/vec4(...)`；其余类型返回 `eInvalidParam`。
- **lua**：Bool/Int/Image 接受整数；Float 接受 number（整数或浮点）；Float3 接受 `vec3`；其余类型输出 `unsupported` 警告后忽略。

# Scene

当前仅支持单场景：`App` 启动时通过 `Engine::CreateDebugScene` 创建调试场景（含视图与主场景根节点），把根节点写入 `SELECTED_S` 和 Lua 主场景。下方 `scene` / `view` / `displayDevice` 相关命令尚未实现。

**创建显示设备 (未实现)**

`engine.displayDevice <type>` 

---

**打印显示设备  (未实现)**

`engine.displayDevice.list` 

---

**创建场景 (未实现)**

`scene` 创建场景 id赋值给`SELECTED_S`  (未实现)

---

**打印场景列表 (未实现)**

`scene.list` 打印场景列表 (未实现)

---

**创建视图**(未实现)

`view` 创建视图 id赋值给`SELECTED_V` (未实现)

---

**在视图上渲染场景 (未实现)**

`view.scene [view_id:SELECTED_V] [scene_id:SELECTED_S]` 在视图上渲染场景 (未实现)

---

**视图渲染到文件 (未实现)**

`view.saveImg <view_id> <file_path>` 视图渲染到文件 (未实现)

---

**在显示设备上绘制视图 (未实现)**

`engine.displayDevice.view [displayDevice_id:SELECTED_D] [view_id:SELECTED_V]`   在显示设备上绘制视图 (未实现)

# Material

**创建材质**

**`cmd`**: `mtl.create <str_mtl_type>`（兼容旧写法 `mtl <str_mtl_type>`）

创建材质，成功后将材质 ID 赋值给`SELECTED_MTL`。类型名取自上方词表，未知类型返回 `eInvalidParam`。

```cmd
mtl.create "Phong"
```

**`lua`**: `engine.mtl.create(mtl_type : string)->int`

创建材质并返回 ID；未知类型输出警告并返回 `-1`。

```lua
mtl_id = engine.mtl.create("Phong")
```

---

**设置材质属性**

**`cmd`**: `mtl.prop <mtl_id> <prop> <value...>`

设置材质属性。属性名区分大小写，取自上方 `MtlProp` 词表；值类型与属性类型不匹配时返回 `eInvalidParam`。Image 类型属性传图像 ID（整数）。

```cmd
mtl.prop $SELECTED_MTL "ColorDiffuse" vec3(1,1,1)
mtl.prop $SELECTED_MTL "TexDiffuse" $SELECTED_IMG
mtl.prop 9 "Roughness" 1
```

**`lua`**: `engine.mtl.prop(mtl_id : int, prop_name : string, value : float | vec3 | int )->void`

```lua
engine.mtl.prop(0, "ColorDiffuse", vec3(1,1,1))
engine.mtl.prop(0, "TexDiffuse", img_id)
engine.mtl.prop(0, "Roughness", 0.5)
```

# SceneNode

**创建节点**

**`cmd`**: `node.create` 

创建普通节点（`NodeType::eNode`，不自动挂到场景，可用 `node.rebase` 挂载），节点 ID 赋值给`SELECTED_N`。

```cmd
node.create
node.position $SELECTED_N vec3(1,1,1)
```

**`lua`**: `engine.node.create()->int`

```lua
node_id = engine.node.create()
```

---

**节点rebase**

**`cmd`**: `node.rebase <parent_node> <child_node>`

把`parent_node`设为`child_node`的父节点。

```cmd
node.rebase $SELECTED_N 9
node.rebase $SELECTED_S $SELECTED_N
```

**`lua`**: `engine.node.rebase(parent_node : int, child_node : int)->void`

```lua
engine.node.rebase(parent_node, child_node)
```

---

**设置材质**

**`cmd`**: `node.mtl <node_id> <mtl_id>`

把`mtl_id`挂在`node_id`上。

```cmd
node.mtl $SELECTED_N $SELECTED_MTL
node.mtl 6 7
```

**`lua`**: `engine.node.mtl(node_id : int, mtl_id : int)->void`

```lua
engine.node.mtl(node_id, mtl_id)
```

---

**节点transform**

**`cmd`**: `node.position <node_id> vec(<x>,<y>,<z>)`

设置节点位置。

**`cmd`**:`node.eulerXYZ <node_id> vec(<roll>,<pitch>,<yaw>)` 

欧拉旋转 XYZ外旋。

**`cmd`**:`node.scale <node_id> vec(<x>,<y>,<z>)` 

缩放节点。

```cmd
node.position $SELECTED_N vec(2,2,2)
node.eulerXYZ $SELECTED_N vec(1.57,0,0)
node.scale $SELECTED_N vec(0.5,1,1)
```

**`lua`**: `engine.node.position(node_id : int, pos : vec3)->void`

**`lua`**: `engine.node.eulerXYZ(node_id : int, rotate : vec3)->void`

**`lua`**: `engine.node.scale(node_id : int, scale : vec3)->void`

```lua
engine.node.position(node_id, vec3(2,2,2))
engine.node.eulerXYZ(node_id, vec3(1.57,0,0))
engine.node.scale(node_id, vec3(0.5,1,1))
```

---

**打印节点列表**

**`cmd`**: `node.list`

打印本次 Shell 中创建的节点 ID，每行一个（`Node: <id>`）。Lua 无对应接口。

```cmd
node.list
```

---

**创建内置几何体节点**

**`cmd`**: `node.mesh.cube <side_len>`

创建边长为side_len的立方体节点, 置为`SELECTED_S`的子节点, 节点ID赋值给`SELECTED_N`

**`cmd`**:`node.mesh.sphere <radius> <long_sub> <lat_sub>` 

创建半径为radius的球体节点 经向细分`long_sub` 纬向细分`lat_sub` 置为`SELECTED_S`的子节点 节点ID赋值给`SELECTED_N`。约束：`long_sub >= 3`、`lat_sub >= 1`（见 `MeshManager::CreateSphere`），否则返回 `eInvalidParam`。

**`cmd`**:`node.mesh.plane <side_len>` 

创建边长为side_len的正方形面片节点 置为`SELECTED_S`的子节点 节点ID赋值给`SELECTED_N`

```cmd
node.mesh.cube 1.0
node.mesh.sphere 1.0 32 16
node.mesh.plane 2.0
```

**`lua`**:`engine.node.mesh.cube(side_len : float | int [, parent : int])->int`

**`lua`**:`engine.node.mesh.sphere(radius: float | int , long_sub : int, lat_sub : int [, parent : int])->int`

**`lua`**:`engine.node.mesh.plane(side_len : float | int [, parent : int])->int`

Lua 侧均返回节点 ID（失败为 `-1`），并挂到可选参数`parent`下；省略时挂到主场景根节点，传 `-1` 则不挂载。

```lua
cube_id = engine.node.mesh.cube(1.0)
sphere_id = engine.node.mesh.sphere(1.0, 32, 16)
plane_id = engine.node.mesh.plane(2.0)
```

---

**创建灯光**

**`cmd`**: `node.light.create <light_type>`（兼容旧写法 `node.light <light_type>`）

创建灯光节点 id赋给`SELECTED_N` 并把它置为`SELECTED_S`的子节点。类型名取自上方灯光词表。

```cmd
node.light.create "LightDirectional"
```

**`lua`**: `engine.node.light.create(light_type : string [, parent : int])->int`

`engine.light.create(...)` 与之等价（同一组函数绑定到两个 table）。返回节点 ID（失败为 `-1`）；`parent` 省略时挂到主场景，传 `-1` 则不挂载。

```lua
light_id = engine.node.light.create("LightDirectional")
-- 等价写法
light_id = engine.light.create("LightDirectional")
```

---

**灯光属性**

灯光节点同时是普通节点，位置、朝向由节点 transform 决定：用 `node.position` 设位置，用 `node.eulerXYZ` 设朝向（方向由旋转决定，默认朝 `-Z`，与 Camera 默认朝向一致）。cmd 与 lua 的接口一一对应（`engine.light.*` 与 `engine.node.light.*` 等价）。

**`cmd`**: `node.light.color <node_id> vec(<r>,<g>,<b>)`

设置灯光颜色。适用所有灯光类型。

**`lua`**: `engine.light.color(node_id : int, color : vec3)->void`

---

**`cmd`**: `node.light.range <node_id> <range>`

设置照亮范围。仅对点光源和聚光灯有效，其它类型返回 `eNoComponent`。

**`lua`**: `engine.light.range(node_id : int, range : float)->void`

---

**`cmd`**: `node.light.radius <node_id> <radius>`

设置球形光半径。仅对球形光有效。

**`lua`**: `engine.light.radius(node_id : int, radius : float)->void`

---

**`cmd`**: `node.light.rectSize <node_id> <u> <v>`

设置矩形光的尺寸。uv分别为两个方向的边长（引擎内部按半宽/半高存储）。矩形光默认朝向-y, u指向x轴，v指向y轴。

**`lua`**: `engine.light.rectSize(node_id : int, u : float, v : float)->void`

---

**`cmd`**: `node.light.spotRadian <node_id> <inner> <outer>`

设置聚光灯内/外锥角（弧度）。内锥角不得大于外锥角（违反时触发断言并抛出 `LT::ExceptionAssert`）。

**`lua`**: `engine.light.spotRadian(node_id : int, inner : float, outer : float)->void`

---

```cmd
node.light.color $SELECTED_N vec(1,1,1)
node.light.range $SELECTED_N 10
node.light.radius $SELECTED_N 1.5
node.light.rectSize $SELECTED_N 2 1
node.light.spotRadian $SELECTED_N 0.3 0.6
```

```lua
engine.light.color(light_id, vec3(1,1,1))
engine.light.range(light_id, 10)
engine.light.radius(light_id, 1.5)
engine.light.rectSize(light_id, 2, 1)
engine.light.spotRadian(light_id, 0.3, 0.6)
```

# Image

**`cmd`**:`img.file <str_file>`  

从文件创建Image 把ID赋值给`SELECTED_IMG`。路径相对于进程工作目录（运行时为输出目录，`TestAsset/` 由构建拷贝到可执行文件旁）。

```cmd
img.file "./TestAsset/UVTest.png"
```

**`lua`**: `engine.img.file(file_path : string)->int`

加载图像并返回 ID（失败为 `-1`）。

```lua
img_id = engine.img.file("./TestAsset/UVTest.png")
```

# Camera

**相机的位置**

设置默认相机的位置

**`cmd`**: `camera.position vec(<x>, <y>, <z>)`

```cmd
camera.position vec(0,0,0)
```

**`lua`**: `engine.camera.position(pos : vec3)->void`

```lua
engine.camera.position(vec3(0,0,0))
```

---

**相机lookat**

设置默认相机的lookat位置

**`cmd`**: `camera.lookat vec(<x>,<y>,<z>)`

```cmd
camera.lookat vec(0,0,1)
```

**`lua`**: `engine.camera.lookat(look_at:Vec3)->void`

```lua
engine.camera.lookat(vec3(0,0,1))
```



# Lua 脚本入口

**`cmd`**: `lua.file <file_path>`

运行 Lua 脚本文件（如启动时自动执行的演示脚本）。

```cmd
lua.file "./TestAsset/DemoScene001.lua"
```

**`cmd`**: `lua.run <script_string>`

运行一段 Lua 字符串。字符串参数需要双引号包裹，脚本内的双引号请改用单引号或写 `\"`。

```cmd
lua.run "engine.light.create('LightDirectional')"
```

当前 `App` 初始化时会在设置好 `SELECTED_S` 后自动执行一次 `lua.file "./TestAsset/DemoScene001.lua"`：

```lua
-- 测试场景
-- 包含400个立方体 1个平行光 1个Phong材质 加载UVTest.png贴图作为

local img_id = engine.img.file("./TestAsset/UVTest.png")
local mtl_id = engine.mtl.create("Phong")

engine.mtl.prop(mtl_id, "TexDiffuse", img_id)
engine.mtl.prop(mtl_id, "ColorDiffuse", vec3(1.0,1.0,1.0))
engine.mtl.prop(mtl_id, "Roughness", 0.5)

engine.mtl.prop(mtl_id, "IOR", 1.5)
engine.mtl.prop(mtl_id, "Metalness", 0)
engine.mtl.prop(mtl_id, "ColorSpecular", vec3(1.0,1.0,1.0))

local light_id = engine.light.create("LightDirectional")
engine.light.color(light_id, vec3(1,1,1))

local function rand_sphere(r)
    local z = math.random() * 2.0 - 1.0
    local phi = math.random() * math.pi * 2.0
    local t = math.sqrt(1.0 - z * z) * r
    return vec3(t * math.cos(phi), t * math.sin(phi), z * r)
end

local cube_count = 0
while(cube_count < 400)
do
    local cube_id = engine.node.mesh.cube(1.0)
    engine.node.mtl(cube_id, mtl_id)
    engine.node.position(cube_id, rand_sphere(20.0))
    engine.node.eulerXYZ(cube_id, vec3(math.random() * math.pi, math.random() * math.pi, math.random() * math.pi))
    cube_count = cube_count + 1
end
```

# 控制台命令

- `quit` / `exit` / `terminate`：结束控制台读取线程（命令已注册，避免报 `unknown command`）。
- 空白行被忽略；Shell 不支持注释语法。
- 外部代码也可以直接调用 `Shell::Command("...")` 注入命令（见 `App.cpp`），命令同样进入队列，在下一帧 `Flush()` 执行。
