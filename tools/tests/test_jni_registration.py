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
            # The fixture is broken both ways: the table registers a method the
            # class does not declare, and the class declares one the table does
            # not register.
            self.assertEqual(2, len(problems))
            self.assertIn("nativeSkipFromParcel", problems[0])
            self.assertIn("aborts", problems[0])
            self.assertIn("nativeCreateFromParcel", problems[1])
            self.assertIn("UnsatisfiedLinkError", problems[1])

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


class DescriptorArityTest(unittest.TestCase):
    def test_counts_mixed_parameters(self):
        self.assertEqual(
            8,
            jni.descriptor_arity(
                "(JIIZZLjava/lang/String;Landroid/graphics/ColorSpace;"
                "Landroid/graphics/Rect;)V"
            ),
        )

    def test_counts_no_parameters(self):
        self.assertEqual(0, jni.descriptor_arity("()Z"))

    def test_counts_arrays_as_one(self):
        self.assertEqual(2, jni.descriptor_arity("([BLjava/lang/String;)V"))

    def test_rejects_malformed(self):
        self.assertIsNone(jni.descriptor_arity("JIIZZ)V"))


class ConstructorArityTest(unittest.TestCase):
    def test_reads_declared_arities(self):
        java = """
        class ImageDecoder {
            private ImageDecoder(long nativePtr, int width, int height,
                    boolean animated, boolean isNinePatch) {
            }
            ImageDecoder() {
            }
        }
        """
        self.assertEqual({5, 0}, jni.java_constructor_arities(java, "ImageDecoder"))

    def test_generic_parameter_is_one_argument(self):
        java = "class Thing { Thing(Map<String, Integer> m, int n) { } }"
        self.assertEqual({2}, jni.java_constructor_arities(java, "Thing"))


class IdLookupTest(unittest.TestCase):
    CPP = """
    int register_android_graphics_ImageDecoder(JNIEnv* env) {
        gImageDecoder_class = MakeGlobalRefOrDie(env,
                FindClassOrDie(env, "android/graphics/ImageDecoder"));
        gImageDecoder_constructorMethodID = GetMethodIDOrDie(env, gImageDecoder_class,
                "<init>", "(JIIZZLjava/lang/String;)V");
        return android::RegisterMethodsOrDie(env, "android/graphics/ImageDecoder",
                                             gMethods, NELEM(gMethods));
    }
    """

    def test_constructor_arity_mismatch_is_reported(self):
        """The ImageDecoder abort: native wants 6 arguments, Java declares 5."""
        java = """
        class ImageDecoder {
            private ImageDecoder(long nativePtr, int width, int height,
                    boolean animated, boolean isNinePatch) { }
        }
        """
        problems = jni.check_id_lookups(
            self.CPP, java, "android/graphics/ImageDecoder", "ImageDecoder.cpp",
            "ImageDecoder.java",
        )
        self.assertEqual(1, len(problems))
        self.assertIn("6 argument(s)", problems[0])
        self.assertIn("[5]", problems[0])

    def test_matching_constructor_is_accepted(self):
        java = """
        class ImageDecoder {
            private ImageDecoder(long nativePtr, int width, int height,
                    boolean animated, boolean isNinePatch, String mimeType) { }
        }
        """
        self.assertEqual(
            [],
            jni.check_id_lookups(
                self.CPP, java, "android/graphics/ImageDecoder",
                "ImageDecoder.cpp", "ImageDecoder.java",
            ),
        )

    def test_lookup_on_another_class_is_not_checked(self):
        cpp = """
        int register_it(JNIEnv* env) {
            jclass rectClass = FindClassOrDie(env, "android/graphics/Rect");
            GetMethodIDOrDie(env, rectClass, "<init>", "()V");
        }
        """
        self.assertEqual(
            [],
            jni.check_id_lookups(cpp, "class ImageDecoder { }",
                                 "android/graphics/ImageDecoder",
                                 "ImageDecoder.cpp", "ImageDecoder.java"),
        )


class UnregisteredDeclarationTest(unittest.TestCase):
    def test_declared_but_unregistered_native_is_reported(self):
        with TemporaryDirectory() as tmp:
            cpp = Path(tmp) / "Bitmap.cpp"
            java = Path(tmp) / "Bitmap.java"
            cpp.write_text(CPP_TEMPLATE % '        {"nativeKept", "(J)V", (void*)Kept},')
            java.write_text(
                "class Bitmap {\n"
                "    private static native void nativeKept(long p);\n"
                "    private static native long nativeGetSourceId(long p);\n"
                "}\n"
            )
            problems = jni.check_pair(cpp, java)
            self.assertEqual(1, len(problems))
            self.assertIn("nativeGetSourceId", problems[0])
            self.assertIn("UnsatisfiedLinkError", problems[0])


class AnnotatedDeclarationTest(unittest.TestCase):
    def test_annotated_return_type_is_a_declaration(self):
        """`native @NonNull String f(` is declared; the checker must not flag it."""
        java = """
        class ApkAssets {
            private static native @NonNull String nativeGetAssetPath(long ptr);
            public static native @Nullable Thing nativeGetOverlayableInfo(long p, String n);
        }
        """
        self.assertEqual(
            {"nativeGetAssetPath", "nativeGetOverlayableInfo"},
            jni.declared_natives(java),
        )

    def test_plain_declaration_still_found(self):
        self.assertEqual(
            {"nClose"}, jni.declared_natives("static native void nClose(long p);")
        )


class CharLiteralTest(unittest.TestCase):
    def test_quote_char_literal_does_not_hide_declarations(self):
        """A source holding '"' must not blank everything that follows it."""
        java = """
        class KeyCharacterMap {
            private char quote() { return '"'; }
            private static native long nativeReadFromParcel(Parcel in);
        }
        """
        self.assertIn("nativeReadFromParcel", jni.declared_natives(java))

    def test_registration_after_char_literal_is_seen(self):
        cpp = """
        static char sep() { return '"'; }
        static const JNINativeMethod gMethods[] = {
            {"nClose", "(J)V", (void*)Close},
        };
        """
        self.assertEqual(
            ["nClose"], [n for n, _, _ in jni.registered_methods(cpp)]
        )


class ReusedClassVariableTest(unittest.TestCase):
    def test_variable_reassigned_to_another_class_is_not_attributed(self):
        """Surface.cpp reuses `clazz` for Rect; Rect's fields are not Surface's."""
        cpp = """
        int register_android_view_Surface(JNIEnv* env) {
            jclass clazz = FindClassOrDie(env, "android/view/Surface");
            clazz = FindClassOrDie(env, "android/graphics/Rect");
            gRectClassInfo.left = GetFieldIDOrDie(env, clazz, "left", "I");
        }
        """
        self.assertEqual(
            [],
            jni.check_id_lookups(cpp, "class Surface { }", "android/view/Surface",
                                 "android_view_Surface.cpp", "Surface.java"),
        )

    def test_single_assignment_is_still_checked(self):
        cpp = """
        int reg(JNIEnv* env) {
            jclass only = FindClassOrDie(env, "android/view/Surface");
            GetFieldIDOrDie(env, only, "mNativeObject", "J");
        }
        """
        problems = jni.check_id_lookups(cpp, "class Surface { }",
                                        "android/view/Surface",
                                        "android_view_Surface.cpp", "Surface.java")
        self.assertEqual(1, len(problems))
        self.assertIn("mNativeObject", problems[0])


class SignatureArityTest(unittest.TestCase):
    def test_declared_arity_counts_multiline_declaration(self):
        java = """
        class ImageDecoder {
            private static native Bitmap nDecodeBitmap(long nativePtr,
                    @NonNull ImageDecoder decoder,
                    int width, int height,
                    @Nullable Rect cropRect,
                    int allocator, int decodeFlags,
                    long desiredColorSpace, long allocationLimit)
                throws IOException;
        }
        """
        self.assertEqual({"nDecodeBitmap": {9}}, jni.declared_native_arities(java))

    def test_name_match_but_signature_mismatch_is_reported(self):
        """The third zygote abort: nDecodeBitmap registered with 9, declared 14."""
        with TemporaryDirectory() as tmp:
            cpp = Path(tmp) / "ImageDecoder.cpp"
            java = Path(tmp) / "ImageDecoder.java"
            cpp.write_text(
                'static const JNINativeMethod gMethods[] = {\n'
                '    {"nDecodeBitmap", "(JLandroid/graphics/ImageDecoder;IIJ)'
                'Landroid/graphics/Bitmap;", (void*)D},\n};\n'
                'int reg(JNIEnv* env) {\n'
                '  return android::RegisterMethodsOrDie(env,'
                ' "android/graphics/ImageDecoder", gMethods, 1);\n}\n'
            )
            java.write_text(
                "class ImageDecoder {\n"
                "    private static native Bitmap nDecodeBitmap(long p,\n"
                "            ImageDecoder d, int w, int h, boolean mutable, long c);\n"
                "}\n"
            )
            problems = jni.check_pair(cpp, java)
            self.assertEqual(1, len(problems))
            # (J, ImageDecoder, I, I, J) is five parameters; Java declares six.
            self.assertIn("taking 5 argument(s)", problems[0])
            self.assertIn("[6]", problems[0])

    def test_matching_signature_passes(self):
        with TemporaryDirectory() as tmp:
            cpp = Path(tmp) / "Thing.cpp"
            java = Path(tmp) / "Thing.java"
            cpp.write_text(
                'static const JNINativeMethod gMethods[] = {\n'
                '    {"nClose", "(J)V", (void*)C},\n};\n'
                'int reg(JNIEnv* env) { return android::RegisterMethodsOrDie(env,'
                ' "android/graphics/Thing", gMethods, 1); }\n'
            )
            java.write_text(
                "class Thing {\n    private static native void nClose(long p);\n}\n"
            )
            self.assertEqual([], jni.check_pair(cpp, java))


class ClassPathConstantTest(unittest.TestCase):
    """Most tables name their class through a constant, not a literal."""

    def test_constant_class_path_resolves(self):
        source = (
            'const char* const kClassPathName = "android/graphics/RenderNode";\n'
            "int reg(JNIEnv* env) {\n"
            "  return RegisterMethodsOrDie(env, kClassPathName, gMethods, 3);\n}\n"
        )
        self.assertEqual(
            "android/graphics/RenderNode",
            jni._java_class_of(source, Path("x/RenderNode.java")),
        )

    def test_literal_class_path_still_resolves(self):
        source = (
            "int reg(JNIEnv* env) {\n"
            '  return RegisterMethodsOrDie(env, "android/graphics/Paint", g, 1);\n}\n'
        )
        self.assertEqual(
            "android/graphics/Paint",
            jni._java_class_of(source, Path("x/Paint.java")),
        )


class StaticMethodSignatureTest(unittest.TestCase):
    """The fourth zygote abort: a name that matches with the wrong signature."""

    def _sources(self, java_params):
        cpp = (
            'const char* const kClassPathName = "android/graphics/RenderNode";\n'
            "int register_android_view_RenderNode(JNIEnv* env) {\n"
            '  jclass clazz = FindClassOrDie(env,\n'
            '      "android/graphics/RenderNode$PositionUpdateListener");\n'
            "  gPositionListener.callPositionChanged2 = GetStaticMethodIDOrDie(\n"
            '      env, clazz, "callPositionChanged2",\n'
            '      "(Ljava/lang/ref/WeakReference;JIIIIIIIIIIZZ)Z");\n'
            "  return RegisterMethodsOrDie(env, kClassPathName, gMethods, 1);\n}\n"
        )
        java = (
            "class RenderNode {\n"
            "    public interface PositionUpdateListener {\n"
            "        static boolean callPositionChanged2(\n"
            f"                {java_params}) {{\n"
            "            return false;\n"
            "        }\n"
            "    }\n"
            "}\n"
        )
        return cpp, java

    def test_wrong_parameter_count_is_reported(self):
        cpp, java = self._sources(
            "WeakReference<PositionUpdateListener> weakListener,\n"
            "                long frameNumber, int left, int top, int right, int bottom,\n"
            "                int clipLeft, int clipTop, int clipRight, int clipBottom,\n"
            "                int nodeWidth, int nodeHeight, boolean shouldDisableClip"
        )
        problems = jni.check_id_lookups(
            cpp, java, "android/graphics/RenderNode", "RenderNode.cpp",
            "RenderNode.java",
        )
        self.assertEqual(1, len(problems))
        self.assertIn("callPositionChanged2", problems[0])
        self.assertIn("taking 14 argument(s)", problems[0])
        self.assertIn("[13]", problems[0])

    def test_matching_parameter_count_passes(self):
        cpp, java = self._sources(
            "WeakReference<PositionUpdateListener> weakListener,\n"
            "                long frameNumber, int left, int top, int right, int bottom,\n"
            "                int clipLeft, int clipTop, int clipRight, int clipBottom,\n"
            "                int nodeWidth, int nodeHeight, boolean shouldDisableClip,\n"
            "                boolean isRotated90or270"
        )
        self.assertEqual(
            [],
            jni.check_id_lookups(
                cpp, java, "android/graphics/RenderNode", "RenderNode.cpp",
                "RenderNode.java",
            ),
        )


class NestedClassLookupTest(unittest.TestCase):
    """A nested class is declared in the outer class's file, so it is checkable."""

    def test_nested_class_constructor_resolves_to_its_own_arity(self):
        cpp = (
            "int reg(JNIEnv* env) {\n"
            '  jclass ex = FindClassOrDie(env, "android/graphics/ImageDecoder$DecodeException");\n'
            '  gCtor = GetMethodIDOrDie(env, ex, "<init>",\n'
            '      "(ILjava/lang/String;Ljava/lang/Throwable;Landroid/graphics/ImageDecoder$Source;)V");\n'
            '  return RegisterMethodsOrDie(env, "android/graphics/ImageDecoder", g, 1);\n}\n'
        )
        java = (
            "class ImageDecoder {\n"
            "    ImageDecoder(long a, int b, int c, boolean d, boolean e,\n"
            "            String f, ColorSpace g, Rect h) { }\n"
            "    public static final class DecodeException extends IOException {\n"
            "        DecodeException(int error, String msg, Throwable cause, Source source) { }\n"
            "    }\n"
            "}\n"
        )
        # The lookup names DecodeException's four-argument constructor, not
        # ImageDecoder's eight-argument one.
        self.assertEqual(
            [],
            jni.check_id_lookups(
                cpp, java, "android/graphics/ImageDecoder", "ImageDecoder.cpp",
                "ImageDecoder.java",
            ),
        )


class NativeModifierOrderTest(unittest.TestCase):
    """`native final @NonNull Type name(` is a declaration like any other."""

    def test_modifier_before_annotation_is_seen(self):
        java = (
            "class AudioTrack {\n"
            "    private native final @NonNull PlaybackParams"
            " native_get_playback_params();\n"
            "    private native final void native_set_playback_params("
            "@NonNull PlaybackParams p);\n"
            "}\n"
        )
        declared = jni.declared_natives(java)
        self.assertIn("native_get_playback_params", declared)
        self.assertIn("native_set_playback_params", declared)


class PerTableTest(unittest.TestCase):
    """One file often holds one table per class; each must be read separately."""

    SOURCE = (
        "static const JNINativeMethod colorfilter_methods[] = {\n"
        '    {"nativeGetFinalizer", "()J", (void*)F},\n};\n'
        "static const JNINativeMethod lighting_methods[] = {\n"
        '    {"native_CreateLightingFilter", "(II)J", (void*)L},\n'
        '    {"native_SetLightingFilterAdd", "(JI)V", (void*)A},\n};\n'
        "int reg(JNIEnv* env) {\n"
        '  RegisterMethodsOrDie(env, "android/graphics/ColorFilter",'
        " colorfilter_methods, 1);\n"
        '  return RegisterMethodsOrDie(env, "android/graphics/LightingColorFilter",'
        " lighting_methods, 2);\n}\n"
    )

    def test_tables_are_read_separately(self):
        tables = jni.tables(self.SOURCE)
        self.assertEqual(
            {"colorfilter_methods": 1, "lighting_methods": 2},
            {name: len(entries) for name, entries in tables.items()},
        )

    def test_each_registration_names_its_own_table(self):
        self.assertEqual(
            [
                ("android/graphics/ColorFilter", "colorfilter_methods"),
                ("android/graphics/LightingColorFilter", "lighting_methods"),
            ],
            jni.registrations(self.SOURCE),
        )

    def test_registration_through_a_constant_names_its_table(self):
        source = (
            'const char* const kClassPathName = "android/graphics/RenderNode";\n'
            "static const JNINativeMethod gMethods[] = {\n"
            '    {"nGetWidth", "(J)I", (void*)W},\n};\n'
            "int reg(JNIEnv* env) {\n"
            "  return RegisterMethodsOrDie(env, kClassPathName, gMethods, 1);\n}\n"
        )
        self.assertEqual(
            [("android/graphics/RenderNode", "gMethods")],
            jni.registrations(source),
        )
