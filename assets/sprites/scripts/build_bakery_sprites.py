"""Rasterise the hand-authored Poko Bakery SVG masters.

Usage:
    python -m pip install cairosvg pillow
    python assets/sprites/scripts/build_bakery_sprites.py

CairoSVG is preferred. If it is not installed, an `inkscape` executable on PATH
is used. The script validates every SVG, exports the runtime PNGs at their exact
contract sizes, writes a contact sheet, and refreshes manifest.json with SHA-256
hashes. SVG files under assets/sprites/bakery/source are the editable originals.
"""
from __future__ import annotations

import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path
from xml.etree import ElementTree

try:
    from PIL import Image, ImageDraw
except ImportError as exc:
    raise SystemExit("Pillow is required: python -m pip install pillow") from exc

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "bakery"
SOURCE = OUT / "source"

PALETTE = {
    "ink": "#24140D",
    "cocoa": "#3A2317",
    "cocoa_soft": "#5A3A26",
    "wood_deep": "#432311",
    "wood": "#6E3F1E",
    "wood_light": "#A26636",
    "dough_dark": "#B86A2D",
    "dough": "#E9A85D",
    "dough_light": "#FFE0A5",
    "glaze_dark": "#7D2F0B",
    "glaze": "#CA5C16",
    "glaze_light": "#F59A38",
    "cream": "#FFF5DE",
    "cream_deep": "#ECD6AF",
    "stone_dark": "#9D8568",
    "stone": "#D8C5A4",
    "stone_light": "#F6E8CA",
    "hearth": "#F47A24",
    "ember": "#FFC15A",
    "sage": "#66745B",
}

ASSETS = {
    "background_wide.png": {
        "source": "environment/background_wide.svg", "size": [1600, 900],
        "role": "background/environment", "use": "16:9 bakery shell and desktop",
        "opaque": True,
    },
    "background_tall.png": {
        "source": "environment/background_tall.svg", "size": [900, 1600],
        "role": "background/environment", "use": "9:16 bakery shell and mobile",
        "opaque": True,
    },
    "bun.png": {
        "source": "hero/bun.svg", "size": [512, 512],
        "role": "hero/interactable", "use": "primary click target",
    },
    "bun_icon.png": {
        "source": "hero/bun.svg", "size": [64, 64],
        "role": "ui/icon", "use": "bun counter glyph",
    },
    "oven.png": {
        "source": "hero/oven_lit.svg", "size": [512, 512],
        "role": "hero/interactable", "use": "owned oven, level 1 or higher",
    },
    "oven_unlit.png": {
        "source": "hero/oven_unlit.svg", "size": [512, 512],
        "role": "hero/interactable", "use": "locked or level-zero oven",
    },
    "sparkle.png": {
        "source": "fx/sparkle.svg", "size": [256, 256],
        "role": "foreground/fx", "use": "one-shot click burst, 220 ms",
    },
    "panel.png": {
        "source": "ui/panel.svg", "size": [96, 96], "role": "ui/container",
        "use": "cream card and oven plinth", "nineSlice": 28,
    },
    "panel_hud.png": {
        "source": "ui/panel_hud.svg", "size": [96, 72], "role": "ui/container",
        "use": "dark timber HUD", "nineSlice": 24,
    },
    "button.png": {
        "source": "ui/button.svg", "size": [96, 72], "role": "ui/control",
        "use": "idle primary action", "nineSlice": 26,
    },
    "button_press.png": {
        "source": "ui/button_press.svg", "size": [96, 72], "role": "ui/control",
        "use": "pressed primary action", "nineSlice": 26,
    },
    "tab_active.png": {
        "source": "ui/tab_active.svg", "size": [96, 64], "role": "ui/navigation",
        "use": "selected tab", "nineSlice": 24,
    },
    "tab_idle.png": {
        "source": "ui/tab_idle.svg", "size": [96, 64], "role": "ui/navigation",
        "use": "unselected tab", "nineSlice": 24,
    },
    "tray.png": {
        "source": "ui/tray.svg", "size": [96, 96], "role": "ui/container",
        "use": "recessed inventory tray", "nineSlice": 30,
    },
    "progress_track.png": {
        "source": "ui/progress_track.svg", "size": [64, 32], "role": "ui/feedback",
        "use": "bake progress track", "nineSlice": 15,
    },
    "progress_fill.png": {
        "source": "ui/progress_fill.svg", "size": [64, 32], "role": "ui/feedback",
        "use": "bake progress fill", "nineSlice": 15,
    },
}


def validate_svg(path: Path) -> None:
    root = ElementTree.parse(path).getroot()
    tag = root.tag.rsplit("}", 1)[-1]
    if tag != "svg":
        raise ValueError(f"{path}: root element must be svg")
    if "viewBox" not in root.attrib:
        raise ValueError(f"{path}: viewBox is required")


def renderer():
    try:
        import cairosvg  # type: ignore

        def render(source: Path, target: Path, width: int, height: int) -> None:
            cairosvg.svg2png(url=str(source), write_to=str(target),
                             output_width=width, output_height=height)

        return "CairoSVG", render
    except ImportError:
        executable = shutil.which("inkscape")
        if not executable:
            raise SystemExit(
                "No SVG renderer found. Install CairoSVG (`python -m pip install "
                "cairosvg`) or put Inkscape on PATH."
            )

        def render(source: Path, target: Path, width: int, height: int) -> None:
            subprocess.run([
                executable, str(source), "--export-type=png",
                f"--export-filename={target}", f"--export-width={width}",
                f"--export-height={height}",
            ], check=True, stdout=subprocess.DEVNULL)

        return "Inkscape", render


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def export_assets() -> tuple[str, dict[str, dict]]:
    name, render = renderer()
    exported: dict[str, dict] = {}
    for output_name, spec in ASSETS.items():
        source = SOURCE / spec["source"]
        target = OUT / output_name
        validate_svg(source)
        width, height = spec["size"]
        render(source, target, width, height)
        with Image.open(target) as image:
            image.load()
            if image.size != (width, height):
                raise ValueError(f"{target}: expected {(width, height)}, got {image.size}")
            if spec.get("opaque") and image.convert("RGBA").getchannel("A").getextrema() != (255, 255):
                raise ValueError(f"{target}: background must be fully opaque")
        item = {key: value for key, value in spec.items() if key != "opaque"}
        if "nineSlice" in item:
            inset = item.pop("nineSlice")
            item["nineSlice"] = {edge: inset for edge in ("left", "top", "right", "bottom")}
        item["sha256"] = sha256(target)
        exported[output_name] = item
        print(f"wrote {target.relative_to(ROOT.parent)}")
    return name, exported


def make_preview() -> None:
    with Image.open(OUT / "background_wide.png") as background:
        sheet = background.convert("RGBA").resize((1200, 675), Image.Resampling.LANCZOS)
    placements = [
        ("oven.png", (48, 186), (330, 330)),
        ("bun.png", (425, 128), (420, 420)),
        ("sparkle.png", (800, 104), (170, 170)),
        ("bun_icon.png", (1040, 40), (112, 112)),
    ]
    for name, position, size in placements:
        with Image.open(OUT / name) as asset:
            asset = asset.convert("RGBA").resize(size, Image.Resampling.LANCZOS)
            sheet.alpha_composite(asset, position)
    chrome_names = [
        "panel.png", "panel_hud.png", "button.png", "button_press.png",
        "tab_active.png", "tab_idle.png", "tray.png", "progress_track.png",
        "progress_fill.png",
    ]
    x = 22
    for name in chrome_names:
        with Image.open(OUT / name) as asset:
            asset = asset.convert("RGBA")
            y = 675 - asset.height - 20
            sheet.alpha_composite(asset, (x, y))
            x += asset.width + 10
    draw = ImageDraw.Draw(sheet)
    draw.rounded_rectangle((942, 568, 1180, 646), radius=18, fill="#24140DDD", outline="#FFE0A5", width=2)
    draw.text((964, 590), "Poko Bakery 4.0", fill="#FFF5DE")
    draw.text((964, 612), "vector master preview", fill="#ECD6AF")
    sheet.convert("RGB").save(OUT / "preview.png", optimize=True)
    print(f"wrote {(OUT / 'preview.png').relative_to(ROOT.parent)}")


def write_manifest(engine: str, sprites: dict[str, dict]) -> None:
    manifest = {
        "asset": {
            "name": "Poko Bakery",
            "style": "hand-painted storybook patisserie with chunky readable silhouettes",
            "version": "4.0",
            "sourceOfTruth": "assets/sprites/bakery/source",
            "generator": "assets/sprites/scripts/build_bakery_sprites.py",
            "renderer": engine,
            "rule": "assets/rules/bakery_click.mute",
            "screens": ["assets/ui/bakery/shop.ui.json", "assets/ui/bakery/oven.ui.json"],
        },
        "palette": PALETTE,
        "sprites": sprites,
        "anchors": {
            "bun": "visual centre; shadow and loose flour stay inside the 512 square",
            "oven": "feet touch y=452; chimney and smoke stay inside the top margin",
            "background": "clear gameplay field in the middle; counter begins at 76% height",
        },
        "quality": {
            "shapeLanguage": "rounded, hand-built, slightly asymmetric; no razor-thin detail",
            "valueRead": "hero props remain readable in greyscale against the pale bakery",
            "lighting": "warm key from upper left, hearth bounce from lower centre, cocoa shadows",
            "edges": "4-8 px dark painted contour on hero props; no contour on environments",
            "minimumDisplay": {"bun": 72, "oven": 160, "icon": 24},
        },
    }
    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {(OUT / 'manifest.json').relative_to(ROOT.parent)}")


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    engine, sprites = export_assets()
    make_preview()
    write_manifest(engine, sprites)
    print(f"Bakery asset build complete using {engine}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
