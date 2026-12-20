"""Reader for the WSD1 dataset files downloaded from the hub (Settings -> AI -> Download dataset)."""
import json, struct
import numpy as np

NF = 120
NG = 13


def read_dataset(path):
    raw = open(path, 'rb').read()
    if raw[:4] != b'WSD1':
        raise ValueError(path + ': not a WSD1 dataset')
    ver, nf, nrows, mlen = struct.unpack('<HHII', raw[4:16])
    if nf != NF:
        raise ValueError('feature length %d != %d' % (nf, NF))
    meta = json.loads(raw[16:16 + mlen].decode('utf-8'))
    dt = np.dtype([('t', '<u4'), ('cls', '<i2'), ('rnd', '<u2'), ('f', '<f4', (NF,))])
    body = np.frombuffer(raw, dtype=dt, count=nrows, offset=16 + mlen)
    return meta, body


def write_dataset(path, meta, t, cls, rnd, f):
    """Used by sim_dataset.py (same layout the hub writes)."""
    m = json.dumps(meta).encode()
    dt = np.dtype([('t', '<u4'), ('cls', '<i2'), ('rnd', '<u2'), ('f', '<f4', (NF,))])
    a = np.zeros(len(t), dtype=dt)
    a['t'] = t; a['cls'] = cls; a['rnd'] = rnd; a['f'] = f
    with open(path, 'wb') as fh:
        fh.write(b'WSD1' + struct.pack('<HHII', 1, NF, len(t), len(m)) + m + a.tobytes())
