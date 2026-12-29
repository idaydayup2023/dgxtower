#!/usr/bin/env python3
"""DGX Tower: physical USB provisioning, pinned HTTPS status/config/OTA."""

import argparse
import hashlib
import http.client
import ipaddress
import json
import os
import re
import secrets
import ssl
import subprocess
import tempfile
from pathlib import Path


def private_file(path, data):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "wb") as f:
        f.write(data)


def provision(args):
    from sparklink import Link

    dest = Path(args.out).expanduser().resolve()
    repo = Path(__file__).resolve().parents[2]
    if dest == repo or repo in dest.parents:
        raise ValueError("Credential directory must be outside project")
    with Link(args.port) as dev:
        lines = "\n".join(dev.cmd("wifi show"))
        m = re.search(r"connected=1 .* ip=(\d+\.\d+\.\d+\.\d+)", lines)
        if not m:
            raise ValueError("Connect ESP32 Wi-Fi over USB first")
        ip = str(ipaddress.IPv4Address(m.group(1)))
        if args.ip and ip != str(ipaddress.IPv4Address(args.ip)):
            raise ValueError("ESP32 IP mismatch")
        if "provisioned=1" in "\n".join(dev.check("remote status")) and not args.rotate:
            raise ValueError("Already provisioned, explicit --rotate required")
        dest.mkdir(mode=0o700, parents=True, exist_ok=False)
        os.chmod(dest, 0o700)
        token = secrets.token_hex(32)
        with tempfile.TemporaryDirectory(prefix="tower-tls-") as td:
            cfg = Path(td) / "openssl.cnf"
            cert = Path(td) / "cert.pem"
            key = Path(td) / "key.pem"
            cfg.write_text(
                f"[req]\ndistinguished_name=dn\nx509_extensions=ext\nprompt=no\n[dn]\nCN=dgxtower-{ip}\n[ext]\nsubjectAltName=IP:{ip}\nbasicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature,keyAgreement\nextendedKeyUsage=serverAuth\n"
            )
            subprocess.run(
                [
                    "openssl",
                    "req",
                    "-new",
                    "-x509",
                    "-newkey",
                    "ec",
                    "-pkeyopt",
                    "ec_paramgen_curve:prime256v1",
                    "-nodes",
                    "-sha256",
                    "-days",
                    "825",
                    "-config",
                    str(cfg),
                    "-keyout",
                    str(key),
                    "-out",
                    str(cert),
                ],
                check=True,
                capture_output=True,
            )
            cb, kb = cert.read_bytes(), key.read_bytes()
            if len(cb) >= 2048 or len(kb) >= 1024:
                raise ValueError("Identity too large")
            private_file(dest / "device.pem", cb)
            private_file(dest / "token.txt", (token + "\n").encode())
            private_file(dest / "device.json", json.dumps({"ip": ip}).encode())
            try:
                dev.check("remote begin " + token, echo_safe=False)
                for tag, blob in (("cert", cb), ("key", kb)):
                    for i in range(0, len(blob), 64):
                        dev.check(f"remote {tag} " + blob[i : i + 64].hex(), echo_safe=False)
                dev.check("remote commit", echo_safe=False)
            except Exception:
                try:
                    dev.check("remote abort", echo_safe=False)
                except Exception:
                    pass
                raise
        if args.reboot:
            dev.check("remote reboot")
    print(f"Saved TLS credentials in {dest}; reserve IP {ip}")


def _connection(ip, ctx, timeout):
    return http.client.HTTPSConnection(ip, 443, context=ctx, timeout=timeout)


def request(args, path, body=None, extra=None):
    d = Path(args.creds).expanduser()
    ip = str(ipaddress.IPv4Address(json.loads((d / "device.json").read_text())["ip"]))
    token = (d / "token.txt").read_text().strip()
    if not re.fullmatch(r"[a-f0-9]{64}", token):
        raise ValueError("Invalid token")
    ctx = ssl.create_default_context(cafile=str(d / "device.pem"))
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    conn = _connection(ip, ctx, 270 if path == "/api/ota" else 15)
    try:
        conn.request(
            "GET" if body is None else "POST",
            path,
            body=body,
            headers={"Authorization": "Bearer " + token, **(extra or {})},
        )
        rsp = conn.getresponse()
        msg = rsp.read(8192).decode("utf-8", "replace")
        if rsp.status != 200:
            raise RuntimeError(f"HTTP {rsp.status}: {msg}")
        return msg
    finally:
        conn.close()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sp = p.add_subparsers(dest="cmd", required=True)
    x = sp.add_parser("provision")
    x.add_argument("--port", required=True)
    x.add_argument("--out", required=True)
    x.add_argument("--ip")
    x.add_argument("--rotate", action="store_true")
    x.add_argument("--reboot", action="store_true")
    for mode in ("status", "set", "ota"):
        x = sp.add_parser(mode)
        x.add_argument("--creds", required=True)
        if mode == "set":
            x.add_argument("key", choices=["fan", "name", "rot", "spark_ip", "wifi_ssids"])
            x.add_argument("value")
        if mode == "ota":
            x.add_argument("image")
            x.add_argument("--sha256", required=True)
    a = p.parse_args()
    if a.cmd == "provision":
        provision(a)
    elif a.cmd == "status":
        print(json.dumps(json.loads(request(a, "/api/status")), indent=2, ensure_ascii=False))
    elif a.cmd == "set":
        print(
            request(
                a,
                "/api/config",
                ("batch\n" + a.key + "=" + a.value.encode().hex() + "\n").encode(),
                {"Content-Type": "text/plain"},
            )
        )
    else:
        b = Path(a.image).read_bytes()
        h = hashlib.sha256(b).hexdigest()
        if not 256 <= len(b) <= 0x3F0000 or not secrets.compare_digest(h, a.sha256.lower()):
            raise ValueError("Invalid size or SHA256; no upload")
        print(request(a, "/api/ota", b, {"Content-Type": "application/octet-stream", "X-Image-SHA256": h}))


if __name__ == "__main__":
    main()
