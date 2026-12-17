import hashlib
import unittest
from pathlib import Path
from unittest.mock import patch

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
