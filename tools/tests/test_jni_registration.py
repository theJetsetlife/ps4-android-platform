"""Host checks for the JNI registration/declaration consistency check."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from tools import check_jni_registration as jni


CPP_TEMPLATE = """
#include "jni.h"

static void Bitmap_skipFromParcel(JNIEnv*, jobject, jobject) {}

static const JNINativeMethod gBitmapMethods[] = {
%s
};
"""


class RegisteredMethodTest(unittest.TestCase):
    def test_reads_name_and_descriptor(self):
        source = CPP_TEMPLATE % (
            '        {"nativeSkipFromParcel", "(Landroid/os/Parcel;)V", '
            "(void*)Bitmap_skipFromParcel},"
        )
        self.assertEqual(
            [("nativeSkipFromParcel", "(Landroid/os/Parcel;)V")],
            [(name, desc) for name, desc, _ in jni.registered_methods(source)],
        )

    def test_ignores_commented_out_registration(self):
        source = CPP_TEMPLATE % (
            '        // {"nativeOld", "(J)V", (void*)Old},\n'
            '        {"nativeKept", "(J)V", (void*)Kept},'
        )
        names = [name for name, _, _ in jni.registered_methods(source)]
        self.assertEqual(["nativeKept"], names)

    def test_reports_line_number(self):
        source = CPP_TEMPLATE % '        {"nativeX", "()V", (void*)X},'
        (_, _, line), = jni.registered_methods(source)
        self.assertEqual(source.splitlines()[line - 1].strip().split(",")[0],
                         '{"nativeX"')


class DeclaredNativeTest(unittest.TestCase):
    def test_finds_declarations_of_each_visibility(self):
        java = """
        public final class Bitmap {
            private static native void nativePrivate(Parcel p);
            static native boolean nativePackage();
            public static native Bitmap nativePublic(Parcel p, long id);
            protected static native void nativeProtected(String a);
            private static native float nativeArray(long p, char[] t, float[] a);
        }
        """
        self.assertEqual(
            {
                "nativePrivate",
                "nativePackage",
                "nativePublic",
                "nativeProtected",
                "nativeArray",
            },
            jni.declared_natives(java),
        )

    def test_commented_declaration_does_not_count(self):
        java = """
        class A {
            // private static native void nativeGone(long p);
            /* private static native void nativeAlsoGone(long p); */
            private static native void nativeHere(long p);
        }
        """
        self.assertEqual({"nativeHere"}, jni.declared_natives(java))


class CheckPairTest(unittest.TestCase):
    def _write(self, root: Path, registration: str, java_body: str):
        cpp = root / "Bitmap.cpp"
        java = root / "Bitmap.java"
        cpp.write_text(CPP_TEMPLATE % registration, encoding="utf-8")
        java.write_text("class Bitmap {\n%s\n}\n" % java_body, encoding="utf-8")
        return cpp, java

    def test_matched_registration_passes(self):
        with TemporaryDirectory() as tmp:
            cpp, java = self._write(
                Path(tmp),
                '        {"nativeSkipFromParcel", "(Landroid/os/Parcel;)V", (void*)S},',
                "    static native void nativeSkipFromParcel(Parcel p);",
            )
            self.assertEqual([], jni.check_pair(cpp, java))

    def test_undeclared_registration_is_reported(self):
        """A registration with no Java declaration: the zygote boot loop."""
        with TemporaryDirectory() as tmp:
            cpp, java = self._write(
                Path(tmp),
                '        {"nativeSkipFromParcel", "(Landroid/os/Parcel;)V", (void*)S},',
                "    private static native Bitmap nativeCreateFromParcel(Parcel p);",
            )
            problems = jni.check_pair(cpp, java)
            self.assertEqual(1, len(problems))
            self.assertIn("nativeSkipFromParcel", problems[0])
            self.assertIn("aborts", problems[0])

    def test_missing_sources_are_reported(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            problems = jni.check_pair(root / "none.cpp", root / "none.java")
            self.assertEqual(1, len(problems))
            self.assertIn("missing C++ source", problems[0])


class TreeTest(unittest.TestCase):
    def test_checked_pairs_cover_the_hwui_tables(self):
        """The tables that aborted zygote must stay in the default set."""
        cpp_files = {cpp for cpp, _ in jni.DEFAULT_PAIRS}
        self.assertIn("frameworks/base/libs/hwui/jni/Bitmap.cpp", cpp_files)
        self.assertIn(
            "frameworks/base/libs/hwui/jni/android_graphics_HardwareRenderer.cpp",
            cpp_files,
        )


if __name__ == "__main__":
    unittest.main()
