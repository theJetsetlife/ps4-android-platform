# Collect Android boot logs from your PS4

**R5 release users** should use the [multicast capture instructions](../FLASHING-README.md#capture-kernel-logs).
The standard release uses authenticated ADB, silent HDMI and multicast
netconsole. The private unicast tester workflow below requires a custom build.

This guide is for a tester who has a PS4 and wants to help find a fault. You
don't need to know anything about this project. You will install a test
version of Android on a spare SSD, start it on your PS4 and run one script on
your PC. The script collects the logs into one file, and you send that file
to the maintainer.

Every command shows where it runs:

- **PC:** run it in a terminal on your Linux PC. The commands work in the
  Fish shell; type `fish` first if your terminal uses another shell.
- **PS4:** do it on the console with the controller.

Expect about an hour the first time, most of it spent writing the SSD.

## Before you start: what this test image does

- **Anyone on your home network can control the test system.** To make log
  collection possible without keys, the test image accepts ADB (Android's
  debug connection, TCP port 5555) from any computer on your network, with
  full administrator (root) rights and no password. Only use it on a home
  network you trust. Never forward port 5555 or UDP port 6666 on your router.
  Power the PS4 off when you are not testing.
- **The logs stay on your hardware until you send them.** Nothing is uploaded
  anywhere. The console keeps the logs of up to 10 boots on the test SSD, and
  the script writes everything to one archive on your PC.
- **The logs describe your hardware and network.** They include the PS4's
  model and serial numbers, its network addresses, and the Android system
  logs. Don't sign in to a Google account on the test system, so that no
  account details end up in the logs.
- **Your PS4's own system and games are not touched.** The test system runs
  from the external SSD. The PS4's internal drive is not written.
- **The spare SSD is erased completely.** Use one with nothing on it that you
  need.

## 1. Gather what you need

Hardware:

- Your PS4. This test is for a console with the "Belize" southbridge chip.
  Tell the maintainer your exact model number (on the label at the back, for
  example `CUH-1215A`) and firmware version (on the PS4: **Settings → System
  → System Information**). The maintainer confirms that the model and firmware
  are suitable before you start.
- The homebrew enabler the maintainer named for your firmware. It must be
  able to receive ELF payloads on port 9021.
- A spare SATA SSD (64 GB or larger) and a USB-to-SATA adapter or enclosure.
- An Ethernet cable for the PS4 and one for the PC, both plugged into the same
  router. Wi-Fi is not used for this test.
- A TV or monitor on the PS4's HDMI port.

Software on the PC (Linux), one line for your distribution:

```fish
# PC: Arch / Manjaro / CachyOS
sudo pacman -S --needed android-tools python fish tar zstd openbsd-netcat
# PC: Debian / Ubuntu / Mint
sudo apt install adb python3 fish tar zstd netcat-openbsd
# PC: Fedora
sudo dnf install android-tools python3 fish tar zstd nmap-ncat
```

Check that the tools are there:

```fish
# PC
adb version; python3 --version; fish --version
```

## 2. Give the PS4 and the PC fixed addresses

The logs are sent to a fixed address that gets built into the test payload, so
neither machine may change its address between tests.

1. **PS4:** connect it with the Ethernet cable and open **Settings → Network
   → View Connection Status**. Note the **IP Address**.
2. **PC:** find the name of your wired network interface. It's the one with an
   address in the same range as the PS4 (for example `enp3s0` or `eth0`):

   ```fish
   # PC
   ip -brief -4 address
   ```

3. In your router's settings, reserve both current addresses for these two
   devices ("DHCP reservation" or "static lease"). Every router does this
   differently; search for your router model plus "DHCP reservation".

In the rest of this guide, replace:

| Placeholder | What to put there |
| --- | --- |
| `PS4_IP` | The PS4's address from step 1, for example `192.168.1.50` |
| `PC_INTERFACE` | Your PC's wired interface from step 2, for example `enp3s0` |

## 3. Send the maintainer your PC's netconsole address

Netconsole is how the PS4's kernel sends its messages to your PC while it
starts, even if Android never gets far enough to save anything. The payload
needs your PC's address built in.

Save the script you got from the maintainer, `ps4-collect-logs.fish`, in your
home folder, then:

```fish
# PC
cd ~
chmod +x ps4-collect-logs.fish
./ps4-collect-logs.fish target PC_INTERFACE
```

It prints one line like `6666@192.168.1.20/aa:bb:cc:dd:ee:ff`. Send that line
to the maintainer together with your PS4 model number and firmware version.

Then let the PS4's messages in through your PC's firewall, on the wired
interface only. Use whichever line matches your firewall (most desktop Linux
installs use one of these, or none):

```fish
# PC: ufw (Ubuntu, Mint)
sudo ufw allow in on PC_INTERFACE to any port 6666 proto udp
# PC: firewalld (Fedora)
sudo firewall-cmd --add-port=6666/udp
```

## 4. Check the files from the maintainer

You'll receive:

- the SSD image, as `ps4-android17-cp2a-eng.raw.zst.part00`, `.part01` and so
  on, plus `ps4-android17-cp2a-eng.raw.zst.sha256`
- `flash_ps4_ssd.py`, which writes the image to the SSD
- `googlebook-loader.elf` and `googlebook-loader.elf.sha256`, the payload that
  starts Android, built for your PC's address
- `ps4-collect-logs.fish`, which you already have

Put them all in one folder, then check the payload:

```fish
# PC
cd ~/ps4-test       # the folder with the files
sha256sum -c googlebook-loader.elf.sha256
```

It must print `googlebook-loader.elf: OK`. The flasher checks the image itself.

## 5. Write the image to the SSD

1. **PC:** connect the spare SSD with the USB adapter.
2. Run the flasher and follow its prompts:

   ```fish
   # PC
   cd ~/ps4-test
   sudo python3 flash_ps4_ssd.py ps4-android17-cp2a-eng.raw.zst.part00
   ```

3. When it lists drives, **choose the spare SSD**. Check the size and model
   carefully. The drive you choose is erased completely. Accept the suggested
   `userdata` size unless the maintainer told you otherwise.
4. Wait for it to finish and verify the image, then eject the SSD:

   ```fish
   # PC: replace sdX with the drive the flasher used
   sudo eject /dev/sdX
   ```

## 6. Run a test

Each test is one PS4 boot. Do the steps in this order: the script on the PC
must already be running when the PS4 starts Android.

1. **PS4:** start the console normally. Plug the SSD (with its adapter) into a
   USB port on the PS4.
2. **PS4:** start the homebrew enabler the maintainer named, and wait until it
   says it's ready to receive payloads.
3. **PC:** start the capture and leave the window open:

   ```fish
   # PC
   cd ~
   ./ps4-collect-logs.fish capture PS4_IP
   ```

   It says `Recording netconsole` and `Now start the PS4 and send the payload`.
4. **PC:** in a second terminal, send the payload:

   ```fish
   # PC
   cd ~/ps4-test
   nc -q0 PS4_IP 9021 < googlebook-loader.elf
   ```

   On Fedora's `ncat`, use `ncat --send-only PS4_IP 9021 < googlebook-loader.elf`.
   On some systems `nc` doesn't know `-q0`; use `nc -N PS4_IP 9021 < googlebook-loader.elf` there.
5. **PS4:** the screen shows `Googlebook:` messages, goes dark, shows lines of
   white text, and then Android starts. The first start is slow: 10 minutes or
   more is normal.
6. **PC:** when the capture window says `ADB connected`, use the PS4 the way
   the maintainer asked, until the fault happens.
7. **PC:** press **Enter** in the capture window. It collects the logs and
   prints the name of the archive, for example
   `~/ps4-logs/ps4-logs-20270102-191500.tar.gz`.
8. Send that file to the maintainer by email, a file-sharing link, or however
   you agreed.

### If the PS4 freezes or the screen stays black

That's exactly the case these logs are for. The console has been saving its
logs to the SSD every few seconds, and the PC has been recording netconsole.

1. Leave the capture window open. Don't press Enter yet.
2. If there is text on the TV, take a clear photo of the whole screen. Send it
   along with the archive.
3. **PS4:** wait one minute, then hold the power button until the console turns
   off (about 7 seconds).
4. **PS4:** start it again, start the homebrew enabler, and send the payload
   again exactly as in step 4.
5. **PC:** when the capture window says `ADB connected`, press **Enter**. The
   archive contains the frozen boot and the new one.

### If the capture window never says `ADB connected`

Read the logs straight from the SSD instead:

1. **PC:** press **Ctrl+C** in the capture window. What it recorded is kept.
2. **PS4:** hold the power button until the console turns off, then move the
   SSD to the PC.
3. **PC:** run this. It copies the logs from the SSD, adds the netconsole
   recording of your last capture and makes one archive:

   ```fish
   # PC
   cd ~
   ./ps4-collect-logs.fish ssd
   ```

4. Send that archive to the maintainer. Eject the SSD before you unplug it.

### If a recovery menu appears instead of Android

If Android has never finished starting since you wrote the SSD, the console
gives up after seven starts and opens a recovery menu. The logs are still on
the SSD. Read them with the `ssd` command above first, because the next step
erases them. Then write the image again (step 5) to get seven new starts.

## 7. When you're done

- **PS4:** unplug the SSD when you finish testing. The PS4 starts its own
  system normally without it.
- **PC:** remove the firewall rule from step 3 if you added one:

  ```fish
  # PC: ufw
  sudo ufw delete allow in on PC_INTERFACE to any port 6666 proto udp
  # PC: firewalld (the rule above lasts only until the next restart anyway)
  sudo firewall-cmd --remove-port=6666/udp
  ```

## Troubleshooting

| What you see | What to do |
| --- | --- |
| `cannot listen on UDP port 6666` | Another capture is still running. Stop it with **Ctrl+C** in its window, or close that terminal, then start again. |
| `Waiting for the console's ADB` never finishes, and the netconsole byte count stays at 0 | The PS4's messages aren't reaching the PC. Check that both are wired to the same router, that the PC still has the address you sent the maintainer (`ip -brief -4 address`), and the firewall rule from step 3. |
| The netconsole count grows but ADB never connects | Android didn't get as far as starting its network service. Wait 5 minutes (15 on the first start), then follow [If the PS4 freezes](#if-the-ps4-freezes-or-the-screen-stays-black). |
| `no test SSD found` | Connect the SSD to the PC with its adapter, wait a few seconds and run the command again. |
| `the SSD has no saved boot logs` | Android stopped before it could save anything. Send the maintainer `netconsole.log` from the newest `~/ps4-logs/run-…` folder. |
| `the console asks for an ADB key` | The SSD doesn't have the test image. Flash it again from step 5 and check that you used the files from the maintainer. |
| `nc: connection refused` when sending the payload | The homebrew enabler isn't ready, or doesn't accept payloads on port 9021. Restart it on the PS4, or ask the maintainer which one to use. |
| The PS4 shows the payload's `Googlebook:` messages and then stops with a `STOP` message | Take a photo of the screen and send it with the netconsole log. The message names the reason. |
| `adb: command not found` or `python3: command not found` | Install the PC software from step 1. |
| `PS4_IP` changed | Reserve the address in the router (step 2) and tell the maintainer if the PC's address changed. |

## What's in the archive

| Path in the archive | Contents |
| --- | --- |
| `netconsole.log` | Kernel messages sent over the network from the very start of each boot, including boots that never reached Android |
| `device-bootlog/boot-NNNN/`, or `ssd-bootlog/boot-NNNN/` when read from the SSD | One folder per boot (newest has the highest number), saved on the console while it ran: `kernel.log`, `logcat.txt*` (all Android log buffers), `southbridge.txt`, `getprop.txt`, `services.txt`, `network.txt`, `interrupts*.txt`, `pci-devices.txt`, `cmdline.txt`, `bootconfig.txt`, `build.txt`, `kernel-version.txt`, `collector.txt`, `tombstones/` (crash reports), and `network-stuck.txt` if the console's network commands hung |
| `tombstones/`, `pstore/` | The console's crash reports, and any kernel crash record kept over a restart |
| `live/` | The console's state when you pressed Enter: properties, kernel log, all logs, PCI devices and drivers, services, network, processes |
| `capture-info.txt` | When the capture ran and which console address it used |

## For the image maintainer

This section is for whoever builds the image and payload. A tester doesn't need it.

**Kernel.** Send only an image with kernel `#36` or later. Earlier 7.3 kernels
can lock up all networking, ADB included, once a Wi-Fi card is found
([details](WIFI-BRINGUP.md#two-kernel-faults-december-28-2026)).

**Image.** The `eng` product (`lunch ps4_android-cp2a-eng`) selects
unauthenticated network ADB by default: `ro.adb.secure=0`,
`service.adb.tcp.port=5555` and `persist.adb.tcp.port=5555`. It also
installs the boot log collector from
[`device/sony/ps4/bootlog`](../device/sony/ps4/bootlog/ps4-bootlog.sh), and
the boot image command line carries `loglevel=8`. `userdebug` behaves the
same. `user` keeps `ro.adb.secure=1` and `loglevel=7`, installs no collector,
and rejects `PS4_ADB_AUTH_REQUIRED=false`. Build, package and verify as in
[the netconsole + ADB guide](NETCONSOLE-ADB.md#private-engineering-image-without-host-key-authentication),
leaving `PS4_ADB_KEYS` unset. AVB signing, OTA and the slot layout are unchanged.

Leave `PS4_KERNEL_LOG_ON_TV` unset to keep [HDMI silent](../BUILDING.md#kernel-messages-on-the-tv).
Use netconsole and GBLOG for diagnostics.

**Payload.** Build it with the line the tester sent from step 3:

```fish
# Maintainer's PC
make -C payload/googlebook-loader-elf clean
make -C payload/googlebook-loader-elf PS4_PAYLOAD_SDK=REPLACE_WITH_PS4_PAYLOAD_SDK \
    NETCONSOLE=6666@REPLACE_WITH_TESTER_PC_IP/REPLACE_WITH_TESTER_PC_MAC
```

The payload adds `netconsole=6665@<console IPv4>/eth0,<that line>` and a
static `ip=<console IPv4>::0.0.0.0:<netmask>::eth0:off`, both from the address
Orbis holds when the payload runs. `eth0` is the PS4's wired port on every
southbridge. The static address is what lets ADB answer before the
framework's network stack starts. A payload built with an explicit empty `NETCONSOLE=`
passes neither argument, so early ADB also needs the netconsole build. Send
the tester `build/googlebook-loader.elf`, its `.sha256`, the image parts with
their `.sha256`, `tools/flash_ps4_ssd.py` and
[`tools/tester/ps4-collect-logs.fish`](../tools/tester/ps4-collect-logs.fish).
Don't commit tester addresses.

**When things start.** `ps4-bootlog.rc` mounts the GBLOG partition on
`/mnt/ps4-bootlog` and starts the collector in `post-fs`, before `/data` is
mounted. It starts `adbd` in `post-fs-data`: `adbd` is an updatable APEX
service, and init holds its start until the APEX configs are loaded. Neither
waits for the framework. The collector streams `dmesg -w` and `logcat -b all`
to the boot folder, refreshes the snapshots every 30 s and runs `sync` every
5 s. It keeps up to 10 boot folders, and never deletes the boot before the
current one.

**Why the logs aren't on `/data`.** Until a slot has finished one boot, vold
undoes everything an unfinished boot wrote to `/data`, which would delete the
logs of every boot that hung. `package_ps4.py` formats GBLOG (256 MiB, ext4)
in `eng` and `userdebug` images and leaves it empty in `user` images. Flashing
an image erases it.

**ADB without the framework.** netd deletes the kernel's default routing rules
when it starts, so nothing on the payload's static address could answer until
the framework sets up Ethernet. The collector adds one rule at priority 0,
which netd leaves alone: `from <console IPv4> lookup main`. If a driver never
releases the kernel's network lock, `ip` can't return. The collector then keeps
saving the other logs and writes `network-stuck.txt`.

**Southbridge comparison.** `southbridge.txt` lists the payload's
`androidboot.ps4.southbridge`, the kernel's detection lines
(`x86_ps4_early_setup: southbridge …`, chip revision, SATA PHY init), and for
each Sony (vendor `104d`) PCI function its ID, IRQ, bound driver (or
`NO DRIVER BOUND`) and every kernel line naming it. The bound driver comes
from `/proc/bus/pci/devices`, which has its own SELinux label for this
purpose. The kernel has no `CONFIG_DYNAMIC_DEBUG`, so a probe that succeeds
silently shows up only as its bound driver. Diff a Belize `southbridge.txt`
against an Aeolia one.

**SELinux** stays enforcing. The collector runs in `ps4_bootlog`
([policy](../device/sony/ps4/sepolicy_private/ps4_bootlog.te)), whose rules are
compiled only into `eng` and `userdebug`. pstore is the one input it can't
read: AOSP's `coredomain.te` neverallow limits pstore to a fixed list of
domains, so the capture script copies it over `adb root` instead. On a PS4 a
cold power cycle goes through Orbis and loses RAM, so pstore can hold
anything only after a kexec reboot, and the prebuilt kernel's command line
reserves no ramoops region.
