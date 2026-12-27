# Tray Neo asset notices

## Type

[IBM Plex](https://github.com/IBM/plex) is distributed under the [SIL Open Font License 1.1](Plex-OFL.txt). Copyright © 2017 IBM Corp. with Reserved Font Name “Plex”. The Simplified Chinese source fonts also carry copyright 2018 IBM Corp.

- `TrayNeoSans-Regular.ttf` and `TrayNeoSans-SemiBold.ttf` are subsets of IBM Plex Sans.
- `TrayNeoMono-Regular.ttf` is a subset of IBM Plex Mono.
- `TrayNeoSC-Regular.ttf` and `TrayNeoSC-SemiBold.ttf` are subsets of IBM Plex Sans SC version 1.000.
- All five faces were subset and renamed with fontTools. The files retain copyright and license metadata. The script [tools/subset_fonts.py](../tools/subset_fonts.py) collects the UI characters and preserves ASCII for formatted values. See [font maintenance](../docs/carbon.md) for regeneration instructions.
- Older Geist Mono assets in the repository keep their [original license](OFL.txt). The current build embeds only the five renamed subsets.

## Icons

[Carbon Icons](https://github.com/carbon-design-system/carbon/tree/main/packages/icons) copyright IBM Corp. 2016, 2023, distributed under the [Apache License 2.0](Carbon-Apache-2.0.txt).

`include/CarbonIcons.h` adapts the vector outlines in [@carbon/icons 11.94.0](https://www.npmjs.com/package/@carbon/icons/v/11.94.0) to GDI+ paths. Each entry lists its source SVG. Arcs were converted to cubic segments, transforms were applied to coordinates and coordinates were quantized to 0.001 viewBox units. The drawing wrapper is specific to Tray Neo.

Colors and motion parameters follow Carbon Themes 11.88.0, Carbon Charts 1.27.28 and Carbon Motion 11.59.0. The plugin draws the controls locally using MFC, GDI and GDI+.
