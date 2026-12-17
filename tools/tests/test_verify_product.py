"""Host checks for the PS4 product's loader configuration."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from tools import verify_product as product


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
