"""Build the heavy type used for live progress, version and the title screen's fallback text."""
from pathlib import Path
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

project = Path(__file__).resolve().parents[1]
source = project.parents[2] / 'tools/fonts/src/NotoSansSC[wght].ttf'
font = TTFont(source, recalcTimestamp=False)
text = ''.join(map(chr, range(32, 127))) + '肉鸽兵团部队集结中进入游戏'
missing = set(text).difference(map(chr, font.getBestCmap()))
if missing:
    raise ValueError(f'Missing title glyphs: {sorted(missing)}')
options = subset.Options()
options.name_IDs += [13, 14]  # Preserve the license and its URL, see B/fonts/noto-OFL.txt.
sub = subset.Subsetter(options)
sub.populate(text=text)
sub.subset(font)
instantiateVariableFont(font, {'wght': 900}, inplace=True)
font.save(project / 'Content/B/fonts/title-sc.ttf')
