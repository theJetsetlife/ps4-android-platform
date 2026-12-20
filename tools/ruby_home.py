#!/usr/bin/env python3
"""Select the signed Ruby launcher on the active, unlocked PS4 ENG desktop."""
import argparse
import subprocess
import time

LAUNCHER = "com.google.android.apps.nexuslauncher"
HOME = LAUNCHER + "/.NexusLauncherActivity"
SETUP = "com.google.android.setupwizard/.SetupWizardActivity"
LOGIN = "com.google.android.desktop.identity.login/.LoginLauncherActivity"
ROLE = "android.app.role.HOME"
INTENT = "-a android.intent.action.MAIN -c android.intent.category.HOME"
PROVIDER = "org.ps4android.search/.LocalSearchService"


def require(value, message):
    if not value:
        raise RuntimeError(message)


def select_home(shell, *, offline=False, apply=False):
    for prop, expected in (("ro.product.name", "ps4_android"), ("ro.product.device", "ps4"),
                           ("ro.build.type", "eng"), ("sys.boot_completed", "1")):
        require(shell("getprop " + prop) == expected, f"Unexpected {prop}, expected {expected}")
    user = shell("am get-current-user")
    require(user.isdecimal() and int(user) >= 10, "Expected a foreground desktop owner")
    require(shell(f"am get-started-user-state {user}") == "RUNNING_UNLOCKED",
            "Desktop must be unlocked")
    target = f"--user {user}"
    role = f"cmd role get-role-holders {target} {ROLE}"
    resolve = f"cmd package resolve-activity --components {target} {INTENT}"
    candidates = shell(f"cmd package query-activities --components {target} {INTENT}").splitlines()
    old = shell(role)
    print(f"User {user}, HOME role {old}, resolved {shell(resolve)}")
    require(HOME in candidates, "Ruby is unavailable")
    require(shell("service check search_ui") == "Service search_ui: found",
            "Missing search_ui. Keep the current Home to avoid a launcher crash loop.")
    require(PROVIDER in shell(f"cmd package query-services --components {target} "
                              "-a android.service.search.SearchUiService").splitlines(),
            "Missing local search provider")
    settings = [("global device_provisioned", "settings"),
                ("secure user_setup_complete", f"settings {target}")]
    if offline:
        # The always-powered ENG console otherwise blanks setup after 121 s.
        settings.append(("global stay_on_while_plugged_in", "settings"))
    previous = [(key, cmd, shell(f"{cmd} get {key}")) for key, cmd in settings]
    require(offline or all(v == "1" for _, _, v in previous), "Finish setup or use --offline")
    require(old in ("", LAUNCHER, SETUP.split("/")[0], LOGIN.split("/")[0]),
            "An unrelated Home app is configured")
    if not apply:
        return

    def stable():
        pid = shell("pidof " + LAUNCHER)
        require(pid, "Launcher did not start")
        for _ in range(5):
            time.sleep(3)
            require(shell("am get-current-user") == user, "Foreground user changed")
            require(shell("pidof " + LAUNCHER) == pid, "Launcher restarted")
        require(HOME in shell("dumpsys activity activities | grep ResumedActivity"),
                "Ruby did not stay resumed")

    # Exercise the exact activity before changing any persistent preferences.
    shell(f"am start -W {target} {INTENT} -n {HOME}")
    stable()
    changed = []
    disabled = []
    try:
        if offline:
            for key, cmd, value in previous:
                if value != "1":
                    changed.append((key, cmd, value))
                    shell(f"{cmd} put {key} 1")
                    require(shell(f"{cmd} get {key}") == "1", f"Cannot set {key}")
        shell(f"cmd package set-home-activity {target} {HOME}")
        # ResolveIntentHelper checks priority before preferences. Only retire
        # competing onboarding entries for this explicitly offline owner.
        for component in (SETUP, LOGIN):
            if offline and shell(resolve) == component:
                disabled.append(component)
                shell(f"pm disable {target} {component}")
        if shell(role) != LAUNCHER:
            shell(f"cmd package set-home-activity {target} {HOME}")
        require(shell(role) == LAUNCHER and shell(resolve) == HOME, "Home selection failed")
        shell(f"am start -W {target} {INTENT}")
        stable()
        print(f"Verified Ruby Home for user {user}")
    except (Exception, KeyboardInterrupt):
        for component in reversed(disabled):
            shell(f"pm default-state {target} {component}")
        for key, cmd, value in reversed(changed):
            shell(f"{cmd} delete {key}" if value == "null" else f"{cmd} put {key} {value}")
        if old:
            shell(f"cmd package set-home-activity {target} {old}")
        else:
            shell(f"cmd role clear-role-holders {target} {ROLE}")
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial", help="Already connected PS4 ADB serial")
    parser.add_argument("--apply", action="store_true", help="Persist Home after launch checks")
    parser.add_argument("--offline", action="store_true",
                        help="Finish ENG provisioning and retire competing onboarding HOME entries")
    args = parser.parse_args()

    def shell(command):
        disks = subprocess.check_output(["lsblk", "-dn", "-o", "MODEL"], text=True)
        require("MX500" not in disks, "SSD is attached to this host")
        return subprocess.check_output(["adb", "-s", args.serial, "shell", command],
                                       text=True, timeout=35).strip()

    select_home(shell, offline=args.offline, apply=args.apply)


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error)) from error
