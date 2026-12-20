#!/usr/bin/env python3
"""Train the WiFi-Sense position/presence network (pure NumPy - no PyTorch needed).

  python train.py dataset1.bin [dataset2.bin ...] -o model.bin

Classes: 0 = empty room, 1 = movement outside the zone, 2+k = person at recorded spot k.
Validation uses the LAST recording round (a different session than training) when >= 2 rounds exist -
that number is the honest estimate of how it will behave tomorrow."""
import argparse, json, sys, struct
import numpy as np
from dataset import read_dataset, NF, NG

SCAL = 29


def build_features(body, ema, drop=3):
    """Same smoothing as the firmware: x_s += a*(x - x_s), restarted at each recording segment."""
    f = body['f'].astype(np.float64); cls = body['cls']; rnd = body['rnd']; t = body['t']
    xs = np.zeros_like(f); keep = np.ones(len(f), bool)
    start = 0
    for i in range(len(f)):
        new = (i == 0 or cls[i] != cls[i - 1] or rnd[i] != rnd[i - 1] or t[i] - t[i - 1] > 1500)
        if new:
            xs[i] = f[i]; start = i
        else:
            xs[i] = xs[i - 1] + ema * (f[i] - xs[i - 1])
        if i - start < drop:
            keep[i] = False
    return xs, keep


def augment(rng, x):
    x = x.copy(); n = len(x)
    for l in range(4):
        b = l * SCAL
        g = rng.uniform(0.8, 1.25, (n, 1))
        x[:, b:b + 28] *= g
        valid = x[:, 116 + l] > 0.5
        x[:, b + 28] += np.where(valid, rng.uniform(-3, 3, n), 0)
        drop = rng.random(n) < 0.08                                   # a link randomly missing
        x[drop, b:b + SCAL] = 0; x[drop, 116 + l] = 0
    return x


class MLP:
    def __init__(self, dims, rng):
        self.dims = dims
        self.W = [rng.standard_normal((dims[i], dims[i + 1])) * np.sqrt(2.0 / dims[i]) for i in range(len(dims) - 1)]
        self.b = [np.zeros(dims[i + 1]) for i in range(len(dims) - 1)]
        self.m = [np.zeros_like(p) for p in self.W + self.b]; self.v = [np.zeros_like(p) for p in self.W + self.b]; self.t = 0

    def forward(self, x, train=False, rng=None, drop=0.1):
        acts = [x]; masks = []
        for i in range(len(self.W)):
            z = acts[-1] @ self.W[i] + self.b[i]
            if i < len(self.W) - 1:
                z = np.maximum(z, 0)
                if train and drop > 0:
                    m = (rng.random(z.shape) > drop) / (1 - drop); z = z * m; masks.append(m)
                else:
                    masks.append(None)
            acts.append(z)
        return acts, masks

    @staticmethod
    def softmax(z):
        z = z - z.max(1, keepdims=True); e = np.exp(z); return e / e.sum(1, keepdims=True)

    def step(self, x, y, cw, rng, lr, wd=1e-4, smooth=0.05, drop=0.1):
        acts, masks = self.forward(x, True, rng, drop)
        p = self.softmax(acts[-1]); n = len(x); C = p.shape[1]
        t = np.full_like(p, smooth / C); t[np.arange(n), y] += 1 - smooth
        w = cw[y][:, None]
        g = (p - t) * w / n
        gW = [None] * len(self.W); gb = [None] * len(self.W)
        for i in range(len(self.W) - 1, -1, -1):
            gW[i] = acts[i].T @ g + wd * self.W[i]; gb[i] = g.sum(0)
            if i > 0:
                g = g @ self.W[i].T
                g = g * (acts[i] > 0)
                if masks[i - 1] is not None: g = g * masks[i - 1]
        self.t += 1
        params = self.W + self.b; grads = gW + gb
        for k, (pr, gr) in enumerate(zip(params, grads)):
            self.m[k] = 0.9 * self.m[k] + 0.1 * gr; self.v[k] = 0.999 * self.v[k] + 0.001 * gr * gr
            mh = self.m[k] / (1 - 0.9 ** self.t); vh = self.v[k] / (1 - 0.999 ** self.t)
            pr -= lr * mh / (np.sqrt(vh) + 1e-8)
        return -(t * np.log(p + 1e-9)).sum() / n

    def predict(self, x):
        acts, _ = self.forward(x); return self.softmax(acts[-1])


def position(probs, spots):
    """expected (x, y) over spot classes, sharpened like the firmware"""
    ps = probs[:, 2:] ** 2; ps = ps / (ps.sum(1, keepdims=True) + 1e-9)
    return ps @ spots


def evaluate(name, probs, y, spots, truth_xy):
    pred = probs.argmax(1)
    acc = (pred == y).mean()
    pres = (probs[:, 0] < 0.5); tpres = (y != 0)
    inzone = y >= 2
    out = {'name': name, 'rows': int(len(y)), 'class_acc': float(acc), 'presence_acc': float((pres == tpres).mean())}
    m = inzone
    if m.any():
        pos = position(probs[m], spots); err = np.hypot(*(pos - truth_xy[m]).T)
        out['inzone_spot_acc'] = float((pred[m] == y[m]).mean()); out['mean_err_m'] = float(err.mean()); out['p90_err_m'] = float(np.percentile(err, 90))
        out['empty_false_alarm'] = float((probs[y == 0, 0] < 0.5).mean()) if (y == 0).any() else None
        out['outside_as_person'] = float((pred[y == 1] >= 2).mean()) if (y == 1).any() else None
    return out


def export(path, net, mean, std, spots, ema, W, D):
    nl = len(net.W)
    with open(path, 'wb') as fh:
        fh.write(b'WSM1'); fh.write(struct.pack('<HHHH', NF, nl, net.dims[-1], len(spots)))
        fh.write(struct.pack('<fff', ema, W, D))
        fh.write(struct.pack('<%dH' % (nl + 1), *net.dims))
        fh.write(mean.astype('<f4').tobytes()); fh.write(std.astype('<f4').tobytes())
        for i in range(nl):
            fh.write(np.ascontiguousarray(net.W[i].T).astype('<f4').tobytes())     # out x in
            fh.write(net.b[i].astype('<f4').tobytes())
        fh.write(np.asarray(spots, '<f4').tobytes())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('data', nargs='+'); ap.add_argument('-o', '--out', default='model.bin')
    ap.add_argument('--epochs', type=int, default=80); ap.add_argument('--hidden', type=int, nargs='+', default=[96, 48])
    ap.add_argument('--seed', type=int, default=1); ap.add_argument('--ema', type=float, default=None)
    ap.add_argument('--vectors', default=None, help='write test vectors for the firmware cross-check')
    a = ap.parse_args(); rng = np.random.default_rng(a.seed)

    Xs, Ys, Rs, metas = [], [], [], []
    for k, p in enumerate(a.data):
        meta, body = read_dataset(p); metas.append(meta)
        ema = a.ema if a.ema is not None else meta.get('ema', 0.4)
        x, keep = build_features(body, ema)
        Xs.append(x[keep]); Ys.append(body['cls'][keep].astype(int)); Rs.append(body['rnd'][keep].astype(int) + 1000 * k)
    X = np.concatenate(Xs); Y = np.concatenate(Ys); R = np.concatenate(Rs)
    meta = metas[0]; classes = meta['classes']
    nspots = len([c for c in classes if c['id'] >= 2]); C = 2 + nspots
    spots = np.array([[c['x'], c['y']] for c in classes if c['id'] >= 2])
    truth = np.zeros((len(Y), 2)); m = Y >= 2; truth[m] = spots[Y[m] - 2]
    print('rows %d, rounds %s, classes %d' % (len(Y), sorted(set(R.tolist())), C))
    print('rows per class: empty %d outside %d spots %d..%d' % ((Y == 0).sum(), (Y == 1).sum(), np.bincount(Y[Y >= 2], minlength=C)[2:].min(), np.bincount(Y[Y >= 2], minlength=C)[2:].max()))

    rounds = sorted(set(R.tolist()))
    if len(rounds) >= 2:
        va = R == rounds[-1]; print('validation = last recording round (%s)' % rounds[-1])
    else:
        va = (np.arange(len(Y)) // 25) % 5 == 4; print('only one round: validating on every 5th block - RECORD MORE ROUNDS for a trustworthy number')
    tr = ~va
    mean = X[tr].mean(0); std = X[tr].std(0) + 1e-3
    cnt = np.bincount(Y[tr], minlength=C).astype(float); cw = (cnt.sum() / (C * np.maximum(cnt, 1)))
    cw = np.clip(cw, 0.3, 3.0)

    net = MLP([NF] + a.hidden + [C], rng)
    Xtr, Ytr = X[tr], Y[tr]
    for ep in range(a.epochs):
        lr = 2e-3 * (0.5 * (1 + np.cos(np.pi * ep / a.epochs))) + 1e-5
        idx = rng.permutation(len(Ytr)); tot = 0; nb = 0
        for i in range(0, len(idx), 128):
            bi = idx[i:i + 128]
            xb = (augment(rng, Xtr[bi]) - mean) / std
            xb = xb + 0.05 * rng.standard_normal(xb.shape)
            tot += net.step(xb, Ytr[bi], cw, rng, lr); nb += 1
        if ep % 10 == 0 or ep == a.epochs - 1:
            pv = net.predict((X[va] - mean) / std); print('epoch %3d  loss %.3f  val class acc %.3f' % (ep, tot / nb, (pv.argmax(1) == Y[va]).mean()))
    rep = {'train': evaluate('train', net.predict((X[tr] - mean) / std), Y[tr], spots, truth[tr]),
           'validation': evaluate('validation', net.predict((X[va] - mean) / std), Y[va], spots, truth[va])}
    print(json.dumps(rep, indent=1))
    export(a.out, net, mean, std, spots, a.ema if a.ema is not None else meta.get('ema', 0.4), meta['W'], meta['D'])
    json.dump(rep, open(a.out + '.report.json', 'w'), indent=1)
    print('wrote', a.out)
    if a.vectors:
        sel = np.arange(0, len(Y), max(1, len(Y) // 64))[:64]
        pr = net.predict((X[sel] - mean) / std)
        with open(a.vectors, 'wb') as fh:
            fh.write(struct.pack('<III', len(sel), NF, C)); fh.write(X[sel].astype('<f4').tobytes()); fh.write(pr.astype('<f4').tobytes())


if __name__ == '__main__':
    main()
