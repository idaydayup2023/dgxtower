import http.client
import json
import pathlib
import ssl
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
import tower_remote  # noqa: E402


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        status = 200 if self.headers.get("Authorization") == "Bearer " + "a" * 64 else 401
        self.send_response(status)
        self.end_headers()
        self.wfile.write(b'{"ok":true}' if status == 200 else b"Unauthorized")

    def log_message(self, *_):
        pass


class PinnedTransport(unittest.TestCase):
    def test_real_tls_pin_and_token(self):
        with tempfile.TemporaryDirectory() as t:
            d = pathlib.Path(t)
            cert = d / "device.pem"
            key = d / "test.pem"
            cfg = d / "openssl.cnf"
            cfg.write_text(
                "[req]\ndistinguished_name=dn\nx509_extensions=ext\nprompt=no\n"
                "[dn]\nCN=127.0.0.1\n[ext]\nsubjectAltName=IP:127.0.0.1\n"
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
                    "-days",
                    "1",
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
            (d / "device.json").write_text(json.dumps({"ip": "127.0.0.1"}))
            (d / "token.txt").write_text("a" * 64)
            srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(cert, key)
            srv.socket = context.wrap_socket(srv.socket, server_side=True)
            thread = threading.Thread(target=srv.serve_forever, daemon=True)
            thread.start()
            cls = http.client.HTTPSConnection

            def local(host, ctx, timeout):
                return cls(host, srv.server_port, context=ctx, timeout=timeout)

            try:
                with patch.object(tower_remote, "_connection", local):
                    self.assertEqual(
                        json.loads(tower_remote.request(SimpleNamespace(creds=str(d)), "/api/status")),
                        {"ok": True},
                    )
                    (d / "token.txt").write_text("b" * 64)
                    with self.assertRaisesRegex(RuntimeError, "401"):
                        tower_remote.request(SimpleNamespace(creds=str(d)), "/api/status")
                    (d / "device.pem").write_text("not a PEM")
                    with self.assertRaises(ssl.SSLError):
                        tower_remote.request(SimpleNamespace(creds=str(d)), "/api/status")
            finally:
                srv.shutdown()
                srv.server_close()
                thread.join(timeout=2)


if __name__ == "__main__":
    unittest.main()
