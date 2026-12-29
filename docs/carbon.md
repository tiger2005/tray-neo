# Tray Neo 的 Carbon 原生实现

弹窗采用 Windows 原生绘制，尺寸以 96 DPI 为基准。绘制、命中测试和键盘焦点使用相同的边界。高 DPI 下按屏幕比例缩放，工作区不足时整体缩小以保留时间栏和底部读数。

| 部位 | 采用的规范 | 实现 |
|---|---|---|
| 面板 | [Carbon 主题](https://carbondesignsystem.com/elements/color/overview/) | Gray 100 和 Gray 10。标题栏使用 background，正文使用 layer-01，标题栏与图表区分别使用对应层级的边线。 |
| 字号 | [Type sets](https://carbondesignsystem.com/elements/typography/type-sets/) | IBM Plex Sans 与 IBM Plex Sans SC。标题 16，正文和标签页 14，说明 12，百分比读数 28。时间轴采用 IBM Plex Mono 12。 |
| 间距 | [Spacing](https://carbondesignsystem.com/elements/spacing/overview/) | 边距 16，绘图区上下留白 12，图标与相邻文字间距 8。 |
| 时间栏 | [Line tabs](https://carbondesignsystem.com/components/tabs/style/) | 高 40，选中线 2，常规字重 400，选中字重 600。焦点框使用 focus，方向键可循环切换。 |
| 联动 | [Small toggle](https://carbondesignsystem.com/components/toggle/style/) | 轨道 32 × 16，滑块直径 10。开启状态带勾，使用 support-success。 |
| 趋势 | [图表色板](https://carbondesignsystem.com/data-visualization/color-palettes/) | 四项利用率使用 Carbon Charts 四分类色组，网络及小时图使用双分类色组。上下行同时通过箭头和文字读数区分。 |
| KPS | [Carbon Charts 半圆仪表](https://charts.carbondesignsystem.com/gauge) | 采用半环、平切端点与居中读数，标签在上方。任务栏适配尺寸为 28 × 14，与首个可见指标的间距比普通列大一档。 |
| 动效 | [Productive motion](https://carbondesignsystem.com/elements/motion/overview/) | 弹窗 110 ms，开关 70 ms，时间栏指示线和仪表弧线 150 ms。入场曲线为 cubic-bezier(0, 0, 0.38, 0.9)，控件过渡为 cubic-bezier(0.2, 0, 0.38, 0.9)。 |

Windows 禁用客户端区域动画、开启高对比度或处于远程桌面会话时，界面直接切换状态。展示区使用宿主提供的背景和高度。空间不足时任务栏会缩小字号并省略底部用量条，保留实时读数。网络速度沿用宿主的单位约定。

此实现没有嵌入浏览器。屏幕阅读器、系统高对比度配色和真实多屏切换仍需在目标环境单独验证。

两个面板的标题栏右侧依次为设置和关闭。两个按钮分别占 48 × 48，使用 20 像素的 Carbon 图标。设置按钮先关闭浮层，再以宿主窗口为父窗口打开插件选项，沿用右键入口的保存与取消逻辑。

中文标题和标签在字体或缩放变化时测量 IBM Plex Sans SC 的代表字形，用字形的可见高度与图标、状态点和开关对齐。同一字号与字重共用基线。英文界面和数字读数保留原有的排版方式。

## 任务栏编排与设置

参考 [TrayPulsy](https://github.com/krissss/tray-pulsy) 的两行居中布局。左侧是可选的 KPS 仪表，系统指标与网络各自等宽。标签采用 IBM Plex Mono 12，读数采用 IBM Plex Sans SemiBold 14。底部进度条高 2 个逻辑像素，两端各内缩 2。空间由间距区分，数值变化时不会移动相邻列。

字号变化时测量大写字母和数字的实际字形高度，将剩余空间均分到标签、数值和进度条之间。奇数像素的余量留在数值下方。高度为 32 个逻辑像素、缩放为 100% 时，两段间距均为 5 像素。

任务栏整体利用底部 1 个逻辑像素的留白向下微调。六项指标的标签、读数和底轨分别对齐。任务栏低于 28 个逻辑像素时隐藏全部底轨，保留两行文字。

网络列的数字显示瞬时速度，保留警告和严重阈值。箭头区分上下行。两条底条固定等长，使用 Carbon 的 `border-subtle-01` 和 `interactive` 作为色阶端点。深色主题从 `#525252` 变为 `#4589FF`，浅色主题从 `#E0E0E0` 变为 `#0F62FE`。

将最近 5 秒的均速除以该方向的参考带宽，限制在 0 到 1 之间得到 `r`。对数刻度为 `L = log2(1 + 65535 × r) / 16`。设置中的对数映射强度除以 100 得到 `s`，用 `(1 − s) × r + s × L` 作为灰色到蓝色的插值系数。强度为 0% 时完全线性，100% 时完全对数。各档都以灰色表示空闲，以蓝色表示达到或超过参考带宽。

![对数映射强度对比](network-strength.png)

![从空闲到满速的六组示例](network-colors.png)

底条复用历史记录的每秒样本。两路独立计算，零网速参与平均，缺失值跳过。启动时只统计已有样本，重绘不会增加样本。上下行的参考值分别保存在 `net_down_reference_mb_s` 和 `net_up_reference_mb_s`，均接受大于零的数值。缺失或无效时各自回退到 20 和 5 MB/s。单位沿用宿主的换算方式，1 MB 对应 1,048,576 字节。

任务栏使用 [Carbon Productive Motion](https://www.carbondesignsystem.com/building-blocks/foundations/motion/overview) 的标准缓动。数字、底条和 KPS 弧线用 110 ms（`duration-fast-02`）切换颜色，每一帧保持纯色。中途收到新读数时，从当前颜色继续过渡。每次收到采样仅计算一次均速。若所有 RGB 通道的变化都不超过 1，直接更新颜色，省去额外重绘。

网络流量本身不会启动高频刷新。颜色过渡和近期的 KPS 活动共用按需定时器，每隔约 16 毫秒请求更新相关区域。宿主刚绘制过时会跳过重复请求。动效结束、任务栏隐藏、窗口失效或连续 250 毫秒收不到绘制回调后停止额外重绘。

![125% 缩放下的紧凑模式](alignment.png)

| 间距 | 系统指标间距（含网络） | KPS 右侧间距 |
|---|---|---|
| 紧凑 | 8 | 12 |
| 标准 | 12 | 16 |
| 宽松 | 16 | 24 |

插件选项使用 [Carbon 模态框](https://www.carbondesignsystem.com/building-blocks/core/components/modal/specifications) 的布局，标题为 heading-03，底部取消与保存按钮各占一半宽度。原生[单选按钮](https://www.carbondesignsystem.com/building-blocks/core/components/radio-button/specifications)的外径为 20，选中点直径为 8。[复选框](https://www.carbondesignsystem.com/building-blocks/core/components/checkbox/specifications)边长为 16，标签间距为 8。表格中的输入框高 32。预览使用任务栏的绘制函数和固定的示例数据，无需开启实际按键统计。

滑块右上方的「下载 / 上传」借用 Carbon [小号面包屑的排版](https://www.carbondesignsystem.com/building-blocks/core/components/breadcrumb/specifications)。文字采用 12 号常规字重，斜杠两侧各留 4 的间距。当前项和斜杠使用 `text-primary`，另一项使用 `link-primary`，悬停时变为 `link-primary-hover` 并显示下划线。斜杠不响应点击。

[面包屑通常表示层级](https://www.carbondesignsystem.com/building-blocks/core/components/breadcrumb/guidelines)。这里的两个方向平级，顺序固定，仍使用两个原生单选按钮，高度为 32，共用一个 Tab 停靠点。左右方向键可直接切换，按下或键盘聚焦时仅用下划线提示。打开设置时默认预览下载，只有上传列可见时默认预览上传。预览方向仅在本次对话框内有效。

滑块下方的七个示例各占 64 × 48，使用所选方向的当前阈值、参考带宽和共用的映射强度。最左端表示空闲，最右端表示达到参考带宽。编辑参考带宽不会切换方向。拖动、键盘调整和输入数字都会触发重绘，无需额外的刷新定时器。

设置写入 DLL 对应的 INI。`ui_language` 支持 `auto`、`zh-CN` 和 `en-US`。自动模式优先使用宿主语言，语言 ID 为 0 时回退到 Windows 用户界面语言。`tray_gap` 保存所选的列间距。`tray_columns` 的低六位依次对应 CPU、GPU、内存、磁盘、下载和上传。历史时长与联动直接在历史面板中修改。

参考带宽下方的[滑块](https://www.carbondesignsystem.com/building-blocks/core/components/slider/specifications)使用原生轨道栏控件，轨道高 4，滑块直径 14，拖动时放大至 20。右侧输入框和滑块同步。[键盘操作](https://carbondesignsystem.com/components/slider/accessibility/)支持方向键逐步调整、Shift 加方向键每次调整 10 个百分点，以及 Home 和 End 跳到两端。设置保存到 `net_log_strength`，仅接受 0 到 100 的整数。旧配置缺少该项或数值无效时使用 50%。

## 任务栏绘制缓存

TrafficMonitor 的任务栏每次重绘都会准备新的缓冲区，并调用各个可见显示项。插件只请求更新动画所在的矩形，宿主仍可能重画整条监控栏。[TrayCache](../src/TrayCache.cpp) 只减少 Tray Neo 自己的绘制工作。

在兼容的 GDI 缓冲区上，插件先检查当前背景、尺寸、DPI、主题和列布局。它们一致时，插件把上一帧复制到宿主缓冲区。随后按实际显示内容比较各列。只有底条变色或长度变化时，直接覆盖底条。数字、文字颜色或仪表变化时，先从保留了标签的底图恢复所在列，再补画动态内容。动画进度与点击范围每帧都照常计算。

缓存只保留两张用于比对的背景、一张含标签的底图和一张完成的画面。四张 32 位位图在 306 × 32 像素时共占 153 KiB，尺寸改变时重新分配。Direct2D 的透明位图、裁剪不完整的绘图区域和设置预览沿用直接绘制路径。[对照测试](../tests/TrayCacheChecks.cpp)逐像素比较两条路径，并核对动画范围和 KPS 点击区域。

## 任务栏仪表

KPS 取最近一秒的按键总数，默认关闭。打开后，任务栏的测量宽度根据间距档位增加 40、44 或 52 个逻辑像素。仪表与首个可见指标之间的间隙以中点划分点击区域。单击仪表或上方标签可查看最近 24 小时的按键统计。

沿用原有的 8 和 16 KPS 阈值。弧线在 0 至 16 之间按比例填充，颜色分别使用 `interactive`、`support-warning` 和 `support-error`。读数用 `text-primary`，达到满刻度后仍显示实际次数。数字立即更新，弧线利用宿主现有的重绘节奏过渡。值在动画中途变化时，新一段动画从当前弧长开始。

## 应用排行与日历

点击资源行后复用同一个 480 × 492 的窗口和时间栏。选中指标沿用概览里的单位、颜色和曲线采样方式。下方表格行高 40，应用名左对齐，进程数和数值右对齐。CPU、GPU 和内存条以当次第一名为满长，百分比或容量以右侧数字为准。网络和读写各保留两列，按两列之和降序排列。

两个面板在按下鼠标左键时记录目标，松开时再次核对控件和具体项。移动超过 Windows 的拖动阈值、失焦或失去鼠标捕获都会取消操作。设置页的滑块仍然在拖动中实时预览。

整机曲线和应用排行由宿主的 `DataRequired` 驱动。工作线程读取系统计数器，用相邻两次采样的实际时间差计算速率。第一份样本用作基线。上一轮尚未完成时跳过新任务。同一秒内只保留最后一份快照。界面根据回调间隔判断数据是否过期。悬停时只匹配选中秒，时间只显示在曲线下方的时间轴上。

[连接选择](../src/HostNetwork.h)读取宿主保存的自动、手动或全部连接设置。插件接口没有当前网卡编号。对尚未保存的切换，连续两次观察到某个候选项的收发速率与宿主吻合，并且能与其他项明确区分时才修正选择。切换后只重置网络基线。历史快照共享该次选择的网卡名，避免给旧快照贴上新标签。

[x64 辅助程序](../src/NetworkReader.cpp)通过 Windows 实时性能事件汇总 TCP 和 UDP 收发字节数，按本地单播地址对应的接口编号筛选。两端均为本机、无法唯一归属或未分配给进程的活动会被跳过。只在内存中处理，停止采样或宿主退出时关闭事件会话。网卡计数器与可归属到进程的字节数口径不同。

按键统计采用「24 小时」和「日历」两个标签。日期格按星期一到星期日排列，使用 Carbon Blue 20、30、40、60、80 表示当月非零日计数的五档强度。下划线标记今天，描边标记当前查看的日期。右侧文字给出精确计数，日期切换不依赖颜色。

今天的按键总数沿用 `[kps_totals]`。跨日后把总数归入 `[kps_daily]`，按本地日历序号裁剪到含今天的 366 天。升级前仅有月度或年度总数的日期保持空白。

## 面板生命周期

历史图表、按键统计和设置页共用一个按需启动的 GDI+ 会话。首次打开任意一处时，插件在宿主窗口上创建一个零尺寸、不可见、禁用的子窗口。它只负责接收销毁通知。重新打开设置或切换面板都能复用会话。若先从插件管理器打开设置，随后在任务栏打开面板，会话会随面板转移到任务栏窗口。

设置页保留调用方指定的父窗口，在对话框存续期间持有会话引用。即使任务栏在这期间被重建，正在使用的会话也会保留到对话框退出。宿主窗口和最后一个使用者都释放引用后再关闭 GDI+。没有可用的父窗口且没有现成会话时，仅为该次对话框启动会话。

插件静态链接 MFC，临时句柄映射与 TrafficMonitor 分开维护。设置页在进入模态调用前锁定本线程的临时映射，在对话框对象析构后解锁。最外层锁释放时由 MFC 清理临时包装对象，避免它们随反复开关而累积。

主动关闭期间忽略重复的失焦通知。正常失焦时，面板先投递一条私有窗口消息，等焦点转移结束后再检查。焦点已经返回时保留面板，已经切换面板时旧消息只针对原窗口。点击任务栏原位置仍交给点击处理逻辑决定关闭或切换。

## 设置页的语言切换

插件初始化时从 DLL 加载一次字体资源。[设置页](../src/OptionsDlg.cpp)按当前缩放比例准备中英文两套字体。切换语言时，窗口暂停重绘，更新文案和预览位置后统一绘制父窗口与子控件。原生输入框保留原来的文本和编辑状态。切换到相同显示语言时会跳过这一步。

[语言切换测试](../tests/OptionsChecks.cpp)在屏幕外反复切换语言，检查每次切换时父窗口的绘制次数、GDI 对象数量、未保存的输入和预览方向。它无法测量显示器实际呈现的帧。

## 字体子集

仓库中包含五个可直接编译的字形子集。普通构建无需 Python，也无需在系统上安装字体。插件只在宿主进程内注册这些字体。两种简体中文字重共 113,976 字节，全部五个文件共 210,552 字节。

新增界面文案后，可用 Python 和 fontTools 检查覆盖情况。检查只需仓库中的子集文件。

```bat
python -m pip install fonttools==4.60.1
python tools\subset_fonts.py --check
```

重新生成时，请准备 [IBM Plex](https://github.com/IBM/plex) 原版 TTF 文件。脚本会按顺序搜索各个 `--source-dir` 和 Windows 字体目录。

- `IBMPlexSans-Regular.ttf` 和 `IBMPlexSans-SemiBold.ttf`
- `IBMPlexMono-Regular.ttf`
- `IBMPlexSansSC-Regular.ttf` 和 `IBMPlexSansSC-SemiBold.ttf`

```bat
python tools\subset_fonts.py --source-dir "D:\Fonts\IBM-Plex"
python tools\subset_fonts.py --check
```

脚本从绘图源文件的宽字符串中提取界面字符，并保留可打印 ASCII、动态读数需要的符号和字形依赖。新增绘图模块时请同步更新 `characters()` 的文件列表。为遵守字体的保留名称要求，输出的字体家族名均改用 Tray Neo。许可和来源见[资源说明](../assets/NOTICE.md)。

## 再现预览

在仓库根目录编译并运行 `tests/RenderSmoke.vcxproj`。预览数据来自固定样本，测试进程无需实时采集。额外传入 `--sample` 可检查本机进程计数器，输出每项的可用状态、行数和耗时，应用名不会写入日志。需要生成动效帧时，先准备一个空目录，再把路径传给测试程序。

```bat
mkdir Bin\frames
Bin\tests\RenderSmoke.exe --preview Bin\frames
```

输出包括深浅色对照图、三档间距对照图、200% 缩放的仪表示例，以及两组每秒 60 帧的动画。`frame%03d.png` 展示深浅色面板各 3 秒。`network%03d.png` 展示 125% 缩放下从空闲到下载峰值再到上传的 10 秒示例。
