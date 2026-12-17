"""Host checks for PS4 product identity and graphics loader configuration."""

from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from tools import verify_product as product


class SystemProductTest(unittest.TestCase):
    def test_boot_metadata(self):
        header = dict(boot_magic="ANDROID!", header_version=4,
                      os_version="17.0.0", os_patch_level="2026-06")
        product.verify_boot_header("boot", SimpleNamespace(**header), "2026-06-05")
        for key, value in (("header_version", 3), ("boot_magic", "VNDRBOOT"),
                           ("os_version", "16.0.0"), ("os_patch_level", "2026-05"),
                           ("os_patch_level", None)):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                info = SimpleNamespace(**{**header, key: value})
                product.verify_boot_header("init_boot", info, "2026-06-05")

    def test_ps4_system_identity(self):
        properties = {
            "ro.product.system.name": "ps4_android",
            "ro.product.system.device": "ps4",
            "ro.system.product.cpu.abilist": "x86_64",
            "ro.build.version.release": "17",
            "ro.build.version.sdk": "37",
            "ro.build.version.security_patch": "2026-06-05",
            "ro.build.type": "eng",
            "ro.adb.secure": "1",
        }
        with TemporaryDirectory() as folder:
            prop = Path(folder) / "build.prop"
            contents = "".join(f"{key}={value}\n" for key, value in properties.items())
            prop.write_text(contents)
            product.verify_system_properties(prop, "2026-06-05")
            with self.assertRaisesRegex(ValueError, "security_patch"):
                product.verify_system_properties(prop, "2026-06-01")
            for key, value in properties.items():
                line = f"{key}={value}\n"
                for change in ("", f"{key}=wrong\n", line + f"{key} = wrong\n"):
                    with self.subTest(key=key, change=change), self.assertRaises(ValueError):
                        prop.write_text(contents.replace(line, change))
                        product.verify_system_properties(prop, "2026-06-05")


class GraphicsProductTest(unittest.TestCase):
    def test_driver_selection(self):
        with TemporaryDirectory() as folder:
            prop = Path(folder) / "build.prop"
            vulkan = "ro.hardware.vulkan=radeon\n"
            egl = "ro.hardware.egl=mesa\n"
            prop.write_text("# vendor properties\n" + vulkan + egl)
            product.verify_driver_properties(prop)
            for contents in (egl, vulkan, vulkan + egl + vulkan,
                             vulkan + "ro.hardware.egl=angle\n"):
                with self.subTest(contents=contents), self.assertRaises(ValueError):
                    prop.write_text(contents)
                    product.verify_driver_properties(prop)

    @patch.object(product.subprocess, "check_output")
    def test_presentation_flag_contract(self, dump):
        fifo = "present_mode_fifo_latest_ready_ext2 ENABLED READ_ONLY system\n"
        others = ("present_id2_khr ENABLED READ_ONLY system\n"
                  "vk_khr_present_wait2_gpu ENABLED READ_ONLY system\n"
                  "unrelated_flag DISABLED READ_WRITE system\n")
        cache = Path("system/etc/aconfig_flags.pb")
        dump.return_value = others + fifo
        product.verify_vulkan_flags(Path("out"), cache)
        self.assertIn("--filter=package:com.android.graphics.libvulkan.flags",
                      dump.call_args.args[0])
        for change in ("", fifo * 2, fifo.replace("ENABLED", "DISABLED"),
                       fifo.replace("READ_ONLY", "READ_WRITE"), fifo.replace("system", "vendor")):
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, "fifo_latest"):
                dump.return_value = others + change
                product.verify_vulkan_flags(Path("out"), cache)
