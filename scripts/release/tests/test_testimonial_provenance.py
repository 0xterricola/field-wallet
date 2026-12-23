"""The embedded Testimonial ELF is the one the deployment record describes.

Offline; nothing is rebuilt. Checks that
- sdk/cpp/examples/testimonial-demo/reference/testimonial_reference_bytes.inc decodes to the user
  ELF named in programs/testimonial/deployments/lez-testnet-v1/manifest.json
  (SHA256 and size), and that splitting it in order gives the three on-chain
  segment hashes;
- the tracked guest sources and the build's Cargo.lock match the manifest and
  its SHA256SUMS;
- Field's built-in artifact record pins the same zone, program, loader, image,
  ELF, segment accounts and manifest hash.
This proves the pinned bytecode matches the record. It does not prove that the
sources rebuild to it reproducibly; that needs an independent rebuild.
"""
import hashlib
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
DEPLOY = ROOT / "programs/testimonial/deployments/lez-testnet-v1"


def sha(data):
    return hashlib.sha256(data).hexdigest()


B58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"


def b58hex(text):
    n = 0
    for c in text:
        n = n * 58 + B58.index(c)
    return n.to_bytes(32, "big").hex()


class TestimonialProvenanceTests(unittest.TestCase):
    def setUp(self):
        self.manifest = json.loads((DEPLOY / "manifest.json").read_text())
        inc = (ROOT / "sdk/cpp/examples/testimonial-demo/reference/testimonial_reference_bytes.inc").read_text()
        self.elf = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", inc))

    def test_embedded_elf_is_the_recorded_user_elf(self):
        program = self.manifest["program"]
        self.assertEqual(len(self.elf), program["user_elf_size_bytes"])
        self.assertEqual(sha(self.elf), program["user_elf_sha256"])
        self.assertEqual(self.manifest["artifacts"]["artifacts/field_testimonial.user.elf"]["sha256"],
                         program["user_elf_sha256"])

    def test_segments_are_the_embedded_elf_in_order(self):
        offset = 0
        for segment in sorted(self.manifest["program"]["segments"], key=lambda s: s["index"]):
            chunk = self.elf[offset:offset + segment["size_bytes"]]
            offset += segment["size_bytes"]
            self.assertEqual(sha(chunk), segment["sha256"], segment["index"])
        self.assertEqual(offset, len(self.elf))

    def test_sources_and_lock_match_the_record(self):
        artifacts = self.manifest["artifacts"]
        tracked = {
            "artifacts/field_testimonial.rs": ROOT / "programs/testimonial/field_testimonial.rs",
            "artifacts/protocol.rs": ROOT / "programs/testimonial/protocol.rs",
        }
        for name in ("upstream-Cargo.lock", "upstream-revision.txt",
                     "builder-provenance.txt", "cargo-build-config.toml"):
            tracked["artifacts/" + name] = DEPLOY / "artifacts" / name
        for name, path in tracked.items():
            self.assertEqual(sha(path.read_bytes()), artifacts[name]["sha256"], name)
        self.assertEqual(sha((DEPLOY / "manifest.json").read_bytes()),
                         "745faa25fbef586836a8de2588e7df0ac949460cd1606fdd6305c93d8635373b")
        sums = dict(reversed(line.split("  ", 1)) for line in (DEPLOY / "SHA256SUMS").read_text().splitlines())
        for path in sorted(DEPLOY.rglob("*")):
            rel = str(path.relative_to(DEPLOY))
            if path.is_file() and rel in sums:
                self.assertEqual(sha(path.read_bytes()), sums[rel], rel)
        self.assertEqual((DEPLOY / "artifacts/upstream-revision.txt").read_text().strip(),
                         self.manifest["source"]["upstream_revision"])

    def test_field_pins_the_same_deployment(self):
        record = (ROOT / "sdk/cpp/examples/testimonial-demo/reference/builtin_program_artifacts.h").read_text()
        program = self.manifest["program"]
        hexes = re.findall(r'"([0-9a-f]{64})"', record)
        segments = [b58hex(s["account"]) for s in sorted(program["segments"], key=lambda s: s["index"])]
        zone, prog, loader, image, elf = hexes[3:8]   # after the three segment accounts
        self.assertEqual(hexes[:3], segments)
        self.assertEqual(zone, self.manifest["network"]["zone_id"])
        self.assertEqual(prog, b58hex(program["account"]))
        self.assertEqual(loader, b58hex(program["loader_account"]))
        self.assertEqual(image, program["image_id"])
        self.assertEqual(elf, program["user_elf_sha256"])
        self.assertIn(str(program["user_elf_size_bytes"]) + ",", record)
        self.assertIn(sha((DEPLOY / "manifest.json").read_bytes()), record)

    def test_recorded_rebuild_receipt_matches_the_deployment_and_the_pin(self):
        """The 2026-12-21 no-cache rebuild receipt: consistent with the deployment
        record, sanitized, and pinned in builtin_program_artifacts.h. Offline, no rebuild."""
        rdir = DEPLOY / "reproduction/2026-12-21-nocache"
        for line in (rdir / "SHA256SUMS").read_text().splitlines():
            digest, name = line.split()
            self.assertEqual(sha((rdir / name).read_bytes()), digest, name)
        receipt = json.loads((rdir / "receipt.json").read_text())
        art = self.manifest["artifacts"]
        out = receipt["outputs"]
        self.assertEqual(receipt["result"], "match")
        self.assertEqual(out["r0bf"]["sha256"], art["artifacts/field_testimonial.bin"]["sha256"])
        self.assertEqual(out["r0bf"]["size_bytes"], art["artifacts/field_testimonial.bin"]["size_bytes"])
        self.assertEqual(out["user_elf"]["sha256"], sha(self.elf))
        self.assertEqual(out["user_elf"]["size_bytes"], len(self.elf))
        self.assertEqual(out["kernel_elf"]["sha256"], art["artifacts/field_testimonial.kernel.elf"]["sha256"])
        self.assertEqual(out["kernel_elf"]["size_bytes"], art["artifacts/field_testimonial.kernel.elf"]["size_bytes"])
        # header + user ELF + kernel ELF account for every R0BF byte
        self.assertEqual(32 + out["user_elf"]["size_bytes"] + out["kernel_elf"]["size_bytes"], out["r0bf"]["size_bytes"])
        self.assertEqual(out["image_id"], self.manifest["program"]["image_id"])
        src = receipt["source"]
        for name, digest in src["guest"].items():
            self.assertEqual(sha((ROOT / "programs/testimonial" / name).read_bytes()), digest, name)
        self.assertEqual(src["upstream_cargo_lock_sha256"], sha((DEPLOY / "artifacts/upstream-Cargo.lock").read_bytes()))
        self.assertEqual(src["cargo_build_config_sha256"], sha((DEPLOY / "artifacts/cargo-build-config.toml").read_bytes()))
        self.assertEqual(src["lez_revision"], (DEPLOY / "artifacts/upstream-revision.txt").read_text().strip())
        self.assertTrue(receipt["builder"]["docker_no_cache"])
        # Sanitized log: no home directory, no colour codes, and it ends in the recorded result.
        log = (rdir / "build.log").read_text()
        self.assertEqual(sha(log.encode()), receipt["log"]["sha256"])
        self.assertNotIn("/Users/", log)
        self.assertNotIn("/home/", log)
        self.assertNotIn("\x1b", log)
        self.assertIn("ImageID: " + out["image_id"], log)
        self.assertIn(out["r0bf"]["sha256"] + "  field_testimonial.bin", log)
        self.assertTrue(log.rstrip().endswith("FINISH rc=0"))
        # The app pins exactly this receipt and these outputs.
        pins = (ROOT / "sdk/cpp/examples/testimonial-demo/reference/builtin_program_artifacts.h").read_text()
        record = pins[pins.index("kTestimonialV1RecordedRebuild{"):]
        record = record[:record.index("};")]
        for value in (sha((rdir / "receipt.json").read_bytes()), out["r0bf"]["sha256"],
                      out["user_elf"]["sha256"], out["image_id"], src["lez_revision"],
                      receipt["builder"]["local_image_id"]):
            self.assertIn('"%s"' % value, record)

    def test_no_binaries_or_secrets_in_the_record(self):
        for path in DEPLOY.rglob("*"):
            if path.is_file():
                self.assertNotIn(path.suffix, {".elf", ".bin", ".jwk", ".pem", ".key"}, path)
                self.assertNotIn(path.name, {"storage.json", "password"}, path)


if __name__ == "__main__":
    unittest.main()
