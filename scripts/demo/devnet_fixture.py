"""Disposable loopback fixture for the Field CLI devnet demo.

A fixture is a fresh folder provisioned with reviewed official tooling (see
docs/CLI_DEVNET_DEMO.md); this module never creates or funds one. It only
accepts it when every rule holds, and it observes the loopback chain itself.

Rules (all fail closed, mirroring modules/field_wallet/src/local_devnet.h):
- the root is owned by this user, mode 0700, not a symlink, not / or $HOME;
- it holds a 0600 regular marker of this user with exactly the marker text,
  and 0600 regular, single-linked fixture.json, config.json, storage.json and
  password files of this user, reached without symlinks;
- fixture.json names the reviewed official pins, an exact
  http://127.0.0.1:PORT sequencer, the channel id, genesis hash and the zone
  derived from them, and two distinct public accounts;
- config.json is bound to that zone and that endpoint;
- the chain behind the endpoint, read directly over loopback (no name lookup,
  no proxy, no redirect), answers getChannelId, getBlock(1) and getZoneId
  consistently with the fixture: block 1's hash is recomputed from its bytes.
"""
import base64
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import stat

CORE_PIN = "6f12c2528ac9c113fbc40853dcde10f4eb12dbb2"
LEZ_PIN = "347821138182b9daf09b5a8472ef003d959f51b2"
NETWORK = "lez-local-devnet"
MARKER_FILE = ".field-wallet-v04-disposable"
MARKER_TEXT = b"field-wallet-v04-disposable"
HEX64 = re.compile(r"[0-9a-f]{64}")
LOOPBACK = re.compile(r"http://127\.0\.0\.1:([1-9][0-9]{3,4})")
BLOCK_PREFIX = b"/LEE/v0.3/Message/Block/" + b"\0" * 8


class Refusal(Exception):
    """A sanitized failure: no paths, secrets or raw output."""


def require(ok, message):
    if not ok:
        raise Refusal(message)


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, "duplicate JSON field")
        result[key] = value
    return result


def parse(value):
    try:
        obj = json.loads(value, object_pairs_hook=unique_object)
    except (ValueError, UnicodeError) as exc:
        raise Refusal("invalid JSON") from exc
    require(isinstance(obj, dict), "expected a JSON object")
    return obj


def hex64(value):
    return isinstance(value, str) and bool(HEX64.fullmatch(value))


def loopback_port(origin):
    m = isinstance(origin, str) and LOOPBACK.fullmatch(origin)
    require(bool(m) and 1024 <= int(m.group(1)) <= 65535,
            "sequencer must be an explicit http://127.0.0.1:PORT origin")
    return int(m.group(1))


def derive_zone(channel_id, genesis_hash):
    return hashlib.sha256(b"/LEZ/v0.4/GenesisZone" +
                          bytes.fromhex(channel_id + genesis_hash)).hexdigest()


def _owned(path, mode, is_dir=False):
    info = path.lstat()
    kind = stat.S_ISDIR if is_dir else stat.S_ISREG
    require(kind(info.st_mode) and info.st_uid == os.geteuid()
            and stat.S_IMODE(info.st_mode) == mode
            and (is_dir or info.st_nlink == 1),
            "fixture files must be this user's single-linked 0600 regular files "
            "in a 0700 directory")
    return path


def load_fixture(root):
    """The resolved root and fixture.json, or Refusal."""
    root = Path(root)
    require(root.is_absolute(), "fixture root must be absolute")
    try:
        _owned(root, 0o700, is_dir=True)   # the given path itself, not followed
        resolved = root.resolve(strict=True)
        require(resolved not in (Path("/"), Path.home().resolve()),
                "fixture must be a dedicated disposable directory")
        marker = _owned(resolved / MARKER_FILE, 0o600)
        require(marker.read_bytes() == MARKER_TEXT, "disposable fixture marker missing or wrong")
        m = parse(_owned(resolved / "fixture.json", 0o600).read_bytes())
        cfg = parse(_owned(resolved / "config.json", 0o600).read_bytes())
        _owned(resolved / "storage.json", 0o600)
        _owned(resolved / "password", 0o600)
    except OSError as exc:
        raise Refusal("fixture files are missing or unusable") from exc
    require(m.get("network") == NETWORK, "fixture is not a local devnet fixture")
    require(m.get("coreRev") == CORE_PIN and m.get("lezRev") == LEZ_PIN,
            "fixture does not declare the reviewed official pins")
    loopback_port(m.get("sequencer"))
    keys = ("channelId", "genesisHash", "zoneId", "senderId", "recipientId")
    require(all(hex64(m.get(k)) for k in keys), "invalid fixture identity, chain pin, or account ID")
    require(m["senderId"] != m["recipientId"], "sender and recipient must differ")
    require(m["zoneId"] == derive_zone(m["channelId"], m["genesisHash"]),
            "fixture zone does not match its channel and genesis")
    require(cfg.get("zone_id") == m["zoneId"] and isinstance(cfg.get("sequencer"), dict)
            and cfg["sequencer"].get("sequencer_addr") == m["sequencer"],
            "wallet config is not bound to the fixture's loopback zone")
    return resolved, m


# ---- independent loopback observation -------------------------------------

def loopback_rpc(port, timeout=3.0):
    """JSON-RPC over a direct connection to 127.0.0.1:port. http.client makes
    no name lookup for the literal address, uses no proxy settings and never
    follows redirects; any non-200 answer is refused."""
    counter = [0]

    def call(method, params):
        counter[0] += 1
        ident = counter[0]
        body = json.dumps({"jsonrpc": "2.0", "id": ident, "method": method, "params": params})
        conn = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
        try:
            conn.request("POST", "/", body=body,
                         headers={"Content-Type": "application/json", "Connection": "close"})
            resp = conn.getresponse()
            data = resp.read(1 << 20)
            require(resp.status == 200, "loopback sequencer refused or redirected")
        except (OSError, http.client.HTTPException) as exc:
            raise Refusal("loopback sequencer unreachable") from exc
        finally:
            conn.close()
        doc = parse(data)
        require(doc.get("jsonrpc") == "2.0" and doc.get("id") == ident
                and "error" not in doc and "result" in doc, "loopback sequencer answer invalid")
        return doc["result"]

    return call


def genesis_hash(block_b64):
    """Block 1's hash recomputed from its borsh bytes (LEZ v0.4.1)."""
    require(isinstance(block_b64, str), "block 1 missing")
    try:
        raw = base64.b64decode(block_b64, validate=True)
    except ValueError as exc:
        raise Refusal("block 1 is not base64") from exc
    require(len(raw) >= 8 + 32 + 32 + 8 + 4 + 4 + 1, "block 1 truncated")
    require(int.from_bytes(raw[:8], "little") == 1 and raw[-1] <= 2, "not block 1")
    digest = hashlib.sha256(BLOCK_PREFIX + raw[:40] + raw[72:-1]).digest()
    require(digest == raw[40:72], "block 1 hash does not match its contents")
    return digest.hex()


def observe(fixture, rpc=None):
    """Read and verify the chain identity behind the fixture's endpoint."""
    rpc = rpc or loopback_rpc(loopback_port(fixture["sequencer"]))
    channel = rpc("getChannelId", [])
    genesis = genesis_hash(rpc("getBlock", [1]))
    zone = rpc("getZoneId", [])
    require(hex64(channel) and hex64(zone), "loopback chain identity malformed")
    require(channel == fixture["channelId"] and genesis == fixture["genesisHash"],
            "loopback chain is not the fixture's chain")
    require(zone == fixture["zoneId"] == derive_zone(channel, genesis),
            "loopback zone does not match the fixture")
    return {"channelId": channel, "genesisHash": genesis, "zoneId": zone}
