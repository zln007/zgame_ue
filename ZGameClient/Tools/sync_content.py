"""Run from the ZCDS checkout. Preserve original game exports byte for byte."""
from pathlib import Path
import shutil

project = Path(__file__).resolve().parents[1]
assets = project.parents[2] / 'assets'
content = project / 'Content'
# The seraph clips and holy-sword sockets are generated together in UE by
# prepare_seraph_frames.cjs. The infection and attack-down icons are also authored for UE.
retired = ('config/Bond.bin', 'buildings/vampire_castle/',
           'battleunits/angel/card_hd/', 'battleunits/angel/effect/card_hd/',
           'battleunits/angel/flight/', 'battleunits/angel_v2/', 'fx/holy_sword/manifest.json',
           'battleunits/death_knight/', 'battleunits/death_knight_v2/',  # prepare_death_knight_frames.cjs
           'battleunits/necromancer/', 'battleunits/necromancer_v2/',  # prepare_necromancer_frames.cjs
           'battleunits/oni_samurai/', 'battleunits/oni_samurai_v2/',  # registered GIF masters
           'battleunits/grim_reaper/', 'battleunits/scales_arbiter/',
           'battleunits/zombie_v2/decay/attack/', 'battleunits/zombie_v2/decay/animation.json',
           'battleunits/vampire_v2/attack/', 'battleunits/vampire_v2/animation.json',
           'badges/common/buff_105.png', 'badges/common/buff_106.png', 'badges/common/buff_107.png',
           'badges/common/buff_110.png', 'badges/common/buff_111.png', 'badges/common/buff_112.png')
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
