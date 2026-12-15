import unittest
from pathlib import Path
from unittest.mock import patch

from hardware.ps4.graphics.mesa import provenance as p


class MesaProvenanceTest(unittest.TestCase):
    def setUp(self):
        self.manifest = (
            f'<manifest><project path="external/mesa3d" revision="{p.MESA}"/></manifest>'
        )

    def test_clean_sources(self):
        with patch.object(p, "output", side_effect=[p.MANIFEST, "", self.manifest, p.MESA, ""]):
            self.assertEqual(p.sources(Path(".")), {"manifest": p.MANIFEST, "mesa": p.MESA})

    def test_drift_rejected(self):
        for replies in (
            ["different manifest"],
            [p.MANIFEST, " M default.xml"],
            [p.MANIFEST, "", self.manifest.replace(p.MESA, "android17-release")],
            [p.MANIFEST, "", self.manifest, "different checkout"],
            [p.MANIFEST, "", self.manifest, p.MESA, "?? local.c"],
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
