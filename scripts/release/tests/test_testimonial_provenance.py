"""Testimonial V2: the deployed, registered program and every place that names it agree.

Offline; nothing is rebuilt and no network is used. Checks that
- the V2 guest sources, Cargo.lock and idl.json still hash to BUILD_RECEIPT.json
  (the source the registry entry pins at commit 55c1042);
- the deployment receipt (deployments/lez-testnet/RECEIPT.json) agrees with
  the build: image id, lock hash, builder digest, binary and source root;
- idl.json canonicalizes (RFC 8785) to the registered IDL: 808 bytes, the
  registered sha256; the app's attached copy is exactly those bytes;
- the Testimonial app binds the registered program and zone, and the app's,
  guest's and IDL's submission identifier is SHA-256 of the LP-0021 string;
- Field's registry test fixture names the same program, image and IDL;
- no V1 program, deployment or reference material remains.
This checks consistency with the saved independent canonical verifier result.
It does not itself run a rebuild or attempt direct Storage retrieval.
"""
import hashlib
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
V2 = ROOT / "programs/testimonial-v2"
APP = ROOT / "sdk/cpp/examples/testimonial-demo/src"
B58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def b58hex(text):
    n = 0
    for c in text:
        n = n * 58 + B58.index(c)
    return n.to_bytes(32, "big").hex()


def jcs(value):
    """RFC 8785 for an IDL (integers and strings only), as lezreg's jcs.rs."""
    if isinstance(value, dict):
        keys = sorted(value, key=lambda k: k.encode("utf-16-be"))
        return "{" + ",".join(json.dumps(k, ensure_ascii=False) + ":" + jcs(value[k]) for k in keys) + "}"
    if isinstance(value, list):
        return "[" + ",".join(jcs(v) for v in value) + "]"
    if isinstance(value, float):
        raise ValueError("non-integer number")
    return json.dumps(value, ensure_ascii=False)


class TestimonialV2ProvenanceTests(unittest.TestCase):
    def setUp(self):
        self.build = json.loads((V2 / "BUILD_RECEIPT.json").read_text())
        self.receipt = json.loads((V2 / "deployments/lez-testnet/RECEIPT.json").read_text())
        self.canonical = jcs(json.loads((V2 / "idl.json").read_text())).encode()

    def test_sources_match_the_build_receipt(self):
        for name, digest in self.build["source"].items():
            self.assertEqual(sha((V2 / name).read_bytes()), digest, name)
        self.assertEqual(self.build["artifacts"]["Cargo.lock"]["sha256"],
                         sha((V2 / "Cargo.lock").read_bytes()))

    def test_receipt_matches_the_build_and_the_registered_identity(self):
        r, b = self.receipt, self.build
        reg = r["registry"]
        self.assertEqual(r["program"]["id"], "6styXkgQQfpLAMsdXUheLntaMGvmbMRSjVv7SmLB5d23")
        self.assertEqual(r["program"]["idHex"], b58hex(r["program"]["id"]))
        self.assertEqual(reg["program"], "6yM4pBfzJfKFXGzrnUF4GPurGfCnVDYRJfdnCqDLGiCP")
        self.assertEqual(reg["programHex"], b58hex(reg["program"]))
        self.assertEqual(r["program"]["imageId"], b["imageId"])
        self.assertTrue(r["program"]["immutable"])
        self.assertEqual((reg["entryKind"], reg["revision"], reg["freshness"]), ("deployer", 2, "fresh"))
        self.assertEqual(reg["source"], {"repo": "https://github.com/0xterricola/field-wallet",
            "commit": "55c1042514e3f89b76aebdd8a760368fd24259d3", "dockerRoot": "programs/testimonial-v2",
            "archive": None})
        self.assertEqual(reg["build"]["lock_sha256"], b["source"]["Cargo.lock"])
        self.assertIn(reg["build"]["image_digest"], b["build"]["baseImage"])
        self.assertEqual(reg["build"]["binary"], "field_testimonial_v2")
        self.assertEqual(r["deployment"]["tx"],
                         "c3d169f6797f11c6abec5710da259340fb73a47260d904dad59e40f47b83e5f4")
        self.assertEqual(r["deployment"]["block"], 28064)
        # Saved evidence includes a canonical rebuild at revision 1 and direct Storage retrieval.
        ev = r["evidence"]
        repro = ev["canonicalReproduction"]
        self.assertEqual(repro["status"], "reproduced")
        evidence = repro["verification"]
        canonical_bytes = (V2 / "deployments/lez-testnet/CANONICAL_VERIFICATION.json").read_bytes()
        self.assertEqual(evidence["receipt"], "CANONICAL_VERIFICATION.json")
        self.assertEqual(sha(canonical_bytes), evidence["sha256"])
        canonical = json.loads(canonical_bytes)
        self.assertEqual(canonical["verdict"], "Match")
        self.assertEqual(canonical["revision"], 1)
        self.assertEqual(reg["authorLabel"], "lns:terricola")
        self.assertFalse(reg["authorLabelProven"])
        self.assertTrue(r["publisherLabelUpdate"]["imageSourceAndIdlUnchanged"])
        self.assertTrue(canonical["network_denied"])
        self.assertFalse(canonical["offline"])
        for key in ("claimed", "live", "rebuilt"):
            self.assertEqual(canonical[key], r["program"]["imageId"])
        self.assertEqual(evidence["rebuiltUserElfSha256"],
                         b["artifacts"]["field_testimonial_v2.user.elf"]["sha256"])
        self.assertTrue(evidence["recordedSourceFileHashesMatch"])
        self.assertTrue(ev["idlRetrieval"]["storage"].startswith("verified:"))
        storage = ev["storageRetrieval"]
        self.assertEqual((storage["cid"], storage["sha256"], storage["size"]),
                         (reg["idl"]["cid"], reg["idl"]["sha256"], 808))
        self.assertFalse(storage["gitFallback"])
        self.assertEqual(reg["idl"]["retrievedFrom"], "git")
        # No account addresses of the deployer in the repository.
        self.assertNotIn("CWTKd6J6w6ktmKAqFrcmPWqJgDtkt99f3gKnN4pfPsRt",
                         (V2 / "deployments/lez-testnet/RECEIPT.json").read_text())

    def test_registered_idl_is_the_canonical_idl(self):
        idl = self.receipt["registry"]["idl"]
        self.assertEqual(len(self.canonical), 808)
        self.assertEqual((idl["sha256"], idl["size"]), (sha(self.canonical), 808))
        self.assertEqual(idl["sha256"], "5900a0d8d26da5fa0df757cbcef70489dc273fe8e70de3fed5236d2ab8d271eb")
        self.assertEqual((idl["format"], idl["status"]), ("spel-v2", "ok"))
        app = (APP / "testimonial_idl.hpp").read_text()
        embedded = re.search(r'kRegisteredIdl =\s*R"~\((.*?)\)~";', app, re.S).group(1)
        self.assertEqual(embedded.encode(), self.canonical)
        self.assertIn(idl["sha256"], app)

    def test_app_binds_the_registered_program_and_submission(self):
        enc = (APP / "testimonial_encoding.hpp").read_text()
        self.assertIn(f'"{self.receipt["program"]["idHex"]}"', enc)
        self.assertIn(f'"{self.receipt["zoneId"]}"', enc)
        submission = hashlib.sha256(b"LP-0021:github.com/0xterricola/field-wallet").digest()
        def array(text, name):
            body = re.search(name + r"[^{=]*(?:\{|=\s*\[)([^}\]]*)[}\]]", text).group(1)
            return bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", body))
        self.assertEqual(array(enc, "kSubmissionId"), submission)
        self.assertEqual(array((V2 / "protocol.rs").read_text(), "SUBMISSION_ID"), submission)
        self.assertIn('"tag": 2', (V2 / "idl.json").read_text())

    def test_field_fixture_names_the_same_entry(self):
        fixture = (ROOT / "modules/field_wallet/tests/test_program_registry.cpp").read_text()
        for value in (self.receipt["program"]["idHex"], self.receipt["program"]["imageId"],
                      self.receipt["registry"]["idl"]["sha256"], self.receipt["registry"]["source"]["commit"],
                      self.receipt["registry"]["build"]["lock_sha256"]):
            self.assertIn(value, fixture)

    def test_no_v1_material_remains(self):
        for gone in ("programs/testimonial", "sdk/cpp/examples/testimonial-demo/reference",
                     "sdk/cpp/examples/testimonial-demo/src/testimonial_v2_encoding.hpp"):
            self.assertFalse((ROOT / gone).exists(), gone)
        v1_program = "7977543bb29c3b2fe7c6b89b4968c88b82a4e741af72cc874af47cc09ec45779"
        for path in list((ROOT / "modules").rglob("*")) + list((ROOT / "sdk").rglob("*")):
            if path.is_file() and path.suffix in {".h", ".hpp", ".cpp", ".qml", ".md", ".json", ".nix"}:
                self.assertNotIn(v1_program, path.read_text(errors="ignore"), path)


if __name__ == "__main__":
    unittest.main()
