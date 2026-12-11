#!/usr/bin/env python3
"""Packs a .t3x built without compression (its .t3s has -z none).

usage: zt3x.py <t3x>

The file becomes a zstd frame (level 19) of the .t3x, through the system's
libzstd (libzstd.so.1, which apt itself uses, so it is on any Ubuntu). Without
it, "ZT3X", the size of the .t3x (4 bytes, little-endian), then the .t3x as a
zlib stream (level 9). The game reads both (source/readahead.c). On the rooms'
tiles zstd is about a third smaller than zlib and quicker to unpack, and zlib
is about half the size of tex3ds's -z auto (LZ11, Huffman...), which only
looks back 4 KB.
"""
import sys, struct, zlib, ctypes, ctypes.util

ZSTD_MAGIC = b'\x28\xb5\x2f\xfd'


def libzstd():
    for name in ('libzstd.so.1', ctypes.util.find_library('zstd')):
        try:
            lib = ctypes.CDLL(name)
        except (OSError, TypeError):
            continue
        lib.ZSTD_compressBound.restype = ctypes.c_size_t
        lib.ZSTD_compressBound.argtypes = [ctypes.c_size_t]
        lib.ZSTD_compress.restype = ctypes.c_size_t
        lib.ZSTD_compress.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int]
        lib.ZSTD_isError.restype = ctypes.c_uint
        lib.ZSTD_isError.argtypes = [ctypes.c_size_t]
        return lib
    return None


def pack(raw, lib=None):
    lib = lib or libzstd()
    if lib:
        cap = lib.ZSTD_compressBound(len(raw))
        out = ctypes.create_string_buffer(cap)
        n = lib.ZSTD_compress(out, cap, raw, len(raw), 19)
        if not lib.ZSTD_isError(n):
            return out.raw[:n]
    print('zt3x.py: no libzstd, deflated with zlib instead', file=sys.stderr)
    return b'ZT3X' + struct.pack('<I', len(raw)) + zlib.compress(raw, 9)


if __name__ == '__main__':
    path = sys.argv[1]
    raw = open(path, 'rb').read()
    if raw[:4] not in (b'ZT3X', ZSTD_MAGIC):
        open(path, 'wb').write(pack(raw))
