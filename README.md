# Rhythm Forge

**Rhythm Forge** 是一个面向 4K 下落式音游的桌面制谱器，使用 C++17 + Qt 5.15 (Widgets / Multimedia) 开发。整体交互参考 DJMAX、Phigros 等成熟音游与制谱工具：四条轨道、判定线、节拍网格、波形对齐、Tap / Hold 音符与实时试玩。

![制谱界面](docs/editor.png)

![游玩界面](docs/play.png)

## 功能

- **4K 下落式**：固定 4 条轨道（D / F / J / K 默认键位），判定线、节拍线、小节号、波形标尺齐全。
- **工程管理**：启动后进入工程列表，可新建、打开、重命名、删除工程；未命名工程自动命名为「未命名工程」。
- **检索与排序**：工程列表支持按名称即时检索（`Ctrl+F`），并可按最近更新时间或名称首字母排序。
- **独立工程目录**：所有工程保存在同一个总目录下，每个工程拥有独立文件夹（`project.json` + `audio/`）。
- **音乐导入**：支持 MP3 / WAV / FLAC / OGG 等 Qt Multimedia 可解码格式；可随时更换或清除音乐。
- **音乐偏移**：可调整谱面 `0:00` 对应音乐中的位置，支持毫秒精度；正数跳过前奏，负数让音乐延后开始。
- **谱面流速**：`1.0× ~ 15.0×` 全局流速，实时影响画布与游玩速度。
- **Tap / Hold 音符**：点击放置 Tap；Hold 工具放置长按音符，拖动尾部改变长度。
- **单音符倍速**：每个音符可在 `0.5× ~ 3.0×` 范围内单独设置相对流速，画布上有 `×1.25` 等标记。
- **可视化编辑**：拖拽移动音符时间 / 轨道；拖动 Hold 尾部改长度；右键菜单切换类型、删除；滚轮滚动、Ctrl+滚轮缩放。
- **自定义结束时间**：可手动设置，也可一键使用音乐结束位置。
- **游玩测试**：进入游玩前可自定义 4 条轨道按键；支持暂停、重开、自动判定的 MISS、连击、分数与准确率；Tap / Hold 命中时播放不同打击音效，空击或 MISS 不发声；游玩中随时按 `ESC` 退出。
- **保存**：保存按钮 / `Ctrl+S` 保存整个工程，保存状态实时显示。
- **深色霓虹 UI**：自绘封面、渐变、辉光与紧凑的双栏工作区。

## 构建

### 方式一：仓库内脚本（Windows + MSVC + Qt 5.15）

当前开发机使用 Anaconda 提供的 Qt 5.15.2（MSVC 版）。直接运行：

```bat
build.bat
run.bat
```

如果 Qt 或 Visual Studio 不在默认位置，修改 `build.bat` 顶部的 `QT` 和 `VCVARS` 变量。

生成文件：

- `build\RhythmForge.exe`：无控制台窗口的正式版
- `build\RhythmForgeDebug.exe`：`set RF_CONSOLE=1` 后构建的控制台版，方便看日志
- `build\dist\RhythmForge.bat`：已带 Qt 运行库的免安装版启动脚本
- `build\RhythmForge-portable.zip`：可直接分发的便携包（解压后双击 `RhythmForge.bat`）

### 方式二：CMake

```bat
cmake -S . -B build-cmake -DCMAKE_PREFIX_PATH="C:/Qt/5.15.2/msvc2019_64"
cmake --build build-cmake --config Release
```

要求 Qt 5.15（Widgets、Multimedia）与支持 C++17 的编译器。

## 使用

1. 启动后点击「新建工程」。工程会立即创建并进入编辑器，默认名称为「未命名工程」。
2. 在顶部名称框输入工程名，按回车或 `Ctrl+S` 保存。
3. 在右侧「音乐」区域导入音乐；导入后会自动生成波形（WAV 直接解析，压缩格式由播放器加载）。
4. 调整 BPM、基础流速、音乐起始偏移和谱面结束时间；偏移可填负数，负数会让音乐延后开始。
5. 选择 `Tap` 或 `Hold` 工具，在轨道上点击写谱；`选择` 工具下可拖动音符。
6. 选中音符后可在右下角「音符属性」中精确修改轨道、时间、长度与单音符倍速。
7. 点击右上角「游玩」测试谱面；首次进入可设置 4 个按键。
8. 点击「保存」写回 `project.json`。

### 快捷键

| 按键 | 功能 |
| --- | --- |
| `Ctrl+F` | 在工程列表聚焦搜索框 |
| `Space` | 播放 / 暂停试听 |
| `Ctrl+S` | 保存工程 |
| `Ctrl+Z` / `Ctrl+Y` | 撤销 / 重做 |
| `Delete` | 删除选中音符 |
| `1` / `2` / `3` | 选择 / Tap / Hold 工具 |
| 滚轮 | 纵向滚动谱面 |
| `Ctrl` + 滚轮 | 缩放谱面 |
| 游玩中 `ESC` | 退出游玩 |
| 游玩中 `Space` | 暂停 / 继续 |

## 工程结构

```text
RhythmForge/
├─ build.bat                 # MSVC + Qt 直编脚本
├─ run.bat                   # 启动脚本（设置 Qt 运行环境）
├─ CMakeLists.txt
├─ assets/
│  └─ sounds/                # tap.wav / hold.wav 打击音效
├─ src/
│  ├─ main.cpp
│  ├─ core/
│  │  ├─ Log.h/.cpp          # 运行日志
│  │  ├─ Models.h/.cpp       # Note / Chart / Project / JSON 持久化
│  │  └─ ProjectManager.h/.cpp
│  ├─ audio/
│  │  ├─ AudioEngine.h/.cpp  # 音乐播放 / 波形
│  │  └─ HitSound.h/.cpp     # Tap / Hold 打击音效
│  └─ ui/
│     ├─ Theme.h/.cpp
│     ├─ MainWindow.h/.cpp
│     ├─ ProjectHub.h/.cpp   # 工程列表
│     ├─ EditorPage.h/.cpp   # 编辑器
│     ├─ ChartCanvas.h/.cpp  # 4K 画布
│     └─ PlayPage.h/.cpp     # 游玩模式
└─ build/                    # 编译产物（不入库）
```

工程总目录默认是 `文档/RhythmForge/Projects`；如果该位置不可写，会依次回退到应用数据目录和程序目录下的 `Projects`。也可以设置环境变量 `RHYTHMFORGE_PROJECTS` 指定总目录。

单个工程目录示例：

```text
未命名工程/
├─ project.json
└─ audio/
   └─ song.mp3
```

`project.json` 保存工程名、音乐相对路径、音乐时长、音乐偏移、BPM、流速、结束时间、键位与全部音符。

## 自检与截图

```bat
build\RhythmForgeDebug.exe --selftest
build\RhythmForgeDebug.exe --open "build\Projects\MyProject" --screenshot shot.png
build\RhythmForgeDebug.exe --open "build\Projects\MyProject" --play-preview --screenshot play.png
```

`--selftest` 使用临时目录验证工程创建、默认命名、音乐导入、Tap/Hold、单音符倍速、保存重载、波形解析、重命名和删除，不会改动真实工程。

当前构建已验证：

- Debug / Release 的 `--selftest` 均返回 `PASS`。
- 工程列表、空状态、编辑器、游玩预览均可用（见 `docs/` 截图）。
- 便携包在清空 Qt 环境变量、仅保留系统 PATH 的条件下可独立启动。

## 已知限制

- 波形解析内置 WAV 解析器；MP3 / FLAC / OGG 的播放依赖 Qt Multimedia 与系统解码器，这类格式暂不绘制波形。
- 当前使用 Qt 5.15 的 `QMediaPlayer`，在无音频设备的 headless 环境中游玩时钟会退化为单调时钟。
- 游戏判定为制谱器内的测试判定，不等同于正式游戏的判定手感。

## License

仅用于学习与个人制谱用途；示例音乐为脚本生成的正弦波测试音频。
