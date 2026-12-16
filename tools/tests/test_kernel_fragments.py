import tempfile
import unittest
from pathlib import Path

from tools.kernel.check_fragments import check


class KernelFragmentCheckTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.config = self.root / ".config"
        self.fragment = self.root / "ps4.config"

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_matching_set_and_unset_entries_pass(self) -> None:
        self.config.write_text(
            "CONFIG_ANDROID=y\n# CONFIG_DEBUG_INFO is not set\n", encoding="utf-8"
        )
        self.fragment.write_text(
            "CONFIG_ANDROID=y\n# CONFIG_DEBUG_INFO is not set\n", encoding="utf-8"
        )
        self.assertEqual([], check(self.config, [self.fragment]))

    def test_dropped_or_changed_value_fails(self) -> None:
        self.config.write_text("CONFIG_ANDROID=n\n", encoding="utf-8")
        self.fragment.write_text(
            "CONFIG_ANDROID=y\nCONFIG_DRM_AMDGPU=y\n", encoding="utf-8"
        )
        failures = check(self.config, [self.fragment])
        self.assertEqual(2, len(failures))
        self.assertTrue(any("CONFIG_ANDROID=y requested" in item for item in failures))
        self.assertTrue(any("CONFIG_DRM_AMDGPU=y requested" in item for item in failures))

    def test_required_unset_symbol_must_not_be_enabled(self) -> None:
        self.config.write_text("CONFIG_DEBUG_INFO=y\n", encoding="utf-8")
        self.fragment.write_text(
            "# CONFIG_DEBUG_INFO is not set\n", encoding="utf-8"
        )
        failures = check(self.config, [self.fragment])
        self.assertEqual(1, len(failures))
        self.assertIn("must be unset", failures[0])

    def test_multiple_fragments_are_checked(self) -> None:
        self.config.write_text("CONFIG_ANDROID=y\n", encoding="utf-8")
        second = self.root / "device.config"
        self.fragment.write_text("CONFIG_ANDROID=y\n", encoding="utf-8")
        second.write_text("CONFIG_DRM_AMDGPU=y\n", encoding="utf-8")
        self.assertEqual(1, len(check(self.config, [self.fragment, second])))

    def test_scripts_config_commands_are_not_silently_ignored(self) -> None:
        self.config.write_text("CONFIG_ANDROID=y\n", encoding="utf-8")
        self.fragment.write_text("enable CONFIG_ANDROID\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "invalid Kconfig fragment line"):
            check(self.config, [self.fragment])

    def test_empty_fragment_is_rejected(self) -> None:
        self.config.write_text("CONFIG_ANDROID=y\n", encoding="utf-8")
        self.fragment.write_text("# no settings\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "no Kconfig assignments"):
            check(self.config, [self.fragment])

    def test_garbage_appended_to_assignment_is_rejected(self) -> None:
        self.config.write_text("CONFIG_ANDROID=y\n", encoding="utf-8")
        self.fragment.write_text("CONFIG_ANDROID=y enable CONFIG_ANDROID\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "invalid Kconfig value"):
            check(self.config, [self.fragment])

    def test_n_assignment_matches_kconfig_unset_form(self) -> None:
        self.config.write_text("# CONFIG_ANDROID is not set\n", encoding="utf-8")
        self.fragment.write_text("CONFIG_ANDROID=n\n", encoding="utf-8")
        self.assertEqual([], check(self.config, [self.fragment]))
        self.config.write_text("CONFIG_ANDROID=y\n", encoding="utf-8")
        self.assertEqual(1, len(check(self.config, [self.fragment])))

    def test_conflicting_entries_are_rejected(self) -> None:
        self.config.write_text("CONFIG_ANDROID=y\n", encoding="utf-8")
        self.fragment.write_text("CONFIG_ANDROID=y\n# CONFIG_ANDROID is not set\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "conflicting setting"):
            check(self.config, [self.fragment])


if __name__ == "__main__":
    unittest.main()
