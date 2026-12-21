"""Offline integrity tests for the Product 35 replay kit."""
import hashlib
from pathlib import Path
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


KIT = Path(__file__).resolve().parents[2] / "reproduce/product35"


class Product35ReplayTest(unittest.TestCase):
    def test_manifest_and_project_patches(self):
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run([KIT / "manifest.sh", Path(tmp) / "manifest"], check=True)
        projects = {n.get("path", n.get("name")): n.attrib["revision"]
                    for n in ET.parse(KIT / "default.xml").findall("project")
                    if "notdefault" not in n.get("groups", "").split(",")}
        self.assertEqual(len(projects), 1084)
        patches = set()
        for line in (KIT / "projects.lock").read_text().splitlines():
            path, base, tree, digest, name = line.split()
            self.assertEqual(projects[path], base)
            self.assertRegex(tree, "^[a-f0-9]{40}$")
            self.assertEqual(name, path.replace("/", "__") + ".patch")
            self.assertNotIn(name, patches)
            patches.add(name)
            self.assertEqual(hashlib.sha256((KIT / "aosp" / name).read_bytes()).hexdigest(), digest)
        self.assertEqual(len(patches), 21)
        self.assertEqual(patches, {f.name for f in (KIT / "aosp").glob("*.patch")})

    def test_firmware_requirements_match_kbuild(self):
        config = (KIT / "ack.config").read_text().splitlines()
        spec, = (s for s in config if s.startswith("CONFIG_EXTRA_FIRMWARE="))
        required = spec.split('"')[1].split()
        locked = []
        for line in (KIT / "firmware.sha256").read_text().splitlines():
            digest, path = line.split()
            self.assertRegex(digest, "^[a-f0-9]{64}$")
            self.assertFalse(Path(path).is_absolute())
            self.assertNotIn("..", Path(path).parts)
            locked.append(path)
        self.assertEqual(len(set(locked)), 39)
        self.assertEqual(locked, required)
        self.assertFalse(any(s.startswith(("CONFIG_PS4_TRNG=", "CONFIG_PS4_CCP=")) for s in config))
