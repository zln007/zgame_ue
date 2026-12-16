"""Run from the ZCDS checkout. Preserve original game exports byte for byte."""
from pathlib import Path
import shutil

project = Path(__file__).resolve().parents[1]
assets = project.parents[2] / 'assets'
content = project / 'Content'
# The seraph clips and holy-sword sockets are generated together in UE by
# prepare_seraph_frames.cjs. Legacy poses must not overwrite either on export.
retired = ('battleunits/angel/card_hd/', 'battleunits/angel/effect/card_hd/',
           'battleunits/angel/flight/', 'battleunits/angel_v2/', 'fx/holy_sword/manifest.json')
paths = {}
for bundle in ('sub_package', 'hotpatch_package'):
    root = assets / bundle
    assert root.is_dir(), root
    for src in sorted(root.rglob('*')):
        if src.suffix.lower() not in {'.png', '.jpg', '.ttf', '.json', '.bin', '.tmx'}:
            continue
        folder, *rest = src.relative_to(root).parts
        folder = 'battleunits' if folder == 'battleunit' else folder
        relative = Path(folder, *rest)
        if relative.as_posix().startswith(retired):
            continue
        dst = content / 'B' / relative
        if dst in paths and folder != 'battleunits' and paths[dst].read_bytes() != src.read_bytes():
            raise ValueError((src, paths[dst]))
        paths[dst] = src
for dst, src in paths.items():
    dst.parent.mkdir(parents=True, exist_ok=True)
    if not dst.exists() or dst.read_bytes() != src.read_bytes():
        shutil.copyfile(src, dst)
print(f'{len(paths)} resources synchronized')

# The old exported death knight is a single frame with a baked checkerboard.
# Keep the transparent, registered sequence separate from the mirrored Cocos data.
source = assets.parent / 'SrcTexture' / 'character2' / '死亡骑士' / 'idle'
idle = content / 'B' / 'battleunits' / 'death_knight' / 'registered' / 'idle'
idle.mkdir(parents=True, exist_ok=True)
for index in range(1, 12):
    src = source / f'hero_death_knight_{index:04}.png'
    dst = idle / f'{index}.png'
    if not dst.exists() or dst.read_bytes() != src.read_bytes():
        shutil.copyfile(src, dst)
