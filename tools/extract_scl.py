#!/usr/bin/env python3
import os, sys

def extract(scl_path, out_dir):
    data = open(scl_path, 'rb').read()
    if data[:8] != b'SINCLAIR':
        raise SystemExit('not an SCL file')
    count = data[8]
    off = 9
    entries = []
    for _ in range(count):
        rec = data[off:off+14]; off += 14
        name = rec[:8].decode('latin1').rstrip()
        ext = chr(rec[8])
        start = rec[9] | (rec[10] << 8)
        length = rec[11] | (rec[12] << 8)
        sectors = rec[13]
        entries.append((name, ext, start, length, sectors))
    pos = off
    os.makedirs(out_dir, exist_ok=True)
    out = []
    for name, ext, start, length, sectors in entries:
        blob = data[pos:pos + sectors * 256]
        pos += sectors * 256
        payload = blob[:length]
        safe = (name + '.' + ext).replace(' ', '_').replace('/', '_')
        path = os.path.join(out_dir, safe)
        open(path, 'wb').write(payload)
        out.append({'name': name, 'ext': ext, 'start': start, 'length': length, 'path': path})
        print(f'{name:8s} {ext} start={start:#06x} len={length:5d} -> {path}')
    return out

if __name__ == '__main__':
    if len(sys.argv) != 3:
        print('usage: extract_scl.py <file.scl> <out_dir>')
        sys.exit(2)
    extract(sys.argv[1], sys.argv[2])
