"""Rebuild the unarmed zombie king's attack from the white-background take.

Run with Python 3, numpy, scipy, pillow and imageio-ffmpeg, then run
node Tools/export_battle_137.cjs zombie_v2/decay. Both support --check.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re
import subprocess

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

PROJECT = Path(__file__).resolve().parents[1]
SOURCE = PROJECT.parents[2] / 'SrcTexture/character2/尸王'
REGISTER = SOURCE / 'animation_source_registered/decay'
SKIN = PROJECT / 'ArtSource/battleunits/zombie_v2/decay'
PREVIEW = PROJECT.parents[2] / 'outputs/shiwang-attack'
VIDEO = SOURCE / 'attack.mp4'
# No return in the take. End on the recorded open hands in reverse order.
POSES = [6, 11, 60, 67, 68, 69, 73, 78, 86, 5, 4, 3, 2, 0]
PIVOT = (68.5, 90)
FOOT = (600, 697)
# 580 px standing height, 395 px stance and eye line match the decay idle.
PIXELS_PER_UNIT = 9.25
HD = 343
TAKE_SHA = '8bc10969baea0339360788b1f74321ab4c2768c5e5658602394b5341987cb731'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def decode():
    exe = os.environ.get('FFMPEG')
    if not exe:
        import imageio_ffmpeg
        exe = imageio_ffmpeg.get_ffmpeg_exe()
    ids = sorted(POSES)
    select = '+'.join(f'eq(n\\,{i})' for i in ids)
    result = subprocess.run([exe, '-nostdin', '-hide_banner', '-i', str(VIDEO),
                             '-vf', 'showinfo,select=' + select, '-fps_mode', 'passthrough',
                             '-an', '-pix_fmt', 'rgb24', '-f', 'rawvideo', '-'], check=True, capture_output=True)
    log = result.stderr.decode()
    pts = [round(float(t)*1000) for t in re.findall(r'pts_time:([\d.]+)', log)]
    assert len(pts) == 97 and pts[68] == 2833 and '1280x720' in log, 'Recheck take and contact frame'
    raw = np.frombuffer(result.stdout, np.uint8).reshape(len(ids), 720, 1280, 3)
    fps = float(re.search(r'([\d.]+) fps,', log)[1])
    return dict(zip(ids, raw)), pts, fps


def key(rgb):
    # The entire silhouette is inked. Keep enclosed skin, yellow eyes and bone.
    # The gray oval is brighter than the dark contour. Ignore the corner label.
    lum = rgb.astype(np.float32).mean(2)
    ink = lum < 116
    ink[:, :255] = False
    ink[:, 1110:] = False
    shapes, _ = nd.label(nd.binary_closing(ink, np.ones((3, 3))), np.ones((3, 3)))
    body = shapes == (np.bincount(shapes.ravel())[1:].argmax()+1)
    # Fill the enclosed paint, but keep white openings between fingers and limbs.
    # A warm bone highlight has saturation. Only a neutral white may punch through.
    neutral = np.ptp(rgb, axis=2)
    white = nd.binary_propagation((lum > 224) & (neutral < 10),
                                  mask=(lum > 125) & (neutral < 24))
    body = nd.binary_fill_holes(body) & ~white
    assert not body[[0, -1]].any() and not body[:, [0, -1]].any()
    # Estimate subpixel coverage against white or the gray ground shadow.
    # Sample the original black outline at the boundary, never the matte.
    edge = nd.binary_dilation(body) ^ nd.binary_erosion(body, iterations=2)
    bg = nd.maximum_filter(lum, 7)
    alpha = np.where(edge, np.clip((bg-lum)/np.maximum(bg-12, 1), 0, 1), body.astype('f'))
    alpha[edge & (alpha < .10)] = 0
    color = rgb.copy()
    color[edge & (alpha < .98)] = (23, 15, 15)
    color[alpha == 0] = 0
    return Image.fromarray(np.dstack((color, np.rint(alpha*255).astype('uint8'))))


def recover(actor, rest, src):
    """Two in-between poses. Turn the torso at the waist, retaining the planted legs."""
    low = src == 86
    # Cut at the torn hem, front arm and belt. Use the opening pose behind
    # the arm for the parts of the legs obscured by the fists in the take.
    hem = ([(40,516),(124,495),(153,478),(168,474),(179,464),(185,487),(201,459),
            (217,475),(222,470),(240,480),(242,499),(254,516),(278,558),
            (281,581),(300,594),(303,624),(317,638),(323,664),(338,678),
            (345,689),(374,697),(389,692),(404,692),(415,685),(423,686),
            (430,676),(432,661),(445,655),(450,639),(442,610),(450,593),
            (430,562),(410,562),(395,554),(379,557),(360,538),
            (390,525),(406,513),(420,490),(448,507),(457,558),(464,625),
            (487,633),(491,710),(775,710)] if low else
           [(48,512),(125,466),(154,428),(169,460),(178,442),(202,466),
            (218,498),(235,506),(241,522),(255,554),(266,580),(278,592),
            (288,611),(334,623),(348,613),(367,615),(381,599),(378,583),
            (389,569),(390,553),(365,545),(340,533),(330,514),(347,507),
            (362,511),(366,531),(383,539),(394,532),(389,493),(372,483),
            (397,459),(396,423),(435,459),(450,522),(775,545)])
    def cut(sprite, points):
        mask = Image.new('L', actor.size)
        ImageDraw.Draw(mask).polygon([(x+320, y) for x,y in points], 255)
        return Image.composite(sprite, Image.new('RGBA', actor.size), mask)
    torso = cut(actor, [(0,0)] + hem + [(775,0)])
    leg_top = ([(92,508),(144,461),(206,428),(338,419),(402,443),(470,488)] if low else
               [(85,468),(140,398),(211,380),(347,423),(398,446),(460,512)])
    legs = cut(rest, leg_top + [(570,720),(0,720)])
    # Keep an ink line where the fingers lift away from the toes.
    edge = np.asarray(torso.getchannel('A')) > 127
    contour = edge & ~nd.binary_erosion(edge, iterations=3)
    torso.paste((26, 16, 15, 255), (0, 0, *actor.size), Image.fromarray(contour))
    torso = torso.rotate(14 if low else -13, Image.Resampling.BICUBIC, center=(600,475))
    return Image.alpha_composite(legs, torso)


def register(actor, side):
    # One transform from the original for each density. BOX after 4x
    # premultiplied cubic sampling preserves partial ink without ringing.
    scale = PIXELS_PER_UNIT * 137 / (4*side)
    x, y = (v - p * PIXELS_PER_UNIT for v, p in zip(FOOT, PIVOT))
    return actor.convert('RGBa').transform((side*4, side*4), Image.Transform.AFFINE,
        (scale, 0, x, 0, scale, y), Image.Resampling.BICUBIC).resize(
        (side, side), Image.Resampling.BOX).convert('RGBA')


def png(im):
    buf = io.BytesIO()
    im.save(buf, 'PNG', compress_level=9)
    return buf.getvalue()


def json_bytes(value):
    return (json.dumps(value, ensure_ascii=False, indent=2)+'\n').encode()


def review(frames, times):
    PREVIEW.mkdir(parents=True, exist_ok=True)
    panels = []
    sheet = Image.new('RGB', (4*288, 4*254), '#1b1d27')
    draw = ImageDraw.Draw(sheet)
    for i, (actor, ms) in enumerate(zip(frames, times)):
        pic = Image.new('RGB', (286, 228), '#3c4757')
        pic.paste(actor, (-40, -8), actor)
        panels.append(pic)
        x, y = i%4*288, i//4*254
        sheet.paste(pic, (x,y))
        draw.text((x+10,y+232), f'#{i+1:02}    src {POSES[i]:02}    {ms} ms' + ('    HIT' if i==4 else ''),
                  fill='#ffcc6c' if i==4 else '#eff3ff', font_size=14)
    # The spare cells show the raw knuckles and toes at 3x for checking the matte.
    detail = panels[4].crop((86,146,277,222)).resize((573,228), Image.Resampling.NEAREST)
    sheet.paste(detail, (576,762))
    draw.text((586,994), '#05    160 ms    /    3x', fill='#ffcc6c', font_size=14)
    sheet.save(PREVIEW/'attack-frames.png')
    ends = np.rint(np.cumsum([0]+times)/10).astype(int)*10
    panels[0].save(PREVIEW/'attack-body.gif', save_all=True, append_images=panels[1:],
                   loop=0, duration=np.diff(ends).tolist(), disposal=2)
    directory = PROJECT/'Saved/Review/ZombieKing/attack'
    directory.mkdir(parents=True, exist_ok=True)
    (directory/'loop.gif').write_bytes((PREVIEW/'attack-body.gif').read_bytes())
    panels[0].save(directory/'slow.gif', save_all=True, append_images=panels[1:],
                   loop=0, duration=[n*2 for n in times], disposal=2)
    sheet.save(directory/'frames.png')
    wrists = Image.new('RGB', (4*165, 104))
    for i, panel in enumerate(panels[4:8]):
        wrists.paste(panel.crop((89,122,253,226)), (165*i,0))
    wrists.save(directory/'wrist-05-08.png')
    check = Image.new('RGB', (6*240, 5*222))
    idle = PROJECT / 'Content/B/battleunits/zombie_v2/decay/frames137'
    plate = Image.new('RGBA', (HD, HD))
    crop = json.loads((idle/'animation.json').read_text())['actions']['idle']['frameCropBoxes'][0]
    plate.paste(Image.open(idle/'idle/1.png'), crop[:2])
    for i, actor in enumerate([plate]+frames):
        for j, bg in enumerate(('#23202c', '#e1ebec')):
            tile = Image.new('RGB', (240,222), bg)
            d = ImageDraw.Draw(tile)
            d.line((116,0,116,222), fill='#7e8891')
            d.line((0,210,240,210), fill='#a06f55')
            tile.paste(actor, (-55,-15), actor)
            check.paste(tile, (i%3*480+j*240,i//3*222))
    check.save(PREVIEW/'alignment.png')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--check', action='store_true')
    mode.add_argument('--preview', action='store_true')
    args = parser.parse_args()
    manifest = json.loads((SKIN/'animation.json').read_text())
    clip = manifest['actions']['attack']
    times = clip['durationMs']
    assert len(times) == len(POSES) and sum(times) == 840 and clip['hitFrame'] == 5
    assert sum(times[:4]) == clip['hitTimeMs'] == 160 and not clip['loop']
    ratio = float(subprocess.check_output(['node', '-p', "require('./Tools/battle_sprite.cjs').battleRatio"], cwd=PROJECT))
    assert sha(VIDEO.read_bytes()) == TAKE_SHA, 'Recheck the pose indices, hand sockets and cut lines for this take'
    raw, pts, fps = decode()
    take = dict(source='attack.mp4', sha256=TAKE_SHA, sourceSize=[1280, 720],
                sourceFps=fps, sourceFrameCount=len(pts), flipped=False, loop=False, pivot=FOOT,
                pixelsPerUnit=PIXELS_PER_UNIT, sourceCanvas=[137,137], hdSide=HD, hitFrame=5, hitTimeMs=160,
                hitSourceFrame0=68, strippedGroundWave=[68,69,73,78], cleanGroundSourceFrame0=86,
                recoveryStartFrame=9, recoveryLegSourceFrame0=11,
                recoveryTorsoDegrees=[14,-13], frames=[])
    # A fixed lossless window on the 343 plate for the existing 256px fallback.
    # export_battle_137.cjs reconstructs it pixel-for-pixel, then runs cleanMatte.
    shift = (44, 16)
    clip.update(density=HD/137*ratio, frames=[])
    pending, frames = {}, []
    for i, src in enumerate(POSES):
        rgb = raw[src].copy()
        if src in take['strippedGroundWave']:
            # Replace only the contaminated floor strip from the same stationary
            # pose after the wave fades. This also locks the knuckles during impact.
            rgb[590:] = raw[take['cleanGroundSourceFrame0']][590:]
        actor = key(rgb)
        if src in (86, 5):
            actor = recover(actor, key(raw[take['recoveryLegSourceFrame0']]), src)
        hd, lo = register(actor, HD), register(actor, 137)
        filename = f'{i+1}.png'
        for im in (lo, hd):
            a = np.array(im.getchannel('A'))
            assert np.any((a > 0) & (a < 255)) and not (a[[0,-1]].any() or a[:, [0,-1]].any())
        frames.append(hd)
        small, big = png(lo), png(hd)
        pending[REGISTER/'attack'/filename] = small
        pending[REGISTER/'hd/attack'/filename] = big
        take['frames'].append(dict(frame=i+1, sourceFrame0=src, sourceTimeMs=pts[src], durationMs=times[i],
                                   sha256=sha(small), hdSha256=sha(big), alphaBox=hd.getbbox()))
        x,y = shift
        l,t,r,b = hd.getbbox()
        assert x < l < r < x+256 and y < t < b < y+256
        pending[SKIN/'attack'/filename] = png(hd.crop((x,y,x+256,y+256)))
        clip['frames'].append(dict(box=[l-x,t-y,r-x,b-y],pivot=[v*HD/137-s for v,s in zip(PIVOT, shift)]))
    assert len(set(f['sha256'] for f in take['frames'])) == len(POSES)
    for i, frame in enumerate(frames):
        alpha = np.asarray(frame.getchannel('A'))
        assert abs(np.where(alpha >= 96)[0].max()+1 - PIVOT[1]*HD/137) < HD/137
        if 4 <= i < 8:
            # Both hands must stay planted at the sockets in ZZombieSlam.h.
            for x, y in ((9.73,.43), (32.11,1.62)):
                px, py = round((PIVOT[0]+x)*HD/137), round((PIVOT[1]-y)*HD/137)
                assert alpha[py-3:py+2,px-2:px+3].max() > 180, (i+1, x, y)
    pending[REGISTER/'source.json'] = json_bytes(dict(unit='zombie_v2/decay',pivot=PIVOT,actions=dict(attack=take)))
    pending[SKIN/'animation.json'] = json_bytes(manifest)
    if not args.check:
        review(frames, times)
    if not args.preview:
        for path,data in pending.items():
            if path.is_file() and path.read_bytes() == data:
                continue
            assert not args.check, f'Out of sync: {path}'
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(data)
    print(f'Attack {len(POSES)} frames / {sum(times)} ms, contact at {pts[68]} ms -> 160 ms')


if __name__ == '__main__':
    main()
