"""Model the observed HOME priorities, separately from physical acceptance."""
import unittest
from unittest.mock import patch

from tools import ruby_home as home


class RubyHomeTest(unittest.TestCase):
    def setUp(self):
        self.calls = []
        self.activities = [home.SETUP, home.LOGIN, home.HOME]
        self.holder = home.SETUP.split("/")[0]
        self.provisioned = {}
        self.search = True

    def shell(self, command):
        self.calls.append(command)
        if command.startswith("getprop "):
            return {"ro.product.name": "ps4_android", "ro.product.device": "ps4",
                    "ro.build.type": "eng", "sys.boot_completed": "1"}[command.split()[1]]
        if command == "am get-current-user":
            return "10"
        if command == "am get-started-user-state 10":
            return "RUNNING_UNLOCKED"
        if command.startswith("cmd package query-activities"):
            return "\n".join(self.activities)
        if command.startswith("cmd role get-role-holders"):
            return self.holder
        if command.startswith("cmd package resolve-activity"):
            return self.activities[0]
        if command == "service check search_ui":
            return "Service search_ui: found" if self.search else "Service search_ui: not found"
        if command.startswith("cmd package query-services"):
            return home.PROVIDER
        if command.startswith("settings"):
            parts = command.split()
            if "get" in parts:
                return self.provisioned.get(parts[-1], "0")
            self.provisioned[parts[-2]] = parts[-1]
        elif command.startswith("cmd package set-home-activity"):
            self.holder = command.split()[-1].split("/")[0]
        elif command.startswith("pm disable --user 10 "):
            self.activities.remove(command.split()[-1])
        elif command.startswith("pm default-state --user 10 "):
            self.activities.insert(0, command.split()[-1])
        elif command.startswith("pidof "):
            return "5000"
        elif command.startswith("dumpsys activity"):
            return "ResumedActivity: " + home.HOME
        elif not command.startswith("am start -W --user 10 "):
            self.fail(command)
        return ""

    def test_missing_search_does_not_start_or_reassign_home(self):
        self.search = False
        with self.assertRaisesRegex(RuntimeError, "Missing search_ui"):
            home.select_home(self.shell, apply=True, offline=True)
        self.assertFalse(any(c.startswith(("am start", "cmd package set", "pm ", "settings"))
                             for c in self.calls))

    @patch("tools.ruby_home.time.sleep")
    def test_offline_owner(self, sleep):
        home.select_home(self.shell, apply=True, offline=True)
        self.assertEqual(self.activities, [home.HOME])
        self.assertEqual(self.holder, home.LAUNCHER)
        self.assertEqual(self.provisioned, {"device_provisioned": "1", "user_setup_complete": "1",
                                            "stay_on_while_plugged_in": "1"})

    @patch("tools.ruby_home.time.sleep", side_effect=[None] * 5 + [RuntimeError("restart")])
    def test_failed_home_restores_onboarding(self, sleep):
        with self.assertRaisesRegex(RuntimeError, "restart"):
            home.select_home(self.shell, apply=True, offline=True)
        self.assertEqual(self.activities, [home.SETUP, home.LOGIN, home.HOME])
        self.assertEqual(self.holder, home.SETUP.split("/")[0])
        self.assertEqual(set(self.provisioned.values()), {"0"})
