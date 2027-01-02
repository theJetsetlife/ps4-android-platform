#!/usr/bin/env python3
"""ps4-procfs-reader: CPU time and memory of the processes for Task Manager."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

PS4 = Path(__file__).resolve().parents[2] / "device/sony/ps4"
SOURCE = PS4 / "procfs-reader"
CXX = shutil.which("clang++") or shutil.which("g++")
SERVICES = (
    "com.android.server.desktop.serviceability.IDesktopServiceabilityService/default",
    "com.google.android.desktop.procfs_reader.IProcfsReader/default",
)
PROGRAM = r"""
#include <cstdio>
#include <iostream>
#include <iterator>
#include "proc_stat.h"
int main(int argc, char**) {
    std::string text{std::istreambuf_iterator<char>(std::cin), {}};
    int64_t a = -1, b = -1;
    bool ok = argc > 1 ? ps4::parseProcStatm(text, &a) : ps4::parseProcStat(text, &a, &b);
    if (ok) std::cout << a << " " << b;
}
"""


@unittest.skipUnless(CXX, "needs a C++ compiler")
class ParserTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.build.cleanup)
        cls.program = Path(cls.build.name) / "parse"
        subprocess.run([CXX, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", SOURCE, "-x", "c++",
                        "-", "-o", cls.program], input=PROGRAM, text=True, check=True)

    def parse(self, text, *args):
        return subprocess.run([self.program, *args], input=text, text=True, check=True,
                              capture_output=True).stdout

    def test_cpu_time(self):
        rest = "S 1 2 3 4 -1 6 7 8 9 10 111 222 0 0"
        for name in ("init", "a b", "x) S 1 (y", ""):
            self.assertEqual(self.parse(f"12 ({name}) {rest}"), "111 222", name)

    def test_cpu_time_rejects_short_text(self):
        for text in ("", "12", "12 (a)", "12 (a) S 1 2"):
            self.assertEqual(self.parse(text), "", text)

    def test_memory_without_shared_pages(self):
        self.assertEqual(self.parse("100 50 20 1 0 30 0", "statm"), "30 -1")
        self.assertEqual(self.parse("9 2 5", "statm"), "0 -1")
        self.assertEqual(self.parse("", "statm"), "")


class WiringTest(unittest.TestCase):
    """Task Manager closes with an error if only one of the services exists."""

    def test_both_services_are_registered_and_labelled(self):
        code = (SOURCE / "main.cpp").read_text()
        labels = dict(line.split() for line in
                      (PS4 / "sepolicy_private/service_contexts").read_text().splitlines())
        for name in SERVICES:
            self.assertIn(f'"{name}"', code)
            self.assertEqual(labels[name], "u:object_r:ps4_procfs_reader_service:s0")
        self.assertLess(code.index(SERVICES[0]), code.index(SERVICES[1]))

    def test_program_is_installed_and_started(self):
        self.assertIn("    ps4-procfs-reader \\\n", (PS4 / "ps4_android.mk").read_text())
        self.assertIn("/bin/ps4-procfs-reader u:object_r:ps4_procfs_reader_exec:s0",
                      (PS4 / "sepolicy_private/file_contexts").read_text())
        rc = (SOURCE / "ps4-procfs-reader.rc").read_text()
        self.assertIn("group system readproc", rc)
        self.assertNotIn("disabled", rc)


if __name__ == "__main__":
    unittest.main()
