# Tray Neo

[简体中文](README.md) · [Installation](#installation) · [Network colors](#network-colors) · [Build and test](#build-and-test)

Tray Neo puts CPU, GPU, memory, disk, download and upload activity into a single [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) item on the Windows taskbar. If you just missed a spike in network traffic, click a reading to see how high it went and what else was happening at the time.

![The taskbar and history panel in dark and light themes, rendered with sample data](docs/screenshot.png)

## Installation

1. Download the plugin from this repository’s Releases page or [build it locally](#build-and-test). Match the **TrafficMonitor process**. Choose `TrayNeo-Win32.zip` for 32-bit TrafficMonitor or `TrayNeo-x64.zip` for 64-bit TrafficMonitor. Extract the DLL and `TrayNeoNet-x64.exe` together.
2. Exit TrafficMonitor. Copy the downloaded DLL or the extracted files into the `plugins` folder next to the executable. If you’re updating, back up the existing DLL and INI file first, then replace the DLL under its original name. Keep just one copy of Tray Neo in the folder.
3. Start TrafficMonitor, check that Tray Neo is enabled in the plugin manager and select **System activity** in the taskbar display settings.

To open **settings**, click the gear in either panel or right-click TrafficMonitor and choose **Tray Neo → Plugin Options**. The first row of the [settings dialog](docs/settings-en.png) lets you follow the host language with **Automatic** or choose **简体中文** or **English**. You can preview another language without losing pending edits. Click **Save** to keep your changes.

## Looking back at a spike

Click any system metric to open [history](docs/history-chart.png). Point to a peak to see its timestamp and value. Turn on **Link** to compare CPU, disk and network activity at that instant. Move the pointer away to return to live readings.

The panel opens at two minutes by default. Choose 30 seconds, 1, 2, 5, 10, 20 or 30 minutes, or one hour. Changing the range preserves the samples you already have. The panel remembers your range and Link setting automatically.

- **History** stays in memory for up to an hour. If several readings arrive in one second, Tray Neo keeps the last one. History starts fresh when TrafficMonitor restarts. Empty periods stay blank and missing readings appear as “—”.
- **Download and upload** share a vertical scale and follow the network connection selected in TrafficMonitor.
- **Keyboard shortcuts** include `←` and `→` to change the range, `Home` and `End` to jump to the shortest and longest ranges, and `L` to toggle Link. In either panel, press `Tab` to move focus and `Esc` to go back or close the panel.

### Which apps were busy?

Click a chart to keep it at the top and see the [five busiest apps](docs/app-ranking-en.png) below. Processes with the same executable name share a row. Bar lengths are relative to the top app. Hover over the line to see the ranking for that second. Click the chart again or choose **All charts** to go back. You can also use `↑` and `↓` to choose a chart and `Enter` to open it.

App sampling follows TrafficMonitor’s monitoring interval. By default it runs while the system panel is open. To catch a future spike while the panel is closed, turn on **Background** at the bottom of a detail view. Tray Neo saves your choice immediately. Once enabled, sampling continues with the panel closed and resumes when TrafficMonitor starts, until you turn it off.

Rankings stay in memory for up to an hour and start fresh after each restart. The panel marks times with no sample.

Only processes visible to the current user contribute. CPU is the share of total processor capacity. GPU shows each app’s busiest engine. Memory shows private committed bytes. Disk lists process read and write rates, including non-disk I/O. Network follows the host connection and sorts by combined throughput. The footer shows the interface used at the time of the sample, including when you review history.

The plugin API exposes transfer rates. Tray Neo checks the saved connection settings against observed interface counters and the host rates. An automatic change that has yet to reach the configuration file needs two distinct matching intervals to confirm. Changing interfaces resets the network baseline.

Per-interface rankings require 64-bit Windows and `TrayNeoNet-x64.exe` alongside the DLL. During sampling the helper aggregates TCP and UDP bytes by process using Windows performance events and local interface addresses. It reads no packet contents and saves no connection records. Traffic that cannot be assigned to one interface is skipped, so totals may differ from the chart. The panel reports missing permissions or a missing helper. The main network chart continues to work in either case.

## Network colors

The number shows the **current speed**. Its color tells you when the speed crosses a warning or critical threshold. The bar underneath shows the **average speed over the last five seconds**. It stays the same length and fades from gray to blue as the average approaches the reference speed for that direction.

With the defaults, a steady **5 MB/s** download turns the number red. After five seconds, the average is still only a quarter of the download reference. A steady upload at the same speed turns the upload bar fully blue.

| Defaults | Warning | Critical | Reference speed |
| --- | ---: | ---: | ---: |
| Download | 1 MB/s | 5 MB/s | 20 MB/s |
| Upload | 1 MB/s | 5 MB/s | 5 MB/s |
| CPU, GPU | 70% | 90% | — |
| Memory, disk | 80% | 95% | — |

For CPU, GPU, memory and disk, the length of the bar shows utilization. You can adjust the thresholds for each metric independently. Set the warning level at or below the critical level. Tray Neo counts 1 MB as 1,048,576 bytes.

**To adjust the contrast**, set the two reference speeds, then click the blue **Download** or **Upload** label to switch previews. Drag **Log scale strength** to see all seven samples update.

- Raise the strength if slow transfers barely show up. Lower it if medium and high speeds look too similar.
- Both directions share the strength setting. It defaults to 50% and ranges from linear at 0% to fully logarithmic at 100%. Each reference speed affects only its own bar.

![Download colors with linear, default and fully logarithmic mapping](docs/network-strength.png)

## Customizing the taskbar

All six system metrics are visible by default. Keep at least one selected. You can hide a column and still see its graph in history. [Compact, Standard and Relaxed spacing](docs/spacing.png) leave 8, 12 and 16 logical pixels between columns. Standard is the default. You can also display `100%` as `MAX`.

**Keystrokes per second (KPS)** is off by default. When enabled, the [gauge](docs/kps.png) on the left shows how many keys you pressed in the last second. The arc turns yellow at 8 and fills in red at 16. The number keeps counting beyond 16. Click the gauge to see [hourly counts for the last 24 hours](docs/hourly.png) and totals for this hour, today, this month and this year.

Click an hourly bar to see that day in the [calendar](docs/key-calendar-en.png), or choose **Calendar**. Hover to preview a date and click to select it. Darker blues indicate higher counts relative to the busiest day of that month. Gray marks a recorded zero and a blank cell means no record. Use the month arrows or `Page Up` and `Page Down` to change months. Press `Home` to return to today.

KPS uses Windows Raw Input to count key presses locally. The INI file stores aggregate counts and time identifiers, including daily totals for the last 366 days. It contains no key names or typed text. Turning KPS off stops counting and preserves your saved totals.

## Configuration file

Tray Neo uses the configuration folder supplied by TrafficMonitor. If the host doesn’t specify one, the file sits beside the DLL. Its name is the full DLL filename plus `.ini`, such as `TrayNeo-Win32.dll.ini`. Keeping the DLL name unchanged during updates lets the plugin find your existing settings.

You can make everyday adjustments in the panels and settings dialog. If you already have a custom `history_seconds` value from 30 to 3,600 seconds, it stays in effect until you choose a preset. The `[kps_hourly]`, `[kps_daily]` and `[kps_totals]` sections hold the keystroke counts. Upgrading preserves daily totals with a known date.

## Build and test

Install Visual Studio on Windows with Desktop development with C++, the v145 toolset, matching static MFC libraries and a Windows SDK. The repository includes the font subsets. Run these commands from the repository root in a Developer Command Prompt.

```bat
build.bat local
msbuild tests\RenderSmoke.vcxproj /p:Configuration=Release /p:Platform=x64
Bin\tests\RenderSmoke.exe
```

The local build skips PDBs and writes `TrayNeo.dll` to `Bin\local\Win32\plugins` and `Bin\local\x64\plugins`. Both folders also contain `TrayNeoNet-x64.exe`. Run `build.bat` for standard Release builds in `Bin\Release\plugins` and `Bin\x64\Release\plugins`.

The [render tests](tests/RenderSmoke.cpp) use sample data to check configuration, language switching, layout at different display scales, charts and network colors. The same drawing code generates the screenshots above. To check the 32-bit sampler against running processes, build the test project for `Win32` and run `Bin\tests\Win32\RenderSmoke.exe --sample`. The diagnostic prints only status codes, row counts and timings.

<details>
<summary>How a reading reaches the taskbar</summary>

TrafficMonitor calls [TMPluginGetInstance](src/TrayNeo.cpp) to obtain the plugin. On `DataRequired`, [MonitorPanel](src/MonitorPanel.cpp) reads six metrics and [MetricHistory](include/MetricHistory.h) stores the samples and computes the network averages.

Tray Neo borrows the host’s drawing handle (HDC) only for the duration of each measurement or drawing call. [TrayStrip](src/TrayStrip.cpp) handles layout and drawing. On compatible GDI buffers, [TrayCache](src/TrayCache.cpp) reuses unchanged pixels. The settings preview uses the same renderer with sample data.

[OptionsDlg](src/OptionsDlg.cpp) manages pending edits, [OptionControls](src/OptionControls.cpp) draws the controls and [DataManager](src/DataManager.cpp) validates and saves settings. The interface uses native MFC, GDI and GDI+ drawing. The [Carbon implementation notes](docs/carbon.md) cover themes, motion, font subsetting and preview generation in Chinese.

</details>

## Credits and licenses

[TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) provides the plugin interface and monitoring data. [TrayPulsy](https://github.com/krissss/tray-pulsy) inspired the taskbar and chart layouts. The [Carbon Design System](https://carbondesignsystem.com/) guides the visual design and interactions.

The source code uses the [MIT license](LICENSE). The [IBM Plex](https://github.com/IBM/plex) font subsets use [SIL OFL 1.1](assets/Plex-OFL.txt). Carbon icons use [Apache 2.0](assets/Carbon-Apache-2.0.txt). See the [asset notices](assets/NOTICE.md) for details.

## About this project

**For personal use only.** I built Tray Neo for my own Windows desktop. The default layout, spacing and thresholds reflect how I use it day to day.

**AI disclosure.** I used the AI features built into Trae CN for much of the early development and maintenance. OpenAI Codex later helped with the interface redesign, rendering and memory optimizations, tests and documentation. The plugin runs locally, needs no AI service and sends no monitoring data to AI models.
