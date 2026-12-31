"""Placement and packaging of the one-time "Reboot to Orbis" desktop icon."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

APP = Path(__file__).resolve().parents[2] / "device/sony/ps4/orbis-reboot"
SRC = APP / "src/com/ps4/android/orbisreboot"
ANDROID = "{http://schemas.android.com/apk/res/android}"

CHECK = """package com.ps4.android.orbisreboot;
import java.util.*;
public class Check {
    static DesktopGrid.Item one(int x, int y) { return new DesktopGrid.Item(0, x, y, 1, 1); }
    static void expect(String name, String want, List<DesktopGrid.Item> items) {
        String got = Arrays.toString(DesktopGrid.findFreeCell(items));
        if (!got.equals(want)) throw new AssertionError(name + ": " + got + ", expected " + want);
    }
    public static void main(String[] args) {
        // 14x7 at 4K: a wide widget on top and the default icons at the right edge.
        List<DesktopGrid.Item> items = new ArrayList<>();
        items.add(new DesktopGrid.Item(0, 0, 0, 14, 2));
        for (int y = 2; y < 7; y++) items.add(one(13, y));
        expect("4K default", "[0, 12, 2]", items);
        items.remove(one(13, 5));
        expect("gap in the column", "[0, 13, 5]", items);
        expect("empty desktop", "[0, 8, 0]", List.of());
        expect("other pages do not block", "[0, 8, 1]",
                List.of(one(8, 0), new DesktopGrid.Item(1, 8, 1, 1, 1)));
        expect("full page", "null", List.of(new DesktopGrid.Item(0, 0, 0, 10, 5)));
    }
}
"""


class OrbisDesktopIconTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "no JDK")
    def test_placement(self):
        with tempfile.TemporaryDirectory() as tmp:
            check = Path(tmp) / "Check.java"
            check.write_text(CHECK)
            subprocess.run(["javac", "-d", tmp, SRC / "DesktopGrid.java", check], check=True)
            subprocess.run(["java", "-cp", tmp, "com.ps4.android.orbisreboot.Check"], check=True)

    def test_app_may_run_at_the_first_start(self):
        """Without this entry a system app gets no BOOT_COMPLETED until it is opened."""
        state = ET.parse(APP / "initial-package-state-ps4-orbis-reboot.xml").getroot()
        entry = state.find("initial-package-state")
        self.assertEqual(("com.ps4.android.orbisreboot", "false"),
                         (entry.get("package"), entry.get("stopped")))
        self.assertIn('"initial-package-state-ps4-orbis-reboot.xml",', (APP / "Android.bp").read_text())

    def test_permissions_are_allowlisted(self):
        manifest = ET.parse(APP / "AndroidManifest.xml").getroot()
        used = {p.get(ANDROID + "name") for p in manifest.iter("uses-permission")}
        allowed = {p.get("name") for p in ET.parse(
            APP / "privapp-permissions-ps4-orbis-reboot.xml").getroot().iter("permission")}
        self.assertEqual(used - {"android.permission.RECEIVE_BOOT_COMPLETED"}, allowed)


if __name__ == "__main__":
    unittest.main()
