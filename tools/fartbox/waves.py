#!/usr/bin/env python3
"""Draw waveform strips without matplotlib: waves.py <out.png> <ms> <wav>:<start s> ...  (one strip each, normalised)"""
import sys, pathlib, zlib, struct
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'flutepro'))
import sc
out, ms = sys.argv[1], float(sys.argv[2]); W, H = 1400, 130; rows = []
for item in sys.argv[3:]:
    p, t0 = item.rsplit(':', 1); x, ch, sr = sc.read_wav(p); x = np.array(x)
    seg = x[int(float(t0) * sr):int((float(t0) + ms / 1000) * sr)]; seg = seg / (np.max(np.abs(seg)) + 1e-9)
    img = np.full((H, W), 255, np.uint8); img[H // 2, :] = 200; img[-1, :] = 0
    xs = np.linspace(0, len(seg) - 1, W * 4); ys = np.interp(xs, np.arange(len(seg)), seg)
    py = ((1 - ys) * 0.5 * (H - 6) + 3).astype(int); px = (np.arange(W * 4) // 4)
    for a in range(len(px) - 1):
        y0, y1 = sorted((py[a], py[a + 1])); img[y0:y1 + 1, px[a]] = 0
    rows.append(img)
img = np.vstack(rows)
raw = b''.join(b'\0' + r.tobytes() for r in img)
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
pathlib.Path(out).write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', img.shape[1], img.shape[0], 8, 0, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
