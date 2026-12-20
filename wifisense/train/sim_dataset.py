"""Synthetic WSD1 dataset (for testing the pipeline only - NOT a substitute for real recordings).
Usage: python sim_dataset.py out.bin [rounds] [seed]"""
import sys, numpy as np
from dataset import write_dataset, NF, NG

W = D = 2.33
NODES = {0: (0, D), 1: (W, D), 2: (W, 0), 3: (0, 0)}           # TX1, TX2, RX, HUB
LINKS = [(0, 2), (1, 3), (0, 3), (1, 2)]                          # TX1>RX, TX2>HUB, TX1>HUB, TX2>RX


def sens(p, link, sigma=0.45):
    a, b = NODES[LINKS[link][0]], NODES[LINKS[link][1]]
    L = np.hypot(b[0] - a[0], b[1] - a[1])
    d = np.hypot(p[0] - a[0], p[1] - a[1]) + np.hypot(p[0] - b[0], p[1] - b[1]) - L
    return np.exp(-(d / sigma) ** 2)


def spots(g=5):
    m = max(0.3, 0.15 * min(W, D))
    return [(m + (W - 2 * m) * i / (g - 1), m + (D - 2 * m) * j / (g - 1)) for j in range(g) for i in range(g)]


def features(rng, p, kind, gain, rssi0):
    """one window of 120 features. kind: 'empty' | 'outside' | 'person'"""
    f = np.zeros(NF, np.float32)
    for l in range(4):
        if kind == 'person':
            s = gain[l] * sens(p, l)
        elif kind == 'outside':
            s = gain[l] * (0.05 + 0.12 * rng.random()) * (0.6 + 0.8 * rng.random())
        else:
            s = 0.0
        base = l * 29
        # spectral fingerprint depends smoothly on (link, position) -> what makes learned positions work
        ph = 6.28 * (0.13 * l + 0.31 * p[0] + 0.23 * p[1])
        prof = 0.55 + 0.45 * np.sin(ph + np.arange(NG) * 0.7 * (1 + 0.3 * l))
        noise = 0.018 * np.exp(0.25 * rng.standard_normal(NG))
        f[base:base + NG] = noise + 0.22 * s * prof * np.exp(0.12 * rng.standard_normal(NG))
        f[base + NG:base + 2 * NG] = 0.01 * rng.standard_normal(NG) + 0.12 * s * np.cos(ph + np.arange(NG) * 0.9) * (1 + 0.1 * rng.standard_normal(NG))
        f[base + 26] = np.mean(f[base:base + NG]) * (1 + 0.1 * rng.standard_normal())
        f[base + 27] = 0.3 * np.exp(0.3 * rng.standard_normal()) + 1.8 * s
        f[base + 28] = rssi0[l] + 0.6 * rng.standard_normal() - 2.5 * s
        f[116 + l] = 1
    return f


def main():
    out = sys.argv[1]; rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 3; seed = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    rng = np.random.default_rng(seed)
    sp = spots(5)
    T, C, R, F = [], [], [], []
    t = 0
    rssi0 = [-62, -66, -48, -75]
    for r in range(rounds):
        gain = np.array([1.0, 0.8, 1.2, 0.55]) * (1 + 0.12 * rng.standard_normal(4))      # drifts between sessions
        seq = [(0, None, 'empty', 100), (1, None, 'outside', 100)] + [(2 + k, sp[k], 'person', 60) for k in rng.permutation(len(sp))]
        for cls, pos, kind, n in seq:
            for i in range(n):
                p = (0, 0) if pos is None else (pos[0] + rng.uniform(-0.25, 0.25), pos[1] + rng.uniform(-0.25, 0.25))
                F.append(features(rng, p, kind, gain, rssi0)); T.append(t); C.append(cls); R.append(r); t += 200
            t += 4000
    meta = {'W': W, 'D': D, 'nodes': [list(NODES[i]) for i in range(4)],
            'classes': [{'id': 0, 'name': 'empty'}, {'id': 1, 'name': 'outside'}] + [{'id': 2 + k, 'name': 'spot%d' % k, 'x': s[0], 'y': s[1]} for k, s in enumerate(sp)],
            'ema': 0.4, 'sim': True}
    write_dataset(out, meta, np.array(T, np.uint32), np.array(C, np.int16), np.array(R, np.uint16), np.array(F))
    print('wrote', out, len(T), 'rows')


if __name__ == '__main__':
    main()
