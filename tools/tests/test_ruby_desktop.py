"""Exercise the product fragment without staging proprietary inputs."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


class RubyDesktopTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        board = Path("device/sony/ps4")
        source = Path(__file__).resolve().parents[2] / board
        self.ruby = self.root / board / "ruby"
        self.ruby.mkdir(parents=True)
        shutil.copy(source / "ps4_android.mk", self.ruby.parent)
        self.paths = [line.split()[1] for line in (source / "ruby/17068098.sha256").read_text().splitlines()]
        self.assertEqual(len(self.paths), 4)
        bp = (source / "ruby/Android.bp").read_text()
        for path in self.paths:
            self.assertIn('"inputs/' + path + '"', bp)
        overlay = source / "ruby/overlay/frameworks/base/core/res/res/values/config.xml"
        resources = {e.get("name"): e.text for e in ET.parse(overlay).getroot()}
        self.assertEqual(resources["config_secondaryHomePackage"], "com.google.android.apps.nexuslauncher")
        self.assertEqual(resources["config_recentsComponentName"],
                         resources["config_secondaryHomePackage"] + "/com.android.quickstep.RecentsActivity")
        (self.root / "Makefile").write_text(
            "include device/sony/ps4/ps4_android.mk\n"
            "all:\n\t@echo $(PRODUCT_PACKAGES) $(PRODUCT_PACKAGE_OVERLAYS)\n"
        )

    def evaluate(self):
        return subprocess.run(["make", "-s"], cwd=self.root, capture_output=True, text=True)

    def test_unstaged_product_keeps_default(self):
        result = self.evaluate()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("NexusLauncherRelease", result.stdout)
        self.assertNotIn("ruby/overlay", result.stdout)

    def test_only_complete_matching_inputs_select_overlay(self):
        digest = hashlib.sha256(b"test").hexdigest()
        (self.ruby / "17068098.sha256").write_text(
            "".join(f"{digest}  {p}\n" for p in self.paths))
        for path in self.paths:
            apk = self.ruby / "inputs" / path
            apk.parent.mkdir(parents=True)
            apk.write_bytes(b"test")
        result = self.evaluate()
        self.assertEqual(result.returncode, 0, result.stderr)
        for path in self.paths:
            self.assertIn(Path(path).stem, result.stdout.split())
        self.assertIn("device/sony/ps4/ruby/overlay", result.stdout)
        apk.write_bytes(b"changed")
        self.assertNotEqual(self.evaluate().returncode, 0)
        apk.unlink()
        self.assertNotEqual(self.evaluate().returncode, 0)
