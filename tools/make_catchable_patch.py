#!/usr/bin/env python3
"""Disabled catchable patch (no-op).

This used to contain experimental patches for a runaway Destroyer.
Left as a no-op so `make catchable` still works, but produces binaries
equivalent to default ones (no STAR3 byte modifications).
"""
import argparse, pathlib, shutil, sys

ap = argparse.ArgumentParser()
ap.add_argument('--in', dest='inp', default='dist/extracted_ii/STAR3.C')
ap.add_argument('--out', dest='out')
ap.add_argument('--inplace', action='store_true')
ap.add_argument('--check', action='store_true')
args = ap.parse_args()

src = pathlib.Path(args.inp)
if args.check:
    print('disabled (no patch)')
    sys.exit(0)
out = src if args.inplace else pathlib.Path(args.out or 'dist/extracted_ii/STAR3.catchable.C')
if src.resolve() != out.resolve():
    shutil.copyfile(src, out)
print('no-op (patch disabled), wrote', out)
