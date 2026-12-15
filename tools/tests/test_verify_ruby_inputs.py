import hashlib
import tempfile
import unittest
from pathlib import Path

from tools.verify_ruby_inputs import verify_inputs


def record(path: Path, filename: str) -> dict:
    data = path.read_bytes()
    return {
        "filename": filename,
        "size_bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


class VerifyRubyInputsTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.base = Path(self.temp.name)
        self.repository = self.base / "repo"
        self.external = self.base / "private-inputs"
        self.repository.mkdir()
        self.external.mkdir()
        self.partitions = self.external / "partitions"
        self.partitions.mkdir()
        (self.external / "recovery.zip").write_bytes(b"recovery archive")
        (self.external / "GBVENDOR.img").write_bytes(b"vendor image")
        (self.partitions / "boot_a.img").write_bytes(b"boot partition")
        self.lock = {
            "source": {
                "recovery_archive": record(self.external / "recovery.zip", "recovery.zip"),
            },
            "gbvendor": record(self.external / "GBVENDOR.img", "GBVENDOR.img"),
            "partitions": [record(self.partitions / "boot_a.img", "boot_a.img")],
        }

    def tearDown(self) -> None:
        self.temp.cleanup()

    def verify(self, archive: Path | None = None, gbvendor: Path | None = None) -> list[str]:
        return verify_inputs(
            self.lock,
            archive or self.external / "recovery.zip",
            self.partitions,
            gbvendor or self.external / "GBVENDOR.img",
            self.repository,
        )

    def test_matching_inputs_pass(self) -> None:
        self.assertEqual([], self.verify())

    def test_archive_hash_and_size_mismatch_fail(self) -> None:
        (self.external / "recovery.zip").write_bytes(b"changed archive")
        errors = self.verify()
        self.assertTrue(any("recovery.zip: size mismatch" in error for error in errors))
        self.assertTrue(any("recovery.zip: SHA-256 mismatch" in error for error in errors))

    def test_missing_partition_fails(self) -> None:
        (self.partitions / "boot_a.img").unlink()
        errors = self.verify()
        self.assertTrue(any("boot_a.img" in error for error in errors))

    def test_worktree_inputs_are_rejected(self) -> None:
        in_tree = self.repository / "recovery.zip"
        in_tree.write_bytes(b"recovery archive")
        errors = self.verify(archive=in_tree)
        self.assertTrue(any("outside the Git worktree" in error for error in errors))


if __name__ == "__main__":
    unittest.main()
