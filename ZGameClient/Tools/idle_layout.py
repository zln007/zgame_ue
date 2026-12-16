"""Measure the original idle frames for Slate without changing any PNGs."""
import json
from pathlib import Path
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[1] / "Content/B/battleunits"


def measure(directory, count):
    folder = ROOT / directory
    manifest = folder / "animation.json"
    clip = json.loads(manifest.read_text())["actions"]["idle"] if manifest.exists() else {}
    crops = clip.get("frameCropBoxes")
    frames = []
    for index in range(count):
        with Image.open(folder / "idle" / f"{index + 1}.png") as image:
            # Indexed PNGs in the advanced sets store alpha in the palette.
            alpha = image.convert("RGBA").getchannel("A").point(lambda a: 255 if a >= 96 else 0)
            left, top, right, bottom = alpha.getbbox()
            # Register trimmed sprites on the original animation canvas. Unregistered
            # clips already share a centre line and use the visible foot as baseline.
            x, y = crops[index][:2] if crops else (-image.width / 2, -bottom)
            feet = alpha.crop((0, bottom - 5, image.width, bottom)).getbbox()
            frames.append((x, y, x + left, y + top, x + right, y + bottom, x + feet[0], x + feet[2]))

    left = min(f[2] for f in frames)
    right = max(f[4] for f in frames)
    top = min(f[3] for f in frames)
    bottom = max(f[5] for f in frames)
    foot_left = min(f[6] for f in frames)
    foot_right = max(f[7] for f in frames)
    return dict(width=right-left, height=bottom-top, footX=(foot_left+foot_right-left-right)/2,
                footWidth=foot_right-foot_left,
                offsets=[[f[0]-(left+right)/2, f[1]-bottom] for f in frames])


if __name__ == "__main__":
    print(json.dumps([measure(*item) for item in json.load(sys.stdin)]))
