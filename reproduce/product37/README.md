# Product 37 launcher candidate

Use the [replay wrapper](../README.md) with argument `37`.
For a manual build, apply [apply.sh](apply.sh) to the AOSP root directly
after [Product 36](../product36/apply.sh) and before board staging.
The expected frameworks/base tree is `e84cf6721948e840c5a832006cbf0cfb87cbdf76`.

The [Shell patch](../../patches/android17/ruby-37-launch.patch) maps
Ruby's synchronous desktop launch transaction 19 to cp2a transaction 17.
The generated stub still decodes the parcel and checks task permissions.
Recheck both method tables before changing the launcher or Android base.
Ruby's moveToDesktop uses 15 while cp2a uses 14. Code 15 already has
a different meaning on cp2a. This patch deliberately leaves it alone.

Android rejected a standalone APK upgrade because SystemUI is persistent.
Use a verified system image for the physical test.

## Console test

Confirm the SSD is in the PS4 and use the operator's authorized ADB target.
Compare the **active** APK hash to the candidate. An installed update may
override the system partition without changing vbmeta.

```bash
adb -s "$PS4_SERIAL" shell 'pm path com.android.systemui'
adb -s "$PS4_SERIAL" shell 'sha256sum "$(pm path com.android.systemui | head -1 | cut -d: -f2-)"'
adb -s "$PS4_SERIAL" shell 'am get-current-user'
```

Open Settings from the drawer with the mouse. Confirm that a visible,
focused window opens. Repeat with Clock. Close each and reopen it, test
the keyboard, then switch between both using Recents. Check the focus
and crash logs after each action.

```bash
adb -s "$PS4_SERIAL" shell 'dumpsys window displays | grep -E "mCurrentFocus|mFocusedApp"'
adb -s "$PS4_SERIAL" logcat -b crash -d -t 30
```

A successful direct ADB launch alone does not pass this test. Record
the physical result in the [handoff](../../docs/HANDOFF.md).
