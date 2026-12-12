#!/usr/bin/env python3
"""Pack an app folder into a .app file.
  main.lua only        -> the .app is just that Lua file (single-file package)
  main.lua + other .lua -> ESPAPP1 bundle (several files)
usage: pack_app.py <app folder> -o <out.app>"""
import sys, os, argparse
ap = argparse.ArgumentParser(); ap.add_argument('folder'); ap.add_argument('-o', '--out', required=True); a = ap.parse_args()
files = []
for root, _, names in os.walk(a.folder):
    for n in sorted(names):
        full = os.path.join(root, n); rel = os.path.relpath(full, a.folder).replace(os.sep, '/')
        files.append((rel, open(full, 'rb').read()))
files.sort(key=lambda f: (f[0] != 'main.lua', f[0]))
if not files or files[0][0] != 'main.lua': sys.exit('error: folder must contain main.lua')
if len(files) == 1:
    open(a.out, 'wb').write(files[0][1])
else:
    out = b'ESPAPP1\n'
    for rel, data in files: out += b'@file %s %d\n' % (rel.encode(), len(data)) + data + b'\n'
    open(a.out, 'wb').write(out)
print('wrote', a.out, os.path.getsize(a.out), 'bytes,', len(files), 'file(s)')
