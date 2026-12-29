#!/usr/bin/env python3
"""Package only the two validated split-image C6 variants. Never package a merged NVS-destroying image."""

import hashlib
import pathlib
import shlex
import shutil
import struct
import subprocess
import sys

root = pathlib.Path(__file__).resolve().parents[1]
version = (root / "VERSION").read_text().strip()
board = "waveshare-esp32c6-lcd-1.47"
expected = {
    0: "bootloader.bin",
    0x8000: "partition-table.bin",
    0xF000: "ota_data_initial.bin",
    0x20000: "sparkesp32.bin",
}


def table(b):
    rows = {}
    for off in range(0, len(b), 32):
        p = b[off : off + 32]
        if len(p) < 32 or p[:2] != b"\xaa\x50":
            break
        _, typ, sub, addr, size, label, flags = struct.unpack("<HBBII16sI", p)
        rows[label.rstrip(b"\0").decode()] = (typ, sub, addr, size)
    assert rows["nvs"][2:] == (0x9000, 0x6000)
    assert rows["otadata"][2:] == (0xF000, 0x2000)
    assert rows["ota_0"] == (0, 16, 0x20000, 0x3F0000)
    assert rows["ota_1"] == (0, 17, 0x410000, 0x3F0000)
    assert max(a + s for _, _, a, s in rows.values()) <= 0x800000
    return rows


for variant in ("nativeusb", "default"):
    b = root / "firmware/build" / board / variant
    tokens = shlex.split((b / "flash_args").read_text())
    args = []
    images = {}
    it = iter(tokens)
    for t in it:
        if t.startswith("--flash_"):
            val = next(it)
            args.extend((t, val))
        else:
            addr = int(t, 16)
            images[addr] = b / next(it)
    assert set(images) == set(expected), (variant, images)
    assert args[args.index("--flash_size") + 1].upper() == "8MB"
    rows = table(images[0x8000].read_bytes())
    assert images[0xF000].stat().st_size == 0x2000
    assert images[0x20000].stat().st_size < 0x3F0000
    dest = root / "dist" / f"sparkesp32-{board}-firmware-{version}-{variant}"
    dest.mkdir(parents=True, exist_ok=True)
    for addr, name in expected.items():
        shutil.copyfile(images[addr], dest / name)
    (dest / "flash_args").write_text(
        " ".join(args) + "\n" + "\n".join(f"0x{k:x} {v}" for k, v in expected.items()) + "\n"
    )
    image = (dest / "sparkesp32.bin").read_bytes()
    assert struct.unpack_from("<I", image, 32)[0] == 0xABCD5432
    assert image[48:80].split(b"\0", 1)[0].decode() == version
    assert image[80:112].split(b"\0", 1)[0] == b"dgxtower_c6_147"
    cmd = [sys.executable, "-m", "esptool", "--chip", "esp32c6", "image_info", str(dest / "sparkesp32.bin")]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode:
        result = subprocess.run(
            cmd[:-1] + ["--version", "2", cmd[-1]], check=True, capture_output=True, text=True
        )
    info = result.stdout
    (dest / "IMAGE_INFO.txt").write_text(info + "\n" + str(rows) + "\n")
    files = sorted(dest.glob("*.bin")) + [dest / "flash_args", dest / "IMAGE_INFO.txt"]
    (dest / "SHA256SUMS").write_text(
        "".join(hashlib.sha256(p.read_bytes()).hexdigest() + "  " + p.name + "\n" for p in files)
    )
    print(variant, "split package", dest, "app bytes", images[0x20000].stat().st_size, flush=True)
