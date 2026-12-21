"""Synthetic fixtures for the devnet demo tests: owner-only folders, a
synthetic block 1 and a loopback JSON-RPC server inside the test process.
No wallet, no sequencer, no network beyond 127.0.0.1."""
import base64
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import sys
import tempfile
import threading

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import devnet_fixture as fx  # noqa: E402

CHANNEL = "4" * 64
SENDER = "a1" * 32
RECIPIENT = "b2" * 32


def block_one(timestamp=7, block_id=1):
    raw = bytearray(block_id.to_bytes(8, "little") + bytes(32) + bytes(32)
                    + timestamp.to_bytes(8, "little") + bytes(4) + bytes(4) + b"\x02")
    raw[40:72] = hashlib.sha256(fx.BLOCK_PREFIX + bytes(raw[:40]) + bytes(raw[72:-1])).digest()
    return bytes(raw)


def chain(timestamp=7):
    block = block_one(timestamp)
    genesis = block[40:72].hex()
    return {"channel": CHANNEL, "block": base64.b64encode(block).decode(),
            "genesis": genesis, "zone": fx.derive_zone(CHANNEL, genesis)}


class Sequencer:
    """Loopback JSON-RPC stand-in. `answers` maps method -> result; a
    callable `status` can force another HTTP status (e.g. a redirect)."""

    def __init__(self, answers, status=200):
        self.answers, self.status, self.calls = dict(answers), status, []
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def do_POST(self):
                req = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                outer.calls.append(req["method"])
                if outer.status != 200:
                    self.send_response(outer.status)
                    self.send_header("Location", "https://testnet.lez.logos.co/")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                body = json.dumps({"jsonrpc": "2.0", "id": req["id"],
                                   "result": outer.answers.get(req["method"])}).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args):
                pass

        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.port = self.server.server_address[1]
        self.origin = f"http://127.0.0.1:{self.port}"
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()


def answers_for(c):
    return {"getChannelId": c["channel"], "getBlock": c["block"], "getZoneId": c["zone"]}


def write(path, data, mode=0o600):
    path.write_bytes(data if isinstance(data, bytes) else data.encode())
    os.chmod(path, mode)


def make_fixture(origin, c=None, **override):
    """A complete owner-only fixture folder; returns its Path."""
    c = c or chain()
    root = Path(tempfile.mkdtemp(prefix="fw-devnet-"))
    os.chmod(root, 0o700)
    meta = {"network": fx.NETWORK, "coreRev": fx.CORE_PIN, "lezRev": fx.LEZ_PIN,
            "sequencer": origin, "channelId": c["channel"], "genesisHash": c["genesis"],
            "zoneId": c["zone"], "senderId": SENDER, "recipientId": RECIPIENT}
    meta.update(override)
    write(root / fx.MARKER_FILE, fx.MARKER_TEXT)
    write(root / "fixture.json", json.dumps(meta))
    write(root / "config.json", json.dumps({"zone_id": meta["zoneId"],
                                            "sequencer": {"sequencer_addr": meta["sequencer"]}}))
    write(root / "storage.json", "{}")
    write(root / "password", "synthetic-fixture-password")
    return root
