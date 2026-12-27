"""Generate the five private UI font faces. See docs/carbon.md for usage."""
import argparse
import io
import os
import re
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets"
# Source family, renamed family, style, Windows family. OFL reserves "Plex".
FACES = (
    ("IBMPlexSans", "TrayNeoSans", "Regular", "Tray Neo Sans"),
    ("IBMPlexSans", "TrayNeoSans", "SemiBold", "Tray Neo Sans SmBld"),
    ("IBMPlexMono", "TrayNeoMono", "Regular", "Tray Neo Mono"),
    ("IBMPlexSansSC", "TrayNeoSC", "Regular", "Tray Neo SC"),
    ("IBMPlexSansSC", "TrayNeoSC", "SemiBold", "Tray Neo SC SmBld"),
)


def characters(*, include_options=True):
    # Keep ASCII for formatted values and time labels. Discover all non-ASCII
    # code points in the native renderer, without collecting source comments.
    chars = set(range(32, 127))
    for name in ("PanelStyle", "HistoryChartWnd", "HourlyKpsWnd", "MonitorPanel", "TrayStrip",
                 "PanelPopup", "HistoryRanges", "OptionsDlg", "OptionControls"):
        # The settings form uses regular SC throughout, including heading-03.
        if name in ("OptionsDlg", "OptionControls") and not include_options:
            continue
        for path in (ROOT / "src" / (name + ".cpp"), ROOT / "include" / (name + ".h")):
            if not path.exists():
                continue
            source = path.read_text(encoding="utf-8-sig")
            for text in re.findall(r'L"((?:[^"\\]|\\.)*)"', source):
                chars.update(ord(c) for c in text if ord(c) > 127)
                chars.update(int(c, 16) for c in re.findall(r"\\u([0-9a-fA-F]{4})", text))
    return chars


def compile_face(source, stem, style, family, required):
    font = TTFont(source, recalcTimestamp=False)
    if "Open Font License" not in (font["name"].getDebugName(13) or ""):
        raise ValueError(f"Expected an OFL source font at {source}")
    missing = required - font.getBestCmap().keys()
    if missing:
        raise ValueError(f"{source.name} lacks {sorted(missing)}")
    opts = subset.Options()
    opts.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14, 16, 17]
    opts.drop_tables.append("meta")
    reduce = subset.Subsetter(options=opts)
    reduce.populate(unicodes=required)
    reduce.subset(font)
    names = font["name"]
    ps_name = f"{stem}-{style}"
    group = family.removesuffix(" SmBld")
    for key, value in {1: family, 2: "Regular", 3: f"{stem};1.0;{style}", 4: f"{group} {style}",
                       5: "Version 1.0", 6: ps_name, 16: group, 17: style}.items():
        names.removeNames(nameID=key)
        names.setName(value, key, 3, 1, 1033)
    data = io.BytesIO()
    font.save(data)
    return data.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-dir", type=Path, action="append", default=[],
                        help="Directory of original IBM Plex TTF files, repeatable")
    parser.add_argument("--check", action="store_true",
                        help="Verify checked-in font coverage without the original fonts")
    args = parser.parse_args()
    roots = list(args.source_dir)
    if "WINDIR" in os.environ:
        roots.append(Path(os.environ["WINDIR"]) / "Fonts")
    required = characters()
    latin = {x for x in required if x < 0x3000}
    outputs = {}
    original_size = 0
    for src, stem, style, family in FACES:
        want = required if stem == "TrayNeoSC" else latin
        if stem == "TrayNeoSC" and style == "SemiBold":
            want = characters(include_options=False)
        output = ASSETS / f"{stem}-{style}.ttf"
        if args.check:
            data = output.read_bytes()
        else:
            filename = f"{src}-{style}.ttf"
            source = next((p / filename for p in roots if (p / filename).is_file()), None)
            if source is None:
                parser.error(f"Missing {filename}. Specify its folder with --source-dir.")
            original_size += source.stat().st_size
            data = compile_face(source, stem, style, family, want)
        check = TTFont(io.BytesIO(data))
        missing = want - check.getBestCmap().keys()
        if missing or check["name"].getDebugName(1) != family:
            raise ValueError(f"{output.name} needs regeneration. Missing glyphs: {sorted(missing)}")
        outputs[output] = data
        print(output.name, len(data), "bytes", len(check.getBestCmap()), "code points")
    # Do not update any assets until every source and output is validated.
    if not args.check:
        print("Source:", original_size, "bytes")
        for path, data in outputs.items():
            if not path.exists() or path.read_bytes() != data:
                path.write_bytes(data)
    print("Embedded:", sum(map(len, outputs.values())), "bytes")


if __name__ == "__main__":
    main()
