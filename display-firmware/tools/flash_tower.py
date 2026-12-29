#!/usr/bin/env python3
"""User-run USB migration to the 8MB DGX Tower board. Private full-flash backup first."""

import argparse
import hashlib
import pathlib
import re
import shlex
import struct
import subprocess
import sys
import os


def run(port, *argv, capture=False):
    return subprocess.run(
        [sys.executable, "-m", "esptool", "--port", port, *map(str, argv)],
        check=True,
        capture_output=capture,
        text=capture,
    )


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--port", required=True)
    p.add_argument("--bundle", type=pathlib.Path, required=True)
    p.add_argument("--backup", type=pathlib.Path, required=True)
    p.add_argument("--confirm-board", required=True, choices=["waveshare-esp32c6-lcd-1.47"])
    a = p.parse_args()
    d = a.bundle.resolve()
    b = a.backup.expanduser().resolve()
    repo = pathlib.Path(__file__).resolve().parents[2]
    if repo == b or repo in b.parents:
        raise ValueError("backup contains private NVS; store outside Git")
    manifest = {}
    for line in (d / "SHA256SUMS").read_text().splitlines():
        h, f = line.split(maxsplit=1)
        f = f.strip()
        if not re.fullmatch(r"[0-9a-f]{64}", h) or pathlib.Path(f).name != f:
            raise ValueError("bad manifest")
        manifest[f] = h
    for f, h in manifest.items():
        if hashlib.sha256((d / f).read_bytes()).hexdigest() != h:
            raise ValueError(f"checksum mismatch: {f}")
    required = {
        "bootloader.bin",
        "partition-table.bin",
        "ota_data_initial.bin",
        "sparkesp32.bin",
        "flash_args",
    }
    if not required <= set(manifest):
        raise ValueError("missing split-image manifest entries")
    text = (d / "flash_args").read_text()
    tokens = shlex.split(text)
    expected = {
        0: "bootloader.bin",
        0x8000: "partition-table.bin",
        0xF000: "ota_data_initial.bin",
        0x20000: "sparkesp32.bin",
    }
    args = []
    offsets = {}
    it = iter(tokens)
    for t in it:
        if t in ("--flash_mode", "--flash_freq", "--flash_size"):
            args.extend((t, next(it)))
        else:
            offsets[int(t, 16)] = next(it)
    if offsets != expected or args[args.index("--flash_size") + 1].upper() != "8MB":
        raise ValueError("unexpected offsets/size")
    probe = run(a.port, "flash_id", capture=True).stdout
    print(probe)
    if "ESP32-C6" not in probe or not re.search(r"Detected flash size:\s*8\s*MB", probe, re.I):
        raise ValueError("not confirmed C6 8MB; no flash")
    old_umask = os.umask(0o077)
    try:
        b.mkdir(mode=0o700, parents=True, exist_ok=False)
        table = b / "legacy-partition-table.bin"
        run(a.port, "read_flash", "0x8000", "0x1000", table)
        rows = {}
        data = table.read_bytes()
        for off in range(0, len(data), 32):
            v = data[off : off + 32]
            if len(v) < 32 or v[:2] != b"\xaa\x50":
                break
            _, _, _, addr, size, name, _ = struct.unpack("<HBBII16sI", v)
            rows[name.rstrip(b"\0").decode(errors="replace")] = (addr, size)
        if rows.get("nvs") != (0x9000, 0x6000):
            raise ValueError("legacy NVS layout differs; no flash")
        full = b / "factory-8MB.bin"
        run(a.port, "read_flash", "0x0", "0x800000", full)
        if full.stat().st_size != 0x800000:
            raise ValueError("backup incomplete; no flash")
        (b / "SHA256SUMS").write_text(hashlib.sha256(full.read_bytes()).hexdigest() + "  factory-8MB.bin\n")
        print(
            "Backup verified. Confirm independent cooling, actual board and correct console package."
        )
        if input("Type FLASH to write ONLY split images (NVS preserved): ").strip() != "FLASH":
            return
        cmd = [
            sys.executable,
            "-m",
            "esptool",
            "--chip",
            "esp32c6",
            "--port",
            a.port,
            "--baud",
            "460800",
            "write_flash",
            *args,
        ]
        for addr, name in expected.items():
            cmd.extend((hex(addr), str(d / name)))
        subprocess.run(cmd, check=True)
        print("USB flash completed; follow provisioning/bench checklist, do not assume deployed success.")
    finally:
        os.umask(old_umask)


if __name__ == "__main__":
    main()
