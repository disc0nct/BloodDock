#!/usr/bin/env python3
"""Generate the BloodDock application icon: a glossy blood drop docking into a metallic dock bar."""
from PIL import Image, ImageDraw, ImageFilter
from io import BytesIO
import math, os, struct

S = 2048  # supersampled master
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)))

def lerp(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(len(a)))

def vertical_gradient(size, top, bottom, radius=0):
    w, h = size
    g = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    p = g.load()
    for y in range(h):
        c = lerp(top, bottom, y / max(1, h - 1))
        for x in range(w):
            p[x, y] = c
    if radius > 0:
        mask = Image.new("L", (w, h), 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], radius=radius, fill=255)
        g.putalpha(mask)
    return g

def drop_polygon(cx, cy, R, tip_y, steps=120):
    d = cy - tip_y
    if d <= R:
        d = R * 1.02
    yp = cy - (R * R) / d
    xp = R * math.sqrt(max(0.0, 1.0 - (R / d) ** 2))
    # tip -> left tangent point, quadratic curve
    pts = []
    T = (cx, tip_y)
    C = (cx - 0.36 * R, tip_y + 0.52 * (yp - tip_y))
    P = (cx - xp, yp)
    for i in range(steps):
        t = i / steps
        x = (1 - t) ** 2 * T[0] + 2 * (1 - t) * t * C[0] + t * t * P[0]
        y = (1 - t) ** 2 * T[1] + 2 * (1 - t) * t * C[1] + t * t * P[1]
        pts.append((x, y))
    # circle arc around bottom
    a0 = math.degrees(math.atan2(yp - cy, -xp))  # left tangent, e.g. -145 deg
    a1 = math.degrees(math.atan2(yp - cy, xp))   # right tangent, e.g. -35 deg
    # go from a0 down through 90deg (bottom) to a1: normalize start to (-180,180]
    if a0 < 0:
        a0 += 360.0  # 215 deg
    if a1 < 0:
        a1 += 360.0  # 325 deg
    # decreasing from 215 -> 325? bottom at 90+360=450? images y down: bottom is +90 deg.
    # We need angles 215 -> 180 -> 90 -> 0 -> -35(=325). Use start=a0 (215), end=360+a1(325)? no, 215 -> 325 decreasing?
    # Use direct parametrization: start at left tangent, sweep clockwise through bottom (angle 90) to right tangent.
    start = a0          # 215 deg
    end = a1            # 325 deg
    # sweep decreasing from 215 down to -35 (=325-360)
    end2 = a1 - 360.0   # -35 deg
    for i in range(1, steps + 1):
        t = i / steps
        a = math.radians(start + (end2 - start) * t)
        pts.append((cx + R * math.cos(a), cy + R * math.sin(a)))
    # right side back to tip
    C2 = (cx + 0.36 * R, tip_y + 0.52 * (yp - tip_y))
    P2 = (cx + xp, yp)
    for i in range(1, steps):
        t = i / steps
        x = (1 - t) ** 2 * P2[0] + 2 * (1 - t) * t * C2[0] + t * t * T[0]
        y = (1 - t) ** 2 * P2[1] + 2 * (1 - t) * t * C2[1] + t * t * T[1]
        pts.append((x, y))
    return pts

def make_icon():
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    # rounded-square backdrop
    pad = 104
    r = 430
    bg = vertical_gradient((S - 2 * pad, S - 2 * pad), (38, 48, 78, 255), (11, 15, 27, 255), 0)
    mask = Image.new("L", (S - 2 * pad, S - 2 * pad), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 2 * pad - 1, S - 2 * pad - 1], radius=r, fill=255)
    # radial crimson glow behind the drop
    glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    gp = glow.load()
    cx = S // 2
    gx, gy = cx, 1030
    for y in range(S):
        for x in range(S):
            d = math.hypot((x - gx) / 760.0, (y - gy) / 860.0)
            a = max(0.0, 1.0 - d)
            if a > 0:
                a = (a ** 2) * 115
                gp[x, y] = (255, 46, 74, int(a))
    glow = glow.filter(ImageFilter.GaussianBlur(40))

    base = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    base.alpha_composite(bg, (pad, pad))
    base.putalpha(mask.crop((0, 0, S - 2 * pad, S - 2 * pad)) if False else base.getchannel("A"))
    # apply rounded mask correctly
    rounded = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    rounded.paste(bg, (pad, pad), mask)
    # clip glow to rounded backdrop
    clip = Image.new("L", (S, S), 0)
    clip.paste(mask, (pad, pad))
    glow_clipped = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    glow_clipped.paste(glow, (0, 0), clip)
    rounded = Image.alpha_composite(rounded, glow_clipped)

    # subtle top-edge sheen + border
    d = ImageDraw.Draw(rounded)
    d.rounded_rectangle([pad, pad, S - pad - 1, S - pad - 1], radius=r, outline=(255, 255, 255, 38), width=7)
    sheen = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sheen)
    sd.rounded_rectangle([pad + 16, pad + 12, S - pad - 17, pad + 300], radius=r - 12, fill=(255, 255, 255, 12))
    sheen = sheen.filter(ImageFilter.GaussianBlur(30))
    sheen_clip = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sheen_clip.paste(sheen, (0, 0), clip)
    rounded = Image.alpha_composite(rounded, sheen_clip)

    # --- blood drop ---
    cx, cy, R = S // 2, 940, 292
    tip_y = 440
    pts = drop_polygon(cx, cy, R, tip_y)
    drop_mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(drop_mask).polygon(pts, fill=255)
    # glossy red gradient (top bright coral -> deep crimson)
    grad = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    p = grad.load()
    top_y, bot_y = tip_y, cy + R
    for y in range(top_y, bot_y + 1):
        t = (y - top_y) / max(1, (bot_y - top_y))
        if t < 0.45:
            c = lerp((255, 106, 112), (226, 36, 62), t / 0.45)
        else:
            c = lerp((226, 36, 62), (118, 10, 32), (t - 0.45) / 0.55)
        for x in range(cx - 340, cx + 341):
            p[x, y] = (*c, 255)
    # radial shading inside the round part
    shade = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sp = shade.load()
    for y in range(cy - R - 10, cy + R + 10):
        for x in range(cx - R - 10, cx + R + 10):
            dx = (x - (cx - 70)) / (R * 1.35)
            dy = (y - (cy - 80)) / (R * 1.35)
            d2 = dx * dx + dy * dy
            if d2 < 1.0:
                a = int(70 * (1.0 - d2) ** 1.5)
                sp[x, y] = (255, 170, 170, a)
    grad = Image.alpha_composite(grad, shade)
    drop = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    drop.paste(grad, (0, 0), drop_mask)
    # dark outline
    outline = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    od = ImageDraw.Draw(outline)
    od.line(pts + [pts[0]], fill=(74, 4, 22, 230), width=18, joint="curve")
    drop = Image.alpha_composite(drop, outline)
    # specular highlight (soft ellipse, upper-left of the round part)
    hi = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hi)
    hd.ellipse([cx - 178, cy - 196, cx - 52, cy - 92], fill=(255, 236, 236, 130))
    hd.ellipse([cx - 148, cy - 172, cx - 98, cy - 130], fill=(255, 255, 255, 165))
    hi = hi.filter(ImageFilter.GaussianBlur(12))
    drop = Image.alpha_composite(drop, Image.composite(hi, Image.new("RGBA", (S, S), (0, 0, 0, 0)), drop_mask))
    # rim light bottom right
    rim = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim)
    rd.arc([cx - R + 28, cy - R + 28, cx + R - 28, cy + R - 28], 20, 110, fill=(255, 140, 150, 70), width=12)
    rim = rim.filter(ImageFilter.GaussianBlur(7))
    drop = Image.alpha_composite(drop, Image.composite(rim, Image.new("RGBA", (S, S), (0, 0, 0, 0)), drop_mask))
    rounded = Image.alpha_composite(rounded, drop)

    # small falling droplets
    sdw = ImageDraw.Draw(rounded)
    for (dx, dy, rr) in [(cx + 6, 1322, 44), (cx - 2, 1420, 22)]:
        dpts = drop_polygon(dx, dy, rr, dy - int(rr * 1.9), steps=48)
        sdw.polygon(dpts, fill=(240, 58, 82, 245))
    # --- dock bar ---
    bx0, bx1, by0, by1 = 250, S - 250, 1510, 1782
    br = (by1 - by0) // 2
    bar_mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(bar_mask).rounded_rectangle([bx0, by0, bx1, by1], radius=br, fill=255)
    bar = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    bp = bar.load()
    for y in range(by0, by1 + 1):
        t = (y - by0) / max(1, by1 - by0)
        c = lerp((116, 136, 178), (34, 46, 78), t)
        for x in range(bx0, bx1 + 1):
            bp[x, y] = (*c, 255)
    bar = Image.composite(bar, Image.new("RGBA", (S, S), (0, 0, 0, 0)), bar_mask)
    # top highlight stripe
    stripe = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(stripe).rounded_rectangle([bx0 + 26, by0 + 16, bx1 - 26, by0 + 92], radius=40, fill=(255, 255, 255, 34))
    stripe = stripe.filter(ImageFilter.GaussianBlur(16))
    stripe_masked = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    stripe_masked.paste(stripe, (0, 0), bar_mask)
    bar = Image.alpha_composite(bar, stripe_masked)
    bd = ImageDraw.Draw(bar)
    bd.rounded_rectangle([bx0, by0, bx1, by1], radius=br, outline=(214, 228, 255, 150), width=10)
    bd.rounded_rectangle([bx0 + 12, by1 - 52, bx1 - 12, by1 - 12], radius=br - 12, fill=(8, 12, 24, 60))
    # bar lights: four pale app slots + one accent pill
    cyb = (by0 + by1) // 2 + 8
    for i, x in enumerate([430, 540, 650, 760]):
        rr = 28
        bd.ellipse([x - rr, cyb - rr, x + rr, cyb + rr], fill=(206, 221, 248, 235))
    # active accent pill on the right
    bd.rounded_rectangle([1050, cyb - 20, 1270, cyb + 20], radius=20, fill=(255, 178, 92, 255))
    bd.rounded_rectangle([1380, cyb - 28, 1436, cyb + 28], radius=28, fill=(255, 107, 118, 255))
    rounded = Image.alpha_composite(rounded, bar)
    # thin outer rim around the whole tile
    d = ImageDraw.Draw(rounded)
    d.rounded_rectangle([pad, pad, S - pad - 1, S - pad - 1], radius=r, outline=(8, 10, 18, 180), width=10)
    return rounded

def ico_frames(images, sizes, bmp):
    base = max(images, key=lambda im: im.width)
    buf = BytesIO()
    base.save(
        buf, format="ICO", sizes=[(s, s) for s in sizes],
        append_images=images, bitmap_format=("bmp" if bmp else None),
    )
    data = buf.getvalue()
    count = struct.unpack_from("<H", data, 4)[0]
    frames = []
    for i in range(count):
        w, h, colors, _res, planes, bits, size, off = struct.unpack_from("<BBBBHHII", data, 6 + i * 16)
        frames.append((data[off:off + size], w, h, colors, planes or 1, bits or 32))
    return frames


def write_ico(images, path):
    # BMP/DIB entries for legacy shell sizes and a PNG-compressed 256 px entry.
    small_sizes = (16, 24, 32, 48, 64, 128)
    frames = ico_frames([images[s] for s in small_sizes], small_sizes, True)
    frames += ico_frames([images[256]], (256,), False)
    frames.sort(key=lambda f: (256 if f[1] == 0 else f[1]))
    out = BytesIO()
    out.write(struct.pack("<HHH", 0, 1, len(frames)))
    offset = 6 + 16 * len(frames)
    blobs = []
    for blob, w, h, colors, planes, bits in frames:
        out.write(struct.pack("<BBBBHHII", w, h, colors, 0, planes, bits, len(blob), offset))
        blobs.append(blob)
        offset += len(blob)
    for blob in blobs:
        out.write(blob)
    with open(path, "wb") as f:
        f.write(out.getvalue())
    print("wrote", path)


img = make_icon()
# Bounding crop/trim is not applied: the rounded tile keeps transparent corners.
images = {}
for size in (512, 256, 128, 64, 48, 32, 24, 16):
    resized = img.resize((size, size), Image.LANCZOS)
    images[size] = resized
    resized.save(os.path.join(OUT, f"blooddock-{size}.png"))
    print("wrote", os.path.join(OUT, f"blooddock-{size}.png"))
write_ico(images, os.path.join(OUT, "blooddock.ico"))
