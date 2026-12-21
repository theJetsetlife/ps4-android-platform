"""Offline checks for the Product 36 framework patch and Ruby resource IDs."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

from reproduce.product36.verify import RUBY, check


ROOT = Path(__file__).resolve().parents[2]
PATCH = (ROOT / "patches/android17/ruby-36-desktop.patch").read_text()


class Ruby36Test(unittest.TestCase):
    def test_stable_resource_names(self):
        entries = re.findall(r"^\+android:bool/(\w+) = (0x[0-9a-f]+)$", PATCH, re.M)
        self.assertEqual(len(entries), 20)
        self.assertEqual(len(set(k for k, _ in entries)), 20)
        self.assertEqual(len(set(v for _, v in entries)), 20)
        table = "\n".join(f"resource {v} bool/{k}" for k, v in entries)
        self.assertEqual(len(RUBY), 10)
        check(table)
        with self.assertRaisesRegex(ValueError, "config_isDesktopModeSupported"):
            check(table.replace("config_isDesktopModeSupported",
                                "config_letterboxIsHorizontalReachabilityEnabled"))

        with self.assertRaisesRegex(ValueError, "config_force_phone_globals_creation"):
            check(table.replace("config_force_phone_globals_creation", "unexpected"))
        with self.assertRaisesRegex(ValueError, "unexpected public resource"):
            check(table.replace("config_showHomeBehindDesktop",
                                "config_showHomeBehindDesktop PUBLIC"))

    @unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "requires JDK")
    def test_navigation_flags(self):
        # Run the actual added switch arm with a minimal LayoutParams stand-in.
        # Full WMS relayout coverage lives in the Android DisplayPolicyTests patch.
        added = "\n".join(line[1:] for line in PATCH.splitlines() if line.startswith("+"))
        start = added.index("case TYPE_NAVIGATION_BAR:")
        code = added[start:added.index("break;", start) + 6]
        source = """
class FocusTest {
    static final int TYPE_NAVIGATION_BAR = 2019;
    static class WindowManager {
        static class LayoutParams {
            static final int FLAG_NOT_FOCUSABLE = 8, FLAG_ALT_FOCUSABLE_IM = 131072;
            int flags, inputFeatures;
        }
    }
    public static void main(String[] args) {
        var attrs = new WindowManager.LayoutParams();
        for (int type : new int[]{2019, 2, 2024}) {
            for (int features : new int[]{192, 0, 64, 128, 193, 0}) {
                for (int initial : new int[]{0, 32, 131104, 262176}) {
                    attrs.inputFeatures = features;
                    attrs.flags = initial;
                    switch (type) {
        """ + code + """
                    }
                    int expected = type == 2019 && (features & 192) == 192
                            ? (initial | 8) & ~131072 : initial;
                    if (attrs.flags != expected || attrs.inputFeatures != features)
                        throw new AssertionError();
                }
            }
        }
    }
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "FocusTest.java"
            path.write_text(source)
            subprocess.run(["javac", str(path)], check=True)
            subprocess.run(["java", "-cp", tmp, "FocusTest"], check=True)
