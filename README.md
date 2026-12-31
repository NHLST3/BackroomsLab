# BackroomsLab — 第一人称低恐后室（OpenGL 3.3）

计算机图形图像处理课程上机实验。使用 C++17 与 OpenGL 3.3 Core 编写，仅依赖 GLAD、GLFW、GLM；没有引入游戏引擎、渲染框架、模型/场景加载库。

**所有几何体、贴图、HUD 字体、小地图与暗角均在运行时由代码生成**，仓库中没有任何运行期图片、模型或音频资源。着色器为独立的 `.vert` / `.frag` 文件，启动时从磁盘读取并编译。

> 项目仓库：<https://github.com/NHLST3/BackroomsLab>

![长走廊](docs/screenshots/08_long_corridor.png)

> 实机截图（种子 20261220，1280×720）。更多截图见 [docs/screenshots](docs/screenshots/)。

## 功能一览

- 每次启动随机生成 7×7 后室布局；`--seed N` 可复现；标题栏与 HUD 显示种子。
- 随机 DFS 生成树保证连通，再增加回路/分支；保证至少有坡道、平地、多条走廊、多个转角与分支。
- 0/1/2 三级高度（步长 0.52 m），开放边之间是连续坡道，其余为平地。
- 第一人称相机：WASD 移动、鼠标转向、Shift 奔跑；圆形碰撞体（半径 0.28 m）与全部墙体 AABB 碰撞，子步进防穿墙；相机高度跟随地面与坡度。
- 11 盏吸顶荧光灯（稳定/慢闪/将熄/坏灯），每盏正常灯对应一个点光源，Blinn-Phong 光照 + `1/(1+0.12d+0.055d²)` 距离衰减；另有死路红色 EXIT 门与红色点光源。
- 片元着色器实现线性距离雾（2.2 m → 22 m）。
- 窗口左上角 FPS/相机坐标/种子 HUD、右上角俯视小地图、窗口标题栏、暗角与准星；HUD 与标题每 0.25 s 刷新，小地图每帧更新。
- `--capture DIR` 自动规划并输出 8 张 1280×720 截图（BMP）与 `capture_manifest.txt`。

## 硬性要求对照（摘要）

| 要求 | 实现 |
| --- | --- |
| C++ / OpenGL / GLAD / GLFW / GLM，无引擎 | C++17 + OpenGL 3.3 Core；依赖源码随仓库提供 |
| 独立 `.vert` / `.frag`，运行时加载 | `shaders/scene.{vert,frag}`、`shaders/overlay.{vert,frag}` |
| 几何全部代码生成 | `World::generate()` + `Renderer::buildGeometry()` |
| 纹理运行时算法生成，无外部素材 | `Procedural.cpp`：哈希、值噪声、FBM、条纹、网格、点阵 |
| 每次启动随机布局 | `random_device` + 时钟混合种子；`--seed` 复现 |
| 坡道、平地、≥6 条走廊、多个转角、≥1 分支、连通 | DFS + 回路 + 高度区域 + 分支保底；见 [自测](#自动测试) |
| 不掉出地面/不穿天花板/不穿墙 | 连续高度场 + 墙盒碰撞 + 子步进 |
| 第一人称 + WASD + 碰撞 | `Camera` + `updatePlayer()` + `resolveCollision()` |
| 雾 | 线性距离雾，`scene.frag` |
| ≥2 个来源明确的点/面光源，按距离衰减 | 吸顶灯具面板处点光源（至少 2 盏稳定）+ EXIT 红灯 |
| FPS 与相机坐标周期刷新 | 标题栏 + HUD，每 0.25 s |
| 右上角俯视小地图 | 程序化俯视图 + 玩家箭头/视锥，`minimapBase/minimapWithPlayer` |
| 禁止强闪/血腥/肢体/强恐 | 无怪物/追逐/跳脸/全屏强闪/血腥；灯光闪烁限制在局部、低幅值 |
| 低恐氛围设计 | 不稳定灯光、虚假出口、潮渍、雾、暗角、极简 HUD、行走起伏 |

完整对照表、设计意图与 8 张截图见 **[项目说明文档](docs/项目说明.docx)**（附 PDF：[docs/项目说明.pdf](docs/项目说明.pdf)）。

## 截图

| | |
| --- | --- |
| ![起始走廊](docs/screenshots/01_start_corridor.png) | ![下坡](docs/screenshots/02_ramp_down.png) |
| 01 起始走廊 | 02 下坡坡道 |
| ![上坡](docs/screenshots/03_ramp_up.png) | ![分支转角](docs/screenshots/04_junction_branch.png) |
| 03 上坡坡道 | 04 分支转角 |
| ![暗走廊](docs/screenshots/05_dark_corridor.png) | ![荧光灯源](docs/screenshots/06_fluorescent_light.png) |
| 05 暗走廊 | 06 荧光灯源 |
| ![红色 EXIT 门](docs/screenshots/07_red_exit_door.png) | ![长走廊](docs/screenshots/08_long_corridor.png) |
| 07 红色 EXIT 门 | 08 长走廊 |

全部截图由 `--capture --seed 20261220` 直接渲染，未改动画面内容（仅 BMP → PNG 用于排版）。

## 构建与运行

支持 Windows x64 + Visual Studio 的 C++ 工具链（本次在 Visual Studio 2026 / MSVC 19.51、Windows SDK 10.0.26100、Intel Iris Xe 上验证）。

### 方式 A：CMake（Visual Studio 生成器）

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
build\Release\BackroomsLab.exe
```

如果有多个 Visual Studio 版本，可显式指定生成器，例如：

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
# 或 -G "Visual Studio 17 2022"
```

如 CMake 报找不到编译器，请确认在对应 Visual Studio 的 Developer Command Prompt 中运行，或直接使用方式 B。

### 方式 B：`build_msvc.bat`（无需 CMake）

```powershell
.\build_msvc.bat
.\build_direct\BackroomsLab.exe
```

脚本通过 `vswhere.exe` 自动寻找 Visual Studio 的 `vcvars64.bat`；如果自动定位失败，可先设置环境变量 `BACKROOMS_VS_PATH` 为 Visual Studio 安装目录。该方式只依赖 Visual Studio 的 C++ 工具链，已在开发机上实际验证。

两种构建方式都会把 `shaders/` 复制到可执行文件旁；程序启动时也会按可执行文件目录、工作目录及其上级目录依次查找 `shaders/`。需要联网安装的只有系统自带的图形驱动；GLAD、GLFW、GLM 源码都在 `third_party/` 中。

### 正常运行

```powershell
.\build_direct\BackroomsLab.exe
# 或
.\build\Release\BackroomsLab.exe
```

控制台会打印 OpenGL 版本、显卡、随机种子、格子数、走廊/坡道/分支/转角/死路数、红门位置、灯具数与着色器目录。

## 操作

| 输入 | 作用 |
| --- | --- |
| W / A / S / D | 前进 / 左移 / 后退 / 右移（水平移动） |
| 鼠标 | 转动视角（俯仰 ±89°） |
| Shift | 奔跑（4.2 m/s；正常 2.6 m/s） |
| ESC | 退出 |
| 鼠标左键 | 窗口失焦后重新捕获鼠标 |

左键点击窗口会在鼠标未捕获时重新禁用系统光标。程序启动时默认捕获鼠标。

## 命令行

```text
BackroomsLab.exe [--seed N] [--capture DIR] [--help]
```

- `--seed N`：使用固定种子复现布局；缺省时每次启动随机。
- `--capture DIR`：以隐藏窗口渲染 8 个固定视角，输出 BMP 与 `capture_manifest.txt` 后退出；缺省种子为 20261220。
- `--help`：打印用法。

复现报告截图：

```powershell
.\build_direct\BackroomsLab.exe --capture capture --seed 20261220
```

输出文件：`01_start_corridor.bmp`、`02_ramp_down.bmp`、`03_ramp_up.bmp`、`04_junction_branch.bmp`、`05_dark_corridor.bmp`、`06_fluorescent_light.bmp`、`07_red_exit_door.bmp`、`08_long_corridor.bmp`。`docs/screenshots/` 中的 PNG 是它们的无损格式转换。

## 低恐氛围设计

1. **不稳定的荧光灯**：稳定/慢闪/将熄/坏灯四类灯具；坏灯只保留暗色外壳。闪烁局限于单个灯具与点光源强度，不出现全屏强闪。
2. **死路尽头的红色 EXIT 门**：程序化红门 + 自绘 5×7 像素字 EXIT 标志 + 低强度红色点光源；不可打开，制造“虚假出口”。
3. **潮渍、霉斑与旧墙纸**：墙纸水痕、地毯潮湿斑、天花板陈旧斑和门底污迹全部用噪声生成。
4. **线性雾与黑暗纵深**：2.2 m → 22 m 的线性雾，与点光源距离衰减配合，令走廊尽头消失。
5. **暗角、极简 HUD、微小准星**：收窄注意力，保留实验要求的显示项。
6. **空旷、重复与色温对比**：均匀网格、单一泛黄色调，仅用红灯打破色温；无 NPC、无怪物、无音频。
7. **轻微行走视角起伏**：移动时 0.022 m 幅度的正弦起伏，停下后回落到正常眼高。

每项的实现与设计意图在 [项目说明文档](docs/项目说明.docx) 第 5 节中详细说明。以上均遵守题目第 3.4 条禁令：没有怪物、追逐、跳脸、全屏强闪、血腥或肢体。

## 目录结构

```text
.
├─ CMakeLists.txt            CMake 构建
├─ build_msvc.bat            直接调用 MSVC 的备用构建脚本
├─ shaders/                  scene.vert/frag、overlay.vert/frag（运行时加载）
├─ src/
│  ├─ main.cpp               入口、窗口、输入、主循环、HUD/标题、截图调度
│  ├─ World.h/.cpp           随机迷宫、高度、灯具、红门、墙体与碰撞
│  ├─ Renderer.h/.cpp        网格/纹理、光照、雾、小地图、HUD 渲染
│  ├─ Procedural.h/.cpp      程序化纹理、5×7 字体、小地图、暗角
│  ├─ Capture.h/.cpp         截图视角规划与 BMP 写出
│  ├─ Camera.h              课程提供的相机（沿用接口）
│  └─ Shader.h              课程提供的着色器封装（增加异常处理）
├─ third_party/
│  ├─ glad/                  GL 3.3 Core loader（源码）
│  ├─ glfw/                  GLFW 3.4（源码）
│  └─ glm/                   GLM 0.9.8.5（头文件 + 许可）
├─ tools/
│  └─ layout_stress_test.cpp 3000 种子布局/连通/碰撞自测（不依赖 OpenGL）
├─ docs/
│  ├─ 项目说明.docx / .pdf   项目报告
│  ├─ screenshots/           8 张 1280×720 实机截图（PNG）
│  └─ capture_manifest.txt   截图相机位置、朝向、时间与说明
└─ README.md
```

## 自动测试

`tools/layout_stress_test.cpp` 只依赖 `World.cpp` 与 GLM，不依赖 OpenGL。测试内容：

- 对 3000 个连续种子生成 7×7 布局，检查走廊数 ≥6、坡道 ≥1、分支格 ≥1、转角格 ≥1；
- 从起点 BFS，检查 49/49 个格子全部连通；
- 检查高度在 0~2 之间，所有开放边两端高度差 ≤1，并同时存在平地边与坡道边；
- 对其中的 300 个种子做 1500 步随机方向移动碰撞游走，检查始终在可走区域内、半径内不重叠墙体、高度合法。

结果：

```text
seeds tested: 3000, stat failures: 0, walk failures: 0
min corridors=48 min ramps=2 min branches=2 min turns=10 min deadEnds=0
```

编译/运行方式（在 Visual Studio Developer Command Prompt 中，工程根目录）：

```bat
cl /nologo /std:c++17 /EHsc /O2 /MD /I src /I third_party\glm ^
   tools\layout_stress_test.cpp src\World.cpp /Fe:layout_stress_test.exe
layout_stress_test.exe
```

另外做过交互冒烟测试：枚举 GLFW 窗口标题确认显示 `Backrooms | FPS 60 | Pos (x, y, z) | Seed ...`；向窗口发送 W 键后坐标发生变化，碰撞到墙后停止；关闭后进程退出码为 0。

## 项目报告

- [docs/项目说明.docx](docs/项目说明.docx)（可编辑）
- [docs/项目说明.pdf](docs/项目说明.pdf)（便于阅读）
- [docs/screenshots](docs/screenshots/)
- [docs/capture_manifest.txt](docs/capture_manifest.txt)

报告包含：硬性要求逐项对照、场景参数与生成流程、渲染与交互实现、每项低恐氛围设计与设计意图、8 张不同区域/光照的截图、自测与性能、已知限制与复现命令。

> 报告封面的个人信息：姓名 吴宇翔 · 学号 2024003355 · 班级 计科12406 · 2026 年 12 月 31 日。

## 仓库信息

- 公开仓库地址：<https://github.com/NHLST3/BackroomsLab>
- 作者：吴宇翔（GitHub：NHLST3）
- 默认分支：`main`
- 项目说明文档：[docs/项目说明.docx](docs/项目说明.docx) · [docs/项目说明.pdf](docs/项目说明.pdf)

仓库内容即最终提交版本：源码、着色器、第三方依赖、报告、8 张截图与截图元数据均已包含。

## 依赖与许可

- GLFW 3.4：zlib/libpng 许可，见 `third_party/glfw/LICENSE.md`；
- GLM 0.9.8.5：MIT 许可，见 `third_party/glm/copying.txt`；
- GLAD：由 glad.dav1d.de 生成的 GL 3.3 Core loader，见 `third_party/glad/`；
- `Camera.h`、`Shader.h` 基于课程提供版本（`Shader.h` 增加了错误处理）。
