#!/usr/bin/env python3
"""Builds synthetic SD images (MBR/GPT, FAT16/FAT32/exFAT, various labelling styles) and runs
the C++ partition finder (src/part_finder.h) against them on the host."""
import struct, subprocess, sys, os, tempfile, uuid

SEC = 512
def vbr32(label_boot, spc=8, rsvd=32, fatsz=100):
    s = bytearray(512)
    s[0:3] = b'\xEB\x58\x90'; s[3:11] = b'MSDOS5.0'
    struct.pack_into('<HBHBHHBHHHII', s, 11, 512, spc, rsvd, 2, 0, 0, 0xF8, 0, 63, 255, 0, 0)
    struct.pack_into('<I', s, 36, fatsz); struct.pack_into('<I', s, 44, 2)
    s[0x42] = 0x29; s[0x47:0x47+11] = label_boot.ljust(11).encode(); s[0x52:0x5A] = b'FAT32   '
    s[510:512] = b'\x55\xAA'; return s, rsvd + 2*fatsz
def vbr16(label_boot):
    s = bytearray(512); s[0:3] = b'\xEB\x3C\x90'
    struct.pack_into('<HBHBHHBH', s, 11, 512, 4, 4, 2, 512, 0, 0xF8, 20)
    s[0x26] = 0x29; s[0x2B:0x2B+11] = label_boot.ljust(11).encode(); s[0x36:0x3E] = b'FAT16   '
    s[510:512] = b'\x55\xAA'; return s, 4 + 2*20
def vbrex(): 
    s = bytearray(512); s[0:3] = b'\xEB\x76\x90'; s[3:11] = b'EXFAT   '
    struct.pack_into('<I', s, 88, 64); struct.pack_into('<I', s, 96, 4); s[108] = 9; s[109] = 3
    s[510:512] = b'\x55\xAA'; return s
def put(img, lba, data): img[lba*SEC:lba*SEC+len(data)] = data

def fat32_part(img, lba, boot_label, dir_label):
    v, root = vbr32(boot_label); put(img, lba, v)
    if dir_label is not None:
        e = bytearray(32); e[0:11] = dir_label.ljust(11).encode(); e[11] = 0x08
        put(img, lba + root, e)
def fat16_part(img, lba, boot_label, dir_label):
    v, root = vbr16(boot_label); put(img, lba, v)
    if dir_label is not None:
        e = bytearray(32); e[0:11] = dir_label.ljust(11).encode(); e[11] = 0x08; put(img, lba + root, e)
def exfat_part(img, lba, label):
    put(img, lba, vbrex())
    first = lba + 64 + (4-2)*8
    e = bytearray(32); e[0] = 0x83; e[1] = len(label)
    for i, c in enumerate(label): struct.pack_into('<H', e, 2+2*i, ord(c))
    put(img, first, e)

def mbr(img, parts):
    m = bytearray(512)
    for i, (t, st, n) in enumerate(parts): struct.pack_into('<8xBxxxII', m, 446+16*i, 0, 0, 0) if False else m.__setitem__(slice(446+16*i, 446+16*i+16), struct.pack('<B3sB3sII', 0, b'\0\0\0', t, b'\0\0\0', st, n))
    m[510:512] = b'\x55\xAA'; put(img, 0, m)
def gpt(img, total, parts):   # parts: (name, start, count)
    m = bytearray(512); m[446+4] = 0xEE; struct.pack_into('<II', m, 446+8, 1, total-1); m[510:512] = b'\x55\xAA'; put(img, 0, m)
    h = bytearray(512); h[0:8] = b'EFI PART'; struct.pack_into('<Q', h, 72, 2); struct.pack_into('<II', h, 80, 128, 128); put(img, 1, h)
    for i, (nm, st, n) in enumerate(parts):
        e = bytearray(128); e[0:16] = uuid.uuid4().bytes; struct.pack_into('<QQ', e, 32, st, st+n-1)
        e[56:56+2*len(nm)] = nm.encode('utf-16-le'); lba = 2 + (i*128)//512; img[lba*SEC+(i*128)%512: lba*SEC+(i*128)%512+128] = e

cases = []
def case(name, builder, want_start):
    total = 200000; img = bytearray(total*SEC); builder(img, total); cases.append((name, img, total, want_start))

case('MBR: dir-label on 2nd of 3 partitions', lambda i,t: (mbr(i,[(0x0C,2048,20000),(0x0C,30000,100000),(0x0C,140000,50000)]),
     fat32_part(i,2048,'NO NAME','BOOT'), fat32_part(i,30000,'NO NAME','ESP-SDC'), fat32_part(i,140000,'DATA',None)), 30000)
case('MBR: boot-sector label only (lowercase)', lambda i,t: (mbr(i,[(0x0C,2048,20000),(0x0B,30000,100000)]), fat32_part(i,2048,'X',None), fat32_part(i,30000,'esp-sdc',None)), 30000)
case('MBR: FAT16', lambda i,t: (mbr(i,[(0x06,2048,20000)]), fat16_part(i,2048,'NO NAME','ESP-SDC')), 2048)
case('MBR: exFAT', lambda i,t: (mbr(i,[(0x07,2048,100000)]), exfat_part(i,2048,'ESP-SDC')), 2048)
case('GPT: partition name', lambda i,t: (gpt(i,t,[('Other',2048,20000),('ESP-SDC',30000,100000)]), fat32_part(i,30000,'NO NAME',None)), 30000)
case('GPT: fs label only', lambda i,t: (gpt(i,t,[('Basic data partition',2048,20000),('Basic data partition',30000,100000)]), fat32_part(i,2048,'A','A'), fat32_part(i,30000,'ESP-SDC','ESP-SDC')), 30000)
case('Whole card (super floppy)', lambda i,t: fat32_part(i,0,'NO NAME','ESP-SDC'), 0)
case('NEGATIVE: similar names ESP-SDC2 / ESPSDC', lambda i,t: (mbr(i,[(0x0C,2048,20000),(0x0C,30000,100000)]), fat32_part(i,2048,'ESP-SDC2','ESP-SDC2'), fat32_part(i,30000,'ESPSDC','ESPSDC')), None)
case('NEGATIVE: card with only unlabeled FAT32', lambda i,t: (mbr(i,[(0x0C,2048,150000)]), fat32_part(i,2048,'NO NAME',None)), None)
case('NEGATIVE: blank card', lambda i,t: None, None)

tmp = tempfile.mkdtemp()
src = os.path.join(os.path.dirname(__file__), '..', 'src')
exe = os.path.join(tmp, 't')
open(os.path.join(tmp, 't.cpp'), 'w').write(r'''
#include <stdio.h>
#include <stdlib.h>
#include "part_finder.h"
struct R : SectorReader { FILE* f; bool read(uint32_t l, uint8_t* b) override { fseek(f, (long)l*512, SEEK_SET); return fread(b,1,512,f)==512; } };
int main(int c, char** v){ R r; r.f=fopen(v[1],"rb"); uint32_t s=0,n=0; char how[32]=""; uint32_t total=atoi(v[2]);
  bool ok=pf::find(r,"ESP-SDC",total,s,n,how); if(ok) printf("FOUND %u %u %s\n",s,n,how); else printf("NONE\n"); }''')
subprocess.check_call(['g++', '-std=c++17', '-Wall', '-I', src, '-o', exe, os.path.join(tmp, 't.cpp')])
bad = 0
for name, img, total, want in cases:
    p = os.path.join(tmp, 'img.bin'); open(p, 'wb').write(img)
    out = subprocess.check_output([exe, p, str(total)]).decode().strip()
    got = int(out.split()[1]) if out.startswith('FOUND') else None
    ok = got == want; bad += not ok
    print(('PASS' if ok else 'FAIL'), '-', name, '->', out)
sys.exit(1 if bad else 0)
