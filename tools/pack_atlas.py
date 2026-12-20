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

def is_magenta_bg(r, g, b):
    """Strict + aggressive magenta chroma key (#FF00FF) for DOOM sprite tiles."""
    if (min(r, b) - g) > 36 and r > 105 and b > 105:
        return True
    if r > 165 and b > 155 and g < 130:
        return True
    return False

def defringe_sprite(pixels, dim):
    """2-pass magenta fringe removal + dark pixel-outline despill -> 0% pink halo!"""
    bg = [is_magenta_bg(r, g, b) for (r, g, b) in pixels]
    # Pass 1: expand bg into any faint purple/pink pixel touching bg (2 iterations!)
    for _ in range(2):
        nxt = list(bg)
        for y in range(dim):
            for x in range(dim):
                i = y * dim + x
                if bg[i]:
                    continue
                r, g, b = pixels[i]
                if (min(r, b) - g) > 14:
                    for dy, dx in ((-1,0),(1,0),(0,-1),(0,1),(-1,-1),(1,1),(-1,1),(1,-1)):
                        ny, nx = y + dy, x + dx
                        if 0 <= ny < dim and 0 <= nx < dim and bg[ny * dim + nx]:
                            nxt[i] = True
                            break
        bg = nxt
    # Pass 2: despill any residual purplish border pixels into crisp dark DOOM ink outline!
    for y in range(dim):
        for x in range(dim):
            i = y * dim + x
            if bg[i]:
                continue
            r, g, b = pixels[i]
            if (min(r, b) - g) > 10:
                # Neutralize purple contamination cleanly
                m = min(r, b)
                ex = m - g
                pixels[i] = (max(16, r - ex), g, max(16, b - ex))
    return bg

def quantize_tile_128(pixels, alpha_key=False):
    """True Native 128x128 4-bit (16-color) DOOM Pixel-Art Quantizer (index 0 = transparent when alpha_key=True)."""
    dim = 128
    bg_mask = defringe_sprite(pixels, dim) if alpha_key else [False] * (dim * dim)
    opaque = [pixels[i] for i in range(dim * dim) if not bg_mask[i]]
    if not opaque:
        opaque = [(128, 128, 128)]

    K = 15 if alpha_key else 16
    sorted_p = sorted(opaque, key=lambda c: c[0] * 3 + c[1] * 6 + c[2])
    n = len(sorted_p)
    centroids = [list(sorted_p[int((i + 0.5) * n / K)]) for i in range(K)]

    step = max(1, len(sorted_p) // 2048)
    sample = sorted_p[::step]
    for _ in range(10):
        sums = [[0, 0, 0, 0] for _ in range(K)]
        for r, g, b in sample:
            best_i = 0; best_d = 1e18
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

    pal565 = []
    pal_rgb = []
    if alpha_key:
        pal565.append(0xF81F)  # Index 0 = Transparent key!
        pal_rgb.append((255, 0, 255))
    for r, g, b in centroids:
        r5 = (r >> 3) & 31
        g6 = (g >> 2) & 63
        b5 = (b >> 3) & 31
        c565 = (r5 << 11) | (g6 << 5) | b5
        if alpha_key and c565 == 0xF81F:
            c565 = 0xF81E
        pal565.append(c565)
        pal_rgb.append(((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2)))

    start_idx = 1 if alpha_key else 0
    bayer = ((-2, 2), (2, -2))
    packed = bytearray((dim * dim) // 2)
    for idx in range(0, dim * dim, 2):
        byte = 0
        for sub in (0, 1):
            pidx = idx + sub
            if bg_mask[pidx]:
                best_i = 0
            else:
                x = pidx & 127
                y = pidx >> 7
                dth = bayer[y & 1][x & 1]
                r, g, b = pixels[pidx]
                r = max(0, min(255, r + dth))
                g = max(0, min(255, g + dth))
                b = max(0, min(255, b + dth))
                best_i = start_idx; best_d = 1e18
                for i in range(start_idx, 16):
                    cr, cg, cb = pal_rgb[i]
                    dr = r - cr; dg = g - cg; db = b - cb
                    d = dr * dr * 2 + dg * dg * 4 + db * db
                    if d < best_d:
                        best_d = d; best_i = i
            byte |= (best_i << (sub * 4))
        packed[idx >> 1] = byte
    return pal565, bytes(packed)

def extract_sheet_tiles(src_img, alpha_rows_from=99):
    with tempfile.NamedTemporaryFile(suffix=".bmp", delete=False) as tf:
        bmp_path = tf.name
    try:
        subprocess.run(["/usr/bin/sips", "-z", "512", "512", "-s", "format", "bmp", src_img, "--out", bmp_path],
                       check=True, stdout=subprocess.DEVNULL)
        w, h, img = load_bmp_rgb(bmp_path)
    finally:
        if os.path.exists(bmp_path):
            os.unlink(bmp_path)
    assert w == 512 and h == 512, f"Expected 512x512, got {w}x{h}"

    tiles = []
    for ty in range(4):
        alpha_key = (ty >= alpha_rows_from)
        for tx in range(4):
            pix = []
            # Crop 1px inset on each tile edge to guarantee zero neighbor bleed
            for y in range(128):
                sy = ty * 128 + min(126, max(1, (y * 126) // 128 + 1))
                for x in range(128):
                    sx = tx * 128 + min(126, max(1, (x * 126) // 128 + 1))
                    pix.append(img[sy][sx])
            tiles.append(quantize_tile_128(pix, alpha_key=alpha_key))
    return tiles

def main():
    if len(sys.argv) < 3:
        print("Usage: pack_atlas.py <out.h> <sheet1> [sheet2 ...]")
        sys.exit(1)
    out_h = sys.argv[1]
    sheets = sys.argv[2:]

    all_tiles = []
    for idx, sh in enumerate(sheets):
        # Sheet 3 (idx=2): opaque HUD/Portraits row 0, alpha sprites rows 1..3
        # Sheets 4 & 5 (idx=3,4): 100% alpha-keyed DOOM sprites (8-dir soldiers, props & 1P weapons)
        # Sheet 6 (idx=5): Maintenance Bunker opaque walls/ceil/floor rows 0..1, alpha props & centered weapons rows 2..3!
        alpha_from = 1 if idx == 2 else (0 if idx in (3, 4) else (2 if idx == 5 else 99))
        print(f"Packing 4x4 native 128x128 sheet {idx+1}: {os.path.basename(sh)} (alpha_from_row={alpha_from})...")
        all_tiles.extend(extract_sheet_tiles(sh, alpha_rows_from=alpha_from))

    total = len(all_tiles)
    with open(out_h, "w") as f:
        f.write("#ifndef FRONTLINE_ATLAS_DATA_H\n#define FRONTLINE_ATLAS_DATA_H\n#include <stdint.h>\n\n")
        f.write(f"#define ATLAS_TILE_COUNT {total}\n#define ATLAS_TILE_DIM 128\n\n")
        f.write("static const uint16_t ATLAS_PAL[ATLAS_TILE_COUNT][16] = {\n")
        for pal, _ in all_tiles:
            f.write("  {" + ",".join(f"0x{c:04X}" for c in pal) + "},\n")
        f.write("};\n\n")
        f.write("static const uint8_t ATLAS_IDX[ATLAS_TILE_COUNT][8192] = {\n")
        for _, data in all_tiles:
            f.write("  {\n")
            for i in range(0, len(data), 32):
                f.write("    " + ",".join(str(b) for b in data[i:i+32]) + ",\n")
            f.write("  },\n")
        f.write("};\n\n#endif\n")

    raw_b = total * (32 + 8192)
    print(f"Packed {total} true 128x128 DOOM pixel-art tiles -> {out_h} ({raw_b} B raw = {raw_b/1024:.1f} KB!)")

if __name__ == "__main__":
    main()
