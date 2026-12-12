#!/usr/bin/env python3
"""Build store/apps/*.app and store/index.json from store/src/<id>/ folders (sha256 + size are filled in)."""
import os, re, json, hashlib, subprocess, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
src, out = os.path.join(root, 'store', 'src'), os.path.join(root, 'store', 'apps')
os.makedirs(out, exist_ok=True)
apps = []
for d in sorted(os.listdir(src)):
    folder = os.path.join(src, d)
    if not os.path.isdir(folder): continue
    dst = os.path.join(out, d + '.app')
    subprocess.check_call([sys.executable, os.path.join(root, 'tools', 'pack_app.py'), folder, '-o', dst], stdout=subprocess.DEVNULL)
    hdr = {}
    for line in open(os.path.join(folder, 'main.lua'), encoding='utf8'):
        m = re.match(r'--@(\w+)\s+(.*)', line.strip())
        if not m: break
        hdr[m.group(1)] = m.group(2)
    data = open(dst, 'rb').read()
    assert hdr.get('id') == d, f'{d}: --@id must equal folder name'
    apps.append({'id': d, 'name': hdr.get('name', d), 'version': hdr.get('version', '1.0'), 'author': hdr.get('author', ''), 'desc': hdr.get('desc', ''),
                 'url': f'apps/{d}.app', 'size': len(data), 'sha256': hashlib.sha256(data).hexdigest()})
json.dump({'name': 'ESP Mobile Store', 'apps': apps}, open(os.path.join(root, 'store', 'index.json'), 'w'), indent=1)
print(len(apps), 'apps ->', os.path.join('store', 'index.json'))
