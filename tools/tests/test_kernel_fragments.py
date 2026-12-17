import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from tools.kernel import check_cmdline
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

    def test_required_unset_symbol_absent_from_resolved_config_fails(self) -> None:
        # A misspelled or renamed symbol must not pass just because it is absent.
        self.config.write_text("CONFIG_DEVMEM=y\n", encoding="utf-8")
        self.fragment.write_text("# CONFIG_DEVMEN is not set\n", encoding="utf-8")
        failures = check(self.config, [self.fragment])
        self.assertEqual(1, len(failures))
        self.assertIn("CONFIG_DEVMEN must be unset, absent from resolved config", failures[0])
        self.fragment.write_text("CONFIG_DEVMEN=n\n", encoding="utf-8")
        self.assertEqual(1, len(check(self.config, [self.fragment])))

    def test_required_unset_symbol_recorded_as_not_set_passes(self) -> None:
        self.config.write_text("# CONFIG_DEVMEM is not set\n", encoding="utf-8")
        self.fragment.write_text("# CONFIG_DEVMEM is not set\n", encoding="utf-8")
        self.assertEqual([], check(self.config, [self.fragment]))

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


class KernelCmdlineCheckTest(unittest.TestCase):
    BUILTIN = "rdinit=/init console=tty0 amd_iommu=force_isolation"

    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.config = self.root / ".config"
        self.loader = self.root / "bootargs.txt"

    def tearDown(self) -> None:
        self.temp.cleanup()

    def write_config(self, override: bool = False) -> None:
        self.config.write_text(
            "CONFIG_CMDLINE_BOOL=y\n"
            f'CONFIG_CMDLINE="{self.BUILTIN}"\n'
            + ("CONFIG_CMDLINE_OVERRIDE=y\n" if override
               else "# CONFIG_CMDLINE_OVERRIDE is not set\n"),
            encoding="utf-8",
        )

    def run_loader(self, loader: str, override: bool = False) -> int:
        self.write_config(override)
        self.loader.write_text(loader + "\n", encoding="utf-8")
        with contextlib.redirect_stdout(io.StringIO()):
            return check_cmdline.main([str(self.config), "--loader", str(self.loader)])

    def test_loader_appends_after_builtin(self) -> None:
        self.write_config()
        builtin, override = check_cmdline.builtin_cmdline(self.config)
        self.assertEqual((self.BUILTIN, False), (builtin, override))
        self.assertEqual(self.BUILTIN + " root=/dev/sda",
                         check_cmdline.compose(builtin, override, "root=/dev/sda"))

    def test_clean_loader_arguments_pass(self) -> None:
        self.assertEqual(0, self.run_loader("root=/dev/nvme0n1p2 quiet iommu=nopt"))
        self.assertEqual(0, self.run_loader("acpi=strict"))

    def test_loader_iommu_disabling_arguments_are_rejected(self) -> None:
        for loader in ("amd_iommu=off", "amd-iommu=fullflush,off", "iommu=off",
                       "iommu=pt", "iommu.passthrough=1", "iommu.passthrough=on",
                       "iommu.strict=0", 'amd_iommu="off"', "acpi=off"):
            with self.subTest(loader=loader):
                self.assertEqual(1, self.run_loader(loader))

    def test_override_ignores_loader_arguments(self) -> None:
        self.assertEqual(0, self.run_loader("amd_iommu=off", override=True))

    def test_arguments_after_double_dash_go_to_init(self) -> None:
        self.assertEqual([], check_cmdline.check(self.BUILTIN + " -- amd_iommu=off"))
        self.assertTrue(check_cmdline.check("-- amd_iommu=force_isolation"))

    def test_kernel_quote_and_bool_parsing(self) -> None:
        # next_arg() strips only a leading value quote and its final quote.
        self.assertEqual([("amd_iommu", 'o"ff"')],
                         check_cmdline.kernel_params('amd_iommu=o"ff"'))
        self.assertEqual([("amd_iommu", 'x,"force_isolation')],
                         check_cmdline.kernel_params('amd_iommu=x,"force_isolation'))
        self.assertTrue(check_cmdline.check('amd_iommu=x,"force_isolation'))
        self.assertEqual([("a", "b c"), ("d", None)],
                         check_cmdline.kernel_params('  a="b c"  d'))
        # kstrtobool() accepts enable/disable as well as y/n/1/0/on/off.
        self.assertEqual(1, self.run_loader("iommu.passthrough=enable"))
        self.assertEqual(1, self.run_loader("iommu.strict=disable"))
        self.assertEqual(0, self.run_loader("iommu.passthrough=disable iommu.strict=on"))

    def test_escaped_builtin_cmdline_is_unescaped(self) -> None:
        self.config.write_text('CONFIG_CMDLINE_BOOL=y\nCONFIG_CMDLINE="a=\\\\ b=\\"c\\""\n',
                               encoding="utf-8")
        self.assertEqual(('a=\\ b="c"', False), check_cmdline.builtin_cmdline(self.config))

    def test_applied_bootconfig_is_rejected_for_loader_lines(self) -> None:
        self.assertEqual(1, self.run_loader("bootconfig root=/dev/sda"))
        self.assertEqual(0, self.run_loader("root=/dev/sda -- bootconfig"))
        self.write_config()
        with self.config.open("a", encoding="utf-8") as config:
            config.write("CONFIG_BOOT_CONFIG=y\nCONFIG_BOOT_CONFIG_FORCE=y\n")
        self.loader.write_text("root=/dev/sda\n", encoding="utf-8")
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(1, check_cmdline.main(
                [str(self.config), "--loader", str(self.loader)]))
            # A captured /proc/cmdline already contains the bootconfig keys.
            self.loader.write_text(self.BUILTIN + " bootconfig\n", encoding="utf-8")
            self.assertEqual(0, check_cmdline.main(
                [str(self.config), "--proc-cmdline", str(self.loader)]))

    def test_missing_force_isolation_is_rejected(self) -> None:
        failures = check_cmdline.check("console=tty0 iommu.strict=1")
        self.assertEqual(1, len(failures))
        self.assertIn("force_isolation is absent", failures[0])


if __name__ == "__main__":
    unittest.main()
