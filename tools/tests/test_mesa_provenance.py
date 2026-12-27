import hashlib
import json
import os
import subprocess
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import xml.etree.ElementTree as ET

from hardware.ps4.graphics.mesa import provenance as p

# Isolate the Git repositories created below from user and system settings.
GIT_ENV = {"GIT_CONFIG_GLOBAL": os.devnull, "GIT_CONFIG_NOSYSTEM": "1",
           "GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@example.invalid",
           "GIT_COMMITTER_NAME": "t", "GIT_COMMITTER_EMAIL": "t@example.invalid"}


def git(directory, *args):
    return subprocess.run(["git", *args], cwd=directory, check=True,
                          stdout=subprocess.PIPE).stdout


class OverlayTest(unittest.TestCase):
    """Exercise the overlay check against real Git checkouts."""

    def setUp(self):
        env = patch.dict(os.environ, GIT_ENV)
        env.start()
        self.addCleanup(env.stop)
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        root = Path(temporary.name)
        self.repo = root / "source"
        self.repo.mkdir()
        git(self.repo, "init", "-q")
        (self.repo / ".gitignore").write_text("*.o\n__pycache__/\n")
        for name in ("a.c", "b.c", "c.c"):
            (self.repo / name).write_text("".join(f"{name} line {i}\n" for i in range(20)))
        git(self.repo, "add", ".")
        git(self.repo, "commit", "-q", "-m", "base")
        # The overlay changes a.c and adds new.c.
        (self.repo / "a.c").write_text((self.repo / "a.c").read_text().replace("line 7", "PS4"))
        self.patch = root / "overlay.patch"
        self.patch.write_bytes(git(self.repo, "diff", "--binary", "HEAD"))
        (self.repo / "new.c").write_text("int ps4;\n")
        self.zero = root / "zero.patch"
        new = subprocess.run(["git", "diff", "--binary", "--full-index", "--unified=0",
                              "--no-index", "/dev/null", "new.c"],
                             cwd=self.repo, stdout=subprocess.PIPE).stdout
        self.zero.write_bytes(git(self.repo, "diff", "--binary", "--full-index",
                                  "--unified=0", "HEAD") + new)
        git(self.repo, "checkout", "-q", "--", ".")
        (self.repo / "new.c").unlink()

    def mesa(self):
        return p.check_overlay(self.repo, self.patch, apply_args=(), context=3)

    def minigbm(self):
        return p.check_overlay(self.repo, self.zero, context=0, added=("new.c",),
                               apply_args=("--unidiff-zero", "--whitespace=error"))

    def test_apply_once_then_verify(self):
        digest = hashlib.sha256(self.patch.read_bytes()).hexdigest()
        self.assertEqual(self.mesa(), digest)
        self.assertIn("PS4", (self.repo / "a.c").read_text())
        # A second run must verify the applied overlay without reapplying it.
        self.assertEqual(self.mesa(), digest)

    def test_recheck_never_reapplies_removed_overlay(self):
        self.mesa()
        git(self.repo, "checkout", "-q", "--", ".")
        with self.assertRaisesRegex(SystemExit, "overlay.patch overlay"):
            p.check_overlay(self.repo, self.patch, apply_args=(), context=3, apply=False)
        self.assertNotIn("PS4", (self.repo / "a.c").read_text())

    def test_global_attributes_cannot_hide_changes(self):
        self.mesa()
        attributes = self.repo.parent / "attributes"
        attributes.write_text("b.c filter=hide\n")
        git(self.repo, "config", "core.attributesFile", str(attributes))
        # A clean filter that restores the base text would hide the edit.
        git(self.repo, "config", "filter.hide.clean", "sed 's/HIDDEN/b.c line 0/'")
        b = self.repo / "b.c"
        b.write_text(b.read_text().replace("b.c line 0", "HIDDEN"))
        with self.assertRaisesRegex(SystemExit, "overlay.patch overlay"):
            self.mesa()

    def test_local_attributes_cannot_hide_changes(self):
        self.mesa()
        info = self.repo / ".git/info"
        info.mkdir(exist_ok=True)
        (info / "attributes").write_text("# comments only\n\n")
        self.mesa()
        (info / "attributes").write_text("b.c filter=hide\n")
        git(self.repo, "config", "filter.hide.clean", "sed 's/HIDDEN/b.c line 0/'")
        b = self.repo / "b.c"
        b.write_text(b.read_text().replace("b.c line 0", "HIDDEN"))
        with self.assertRaisesRegex(SystemExit, "info/attributes can hide changes"):
            self.mesa()

    def test_new_overlay_file_checked_untracked_or_staged(self):
        digest = hashlib.sha256(self.zero.read_bytes()).hexdigest()
        self.assertEqual(self.minigbm(), digest)
        git(self.repo, "add", "new.c")
        self.assertEqual(self.minigbm(), digest)

    def test_new_overlay_file_must_be_regular(self):
        self.minigbm()
        (self.repo / "new.c").unlink()
        (self.repo / "new.c").symlink_to("a.c")
        with self.assertRaisesRegex(SystemExit, "zero.patch overlay"):
            self.minigbm()

    def test_reject_additional_or_missing_changes(self):
        self.mesa()
        for change in ("edit", "untracked", "staged", "revert"):
            with self.subTest(change=change):
                git(self.repo, "reset", "-q")
                git(self.repo, "checkout", "-q", "--", ".")
                git(self.repo, "clean", "-qfd")
                git(self.repo, "apply", str(self.patch))
                if change == "edit":
                    (self.repo / "b.c").write_text("changed\n")
                elif change == "untracked":
                    (self.repo / "local.c").write_text("int local;\n")
                elif change == "staged":
                    (self.repo / "local.c").write_text("int local;\n")
                    git(self.repo, "add", "local.c")
                else:
                    # Partially revert so the tree is still dirty.
                    (self.repo / "a.c").write_text((self.repo / "a.c").read_text() + "x\n")
                with self.assertRaisesRegex(SystemExit, "overlay.patch overlay"):
                    self.mesa()

    def test_reject_index_flags_hiding_changes(self):
        for flag in ("--assume-unchanged", "--skip-worktree"):
            with self.subTest(flag=flag):
                git(self.repo, "update-index", "--no-assume-unchanged", "--no-skip-worktree", "b.c")
                git(self.repo, "checkout", "-q", "--", ".")
                self.mesa()
                git(self.repo, "update-index", flag, "b.c")
                (self.repo / "b.c").write_text("hidden\n")
                with self.assertRaisesRegex(SystemExit, "assume-unchanged or skip-worktree"):
                    self.mesa()

    def test_reject_ignored_inputs_but_allow_python_caches(self):
        self.mesa()
        cache = self.repo / "src/__pycache__"
        cache.mkdir(parents=True)
        (cache / "gen.cpython-313.pyc").write_bytes(b"\0")
        self.mesa()
        (self.repo / "extra.o").write_bytes(b"\0")
        with self.assertRaisesRegex(SystemExit, "ignored files"):
            self.mesa()

    def test_ignored_inputs_rejected_before_apply(self):
        (self.repo / "extra.o").write_bytes(b"\0")
        with self.assertRaisesRegex(SystemExit, "ignored files"):
            self.mesa()
        self.assertNotIn("PS4", (self.repo / "a.c").read_text())

    def test_user_git_configuration_does_not_change_comparison(self):
        self.mesa()
        self.minigbm_repo_config = [
            ("diff.noprefix", "true"), ("diff.algorithm", "histogram"), ("diff.context", "9"),
            ("core.abbrev", "40"), ("diff.external", "false"), ("diff.mnemonicPrefix", "true"),
            ("diff.renames", "copies"), ("core.quotePath", "false"),
        ]
        for key, value in self.minigbm_repo_config:
            git(self.repo, "config", key, value)
        self.assertEqual(self.mesa(), hashlib.sha256(self.patch.read_bytes()).hexdigest())

    def test_index_lines_ignored_only_in_headers(self):
        self.assertEqual(p.without_index_lines(b"diff --git a/x b/x\nindex 1..2 100644\n+index\n"),
                         b"diff --git a/x b/x\n+index\n")


class MesaProvenanceTest(unittest.TestCase):
    def setUp(self):
        self.manifest = (
            f'<manifest><project path="external/mesa3d" revision="{p.MESA}"/>'
            f'<project path="external/minigbm" revision="{p.MINIGBM}"/></manifest>'
        )

    def test_minigbm_always_checked(self):
        with (patch.object(p, "output", side_effect=[p.MANIFEST, "", self.manifest]),
              patch.object(p, "mesa_sources", return_value={"mesa": p.MESA}) as mesa,
              patch.object(p, "minigbm_sources", return_value={"minigbm": p.MINIGBM}) as minigbm):
            self.assertEqual(p.sources(Path(".")),
                             {"manifest": p.MANIFEST, "mesa": p.MESA, "minigbm": p.MINIGBM})
        mesa.assert_called_once()
        minigbm.assert_called_once()

    def test_minigbm_manifest_and_head_must_match(self):
        mesa_only = f'<manifest><project path="external/mesa3d" revision="{p.MESA}"/></manifest>'
        with self.assertRaisesRegex(SystemExit, "manifest must pin external/minigbm"):
            p.minigbm_sources(Path("."), ET.fromstring(mesa_only))
        with patch.object(p, "output", return_value="other"), self.assertRaises(SystemExit):
            p.minigbm_sources(Path("."), ET.fromstring(self.manifest))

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

    def test_pinned_overlays_compare_without_abbreviated_ids(self):
        for overlay in (p.MESA_PS4_PATCH, p.MINIGBM_PS4_PATCH):
            data = overlay.read_bytes()
            self.assertEqual(data.count(b"\ndiff --git "), p.without_index_lines(data).count(b"\ndiff --git "))
            self.assertNotIn(b"\nindex ", p.without_index_lines(data))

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

    def test_gbm_must_stay_disabled(self):
        option = {"name": "gbm", "value": "disabled"}
        self.assertEqual(p.gbm_value([option]), "disabled")
        for options in ([], [dict(option, value="enabled")], [dict(option, value="auto")]):
            with self.assertRaises(SystemExit):
                p.gbm_value(options)


class ArtifactRecordTest(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.work = Path(temporary.name)
        self.prebuilts = self.work / "prebuilts"
        self.prebuilts.mkdir()
        for name in p.ARTIFACTS:
            (self.prebuilts / name).write_bytes(name.encode())
        self.source = {
            "manifest": p.MANIFEST, "mesa": p.MESA, "minigbm": p.MINIGBM,
            "mesa_ps4_patch_sha256": hashlib.sha256(p.MESA_PS4_PATCH.read_bytes()).hexdigest(),
            "mesa_product38_patch_stack_sha256": p.patch_stack_digest(p.MESA_PRODUCT38_PATCHES),
            "minigbm_ps4_patch_sha256": hashlib.sha256(p.MINIGBM_PS4_PATCH.read_bytes()).hexdigest(),
        }
        pending = dict(self.source, **{"android-strict": True, "gbm": "disabled",
                                       "mapper5_source_configured": True})
        (self.work / "configuration.pending.json").write_text(json.dumps(pending))

    def finalize(self, current=None):
        with patch.object(p, "sources", return_value=current or self.source) as sources:
            record = p.finalize(Path("/android"), self.work)
        sources.assert_called_once_with(Path("/android"), apply=False)
        return record

    def test_finalize_records_artifacts_and_verify_accepts(self):
        record = self.finalize()
        self.assertFalse((self.work / "configuration.pending.json").exists())
        self.assertEqual(set(record["artifacts"]), set(p.ARTIFACTS))
        self.assertEqual(p.verify(self.work), record)

    def test_finalize_rejects_source_drift_and_incomplete_staging(self):
        with self.assertRaisesRegex(SystemExit, "changed during"):
            self.finalize(dict(self.source, mesa="other"))
        (self.prebuilts / "vulkan.radeon.so").unlink()
        with self.assertRaisesRegex(SystemExit, "expected exactly"):
            self.finalize()
        self.assertFalse((self.work / "configuration.json").exists())

    def test_verify_rejects_stale_or_unrecorded_libraries(self):
        with self.assertRaisesRegex(SystemExit, "no completed Mesa build record"):
            p.verify(self.work)
        self.finalize()
        (self.prebuilts / "libEGL_mesa.so").write_bytes(b"stale")
        with self.assertRaisesRegex(SystemExit, "differ from the build record"):
            p.verify(self.work)

    def test_verify_rejects_record_from_other_pins(self):
        self.finalize()
        final = self.work / "configuration.json"
        record = json.loads(final.read_text())
        for key, value in (("mesa_ps4_patch_sha256", "0" * 64), ("gbm", "enabled"),
                           ("mapper5_source_configured", False)):
            with self.subTest(key=key):
                final.write_text(json.dumps(dict(record, **{key: value})))
                with self.assertRaises(SystemExit):
                    p.verify(self.work)


class BuildScriptTest(unittest.TestCase):
    """Static checks on build.sh, which needs an Android tree to run."""

    script = (Path(p.__file__).parent / "build.sh").read_text()

    def test_every_run_checks_all_overlays(self):
        # No target-dependent options: minigbm is always part of the product.
        self.assertIn('python3 "$provenance" "$top"\n', self.script)
        self.assertNotIn("source_options", self.script)

    def test_platform_libcxx_headers_follow_soong(self):
        self.assertNotIn("external/libcxx", self.script)
        self.assertNotIn("clang-r584948b", self.script)
        self.assertIn("RELEASE_BUILD_CLANG_VERSION", self.script)
        config_site = self.script.index('"-isystem", os.environ["PS4_MESA_LIBCXX_CONFIG_SITE"]')
        headers = self.script.index('"-isystem", os.environ["PS4_MESA_LIBCXX_HEADERS"]')
        self.assertLess(config_site, headers)
        # Soong's libc++ module ignores LLVM_PREBUILTS_BASE.
        self.assertIn("libcxx_dir=$top/prebuilts/clang/host/linux-x86/$clang_version", self.script)
        self.assertIn("libcxx_headers=$libcxx_dir/include/c++/v1", self.script)

    def test_output_cleared_before_build_and_recorded_last(self):
        s = self.script
        cleared = s.index('rm -rf "$work/prebuilts" "$work/prebuilts.new"')
        # Cleared before any check can fail, including the source check.
        self.assertLess(cleared, s.index('python3 "$provenance" "$top"\n'))
        self.assertLess(cleared, s.index('build/soong/soong_ui.bash --make-mode "${native_targets[@]}"'))
        self.assertLess(cleared, s.index('setup "$work/mesa"'))
        self.assertLess(s.index('rm -f "$work/configuration.json"'), s.index('setup "$work/mesa"'))
        self.assertLess(s.index('mv "$staging" "$work/prebuilts"'),
                        s.index('libgallium_dri libEGL_mesa libGLESv1_CM_mesa'))
        self.assertTrue(s.rstrip().endswith('python3 "$provenance" "$top" --finalize "$work"'))
