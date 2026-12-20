#!/usr/bin/env python3
"""Ultra-compact 4-bit IMA-ADPCM music packer for Project Frontline.
Preserves 100% of the exact original song duration (no trimming!) while compressing
a 7.4 MB 44.1 kHz stereo WAV down to ~189 KB (Standard @ 8820 Hz) / ~118 KB (Extreme @ 5512 Hz)
with zero runtime RAM decoding buffer and zero external library dependencies.
"""
import wave, struct, sys

STEP_TABLE = [
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,
    50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,
    337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,
    2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,
    15289,16818,18500,20350,22385,24623,27086,29794,32767
]
INDEX_TABLE = [-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8]

def encode_ima_adpcm(samples):
    pred = 0
    idx = 0
    out = bytearray()
    n = len(samples)
    if n & 1:
        samples = samples + [0]
    for i in range(0, len(samples), 2):
        byte_val = 0
        for shift in (0, 4):
            s = samples[i + (shift >> 2)]
            step = STEP_TABLE[idx]
            diff = s - pred
            nib = 0
            if diff < 0:
                nib = 8
                diff = -diff
            vpdiff = step >> 3
            if diff >= step:
                nib |= 4; diff -= step; vpdiff += step
            step >>= 1
            if diff >= step:
                nib |= 2; diff -= step; vpdiff += step
            step >>= 1
            if diff >= step:
                nib |= 1; vpdiff += step
            if nib & 8:
                pred -= vpdiff
            else:
                pred += vpdiff
            if pred > 32767: pred = 32767
            elif pred < -32768: pred = -32768
            idx += INDEX_TABLE[nib]
            if idx < 0: idx = 0
            elif idx > 88: idx = 88
            byte_val |= (nib << shift)
        out.append(byte_val)
    return bytes(out)

def load_mono_wav(path):
    with wave.open(path, "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        raw = w.readframes(n)
        pcm = list(struct.unpack(f"<{n}h", raw))
    peak = max(abs(x) for x in pcm) or 1
    scale = 28500.0 / peak
    pcm = [int(x * scale) for x in pcm]
    return sr, pcm

def main():
    std_wav = sys.argv[1]
    ext_wav = sys.argv[2]
    out_h = sys.argv[3]

    std_sr, std_pcm = load_mono_wav(std_wav)
    ext_sr, ext_pcm = load_mono_wav(ext_wav)

    std_adpcm = encode_ima_adpcm(std_pcm)
    ext_adpcm = encode_ima_adpcm(ext_pcm)

    with open(out_h, "w") as f:
        f.write("#ifndef FRONTLINE_BGM_DATA_H\n#define FRONTLINE_BGM_DATA_H\n#include <stdint.h>\n\n")
        f.write("#ifdef FRONTLINE_EXTREME\n")
        f.write(f"#define BGM_SAMPLE_RATE {ext_sr}\n")
        f.write(f"#define BGM_NUM_SAMPLES {len(ext_pcm)}\n")
        f.write(f"#define BGM_ADPCM_BYTES {len(ext_adpcm)}\n")
        f.write("static const uint8_t BGM_ADPCM_DATA[BGM_ADPCM_BYTES] = {\n")
        for i in range(0, len(ext_adpcm), 24):
            f.write("  " + ",".join(str(b) for b in ext_adpcm[i:i+24]) + ",\n")
        f.write("};\n#else\n")
        f.write(f"#define BGM_SAMPLE_RATE {std_sr}\n")
        f.write(f"#define BGM_NUM_SAMPLES {len(std_pcm)}\n")
        f.write(f"#define BGM_ADPCM_BYTES {len(std_adpcm)}\n")
        f.write("static const uint8_t BGM_ADPCM_DATA[BGM_ADPCM_BYTES] = {\n")
        for i in range(0, len(std_adpcm), 24):
            f.write("  " + ",".join(str(b) for b in std_adpcm[i:i+24]) + ",\n")
        f.write("};\n#endif\n#endif\n")

    print(f"Packed full-length BGM: Standard={len(std_adpcm)} B ({len(std_pcm)/std_sr:.3f}s @ {std_sr}Hz) | Extreme={len(ext_adpcm)} B ({len(ext_pcm)/ext_sr:.3f}s @ {ext_sr}Hz)")

if __name__ == "__main__":
    main()
