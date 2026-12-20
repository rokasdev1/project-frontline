#!/usr/bin/env python3
"""Ultra-compact 4-bit per-tile RGB565 Palette Multi-Sheet Atlas Packer for Project Frontline.
Converts 1..N 4x4 Nano Banana 3 texture sheets (e.g. 3 sheets = 48 bespoke textures!) into
src/core/atlas_data.h: 48 x (32B RGB565 palette + 2048B 4-bit indices) = 97.5 KB raw (~50 KB gzip)!
Uses pure Python stdlib + macOS sips (zero external dependencies).
"""
import subprocess, struct, sys, os, tempfile

def load_bmp_rgb(bmp_path):
    with open(bmp_path, "rb") as f:
        data = f.read()
    pix_off = struct.unpack_from("<I", data, 10)[0]
    w, h = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    top_down = h < 0
    h = abs(h)
    stride = ((w * (bpp // 8) + 3) // 4) * 4
    img = [[None] * w for _ in range(h)]
    step = bpp // 8
    for y in range(h):
        sy = y if top_down else (h - 1 - y)
        row_off = pix_off + sy * stride
        for x in range(w):
            o = row_off + x * step
            b, g, r = data[o], data[o + 1], data[o + 2]
            img[y][x] = (r, g, b)
    return w, h, img

def stylize_pixel_art(pixels):
    """Purposeful Vibrant HD Pixel-Art Pass (64x64):
    1. Edge-sharpening unsharp mask so brick/window/leaf edges snap crisply to pixel boundaries
    2. Vibrant saturation + contrast S-curve + classic pixel-art hue-shifting (warm sunlit highs, cool indigo shadows!)
    """
    W = H = 64
    out = [None] * (W * H)
    for y in range(H):
        ym = max(0, y - 1); yp = min(H - 1, y + 1)
        for x in range(W):
            xm = max(0, x - 1); xp = min(W - 1, x + 1)
            c = pixels[y * W + x]
            n0 = pixels[ym * W + x]; n1 = pixels[yp * W + x]
            n2 = pixels[y * W + xm]; n3 = pixels[y * W + xp]
            # Crisp unsharp mask (snaps blurry photo edges into sharp pixel edges!)
            sr = c[0] + (c[0] * 4 - n0[0] - n1[0] - n2[0] - n3[0]) * 0.34
            sg = c[1] + (c[1] * 4 - n0[1] - n1[1] - n2[1] - n3[1]) * 0.34
            sb = c[2] + (c[2] * 4 - n0[2] - n1[2] - n2[2] - n3[2]) * 0.34
            # Contrast S-curve around midtone
            lum = (sr * 0.299 + sg * 0.587 + sb * 0.114) / 255.0
            # Vibrant saturation boost (1.36x)
            sat = 1.36
            gl = sr * 0.299 + sg * 0.587 + sb * 0.114
            sr = gl + (sr - gl) * sat
            sg = gl + (sg - gl) * sat
            sb = gl + (sb - gl) * sat
            # Contrast punch (1.14x) + subtle pixel-art hue-shift (warm highs, cool shadows!)
            sr = (sr - 124.0) * 1.14 + 124.0
            sg = (sg - 124.0) * 1.14 + 124.0
            sb = (sb - 124.0) * 1.14 + 124.0
            if lum < 0.42:
                sh = (0.42 - lum) * 26.0
                sr -= sh * 0.35; sb += sh * 0.65
            elif lum > 0.62:
                hi = (lum - 0.62) * 24.0
                sr += hi * 0.65; sg += hi * 0.25; sb -= hi * 0.20
            out[y * W + x] = (
                max(0, min(255, int(sr))),
                max(0, min(255, int(sg))),
                max(0, min(255, int(sb)))
            )
    return out

def quantize_tile_16(pixels):
    """Crisp Purposeful 12-Color Pixel-Art Palette Quantizer -> RGB565 + sharp 4-bit pixel clusters."""
    pixels = stylize_pixel_art(pixels)
    K = 12
    sorted_p = sorted(pixels, key=lambda c: c[0] * 3 + c[1] * 6 + c[2])
    n = len(sorted_p)
    centroids = [list(sorted_p[int((i + 0.5) * n / K)]) for i in range(K)]

    sample = sorted_p[::4]
    for _ in range(10):
        sums = [[0, 0, 0, 0] for _ in range(K)]
        for r, g, b in sample:
            best_i = 0
            best_d = 1e18
            for i, (cr, cg, cb) in enumerate(centroids):
                dr = r - cr; dg = g - cg; db = b - cb
                d = dr * dr * 2 + dg * dg * 4 + db * db
                if d < best_d:
                    best_d = d; best_i = i
            s = sums[best_i]
            s[0] += r; s[1] += g; s[2] += b; s[3] += 1
        for i in range(K):
            cnt = sums[i][3]
            if cnt > 0:
                centroids[i] = [sums[i][0] // cnt, sums[i][1] // cnt, sums[i][2] // cnt]

    # Pad to 16 entries (indices 0..11 used -> crisp pixel clusters + better gzip compression!)
    while len(centroids) < 16:
        centroids.append(centroids[-1])

    pal565 = []
    pal_rgb = []
    for r, g, b in centroids:
        r5 = (r >> 3) & 31
        g6 = (g >> 2) & 63
        b5 = (b >> 3) & 31
        pal565.append((r5 << 11) | (g6 << 5) | b5)
        pal_rgb.append(((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2)))

    # Crisp subtle 2x2 pixel-art ordered dithering (clean retro craft, zero noisy static!)
    bayer = ((-3, 2), (2, -3))
    packed = bytearray(len(pixels) // 2)
    for idx in range(0, len(pixels), 2):
        byte = 0
        for sub in (0, 1):
            pidx = idx + sub
            x = pidx & 63
            y = pidx >> 6
            dth = bayer[y & 1][x & 1]
            r, g, b = pixels[pidx]
            r = max(0, min(255, r + dth))
            g = max(0, min(255, g + dth))
            b = max(0, min(255, b + dth))
            best_i = 0
            best_d = 1e18
            for i in range(K):
                cr, cg, cb = pal_rgb[i]
                dr = r - cr; dg = g - cg; db = b - cb
                d = dr * dr * 2 + dg * dg * 4 + db * db
                if d < best_d:
                    best_d = d; best_i = i
            byte |= (best_i << (sub * 4))
        packed[idx >> 1] = byte
    return pal565, bytes(packed)

def extract_sheet_tiles(src_img):
    with tempfile.NamedTemporaryFile(suffix=".bmp", delete=False) as tf:
        bmp_path = tf.name
    try:
        subprocess.run(["/usr/bin/sips", "-z", "256", "256", "-s", "format", "bmp", src_img, "--out", bmp_path],
                       check=True, stdout=subprocess.DEVNULL)
        w, h, img = load_bmp_rgb(bmp_path)
    finally:
        if os.path.exists(bmp_path):
            os.unlink(bmp_path)
    assert w == 256 and h == 256, f"Expected 256x256, got {w}x{h}"

    tiles = []
    for ty in range(4):
        for tx in range(4):
            pix = []
            for y in range(64):
                sy = ty * 64 + min(62, max(1, (y * 62) // 64 + 1))
                for x in range(64):
                    sx = tx * 64 + min(62, max(1, (x * 62) // 64 + 1))
                    pix.append(img[sy][sx])
            tiles.append(quantize_tile_16(pix))
    return tiles

def main():
    if len(sys.argv) < 3:
        print("Usage: pack_atlas.py <out.h> <sheet1> [sheet2 ...]")
        sys.exit(1)
    out_h = sys.argv[1]
    sheets = sys.argv[2:]

    all_tiles = []
    for sh in sheets:
        print(f"Packing 4x4 sheet: {os.path.basename(sh)}...")
        all_tiles.extend(extract_sheet_tiles(sh))

    total = len(all_tiles)
    with open(out_h, "w") as f:
        f.write("#ifndef FRONTLINE_ATLAS_DATA_H\n#define FRONTLINE_ATLAS_DATA_H\n#include <stdint.h>\n\n")
        f.write(f"#define ATLAS_TILE_COUNT {total}\n#define ATLAS_TILE_DIM 64\n\n")
        f.write("static const uint16_t ATLAS_PAL[ATLAS_TILE_COUNT][16] = {\n")
        for pal, _ in all_tiles:
            f.write("  {" + ",".join(f"0x{c:04X}" for c in pal) + "},\n")
        f.write("};\n\n")
        f.write("static const uint8_t ATLAS_IDX[ATLAS_TILE_COUNT][2048] = {\n")
        for _, data in all_tiles:
            f.write("  {\n")
            for i in range(0, len(data), 32):
                f.write("    " + ",".join(str(b) for b in data[i:i+32]) + ",\n")
            f.write("  },\n")
        f.write("};\n\n#endif\n")

    raw_b = total * (32 + 2048)
    print(f"Packed {total} Nano Banana 3 textures -> {out_h} ({raw_b} B raw = {raw_b/1024:.1f} KB!)")

if __name__ == "__main__":
    main()
