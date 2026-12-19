#!/usr/bin/env python3
import argparse, pathlib

def c_bytes(data):
    lines=[]
    for i in range(0,len(data),16):
        chunk=data[i:i+16]
        lines.append('    ' + ','.join(f'0x{b:02X}' for b in chunk) + ',')
    return '\n'.join(lines)

ap = argparse.ArgumentParser()
ap.add_argument('--star3', default='dist/extracted_ii/STAR3.C')
ap.add_argument('--star2', default='dist/extracted_ii/STAR2.C')
ap.add_argument('--out', default='src/game_data.h')
a = ap.parse_args()
s3 = pathlib.Path(a.star3).read_bytes()
s2 = pathlib.Path(a.star2).read_bytes()
out = f'''#ifndef GAME_DATA_H
#define GAME_DATA_H

/* Embedded Star Raiders II game blocks (extracted from StarRaidersII.SCL).
 * STAR3.C: main game code/data, loaded at 0x7530
 * STAR2.C: data block, loaded at 0xF100
 */

static const unsigned char game_sr03[] = {{
{c_bytes(s3)}
}};
static const unsigned int game_sr03_len = {len(s3)};

static const unsigned char game_sr02[] = {{
{c_bytes(s2)}
}};
static const unsigned int game_sr02_len = {len(s2)};

#endif
'''
pathlib.Path(a.out).write_text(out)
print('wrote', a.out)
