# Tray Neo

[English](README.en-US.md) · [安装](#安装) · [网速与颜色](#网速与颜色) · [构建与测试](#构建与测试)

Tray Neo 是 [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) 的 Windows 任务栏插件。它把 CPU、GPU、内存、磁盘和网络上下行放在同一个显示项里。想知道刚才那次网速峰值有多高，点一下任务栏上的读数，就能回看最近一小时的曲线。

![深色和浅色主题下的任务栏与历史面板，使用示例数据](docs/screenshot.png)

## 安装

1. 从仓库的 Releases 页面下载 DLL，或[自行构建](#构建与测试)。按 **TrafficMonitor 的位数**选择文件。32 位用 `TrayNeo-Win32.dll`，64 位用 `TrayNeo-x64.dll`。
2. 退出 TrafficMonitor，把 DLL 放进主程序旁的 `plugins` 文件夹。更新时先备份原来的 DLL 和 INI，再用原文件名替换 DLL。这个目录里只留一份 Tray Neo。
3. 重新打开 TrafficMonitor，在「插件管理」里确认 Tray Neo 已启用，再到任务栏显示设置中勾选「系统资源」。

**打开设置**时，点任一面板右上角的齿轮，或右键单击 TrafficMonitor，选择「Tray Neo → 插件选项」。[设置页](docs/settings-zh.png)第一行可以切换「跟随主程序」、简体中文和 English。切换时会保留正在编辑的内容，点「保存」后生效。

## 回看一次峰值

单击任意系统指标打开[历史面板](docs/history-chart.png)。把鼠标移到峰顶，就能看到时间和当时的读数。打开「联动」，同一时刻的 CPU、磁盘和网络读数会一起显示。移开鼠标即可回到实时读数。

面板默认显示最近 2 分钟。顶部可以选 30 秒、1、2、5、10、20、30 分钟或 1 小时。切换时间范围会保留已有曲线，时间范围和联动状态都会自动保存。

- **历史数据**只保留在内存中，最长一小时。同一秒内采到多次时，保留最后一次。重启后重新积累，尚未采集的时段留白，缺失的读数显示为「—」。
- **网络曲线**使用 TrafficMonitor 选定的网络连接，下载和上传共用纵轴，方便比较。
- **键盘操作**支持用 `←` 和 `→` 切换时段，用 `Home` 和 `End` 跳到最短和最长时段，按 `L` 切换联动。两个面板都可以用 `Tab` 移动焦点，按 `Esc` 关闭。

## 网速与颜色

网速数字显示**当前速度**，颜色由警告和严重阈值决定。数字下方的横条表示**最近 5 秒的平均速度**。横条长度固定，空闲时为灰色，均速越接近该方向的参考带宽，颜色越蓝。

比如持续以 **5 MB/s** 下载 5 秒，按默认设置，数字已经变红，但均速只达到下载参考带宽的四分之一。换成同样的上传速度，横条就会完全变蓝。

| 默认设置 | 警告 | 严重 | 参考带宽 |
| --- | ---: | ---: | ---: |
| 下载 | 1 MB/s | 5 MB/s | 20 MB/s |
| 上传 | 1 MB/s | 5 MB/s | 5 MB/s |
| CPU、GPU | 70% | 90% | — |
| 内存、磁盘 | 80% | 95% | — |

CPU、GPU、内存和磁盘用横条的长度表示利用率。每项指标的阈值都能单独调整，警告值不能高于严重值。网速按 1 MB = 1,048,576 字节换算。

**调节网速色差**时，先分别填入下载和上传的参考带宽，再点「下载 / 上传」中的蓝色文字切换预览。拖动「对数映射强度」滑块，下方七档示例会实时变化。

- 低速时总是一片灰，可以调高强度。中高速看起来太接近，可以调低。
- 两个方向共用一个强度值，默认 50%。0% 为线性映射，100% 为完整对数映射。参考带宽只影响对应方向的横条。

![下载横条在线性、默认和完整对数映射下的颜色对比](docs/network-strength.png)

## 调整任务栏

任务栏默认显示六项系统指标。可以只留下常看的几项，至少保留一项。隐藏某一列后，仍能在历史面板里看到它的曲线。列间距有[紧凑、标准、宽松](docs/spacing.png)三档，分别为 8、12、16 个逻辑像素，默认选中标准。也可以把 `100%` 简写为 `MAX`。

**每秒按键次数（KPS）** 默认关闭。开启后，任务栏左侧的[仪表](docs/kps.png)显示最近一秒的按键次数。每秒 8 次时弧线变黄，达到 16 次时变红并填满，数字仍显示实际次数。点一下仪表，可以查看[最近 24 小时的分时统计](docs/hourly.png)和本小时、今天、本月、今年的累计次数。

KPS 通过 Windows Raw Input 在本机计数。配置文件只保存分时计数、累计次数和对应的时间标识，不写入键名或输入内容。关闭 KPS 后停止统计，已有计数会保留。

## 配置文件

Tray Neo 使用 TrafficMonitor 指定的配置目录。主程序没有指定目录时，配置与 DLL 放在一起。文件名是在 DLL 全名后加 `.ini`，例如 `TrayNeo-Win32.dll.ini`。更新时保留原文件名，就能沿用原有设置。

通常直接在面板和设置页里调整即可。已有的 `history_seconds` 自定义时长（30 至 3,600 秒）会保留到下一次选择预设时段。按键统计保存在 `[kps_hourly]` 和 `[kps_totals]` 两节中。

## 构建与测试

在 Windows 上安装 Visual Studio 的「使用 C++ 的桌面开发」工作负载、v145 工具集、配套的 MFC 静态库和 Windows SDK。仓库已包含裁剪后的字体。在开发者命令提示符中进入仓库根目录后运行以下命令。

```bat
build.bat local
msbuild tests\RenderSmoke.vcxproj /p:Configuration=Release /p:Platform=x64
Bin\tests\RenderSmoke.exe
```

本地构建会跳过 PDB，在 `Bin\local\Win32\plugins` 和 `Bin\local\x64\plugins` 下分别生成 `TrayNeo.dll`。直接运行 `build.bat` 可生成常规 Release 版本，输出到 `Bin\Release\plugins` 和 `Bin\x64\Release\plugins`。

[渲染测试](tests/RenderSmoke.cpp)使用模拟数据检查配置读写、语言切换、不同缩放下的布局、图表与网络颜色。上面的截图也由同一套绘制代码生成。

<details>
<summary>从采样到绘制</summary>

TrafficMonitor 通过 [TMPluginGetInstance](src/TrayNeo.cpp) 取得插件实例。收到 `DataRequired` 后，[MonitorPanel](src/MonitorPanel.cpp) 读取六项指标，[MetricHistory](include/MetricHistory.h) 保存样本并计算网速均值。

测宽和绘制只在各自的调用期间借用主程序的绘图句柄（HDC）。[TrayStrip](src/TrayStrip.cpp) 负责布局和绘制。在兼容的 GDI 缓冲区上，[TrayCache](src/TrayCache.cpp) 会复用未改变的画面。设置预览使用同一套绘制逻辑和模拟数据。

[OptionsDlg](src/OptionsDlg.cpp) 管理尚未保存的修改，[OptionControls](src/OptionControls.cpp) 绘制控件，[DataManager](src/DataManager.cpp) 校验并保存配置。界面用 MFC、GDI 和 GDI+ 原生绘制。主题、动效、字体裁剪和预览图生成方式见 [Carbon 实现说明](docs/carbon.md)。

</details>

## 致谢与许可

感谢 [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) 提供插件接口和监控数据。任务栏和图表的布局参考了 [TrayPulsy](https://github.com/krissss/tray-pulsy)，界面与交互参考了 [Carbon Design System](https://carbondesignsystem.com/)。

项目代码采用 [MIT 许可证](LICENSE)。[IBM Plex](https://github.com/IBM/plex) 字体子集采用 [SIL OFL 1.1](assets/Plex-OFL.txt)，Carbon 图标采用 [Apache 2.0](assets/Carbon-Apache-2.0.txt)。详见[资源说明](assets/NOTICE.md)。

## 关于这个项目

**仅供个人使用。** 我为自己的 Windows 桌面做了这个插件，默认布局、间距和提醒阈值都按我的日常习惯设置。

**AI 使用说明。** 早期开发和维护主要使用了 Trae CN 内置的 AI 功能。后续的界面重构、绘制与内存优化、测试和文档整理有 OpenAI Codex 协助。插件在本机运行，无需连接 AI 服务，也不会把监控数据发给 AI。
