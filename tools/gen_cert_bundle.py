#!/usr/bin/env python3
"""Generate certs/x509_crt_bundle.bin (Arduino-ESP32 / ESP-IDF 4.4 format) from the Mozilla root store (certifi).
Format: >H count, then per cert  >H name_len, >H key_len, subject DER, SubjectPublicKeyInfo DER ; sorted by subject DER."""
import struct, certifi, sys, os
from cryptography import x509
from cryptography.hazmat.primitives import serialization
pem = open(certifi.where(), 'rb').read()
certs = []
for blk in pem.split(b'-----END CERTIFICATE-----'):
    if b'-----BEGIN CERTIFICATE-----' not in blk: continue
    c = x509.load_pem_x509_certificate((blk + b'-----END CERTIFICATE-----\n').lstrip())
    certs.append(c)
ents = []
for c in certs:
    name = c.subject.public_bytes()
    key = c.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)
    ents.append((name, key))
ents.sort(key=lambda e: e[0])
out = struct.pack('>H', len(ents))
for n, k in ents: out += struct.pack('>HH', len(n), len(k)) + n + k
dst = os.path.join(os.path.dirname(__file__), '..', 'certs', 'x509_crt_bundle.bin')
open(dst, 'wb').write(out)
print(len(ents), 'certs,', len(out), 'bytes ->', dst)
