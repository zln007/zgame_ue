"""Subset the project's Noto Sans SC for Slate, including nested skill text."""
from pathlib import Path
import re
import sys
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

project = Path(__file__).resolve().parents[1]
root = project.parents[2]
chars = set(map(chr, range(32, 127)))
cartoon_only = "--cartoon-only" in sys.argv
if cartoon_only:
    chars.update(map(chr, TTFont(project / "Content/B/fonts/landscape-sc.ttf").getBestCmap()))
else:
    chars.update(sys.stdin.read())
# Prefer the just-exported hand table. Landscape-only staging uses the live card names.
for name in ('Hand.rules', 'Equipment.rules'):
    hand = Path("Content/B/config") / name
    for folder in (project, root / "UEProject/zgame_ue/ZGameClient"):
        if (folder / hand).is_file():
            chars.update((folder / hand).read_text(encoding="utf-8"))
            break
# Also include the text in the native rule editor and the localized ZAIR string fields.
# Only collect CJK and punctuation from the binary, ignoring the numeric record fields.
config = root / "assets/sub_package/config"
chars.update((config / "AiSandbox.json").read_text())
labels = (config / "AiRules.bin").read_bytes().decode("utf-8", errors="ignore")
chars.update(re.findall(r"[一-鿿。，、；：！？（）【】《》·…“”「」]", labels))
for source in (project / "Source/ZGameClient").glob("*"):
    if source.suffix not in {".cpp", ".inl", ".h"}:
        continue
    for literal in re.findall(r'TEXT\("([^"]*)"\)', source.read_text()):
        chars.update(literal)
chars = {c for c in chars if c.isprintable()}
font = TTFont(root / "tools/fonts/src/NotoSansSC[wght].ttf", recalcTimestamp=False)
missing = chars.difference(map(chr, font.getBestCmap()))
if missing:
    raise ValueError(f"Missing UI glyphs: {sorted(missing)}")
options = subset.Options()
options.name_IDs += [13, 14]  # Preserve the license and its URL.
sub = subset.Subsetter(options)
sub.populate(text="".join(sorted(chars)))
sub.subset(font)
# Heavy, rounded strokes keep the Chinese labels readable against the wood and enamel.
instantiateVariableFont(font, {"wght": 820}, inplace=False).save(project / "Content/B/fonts/lobby-sc.ttf")
if not cartoon_only:
    instantiateVariableFont(font, {"wght": 540}, inplace=True)
    font.save(project / "Content/B/fonts/landscape-sc.ttf")
(project / "Content/B/fonts/noto-OFL.txt").write_bytes((root / "docs/licenses/noto-OFL.txt").read_bytes())
print(f"Slate font: {len(chars)} glyphs")
