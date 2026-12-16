# Sublevel Zero（分层零点）

一个用 **C++17 + OpenGL 3.3 Core + GLAD + GLFW + GLM** 从零写成的第一人称低恐密林场景
（后室的森林变体，按 F2 可切回原始的后室黄）。
没有引擎、没有模型加载库、没有图片、没有贴图、没有字体文件、没有音频：
**所有几何由代码生成，所有材质在着色器里算出来，每一次启动的布局都不一样。**

> A first-person, low-fear forest corridor built from scratch on OpenGL 3.3 Core —
> a Backrooms layout re-skinned as an overgrown, leaf-eaten space (F2 toggles the
> original yellow Backrooms look). No engine, no model loader, no image assets:
> geometry is generated in code, materials are computed procedurally in the
> fragment shader, and every launch produces a different layout.

![入口走廊](docs/images/01_entrance.jpg)

## 直接运行（Windows 64 位，免编译）

不想编译的话，打开本仓库右侧的 **Releases**（或直接进 [Releases](../../releases/latest)），
下载 `SublevelZero-win64.zip` → 解压 → 双击里面的 `SublevelZero.exe` 即可。

- 压缩包里是 `SublevelZero.exe`、`shaders/`（运行时读盘的着色器）和 `docs/` 里的说明文档；
- exe 已静态链接 C 运行时，不依赖 VC++ 可再发行组件，也不需要显卡驱动以外的任何东西（需支持 OpenGL 3.3）；
- `SublevelZero.exe` 必须和 `shaders/` 保持在同一目录，只拷 exe 出去会报着色器加载失败。

源码构建见下方「构建」一节。

## 特性

- **程序化布局**：41 × 41 格的场地（约 156 × 156 米的可生长范围），以“长走廊段”为基本单位
  生长 10–14 段脊线（每段 10–19 格，即 38–72 米长），再挂 6–10 条支线与房间，
  最后做一遍“补铺”——从已有走廊各处继续长 8–15 格的短支线，直到开放格超过 240 个；
  实测一次典型布局铺开 31 × 27 格（约 118 × 103 米）、约 240 个开放格。
  长走廊 + 稀疏拐角，而不是逐格 DFS 迷宫的一格宽锯齿通道。
- **连续高度场**：每段分配层高增量并在段内插值，产生下坡、上坡与平地；
  节点高度 + 双线性插值，地面连续无台阶，坡度约 22°。
- **连通性由构造保证**：生成后从中心 BFS，不可达格直接封死。
- **零资产材质（密林）**：地面是藤蔓与落叶交错的一层（两条噪声扭曲的相位场取出互相穿插的藤条，
  叶片优先长在藤上），外加墙面的藤茎与叶簇、树冠缝隙的漏光与太阳斑、树皮的竖向沟槽与苔，
  全部由哈希、值噪声与“叶片格”函数在 `world.frag` 里计算；叶片格把 uv 切格、每格放一片随机旋转压扁的椭圆叶，
  格坐标先用噪声扰动以避免点阵感。
- **两套主题**：`--theme forest|backrooms` 决定默认主题，运行时 F2 切换；两套共用同一份几何与灯光，
  只在着色器里换材质与环境参数。树干/根部在切回后室时由 `discard` 隐藏。
- **灯光**：每 3 格一盏吸顶灯板（12% 坏灯、24% 接触不良），一层典型布局约 100 盏，最深层一盏暗红应急灯；
  逐盏点光源 + 1/(1+d²) 衰减，每帧只送最近 12 盏进着色器；灯板亮度与照亮的光用同一个闪烁公式。
- **雾**：片元级距离雾，线性雾 / 指数雾 / 指数平方雾三种模型都实现（`--fog linear|exp|exp2`，
  默认 exp2）；浓度收成一个 `fogAmount(d)`，主表面、光柱薄片、地面光斑共用同一份衰减。
  线性雾的 near / far 由密度反推（≈0.06/σ 与 1.75/σ），负一层密度 +0.014；颜色随主题
  （密林灰绿 / 后室暖黄），可视距离 25–35 米，右下角小字显示当前模型（FOG EXP2）。
- **阳光**：固定太阳方向 (0.22, 1.0, 0.14) 的暖色直射 + 叶影噪声，另加两件附加几何——
  每格 34% 概率的三张交叉光柱薄片（GL_ONE 附加混合、单列绘制、近处淡出），
  以及同格地面上按高度场切 4×4 的光斑（贴坡铺开、不悬空）。
- **HDR 后期链**：RGBA16F → 亮部提取 → 分离高斯泛光 → 4 邻域反锐化（0.20，扣泛光分量）
  → 色散 → ACES → 主题调色 → 暗角 → 颗粒。
- **零字体 HUD**：5×7 点阵字形以内嵌图集绘制；左上角 FPS / POS / SEED / LVL / CORR / BRANCH
  （0.25 s 刷新），标题栏 0.4 s 刷新（含主题名与 `RES n%`），右上角俯视小地图（按层高填色 + 朝向三角，边长固定为屏高的 0.285，格子尺寸不随布局变化）。
- **鼠标跟手**：启用 GLFW 原生鼠标（`GLFW_RAW_MOUSE_MOTION`），绕开系统指针加速；
  灵敏度默认 0.032 °/px（`--sens` 启动时指定，运行中按 `-` / `=` 每次 25% 微调，标题栏实时显示 `SENS`），
  鼠标位移只累加“目标视角”，再以 20 ms 时间常数平滑逼近（几乎无迟滞），并修正了纵向反相（鼠标上推视角上抬）；
  自适应分辨率低于 50 fps 时降到最低 70%，回升后恢复。
- **碰撞**：X/Z 轴分离试探 + 半径 0.34 m 圆周 9 点采样，贴墙可滑行，不穿墙、不穿地、不穿顶。
- **自研 PNG 写出**：`PngWriter.h` 用 store 模式的 deflate 块写 PNG，不依赖任何图像库。

## 构建

环境：Windows 10/11 + Visual Studio 2022（C++ 桌面开发）+ CMake 3.20 以上。
`third_party/` 内已放置 glad、glfw 3.4、glm 0.9.8.5，可完全离线构建。

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
./build/bin/SublevelZero.exe
```

构建结束时会自动把 `shaders/` 复制到 `build/bin/shaders/`，程序从磁盘读取 `.vert` / `.frag` 并现场编译，
所以 **程序必须和 shaders 目录同级运行**。

## 操作

| 按键 | 功能 |
| --- | --- |
| W A S D | 移动（相对相机朝向） |
| Shift | 加速 |
| 鼠标 | 视角（原生鼠标输入 + 目标角平滑，`--sens` 启动时调，默认 0.032 °/px） |
| `-` / `=` | 运行中把灵敏度降 / 升 25%（标题栏显示当前值） |
| F2 | 在“密林 / 后室”两套主题之间切换 |
| F12 | 保存当前帧到 `screenshots/frame_%03d.png` |
| R | 换种子重建世界 |
| ESC | 第一次释放鼠标，第二次退出；左键重新捕获 |

## 命令行

```bash
# 正常启动（默认密林主题）
SublevelZero.exe

# 用原始后室主题启动
SublevelZero.exe --theme backrooms

# 调灵敏度（度/像素，默认 0.032；越小越稳）
SublevelZero.exe --sens 0.022

# 换雾模型（默认 exp2；linear / exp 用来对比）
SublevelZero.exe --fog linear

# 隐藏窗口巡场渲染，输出 8 张 1600x900 截图（用于文档配图）
SublevelZero.exe --shots shots --seed 20261128 --size 1600x900 --theme forest
```

`--shots [dir] --seed N --size WxH --theme forest|backrooms`：创建隐藏窗口，走完整的渲染管线
（场景 + 泛光 + 后期 + HUD + 小地图），把八个预设机位写成 PNG。

## 目录

```
CMakeLists.txt
src/            main.cpp（窗口/输入/碰撞/HUD/小地图/巡场）
                World.h/.cpp（布局生成、高度场、几何、灯位、道具、机位）
                Renderer.h/.cpp（着色器、帧缓冲、泛光、后期、UI 批处理）
                PngWriter.h（自研 PNG 写出）  Font5x7.h（点阵字形）
                Shader.h  Camera.h（课程环境包提供）
shaders/        world.vert/.frag  post.vert/.frag  blur.frag  ui.vert/.frag
third_party/    glad / glfw / glm
docs/           项目说明文档与截图
```

## 与开源同类项目的差异

| 参考 | 它的做法 | 这里的不同 |
| --- | --- | --- |
| pwalig/3D-FPS-OpenGL | 自研小引擎 + Phong/法线视差 + `.obj` 关卡（网格迷宫），程序化关卡仍是 TODO | 全部几何代码生成；以走廊段为尺度；零贴图 |
| myudak.com backrooms-escape | 网格迷宫 + 雾 + 灯 + 手电 + HUD + 小地图 + 敌人寻路 + 音频 | 不做敌人与音频，专注空间、光与后期；不用 DFS 迷宫 |
| DFS 迷宫教程类 | 逐格凿墙，保证连通 | 脊线 + 支线 + 房间 + 高度场，BFS 剪枝保证连通 |

共同的启发是雾、重复灯具、封闭感；差别在世界怎么长出来。

## 说明文档

完整的要求对照表、生成与渲染细节、**12 项低恐设计的设计意图**、8 张截图说明见
[docs/Sublevel Zero 项目说明文档.docx](docs/Sublevel%20Zero%20项目说明文档.docx)。

## 第三方

- [glad](https://github.com/Dav1dde/glad)（生成器输出，MIT）
- [GLFW](https://www.glfw.org/)（zlib/libpng）
- [GLM](https://github.com/g-truc/glm)（MIT）

本项目代码仅用于课程作业。
