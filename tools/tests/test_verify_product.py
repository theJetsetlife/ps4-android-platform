"""Host checks for PS4 product identity and graphics loader configuration."""

from pathlib import Path
import hashlib
import json
import re
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
import xml.etree.ElementTree as ET
from unittest.mock import patch
from zipfile import ZIP_STORED, ZipFile

from tools import verify_product as product


class WifiStartupTest(unittest.TestCase):
    def test_start_driver_asynchronously_during_android_boot(self):
        rc = (product.RUBY.parent / "wifi/init.ps4-wifi.rc").read_text()
        action = None
        triggers = []
        for line in rc.splitlines():
            words = line.partition("#")[0].split()
            if words[:1] in (["on"], ["service"]):
                action = words
            elif words == ["start", "vendor.ps4-wifi-driver"]:
                triggers.append(action)
        self.assertEqual(triggers, [["on", "boot"]])
        self.assertIn("service vendor.ps4-wifi-driver /vendor/bin/modprobe ", rc)


class DesktopPolicyTest(unittest.TestCase):
    def test_full_user_app_policy(self):
        apps = ("calendar", "camera2", "deskclock", "contacts", "gallery3d", "inputmethod.latin")
        rules = "".join(f'<install-in-user-type package="com.android.{app}">'
                        '<install-in user-type="FULL"/></install-in-user-type>' for app in apps)
        with TemporaryDirectory() as folder:
            path = Path(folder) / "policy.xml"
            xml = f"<config>{rules}</config>"
            path.write_text(xml)
            product.verify_desktop_app_policy(path)
            for replacement in ('<install-in user-type="SYSTEM"/>',
                                '<install-in user-type="FULL"/><do-not-install-in user-type="FULL"/>'):
                path.write_text(xml.replace('<install-in user-type="FULL"/>', replacement, 1))
                with self.assertRaisesRegex(ValueError, "com.android.calendar"):
                    product.verify_desktop_app_policy(path)


class BootAnimationTest(unittest.TestCase):
    @staticmethod
    def make_archive(path, desc="1920 1080 60\nc 1 120 partA\nc 0 0 part0\n"):
        png = (b"\x89PNG\r\n\x1a\n" + struct.pack(">I", 13) + b"IHDR"
               + struct.pack(">II", 841, 1080) + b"\x08\x02\x00\x00\x00"
               + b"\x00\x00\x00\x00")
        with ZipFile(path, "w", compression=ZIP_STORED) as archive:
            archive.writestr("desc.txt", desc)
            archive.writestr("partA/trim.txt", "841x1080+539+0\n")
            archive.writestr("partA/intro.png", png)
            archive.writestr("part0/trim.txt", "841x1080+539+0\n")
            archive.writestr("part0/frame.png", png)

    def test_valid_scaled_animation(self):
        with TemporaryDirectory() as tmp:
            archive = Path(tmp) / "bootanimation.zip"
            self.make_archive(archive)
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            product.verify_boot_animation(archive, digest)
            with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
                product.verify_boot_animation(archive, "0" * 64)

    def test_rejects_wrong_geometry_or_looping(self):
        with TemporaryDirectory() as tmp:
            archive = Path(tmp) / "bootanimation.zip"
            for desc in (
                "1920 1200 60\nc 1 120 partA\nc 0 0 part0\n",
                "1920 1080 30\nc 1 120 partA\nc 0 0 part0\n",
                "1920 1080 60\nc 1 120 partA\nc 1 0 part0\n",
            ):
                with self.subTest(desc=desc):
                    self.make_archive(archive, desc)
                    with self.assertRaisesRegex(ValueError, "1920x1080 at 60 fps"):
                        product.verify_boot_animation(archive)


class SystemProductTest(unittest.TestCase):
    def test_audio_apex(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "etc/vintf").mkdir(parents=True)
            (root / "bin/hw").mkdir(parents=True)
            manifest = root / "etc/vintf/android.hardware.audio.service-aidl.xml"
            hal = '<hal format="aidl"><name>android.hardware.audio.{}</name><fqname>{}</fqname></hal>'
            core = "".join(hal.format("core", name) for name in
                           ("IModule/default", "IConfig/default", "IModule/bluetooth", "IModule/r_submix"))
            effect = hal.format("effect", "IFactory/default")
            manifest.write_text(f"<manifest>{core}{effect}</manifest>")
            rc = root / "etc/android.hardware.audio.service-aidl.example.rc"
            lines = []
            for suffix in ("", "effect"):
                binary = "android.hardware.audio." + (suffix + "." if suffix else "") + "service-aidl.example"
                (root / "bin/hw" / binary).write_bytes(b"\x7fELF")
                service = "vendor.audio-effect-hal-aidl" if suffix else "vendor.audio-hal-aidl"
                lines.append(f"service {service} /apex/com.android.hardware.audio/bin/hw/{binary}")
            rc.write_text("\n".join(lines))
            product.verify_audio_services(root)
            rc.write_text(lines[0])
            with self.assertRaisesRegex(ValueError, "audio-effect-hal"):
                product.verify_audio_services(root)
            manifest.write_text(f"<manifest>{core}<!-- {effect} --></manifest>")
            with self.assertRaisesRegex(ValueError, "IFactory"):
                product.verify_audio_services(root)

    def test_service_contexts(self):
        contexts = (product.RUBY.parent / "sepolicy/service_contexts").read_text()
        product.verify_service_contexts(contexts)
        for broken in (None, "", contexts * 2, contexts.replace("mapper/minigbm", "mapper/default"),
                       contexts.replace("hal_gatekeeper_service", "default_android_service")):
            with self.subTest(broken=broken), self.assertRaisesRegex(ValueError, "service label"):
                product.verify_service_contexts(broken)

    def test_android_kernel_config_excludes_unverified_samu(self):
        device = product.RUBY.parent
        config = (device / "kernel/ps4-ack-android.config").read_text()
        for name in ("CONFIG_PS4_TRNG", "CONFIG_PS4_CCP"):
            self.assertNotIn(name, config)
        self.assertNotIn("init.ps4-prng.rc", (device / "ps4_android.mk").read_text())

    def test_combo_radio_services_and_features(self):
        device = product.RUBY.parent
        makefile = (device / "ps4_android.mk").read_text()
        for module in (
            "android.hardware.bluetooth-service.default",
            "wpa_supplicant",
            "hostapd",
            "wificond",
        ):
            with self.subTest(module=module):
                self.assertIn(module, makefile)
        for feature in (
            "android.hardware.wifi.xml",
            "android.hardware.bluetooth.xml",
            "android.hardware.bluetooth_le.xml",
        ):
            with self.subTest(feature=feature):
                self.assertIn(f"frameworks/native/data/etc/{feature}", makefile)
        self.assertIn("wifi.interface=wlan0", makefile)
        supplicant = (device / "wifi/wpa_supplicant.conf").read_text()
        for setting in ("update_config=1", "eapol_version=1", "ap_scan=1"):
            self.assertIn(setting, supplicant)
        self.assertIn("p2p_disabled=1\n", (device / "wifi/wpa_supplicant_overlay.conf").read_text())
        self.assertIn("wpa_supplicant_overlay.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/"
                      "wpa_supplicant_overlay.conf\n", makefile)

    def test_ruby_setup_shared_modules_and_store_policy(self):
        config = ET.parse(product.RUBY / "services/ps4-ruby-product-sysconfig.xml")
        shared = config.findall("app-data-isolation-whitelisted-app")
        self.assertEqual([node.get("package") for node in shared], ["com.google.android.gms"])
        self.assertIsNotNone(config.find(
            "allow-in-power-save-except-idle[@package='com.android.vending']"))
        self.assertIsNotNone(config.find(
            "require-strict-signature[@package='com.google.android.gms']"))

    def test_radio_services_are_declared_and_packaged(self):
        with TemporaryDirectory() as tmp:
            system = Path(tmp)
            vintf = system / "vendor/etc/vintf/manifest.xml"
            vintf.parent.mkdir(parents=True)
            vintf.write_text(
                '<manifest><hal format="aidl"><name>android.hardware.bluetooth</name>'
                '<fqname>IBluetoothHci/default</fqname></hal></manifest>')
            fragments = vintf.parent / "manifest"
            fragments.mkdir()
            (fragments / "android.hardware.wifi.supplicant.xml").write_text(
                '<manifest version="9.0" type="device">'
                '<hal format="aidl"><name>android.hardware.wifi.supplicant</name>'
                '<version>4</version><fqname>ISupplicant/default</fqname></hal></manifest>')
            hardware = system / "vendor/bin/hw"
            hardware.mkdir(parents=True)
            for binary in ("wpa_supplicant",
                           "android.hardware.bluetooth-service.default"):
                (hardware / binary).write_bytes(b"\x7fELFtest")
            permissions = system / "vendor/etc/permissions"
            permissions.mkdir(parents=True)
            for feature in ("wifi", "bluetooth", "bluetooth_le"):
                (permissions / f"android.hardware.{feature}.xml").write_text(
                    f'<permissions><feature name="android.hardware.{feature}" /></permissions>')
            wifi = system / "vendor/etc/wifi/wpa_supplicant.conf"
            wifi.parent.mkdir(parents=True)
            wifi.write_text("update_config=1\neapol_version=1\nap_scan=1\n")

            rc = system / "vendor/etc/init/android.hardware.wifi.supplicant-service.rc"
            rc.parent.mkdir(parents=True)
            with self.assertRaisesRegex(ValueError, "supplicant init service"):
                product.verify_radio_services(system)
            service = "service wpa_supplicant /vendor/bin/hw/wpa_supplicant"
            rc.write_text(service)
            with self.assertRaisesRegex(ValueError, "AIDL interface"):
                product.verify_radio_services(system)
            interface = "    interface aidl android.hardware.wifi.supplicant.ISupplicant/default"
            rc.write_text(f"{service}\nservice other /vendor/bin/other\n{interface}\n")
            with self.assertRaisesRegex(ValueError, "AIDL interface"):
                product.verify_radio_services(system)
            rc.write_text(f"{service}\n{interface}\n")
            overlay = wifi.with_name("wpa_supplicant_overlay.conf")
            for missing in (None, "#p2p_disabled=1\n"):
                if missing:
                    overlay.write_text(missing)
                with self.assertRaisesRegex(ValueError, "Wi-Fi Direct must be off"):
                    product.verify_radio_services(system)
            overlay.write_text("p2p_disabled=1\n")
            product.verify_radio_services(system)
            stale = fragments / "android.hardware.wifi-service.xml"
            stale.write_text('<manifest><hal><name>android.hardware.wifi</name>'
                             '<fqname>IWifi/default</fqname></hal></manifest>')
            with self.assertRaisesRegex(ValueError, "Unexpected IWifi"):
                product.verify_radio_services(system)
            stale.unlink()
            (fragments / "android.hardware.wifi.supplicant.xml").write_text(
                (fragments / "android.hardware.wifi.supplicant.xml").read_text()
                .replace("ISupplicant/default", "ISupplicant/other"))
            with self.assertRaisesRegex(ValueError, "ISupplicant/default"):
                product.verify_radio_services(system)

    def test_second_stage_mounts(self):
        device = product.RUBY.parent
        mount = (device / "init.android-desktop.rc").read_text()
        resize = (device / "init.ps4-data-resize.rc").read_text()
        product.verify_mount_actions(mount, resize)
        for broken in ("", mount.replace("page-cluster 0", "page-cluster 1"),
                       mount.replace("sys.use_memfd true", "sys.use_memfd false"),
                       mount.replace("--late", "--early"),
                       mount.replace("on late-fs", "on post-fs-data"),
                       mount.replace("exec_start", "#exec_start")):
            with self.assertRaisesRegex(ValueError, "early mounts"):
                product.verify_mount_actions(broken, resize)
        with self.assertRaisesRegex(ValueError, "one-shot"):
            product.verify_mount_actions(mount, resize.replace("disabled", "# disabled"))

    def test_boot_metadata(self):
        header = dict(boot_magic="ANDROID!", header_version=4,
                      os_version="17.0.0", os_patch_level="2026-06")
        product.verify_boot_header("boot", SimpleNamespace(**header), "2026-06-05")
        for key, value in (("header_version", 3), ("boot_magic", "VNDRBOOT"),
                           ("os_version", "16.0.0"), ("os_patch_level", "2026-05"),
                           ("os_patch_level", None)):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                info = SimpleNamespace(**{**header, key: value})
                product.verify_boot_header("init_boot", info, "2026-06-05")

    def test_variant_and_adb_policy(self):
        self.assertEqual(product.build_variant({"Eng": True, "Debuggable": True}), "eng")
        self.assertEqual(product.build_variant({"Debuggable": True}), "userdebug")
        self.assertEqual(product.build_variant({}), "user")
        self.assertTrue(product.adb_auth_required("user", None))
        with self.assertRaisesRegex(ValueError, "always requires"):
            product.adb_auth_required("user", "false")
        for setting in (None, "false", "0", "no"):
            self.assertFalse(product.adb_auth_required("userdebug", setting))
        for setting in ("true", "1", "yes"):
            self.assertTrue(product.adb_auth_required("userdebug", setting))
        for variables in ({"Eng": True}, {"Eng": "false"}, {"Debuggable": 1}):
            with self.subTest(variables=variables), self.assertRaisesRegex(ValueError, "variant"):
                product.build_variant(variables)

    def test_ps4_system_identity(self):
        properties = {
            "ro.product.system.name": "ps4_android",
            "ro.product.system.model": "PlayStation 4",
            "ro.product.system.device": "ps4",
            "ro.system.product.cpu.abilist": "x86_64",
            "ro.build.version.release": "17",
            "ro.build.version.sdk": "37",
            "ro.build.version.security_patch": "2026-06-05",
            "ro.build.type": "eng",
            "ro.adb.secure": "0",
            "sys.use_memfd": "true",
            "ro.config.batteryless": "true",
        }
        with TemporaryDirectory() as folder:
            prop = Path(folder) / "build.prop"
            contents = "".join(f"{key}={value}\n" for key, value in properties.items())
            prop.write_text(contents)
            product.verify_system_properties(prop, "2026-06-05")
            with self.assertRaisesRegex(ValueError, "security_patch"):
                product.verify_system_properties(prop, "2026-06-01")
            for key, value in properties.items():
                line = f"{key}={value}\n"
                for change in ("", f"{key}=wrong\n", line + f"{key} = wrong\n",
                               line + f"{key}\r=wrong\n", f"{key}={value}\x1c\n"):
                    with self.subTest(key=key, change=change), self.assertRaises(ValueError):
                        prop.write_text(contents.replace(line, change))
                        product.verify_system_properties(prop, "2026-06-05")

            prop.write_text(contents)
            product.verify_system_properties(prop, "2026-06-05", adb_auth_required=False)
            with self.assertRaisesRegex(ValueError, "ro.adb.secure"):
                product.verify_system_properties(prop, "2026-06-05", adb_auth_required=True)
            prop.write_text(contents.replace("ro.adb.secure=0\n", "ro.adb.secure=1\n"))
            product.verify_system_properties(prop, "2026-06-05", adb_auth_required=True)
            with self.assertRaisesRegex(ValueError, "ro.adb.secure"):
                product.verify_system_properties(prop, "2026-06-05")


class GraphicsProductTest(unittest.TestCase):
    def test_vendor_api_and_driver_selection(self):
        with TemporaryDirectory() as folder:
            prop = Path(folder) / "build.prop"
            vulkan = "ro.hardware.vulkan=radeon\n"
            egl = "ro.hardware.egl=mesa\n"
            api = "ro.product.first_api_level=37\nro.board.api_level=202604\n"
            api += "persist.sys.dalvik.vm.lib.2=libart.so\n"
            api += "ro.sf.lcd_density=160\nwifi.interface=wlan0\ndalvik.vm.heapgrowthlimit=192m\ndalvik.vm.heapsize=512m\n"
            prop.write_text("# vendor properties\n" + api + vulkan + egl)
            product.verify_vendor_properties(prop)
            for contents in (api.replace("libart.so", "libartd.so") + vulkan + egl,
                             api.replace("160", "240") + vulkan + egl,
                             api.replace("192m", "16m") + vulkan + egl,
                             api + egl, api + vulkan, api + vulkan + egl + vulkan,
                             api + vulkan + "ro.hardware.egl=angle\n",
                             api.replace("37", "10000") + vulkan + egl,
                             api.replace("202604", "202504") + vulkan + egl,
                             vulkan + egl):
                with self.subTest(contents=contents), self.assertRaises(ValueError):
                    prop.write_text(contents)
                    product.verify_vendor_properties(prop)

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


class BuildNumberTest(unittest.TestCase):
    def test_vendor_label_matches_system(self):
        system = "ro.system.build.version.incremental=ps4.new\n"
        vendor = "ro.vendor.build.version.incremental=ps4.{}\n"
        product.verify_build_number(system, vendor.format("new"))
        for text in (vendor.format("old"), "", vendor.format("new") * 2):
            with self.subTest(text=text), self.assertRaises(ValueError):
                product.verify_build_number(system, text)
        with self.assertRaises(ValueError):
            product.verify_build_number("", "")


class PropertyOverrideTest(unittest.TestCase):
    def test_later_partitions_keep_values(self):
        expected = {"ro.adb.secure": "1", "ro.build.type": "eng"}
        product.verify_no_overrides({"/system/product/etc/build.prop": None,
                                     "/system/vendor/build.prop": "ro.vendor.x=1\n",
                                     "/system/product/build.prop": "ro.build.type=eng\n"},
                                    expected)
        # init ends lines only at '\n' and trims '\r', '\v' and '\f' around keys.
        for text in ("ro.adb.secure=0\n", " ro.adb.secure = 0\n", "ro.adb.secure\r=0\n",
                     "ro.adb.secure\v=0\n", "ro.adb.secure\f=0\n", "ro.adb.secure=1\x1c\n",
                     "ro.adb.secure=1\nro.adb.secure=0\n", "ro.build.type=userdebug\n",
                     "import /odm/etc/extra.prop\n"):
            with self.subTest(text=text), self.assertRaises(ValueError):
                product.verify_no_overrides({"/system/system_ext/etc/build.prop": text},
                                            expected)

    def test_init_load_order(self):
        # Driver properties are owned by vendor/build.prop; only files init
        # loads after it may override them.
        self.assertNotIn("vendor/build.prop", product.VENDOR_PROPERTY_FILES)
        self.assertNotIn("system_ext/etc/build.prop", product.VENDOR_PROPERTY_FILES)
        for path in ("vendor/odm/etc/build.prop", "product/etc/build.prop"):
            self.assertIn(path, product.VENDOR_PROPERTY_FILES)
        self.assertEqual(product.LATER_PROPERTY_FILES[-3], "product/etc/build.prop")


def xattr_entry(index, name, value):
    data = struct.pack("<BBH", len(name), index, len(value)) + name + value
    return data + b"\0" * (-len(data) % 4)


def erofs_image(shared=(), inline=(), extended=False, incompat=1, mode=0o100644, size=7):
    """Build a minimal EROFS image with one inode (nid 0) at block 1."""
    image = bytearray(3 * 4096)
    struct.pack_into("<IIIBB", image, 1024, 0xE0F5E1E2, 0, 0, 12, 0)
    struct.pack_into("<II", image, 1024 + 40, 1, 0)
    struct.pack_into("<I", image, 1024 + 80, incompat)
    ids = []
    offset = 2048
    for entry in shared:
        image[offset:offset + len(entry)] = entry
        ids.append(offset // 4)
        offset += len(entry)
    body = struct.pack("<IB7x", 0, len(ids)) + struct.pack(f"<{len(ids)}I", *ids)
    body += b"".join(inline)
    icount = (len(body) - 12) // 4 + 1
    if extended:
        inode = struct.pack("<HHHHQ", 1, icount, mode, 0, size).ljust(64, b"\0")
    else:
        inode = struct.pack("<HHHHI", 0, icount, mode, 1, size).ljust(32, b"\0")
    image[4096:4096 + len(inode) + len(body)] = inode + body
    return bytes(image), len(body)


class SelinuxLabelTest(unittest.TestCase):
    LABEL = b"u:object_r:same_process_hal_file:s0\0"

    def label(self, data, ibody, facts=None):
        facts = {"nid": 0, "size": 7, "xattr_size": ibody, "type": "regular file",
                 **(facts or {})}
        with TemporaryDirectory() as folder:
            image = Path(folder) / "system.img"
            image.write_bytes(data)
            with patch.object(product, "erofs_lookup", return_value=facts):
                return product.selinux_label(image, "/system/vendor/lib64/libdrm.so")

    def test_shared_and_inline_labels(self):
        selinux = xattr_entry(6, b"selinux", self.LABEL)
        capability = xattr_entry(6, b"capability", b"\1" * 20)
        user = xattr_entry(1, b"selinux", b"u:object_r:system_file:s0")
        for kwargs in (dict(shared=[selinux]), dict(inline=[selinux]),
                       dict(shared=[capability], inline=[user, selinux]),
                       dict(inline=[selinux], extended=True)):
            with self.subTest(kwargs=kwargs):
                self.assertEqual(self.label(*erofs_image(**kwargs)),
                                 "u:object_r:same_process_hal_file:s0")

    def test_fails_closed(self):
        selinux = xattr_entry(6, b"selinux", self.LABEL)
        cases = (
            (erofs_image(), {}),
            (erofs_image(inline=[xattr_entry(1, b"selinux", self.LABEL)]), {}),
            (erofs_image(inline=[xattr_entry(0x80, b"selinux", self.LABEL)]), {}),
            (erofs_image(inline=[selinux, selinux]), {}),
            (erofs_image(inline=[selinux], incompat=0x81), {}),
            (erofs_image(inline=[selinux], mode=0o120777), {}),
            (erofs_image(inline=[selinux]), {"type": "symlink file"}),
            (erofs_image(inline=[selinux]), {"size": 8}),
            (erofs_image(inline=[selinux]), {"xattr_size": 0}),
        )
        for (data, ibody), facts in cases:
            with self.subTest(facts=facts), self.assertRaises(ValueError):
                self.label(data, ibody, facts)

    def test_required_labels(self):
        labels = product.SELINUX_LABELS
        self.assertEqual(labels["vendor/apex/com.android.hardware.audio.apex"],
                         "u:object_r:vendor_apex_file:s0")
        for path in ("vendor/lib64/egl/libEGL_mesa.so", "vendor/lib64/hw/vulkan.radeon.so",
                     "vendor/lib64/hw/mapper.minigbm.so", "vendor/lib64/libui.so",
                     "vendor/lib64/android.hardware.graphics.allocator@3.0.so",
                     "vendor/lib64/libaconfig_storage_read_api_cc.so"):
            self.assertEqual(labels[path], "u:object_r:same_process_hal_file:s0")
        self.assertEqual(
            labels["vendor/bin/hw/android.hardware.graphics.composer3-service.ps4"],
            "u:object_r:ps4_composer_exec:s0")
        self.assertEqual(labels["system_ext/bin/hwservicemanager"],
                         "u:object_r:hwservicemanager_exec:s0")
        self.assertEqual(labels["system_ext/bin/hw/android.hidl.allocator@1.0-service"],
                         "u:object_r:hal_allocator_default_exec:s0")
        with patch.object(product, "selinux_label", side_effect=lambda image, path: labels[
                path.removeprefix("/system/")]):
            product.verify_selinux_labels(Path("system.img"))
        with patch.object(product, "selinux_label",
                          return_value="u:object_r:vendor_file:s0"), \
                self.assertRaisesRegex(ValueError, "vendor_file"):
            product.verify_selinux_labels(Path("system.img"))

    @patch.object(product.subprocess, "run")
    def test_dump_erofs_lookup(self, run):
        found = ("Path : /system/b\nSize: 2  On-disk size: 2  regular file\n"
                 "NID: 47   Links: 1   Layout: 2   Compression ratio: 100.00%\n"
                 "Inode size: 64   Xattr size: 16\n")
        run.return_value = SimpleNamespace(stdout=found, stderr="")
        self.assertEqual(product.erofs_lookup("img", "/system/b"),
                         {"size": 2, "type": "regular file", "nid": 47, "xattr_size": 16})
        directory = found.replace("/system/b", "/system").replace("regular file", "directory")
        symlink = found.replace("/system/b", "/system/l").replace("regular file", "symlink file")

        def miss(path):
            return SimpleNamespace(stdout="", stderr=f"<E> erofs: read inode failed @ {path}\n")

        # A plain miss is absence only below a real directory.
        run.side_effect = [miss("/system/x"), SimpleNamespace(stdout=directory, stderr="")]
        self.assertIsNone(product.erofs_lookup("img", "/system/x"))
        run.side_effect = [miss("/system/n/x"), miss("/system/n"),
                           SimpleNamespace(stdout=directory, stderr="")]
        self.assertIsNone(product.erofs_lookup("img", "/system/n/x"))
        run.side_effect = [miss("/system/l/x"), SimpleNamespace(stdout=symlink, stderr="")]
        with self.assertRaisesRegex(ValueError, "symlink file"):
            product.erofs_lookup("img", "/system/l/x")
        run.side_effect = None
        for stdout, stderr in (
            ("", "<E> erofs: bogus dirent @ nid 47\n<E> erofs: read inode failed @ /system/x\n"),
            ("", "<E> erofs: read inode failed @ /system/y\n"),
            ("", ""),
            (found, "<E> erofs: something\n"),
            ("Path : /system/x\n", ""),
        ):
            with self.subTest(stdout=stdout, stderr=stderr), self.assertRaises(ValueError):
                run.return_value = SimpleNamespace(stdout=stdout, stderr=stderr)
                product.erofs_lookup("img", "/system/x")


class KernelReleaseTest(unittest.TestCase):
    """The release guard in build_product.sh reads the hashed bzImage itself."""

    def release(self, data):
        script = (Path(product.__file__).parent / "build_product.sh").read_text()
        code = re.search(r"kernel_release=\$\(python3 -I -c '\n(.*?)\n' \"\$PS4_KERNEL_IMAGE\"\)",
                         script, re.DOTALL).group(1)
        with TemporaryDirectory() as folder:
            image = Path(folder) / "bzImage"
            image.write_bytes(data)
            return subprocess.run([sys.executable, "-I", "-c", code, image],
                                  capture_output=True, text=True)

    def bzimage(self, version, protocol=0x20F, magic=b"HdrS"):
        data = bytearray(0x2000)
        data[0x1FE:0x200] = b"\x55\xaa"
        data[0x202:0x206] = magic
        struct.pack_into("<HH", data, 0x206, protocol, 0)
        struct.pack_into("<H", data, 0x20E, 0x1000 - 0x200)
        data[0x1000:0x1000 + len(version) + 1] = version + b"\0"
        return bytes(data)

    def test_release_from_setup_header(self):
        result = self.release(self.bzimage(b"6.18.21-android17-ps4 (builder@host) #1 SMP"))
        self.assertEqual((result.returncode, result.stdout), (0, "6.18.21-android17-ps4\n"))
        for data in (self.bzimage(b"6.18.21 (b@h) #1", magic=b"HdrX"),
                     self.bzimage(b"6.18.21 (b@h) #1", protocol=0x1FF),
                     self.bzimage(b"Linux version 6.18.21"), b"\0" * 0x400):
            with self.subTest(data=data[0x1000:0x1020]):
                self.assertNotEqual(self.release(data).returncode, 0)

    def test_kernel_name_passes_android_version_check(self):
        root = Path(product.__file__).parents[1]
        kernel = root / "device/sony/ps4/kernel"
        release = self.release((kernel / "prebuilt-7.3/bzImage").read_bytes()).stdout.strip()
        record = json.loads((kernel / "prebuilt-7.3/wifi-kernel.json").read_text())
        suffix = re.search(r'^CONFIG_LOCALVERSION="(.*)"$',
                           (kernel / "ps4-mainline-7.3.config").read_text(), re.MULTILINE).group(1)
        self.assertEqual(release, record["kernel_release"])
        self.assertEqual(release, f"7.3.0{suffix}+")
        guard = re.search(r"^\[\[ \$kernel_release == \*-mainline-\* \]\].*?^}",
                          (root / "tools/build_product.sh").read_text(),
                          re.MULTILINE | re.DOTALL).group(0)
        for name, accepted in ((release, True), ("7.3.0-ps4-boot-test+", False)):
            with self.subTest(name=name):
                result = subprocess.run(["bash", "-c", guard], env={"kernel_release": name},
                                        capture_output=True, text=True)
                self.assertEqual(result.returncode == 0, accepted, result.stderr)
