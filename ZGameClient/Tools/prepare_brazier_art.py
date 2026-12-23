#!/usr/bin/env python3
"""Split masters/lantern.png into lantern_body.png (flameless + restored back ring)
and lantern_front.png (front spears, gold band, charcoal bed) for M_Brazier animation.
"""
from collections import deque
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[4]
MASTERS = ROOT / "SrcTexture/buildings/abbey/courtyard_cartoon_v1/masters"
SRC = MASTERS / "lantern.png"
OUT_BODY = MASTERS / "lantern_body.png"
OUT_FRONT = MASTERS / "lantern_front.png"

def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)

def gold_band_bounds(x):
    """Outer dark-iron outline bounds (top_outer, bot_outer) of the front riveted gold band.
    Fitted directly to masters/lantern.png (1254x1254) for x in [395..855].
    """
    dx = (x - 625.0) / 145.0
    t_out = 349.0 - 9.5 * (dx * dx)
    b_out = 431.0 - 11.5 * (dx * dx)
    return t_out, b_out

def back_ring_profile(x):
    """Exact fitted curves for the rear iron ring hidden behind the flame."""
    dx = x - 625.0
    bevel_top = 169.5 + 0.00050 * dx * dx
    return (
        bevel_top - 13.0,  # outer top dark outline edge
        bevel_top,         # bevel top
        bevel_top + 11.5,  # bevel bottom / dark underside top
        bevel_top + 40.5,  # dark underside bottom
        bevel_top + 53.0,  # outer bottom dark outline edge
    )

def main():
    im = Image.open(SRC).convert("RGBA")
    arr = np.array(im, dtype=np.uint8)
    H, W = arr.shape[:2]
    assert (W, H) == (1254, 1254), f"Unexpected master size {W}x{H}"

    r = arr[:, :, 0].astype(np.int32)
    g = arr[:, :, 1].astype(np.int32)
    b = arr[:, :, 2].astype(np.int32)
    a = arr[:, :, 3].astype(np.int32)

    yy, xx = np.mgrid[0:H, 0:W]

    # Classify pixel families inside the brazier crown.
    # Iron outlines are near-black neutral brown: ~(41,19,15), R<58, R-B<40.
    # Flame outlines are reddish-brown: ~(86,21,1), R>=70, B<=25, R-B>=50.
    # Gold band rivets/metal live strictly between gold_band_bounds(x).
    is_iron_dark = (a > 120) & (r < 62) & (g < 42) & (b < 46) & ((r - b) < 40)
    is_iron_fill = (a > 120) & (b >= r - 8) & (r >= 45) & (r <= 190) & (g >= 40) & (g <= 190)
    is_gold_interior = np.zeros((H, W), dtype=bool)

    # Trace exact top & bottom iron outlines of the front gold band across x in [395..855].
    top_band_edge = np.zeros(W, dtype=np.float32)
    bot_band_edge = np.zeros(W, dtype=np.float32)
    for x in range(W):
        t0, b0 = gold_band_bounds(float(x))
        top_band_edge[x] = t0
        bot_band_edge[x] = b0
    # Refine top/bottom edge on exposed flame windows using the actual iron outline pixels
    for x in range(445, 810):
        t0, b0 = int(round(top_band_edge[x])), int(round(bot_band_edge[x]))
        # Search for dark iron run around t0
        lo, hi = max(0, t0 - 12), min(H, t0 + 14)
        ys = np.where(is_iron_dark[lo:hi, x])[0] + lo
        if len(ys) >= 4:
            top_band_edge[x] = float(ys[0])
        lo2, hi2 = max(0, b0 - 14), min(H, b0 + 12)
        ys2 = np.where(is_iron_dark[lo2:hi2, x])[0] + lo2
        if len(ys2) >= 4:
            bot_band_edge[x] = float(ys2[-1])

    # Mark the exact gold band + its dark borders (strictly x in [395..855]).
    in_x_band = (xx >= 395) & (xx <= 855)
    t_col = top_band_edge[xx]
    b_col = bot_band_edge[xx]
    # Note: center front spear rivet circle extends slightly above/below only inside x in [575..675]
    is_gold_band = in_x_band & (yy >= (t_col - 1.5)) & (yy <= (b_col + 1.5))

    # Detect actual charcoal/bowl boundary beneath the gold band via iron-dark + iron-fill flood from below.
    # Anything in the lower bowl below y=490 is guaranteed iron/charcoal/gold.
    is_lower_solid = np.zeros((H, W), dtype=bool)
    seed_y = 500
    for x in range(380, 875):
        if a[seed_y, x] > 180 and (is_iron_fill[seed_y, x] or is_iron_dark[seed_y, x]):
            is_lower_solid[seed_y, x] = True

    # Build a warm flame barrier check: a pixel is part of the static flame if it's warm-colored
    # (orange / amber / yellow / brown-red outline) and NOT inside the gold band, and NOT in the
    # lower rim (y >= 492), and inside the horizontal cavity [400..845].
    is_warm = (a > 16) & ((r - b) >= 42) & (r >= 68)
    is_flame_outline = (a > 16) & (r >= 60) & (r <= 145) & (g <= 65) & (b <= 32) & ((r - b) >= 44)
    in_cavity = (xx >= 400) & (xx <= 845) & (yy >= 0) & (yy <= 490)
    flame_candidate = in_cavity & (is_warm | is_flame_outline) & (~is_gold_band)

    # Also treat the tiny anti-aliased fringe between flame and transparent sky (y < 230) as flame.
    sky_fringe = (xx >= 455) & (xx <= 795) & (yy >= 0) & (yy <= 235) & (a > 0) & (~is_iron_fill) & (~is_iron_dark)
    # Exclude the left/right back spikes (outer sides of the spikes are iron, not warm)
    # Only include sky_fringe pixels adjacent to strong flame_candidate pixels via flood-fill below.

    # Flood-fill flame regions from known interior seeds (main body, peek below gold band L/R, tiny side peeks)
    seeds = [
        (120, 625),  # main upper flame
        (240, 560),  # mid-left flame
        (240, 710),  # mid-right flame
        (310, 510),  # left flame behind left spear
        (310, 735),  # right flame behind right spear
        (450, 515),  # below gold band, left
        (450, 725),  # below gold band, right
    ]
    flame_mask = np.zeros((H, W), dtype=bool)
    q = deque()
    for sy, sx in seeds:
        if flame_candidate[sy, sx]:
            flame_mask[sy, sx] = True
            q.append((sy, sx))
    # 8-connected flood across flame_candidate + anti-aliased flame edges touching flame
    # First flood strictly across strong flame pixels (avoid leaking past dark iron outlines)
    strong_flame = in_cavity & ((is_warm & (a > 40)) | is_flame_outline) & (~is_gold_band) & (~is_iron_dark) & (~is_iron_fill)
    while q:
        cy, cx = q.popleft()
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            ny, nx = cy + dy, cx + dx
            if 0 <= ny < H and 0 <= nx < W and not flame_mask[ny, nx]:
                if strong_flame[ny, nx]:
                    flame_mask[ny, nx] = True
                    q.append((ny, nx))

    # Also catch any remaining isolated flame pockets strictly inside the cavity (e.g. narrow peeks
    # between front spear and gold band, or behind left/right side edges).
    # Any pixel in cavity that is bright flame orange/yellow/cream (R>180, R-B>100) not in gold band.
    bright_flame = in_cavity & (a > 60) & (r > 175) & ((r - b) > 95) & (~is_gold_band)
    # Exclude extreme outer side-band gold peeking behind outer bars (x<442 or x>812)
    bright_flame &= (xx >= 445) & (xx <= 808) & (yy <= 485)
    for sy, sx in zip(*np.where(bright_flame & (~flame_mask))):
        if not flame_mask[sy, sx]:
            flame_mask[sy, sx] = True
            q.append((sy, sx))
    while q:
        cy, cx = q.popleft()
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            ny, nx = cy + dy, cx + dx
            if 0 <= ny < H and 0 <= nx < W and not flame_mask[ny, nx]:
                if strong_flame[ny, nx]:
                    flame_mask[ny, nx] = True
                    q.append((ny, nx))

    # Expand flame_mask by 2px into semi-transparent/warm anti-aliased fringes ONLY where it is
    # NOT solid iron fill and NOT deep black iron outline and NOT inside the gold band.
    expanded = flame_mask.copy()
    for _ in range(3):
        nxt = expanded.copy()
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dy == 0 and dx == 0:
                    continue
                shifted = np.roll(np.roll(expanded, dy, axis=0), dx, axis=1)
                fringe = shifted & in_cavity & (~is_gold_band) & (~is_iron_fill) & (
                    ((r - b) >= 22) | (a < 180)
                ) & (a > 0)
                nxt |= fringe
        expanded = nxt
    flame_mask = expanded

    # --- Build lantern_body.png ---
    body = arr.copy()
    # Erase flame pixels cleanly
    body[flame_mask, 3] = 0
    body[flame_mask, :3] = 0

    # Gently clean warm brown bleed on any remaining iron outline pixels directly bordering flame_mask
    adj_flame = np.zeros((H, W), dtype=bool)
    for dy in (-2, -1, 0, 1, 2):
        for dx in (-2, -1, 0, 1, 2):
            adj_flame |= np.roll(np.roll(flame_mask, dy, axis=0), dx, axis=1)
    bleed = adj_flame & (body[:, :, 3] > 60) & in_cavity & (~is_gold_band) & (
        (body[:, :, 0].astype(np.int32) - body[:, :, 2].astype(np.int32)) >= 18
    ) & (body[:, :, 0].astype(np.int32) < 150) & (body[:, :, 1].astype(np.int32) < 70)
    body[bleed, 0] = 43
    body[bleed, 1] = 20
    body[bleed, 2] = 16

    # Smoothly reconstruct the hidden rear iron ring across the flame gap [465..805].
    # First clear any tiny leftover warm/chipped fragments right inside the reconstructed ring band
    # where the right edge of the flame cut across the bevel (x=700..770), then composite cleanly
    # only into pixels that are not already fully opaque untouched iron.
    c_out = np.array([42.0, 20.0, 16.0])
    c_bevel_l = np.array([113.0, 106.0, 136.0])
    c_bevel_r = np.array([124.0, 118.0, 152.0])
    c_inner = np.array([64.0, 53.0, 65.0])
    # Erase the tiny chipped brown/grey notch along x=700..775 inside the ring only if touched by flame
    for x in range(470, 805):
        y_top_out, y_bev_top, y_bev_bot, y_in_bot, y_bot_out = back_ring_profile(float(x))
        t_lr = np.clip((x - 485.0) / 240.0, 0.0, 1.0)
        c_bevel = c_bevel_l * (1.0 - t_lr) + c_bevel_r * t_lr
        y0 = max(0, int(np.floor(y_top_out - 2)))
        y1 = min(H, int(np.ceil(y_bot_out + 2)))
        # Never overwrite the untouched solid right-back spike tip above y_top_out
        for y in range(y0, y1):
            cur_a = body[y, x, 3]
            if cur_a >= 250 and not (700 <= x <= 740 and y >= y_bev_top - 4 and y <= y_bot_out and adj_flame[y, x]):
                continue
            yf = float(y)
            a_top = smoothstep(y_top_out - 1.2, y_top_out + 0.8, yf)
            a_bot = 1.0 - smoothstep(y_bot_out - 0.8, y_bot_out + 1.2, yf)
            ring_a = float(a_top * a_bot)
            if ring_a <= 0.01:
                continue
            col = c_out.copy()
            w_bev = smoothstep(y_bev_top - 1.0, y_bev_top + 1.0, yf) * (1.0 - smoothstep(y_bev_bot - 1.0, y_bev_bot + 1.0, yf))
            w_in = smoothstep(y_bev_bot - 1.0, y_bev_bot + 1.0, yf) * (1.0 - smoothstep(y_in_bot - 1.0, y_in_bot + 1.0, yf))
            col = col * (1.0 - w_bev) + c_bevel * w_bev
            col = col * (1.0 - w_in) + c_inner * w_in
            if 700 <= x <= 740 and adj_flame[y, x]:
                body[y, x, :3] = np.clip(np.round(col), 0, 255).astype(np.uint8)
                body[y, x, 3] = np.clip(np.round(ring_a * 255.0), 0, 255).astype(np.uint8)
                continue
            fg_a = cur_a / 255.0
            bg_a = ring_a * (1.0 - fg_a)
            out_a = fg_a + bg_a
            if out_a > 0.0:
                out_rgb = (body[y, x, :3].astype(np.float32) * fg_a + col * bg_a) / out_a
                body[y, x, :3] = np.clip(np.round(out_rgb), 0, 255).astype(np.uint8)
                body[y, x, 3] = np.clip(np.round(out_a * 255.0), 0, 255).astype(np.uint8)

    # Also restore the tiny missing dark outline wedge right under the right back ring
    # where the flame outline touched the upper-right back spike's inner corner (x=760..792).
    # Note: do NOT fill the open sky below the back ring; just check the visual preview.

    # --- Build lantern_front.png ---
    # Strictly preserve ONLY the foreground parts that occlude the flame:
    # 1. Three front iron spears + vertical bars (tightly following spearhead cones, no rear stubs)
    # 2. Front gold riveted band (inside gold_band_bounds, x in [402..850])
    # 3. Front charcoal lumps inside the bowl (y in [425..518])
    front = np.zeros_like(arr)
    # Tight triangular envelopes around the upper spearheads (excluding rear ring & rear spikes)
    # Left front spear tip ~(446, 206), shoulders ~(394, 306) & ~(478, 306)
    left_tip = (yy >= 205) & (yy < 306) & (xx >= 443 - (yy - 205) * 0.49) & (xx <= 449 + (yy - 205) * 0.34)
    # Center front spear tip ~(625, 212), shoulders ~(572, 320) & ~(678, 320)
    mid_tip = (yy >= 210) & (yy < 320) & (xx >= 622 - (yy - 210) * 0.54) & (xx <= 628 + (yy - 210) * 0.54)
    # Right front spear tip ~(809, 207), shoulders ~(768, 306) & ~(855, 306)
    right_tip = (yy >= 207) & (yy < 306) & (xx >= 806 - (yy - 207) * 0.36) & (xx <= 812 + (yy - 207) * 0.48)
    # Lower bars + riveted gold band + charcoal bed (strictly stopping at y=516, no lower gold corners)
    front_env = (
        left_tip | mid_tip | right_tip |
        ((xx >= 398) & (xx <= 488) & (yy >= 306) & (yy <= 516)) |
        ((xx >= 565) & (xx <= 685) & (yy >= 320) & (yy <= 516)) |
        ((xx >= 764) & (xx <= 855) & (yy >= 306) & (yy <= 516)) |
        (is_gold_band & (xx >= 402) & (xx <= 850)) |
        ((xx >= 425) & (xx <= 830) & (yy >= 425) & (yy <= 516))
    )
    # Exclude the tiny far-side sliver of outer gap outside left/right bars above the charcoal
    front_mask = front_env & (~flame_mask) & (arr[:, :, 3] > 0)
    front[front_mask] = arr[front_mask]
    front[bleed & front_mask, 0] = 43
    front[bleed & front_mask, 1] = 20
    front[bleed & front_mask, 2] = 16
    # Ensure bottom edge of lantern_front smoothly terminates inside the bowl (never leaks below y=530)
    # Wait: rows 515..530 are solid bowl/gold anyway, so keep full alpha there.

    Image.fromarray(body, "RGBA").save(OUT_BODY)
    Image.fromarray(front, "RGBA").save(OUT_FRONT)

    # Report verification stats
    diff_lower = np.abs(body[550:, :, :].astype(np.int32) - arr[550:, :, :].astype(np.int32)).max()
    print(f"Saved {OUT_BODY.name} and {OUT_FRONT.name}")
    print(f"Flame mask pixels removed: {int(flame_mask.sum())}")
    print(f"Front mask pixels kept: {int(front_mask.sum())}")
    print(f"Max RGBA diff in lower body (y>=550): {diff_lower}")

if __name__ == "__main__":
    main()
