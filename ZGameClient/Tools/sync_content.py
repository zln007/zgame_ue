"""Run from the ZCDS checkout. Preserve original game exports byte for byte."""
import json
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
           'battleunits/ghost_tamer/', 'battleunits/ghost_tamer_v2/',  # registered GIF masters
           'battleunits/ghost_captain/', 'battleunits/ghost_captain_v2/',  # registered rig masters
           'battleunits/grim_reaper/', 'battleunits/scales_arbiter/',
           'battleunits/zombie_v2/decay/attack/', 'battleunits/zombie_v2/decay/animation.json',
           'battleunits/vampire_v2/attack/', 'battleunits/vampire_v2/animation.json',
           'battleunits/knight/attack/', 'battleunits/knight/animation.json',  # prepare_knight_attack.cjs
           'badges/common/buff_105.png', 'badges/common/buff_106.png', 'badges/common/buff_107.png',
           'badges/common/buff_110.png', 'badges/common/buff_111.png', 'badges/common/buff_112.png',
           # Smooth multi-frame idle upgrades (keep UE ArtSource authoritative)
           *(f'battleunits/{u}/{sub}' for u in (
               'shieldman', 'shieldman_v2', 'pikeman', 'pikeman_v2', 'archer', 'archer_v2',
               'monk', 'monk_v2', 'deathsworn', 'deathsworn_v2', 'knight', 'knight_v2',
               'archmage', 'archmage_v2', 'angel', 'skeleton', 'skeleton_v2', 'zombie', 'zombie_v2',
               'ghost', 'ghost_v2', 'gargoyle', 'gargoyle_v2', 'vampire', 'vampire_v2',
           ) for sub in ('idle/', 'hd3/idle/', 'animation.json')),
           'battleunits/zombie_v2/decay/idle/')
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
        if folder == 'battleunits' and len(rest) >= 2:
            # Omit disabled placeholder art, obsolete overlays and duplicated per-action metadata.
            if (rest[0] == 'bone_dragon' or 'staff_fx' in rest or 'holy_sword_mask' in rest or
                    (len(rest) == 3 and rest[1] in {'idle', 'run', 'attack'} and rest[2] == rest[1] + '.json')):
                continue
        # Only the registered export belongs in the staged battle animation tree.
        # Effects keep their runtime paths. The decay skin has a nested source rig.
        motion = (folder == 'battleunits' and len(rest) >= 2 and
                  rest[1] in {'animation.json', 'idle', 'run', 'attack', 'attack2', 'skill', 'hd', 'hd3', 'decay'})
        dst = (project / 'ArtSource' if motion else content / 'B') / relative
        if dst in paths and folder != 'battleunits' and paths[dst].read_bytes() != src.read_bytes():
            raise ValueError((src, paths[dst]))
        paths[dst] = src
# The mounted units' old packages contain extra idle frames. The hotpatch
# manifest takes precedence over the earlier bundle for both forms.
for unit in ('knight', 'knight_v2'):
    folder = project / 'ArtSource/battleunits' / unit
    manifest = paths.get(folder / 'animation.json') or (folder / 'animation.json')
    if manifest.is_file():
        names = set(json.loads(manifest.read_text(encoding='utf-8'))['actions']['idle']['frames'])
        for dst in list(paths):
            if dst.parent == folder / 'idle' and dst.suffix == '.png' and dst.name not in names:
                del paths[dst]
for dst, src in paths.items():
    dst.parent.mkdir(parents=True, exist_ok=True)
    if not dst.exists() or dst.read_bytes() != src.read_bytes():
        shutil.copyfile(src, dst)
print(f'{len(paths)} resources synchronized')
