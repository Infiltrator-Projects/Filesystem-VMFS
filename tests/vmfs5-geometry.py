# SPDX-License-Identifier: GPL-3.0-or-later
"""Independent little-endian geometry checks for the pinned VMFS5 test volume."""
import os
import struct
import sys

image = os.open(sys.argv[1], os.O_RDONLY)
size = os.fstat(image).st_size

def get(at, n=512):
    data = os.pread(image, n, at)
    assert len(data) == n, (at, n, len(data), size)
    return data

def value(data, at, fmt="I"):
    return struct.unpack_from("<" + fmt, data, at)[0]

def info(label, data, words, wide=()):
    print(label, {hex(at): value(data, at, "Q" if at in wide else "I") for at in words}, flush=True)

dev = get(0x100000)
print("device bytes", size, flush=True)
info("LVM device", dev, [0, 4, 8, 90, 94, 102, 106, 110, 122, 190, 202, 210], [94, 122])
assert value(dev, 0) == 0xc001d00d and value(dev, 4) == 5
lvm = get(0x100200)
info("LVM volume", lvm, [0, 8, 16, 100, 112, 116, 120, 128, 144], [0, 8, 120, 128])
pe = get(0x180200, 2048)
print("PE bitmap", pe[:4].hex(), "extended offset", value(dev, 194, "Q"))
for i in range(2):
    off = 1024 + i*128
    print("PE", i, struct.unpack_from("<BIIQQQI", pe, off))
base = value(dev, 122, "Q")
fs = get(base+0x200000)
info("FS", fs, [0, 4, 25, 157, 161, 173, 193, 209, 213, 217], [161])
print("minor", fs[8], "label", fs[29:157].split(b"\0", 1)[0], "LVM identity", fs[177:193] == lvm[84:100])
assert value(fs, 0) == 0x2fabf15e
block = value(fs, 161, "Q")
assert 0 < block <= 0x800000
fdc = ((block + 0x3fffff) // block)*block
catalogue = get(base+fdc)
info("FDC", catalogue, range(0, 32, 4))
start = fdc + value(fs, 209)
info("first allocation entry", get(base+start, 1024), [0, 4, 36, 512, 516, 520, 524], [4])
root = start + value(fs, 213)*1024
for idx in range(12):
    raw = get(base+root+2048*idx, 2048)
    if value(raw, 0) != 0x10c00001:
        continue
    info("descriptor "+str(idx), raw, [4, 36, 512, 516, 520, 524, 532, 540, 548, 580, 1024, 1028], [4, 532, 540, 548])
    if idx == 0:
        assert value(raw, 512) == 4 and value(raw, 524) == 2
os.close(image)
