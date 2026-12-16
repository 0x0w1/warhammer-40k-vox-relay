# SPDX-License-Identifier: GPL-3.0-or-later
"""Lossless Fit3 blocks with bounded in-place expansion, decoded by unpack_block."""


def pack_block(data):
    """Find the cheapest parse into literal runs of 1..128 bytes or copies
    of 3..10 bytes from the last 4096. Copies can overlap. Return both the
    stream and the input offset required to expand it safely in place."""
    n = len(data)
    cost = [0] * (n + 1)
    tokens = [None] * n
    for i in range(n - 1, -1, -1):
        best = min(
            (1 + j + cost[i + j], j, None) for j in range(1, min(n - i, 128) + 1)
        )
        for j in range(3, min(n - i, 10) + 1):
            at = data.rfind(data[i : i + j], max(0, i - 4096), i + j - 1)
            if at < 0:
                break
            if 2 + cost[i + j] < best[0]:
                best = 2 + cost[i + j], j, i - at - 1
        cost[i], length, distance = best
        tokens[i] = length, distance

    i = peak = 0
    out = bytearray()
    while i < n:
        length, distance = tokens[i]
        if distance is None:
            out.append(length - 1)
            out.extend(data[i : i + length])
        else:
            out.extend((128 | ((length - 3) << 4) | (distance >> 8), distance & 255))
        i += length
        peak = max(peak, i - len(out))
    return bytes(out), peak
