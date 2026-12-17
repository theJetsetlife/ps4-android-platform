import hashlib
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch
import xml.etree.ElementTree as ET

from hardware.ps4.graphics.mesa import provenance as p


class MesaProvenanceTest(unittest.TestCase):
    def setUp(self):
        self.manifest = (
            f'<manifest><project path="external/mesa3d" revision="{p.MESA}"/></manifest>'
        )

        self.pins = [p.MANIFEST, "", self.manifest, p.MESA]
        self.overlay = p.MESA_PS4_PATCH.read_bytes()

    def test_apply_once_and_verify_current_overlay(self):
        for clean in (True, False):
            status = ([""] if clean else []) + [" M src/amd/common/ac_gpu_info.c"]
            with (self.subTest(clean=clean),
                  patch.object(p, "output", side_effect=self.pins + status),
                  patch.object(p.subprocess, "run") as apply,
                  patch.object(p.subprocess, "check_output", return_value=self.overlay)):
                self.assertEqual(p.sources(Path(".")), {
                    "manifest": p.MANIFEST, "mesa": p.MESA,
                    "mesa_ps4_patch_sha256": hashlib.sha256(self.overlay).hexdigest(),
                })
                if clean:
                    apply.assert_called_once_with(["git", "apply", str(p.MESA_PS4_PATCH)],
                                                  cwd=Path("external/mesa3d"), check=True)
                else:
                    apply.assert_not_called()

    def test_reject_additional_or_missing_overlay_changes(self):
        for status, diff in (("?? local.c", self.overlay), (" M local.c", b"other"),
                             (" M local.c", b"")):
            with (self.subTest(status=status, diff_size=len(diff)),
                  patch.object(p, "output", side_effect=self.pins + [status]),
                  patch.object(p.subprocess, "run") as apply,
                  patch.object(p.subprocess, "check_output", return_value=diff)):
                with self.assertRaisesRegex(SystemExit, "pinned PS4 Mesa overlay"):
                    p.sources(Path("."))
                apply.assert_not_called()

    def test_minigbm_manifest_and_head_must_match(self):
        with self.assertRaisesRegex(SystemExit, "manifest must pin external/minigbm"):
            p.minigbm_sources(Path("."), ET.fromstring(self.manifest))
        root = ET.fromstring(
            f'<manifest><project path="external/minigbm" revision="{p.MINIGBM}"/></manifest>'
        )
        with patch.object(p, "output", return_value="other"), self.assertRaises(SystemExit):
            p.minigbm_sources(Path("."), root)

    def test_minigbm_new_file_is_checked_alongside_tracked_edits(self):
        root = ET.fromstring(
            f'<manifest><project path="external/minigbm" revision="{p.MINIGBM}"/></manifest>'
        )
        overlay = p.MINIGBM_PS4_PATCH.read_bytes()
        split = overlay.index(b"diff --git a/dri_gbm.c ")
        tracked, new = overlay[:split], overlay[split:]
        with TemporaryDirectory() as directory:
            top = Path(directory)
            source = top / "external/minigbm"
            source.mkdir(parents=True)
            (source / "dri_gbm.c").touch()
            for diff, added, other in ((tracked, new, ""), (tracked + b"x", new, ""),
                                       (tracked, new + b"x", ""), (tracked, new, "\nlocal.c")):
                status = [p.MINIGBM, " M Android.bp", "dri_gbm.c" + other]
                with (self.subTest(tracked=len(diff), added=len(added), extra=other),
                      patch.object(p, "output", side_effect=status),
                      patch.object(p.subprocess, "check_output", return_value=diff),
                      patch.object(p.subprocess, "run",
                                   return_value=SimpleNamespace(returncode=1, stdout=added))):
                    if diff == tracked and added == new and not other:
                        self.assertEqual(p.minigbm_sources(top, root)["minigbm_ps4_patch_sha256"],
                                         hashlib.sha256(overlay).hexdigest())
                    else:
                        with self.assertRaisesRegex(SystemExit, "pinned PS4 minigbm"):
                            p.minigbm_sources(top, root)

    def test_drift_rejected(self):
        for replies in (
            ["different manifest"],
            [p.MANIFEST, " M default.xml"],
            [p.MANIFEST, "", self.manifest.replace(p.MESA, "android17-release")],
            [p.MANIFEST, "", self.manifest, "different checkout"],
        ):
            with self.subTest(replies=replies), patch.object(p, "output", side_effect=replies):
                with self.assertRaises(SystemExit):
                    p.sources(Path("."))

    def test_mapper_must_come_from_selected_tree(self):
        top = Path("/android")
        source = "../external/mesa3d/src/util/u_gralloc/u_gralloc_imapper5_api.cpp"
        p.check_mapper([{"directory": "/android/build", "file": source}], top)
        for commands in ([], [{"directory": "/other/build", "file": source}]):
            with self.assertRaises(SystemExit):
                p.check_mapper(commands, top)

    def test_effective_setting(self):
        option = {"name": "android-strict", "value": True}
        self.assertTrue(p.strict_value([option]))
        self.assertFalse(p.strict_value([dict(option, value=False)]))
        for options in ([], [option, option], [dict(option, value="true")]):
            with self.assertRaises(SystemExit):
                p.strict_value(options)
