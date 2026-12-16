# SPDX-License-Identifier: GPL-3.0-or-later
"""Repack generated Fit3 images without changing any bytes read by LVGL."""
from concurrent.futures import ProcessPoolExecutor
import io
import struct
import zipfile
import zlib


def compact(member):
    """Single-file ZIPs produced by add_file, no extras or data descriptors."""
    from zopfli.zlib import compress

    with zipfile.ZipFile(io.BytesIO(member)) as archive:
        info, = archive.infolist()
        raw = archive.read(info)
    start = 30 + len(info.filename.encode("ascii"))
    end = start + info.compress_size
    if (info.compress_type != zipfile.ZIP_DEFLATED or info.flag_bits or
            info.header_offset or info.extra or member[end:end+4] != b"PK\x01\x02"
            or member[-22:-18] != b"PK\x05\x06"):
        raise ValueError("unexpected Fit3 image ZIP layout")
    # Strip the zlib wrapper. The updater requires raw DEFLATE inside ZIP.
    stream = compress(raw, numiterations=50)[2:-4]
    if len(stream) >= info.compress_size:
        return member
    if zlib.decompress(stream, -15) != raw:
        raise ValueError("lossy Fit3 image compression")
    result = bytearray(member[:start] + stream + member[end:])
    directory = start + len(stream)
    for offset in (18, directory + 20):
        struct.pack_into("<I", result, offset, len(stream))
    struct.pack_into("<I", result, len(result) - 6, directory)
    return bytes(result)


def optimize(package, first):
    # Preserve file order, timestamps, uncompressed sizes and both CRCs.
    before = package.zips[first:]
    with ProcessPoolExecutor(max_workers=4) as workers:
        after = list(workers.map(compact, before))
    package.zips[first:] = after
    return sum(map(len, before)) - sum(map(len, after))
