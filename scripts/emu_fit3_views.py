#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check view-module failure, retry and reuse with the packaged AZA3 loader."""

from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emu_fit3_apps import Screen, extract_image, fwd


def exercise(image):
    s = Screen(str(image), str(image.parent))
    s.seed_txt()
    e = s.e
    boot = 0x200FB4E4 + 16 * 48 + 20
    module = image.parent / "dw_views.bin"
    original = module.read_bytes()
    # The sport window needs no service model. Supply an empty native root
    # and observe registration of DRAW_POST, independent of pixel checks.
    create = (e.u32(0x2C3B421C + 9 * 48) | 0x20000000) & ~1
    e.stub(0x2C0C575C, 0xFFFFFFFE)
    events, opens, freed = [], [], []
    e.hook(0x2C27D9CC, lambda em: events.append((em.arg(0), em.arg(2))) or 0)
    e.hook(0x2C28C544, lambda em: opens.append(em.cstr(em.arg(1))) or s._fs_open(em))
    e.hook(0x2C0EB018, lambda em: freed.append(em.arg(0)) or 0)

    def check(name, themed=False, reads=1, frees=0):
        root = e.call(0x2C27CB84, 0)
        e.stub(0x2C1A59D4, root)
        events.clear()
        opens.clear()
        freed.clear()
        assert e.call(create, 0, 0, 0, 0, max_insns=19000000) == root
        assert ((root, 24) in events) == themed, (name, events)
        assert len(opens) == reads and len(freed) == frees, (name, opens, freed)
        if not themed:
            assert not (e.u32(boot) & 4)
        print("PASS", name, flush=True)

    e.w32(boot, 0xD3A70001)
    check("stock bypasses the module", reads=0)
    e.w32(boot, 0)
    module.unlink()
    check("missing module")
    module.write_bytes(original[:-1])
    check("short read", frees=1)
    module.write_bytes(original[:-1] + bytes([original[-1] ^ 1]))
    check("same length, wrong digest", frees=1)
    module.write_bytes(original)
    e.stub(0x2C0EB00C, 0)
    check("out of memory")
    e.hook(0x2C0EB00C, s._malloc)
    check("retry with original module", themed=True)
    retained = s.heap
    module.unlink()
    check("reuse without a second read", themed=True, reads=0)
    assert s.heap == retained


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        image = Path(folder) / "main.bin"
        extract_image(fwd.Package.load(sys.argv[1]), image)
        exercise(image)
