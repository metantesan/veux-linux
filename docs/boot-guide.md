# Booting mainline Linux on Xiaomi veux

This guide builds mainline Linux boot images for slot A and prepares a
systemd rootfs on microSD. The default profile starts USB serial and SSH
for the first boot. DRM display output and GPU-accelerated Plasma Mobile
work on the configured development phone. See [desktop options](#8-desktop-and-other-hardware)
for the requirements to add a graphical session. Use this guide for the
**Xiaomi Redmi Note 11 Pro 5G, codename `veux`, SM6375**.

The maintainer's phone dual-boots mainline Linux from **slot A** with a
microSD root filesystem and the original **Xiaomi HyperOS 1 from slot B**.
See [switching between Linux and Android](#switch-between-linux-and-android)
for the fastboot commands once both slots are working on your phone.

All host commands below run from the **root of this repository** unless a
command explicitly says it runs on the phone. Keep that terminal in this
directory. No command in the provided build tools flashes the phone.

## 1. What you need to build

**You do not need to dump the phone's kernel or extract its kernel config.**
Build mainline Linux on your PC from the pinned source archive and the
`configs/veux.config` file already in this repository. The first build seeds
`work/build/.config` from that file, then builds the kernel and device tree.
The packager reads the built files and the local pmbootstrap rootfs.
You can run these build steps with the phone disconnected.

- A Linux PC, a reliable USB data cable, a microSD card and card reader.
- Python 3.12 or newer, Git, GNU make, LLVM/Clang/LLD with AArch64 support,
  flex, bison, bc, pkg-config, OpenSSL and ELF development headers, tar/xz,
  `dtc`, `fdtget`, `fdtput`, `lz4`, `readelf` (binutils), Android platform-tools
  (`fastboot`, `adb`), kmod, and the usual host C build tools. The captured
  build used Clang 23.1.4.
- pmbootstrap; commands were inspected with version 3.12.1. See its
  [official installation instructions](https://docs.postmarketos.org/pmbootstrap/installation.html).
  The systemd-capable pmaports checkout below requires pmbootstrap >= 3.11.0.
- The exact `linux-7.3.tar.xz` archive. The source inside reports the kernel
  version as `7.3.0`. Its SHA-256 is
  `87363c24f10e06321eb362765521094e94471f6bff8bce2d6b3e40f39f004953`.
  [Download from kernel.org](https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-7.3.tar.xz)

The build and packaging steps generate `boot.img`, `vendor_boot.img`,
`dtbo.img`, and `sm6375-xiaomi-veux.dtb` locally. The packager takes its kernel
and DTB from your build and copies three early boot programs and libraries
from the AArch64 pmbootstrap rootfs you prepare below. It does not need a
maintainer image or a phone dump. See [the flashing prerequisites](#6-flash-slot-a)
for preparing an Android recovery path.

Place the kernel archive at `inputs/linux-7.3.tar.xz`. The minimal packaging
command uses no external firmware. GPU, ADSP, IPA, and other features that
need firmware may be unavailable unless you supply the matching files locally.

## 2. Prepare the source and build

```sh
python3 tools/prepare-kernel.py inputs/linux-7.3.tar.xz
JOBS=8 bash build.sh
```

The preparation tool checks the archive hash before unpacking or applying
`patches/series` into `work/linux`. Other releases, including `7.3.1` and
later, fail that check. It refuses to overwrite an existing source tree.
The build uses `work/build`, seeds it with `configs/veux.config` on the first
run, resolves the configuration, and builds the kernel, board DTB and modules.
Change `JOBS` to suit the PC. Keep substantial free disk space for a complete
kernel source/build tree and the pmbootstrap chroots.

Expected outputs:

```text
work/build/arch/arm64/boot/Image
work/build/arch/arm64/boot/dts/qcom/sm6375-xiaomi-veux.dtb
work/build/include/config/kernel.release
work/build/modules.builtin
work/build/modules.builtin.modinfo
```

Read the actual release with:

```sh
cat work/build/include/config/kernel.release
```

The release must also match any separately built loadable modules. The minimal
rootfs below packages the built-in driver metadata only. Although `build.sh`
builds modules, they are not automatically installed or loaded in that profile.
Do not substitute modules built for another release.

## 3. Prepare isolated minimal rootfs packages

Use a separate pmaports checkout and pmbootstrap work directory. This avoids
overwriting an existing device configuration, chroots or local signing keys.

```sh
git clone https://gitlab.postmarketos.org/postmarketOS/pmaports.git work/pmaports
git -C work/pmaports checkout f3f926903c1be144b0f92e1a8f3b88383911ad80
python3 tools/stage-minimal-rootfs.py --aports work/pmaports --build work/build
```

The staging tool supplies the locally built kernel/config/DTB and module
metadata, then calculates APK source checksums. It creates a minimal device
recipe in that checkout. This minimal recipe omits the full device template's
mandatory radio, firmware, audio and USB-PD packages and their startup hooks.
It requires only the kernel, base OS, OpenSSH, agetty, unudhcpd and kmod.
The full templates under `pmaports/` are preserved for later integration.
For the optional FPC1542 backend and Plasma integration, follow the
[fingerprint package guide](fingerprint.md).

To include USB-PD, AW8624 feedback, and/or modem GNSS support in this staged
image, repeat `--extra-package` for each package:

```sh
python3 tools/stage-minimal-rootfs.py --aports work/pmaports --build work/build \
    --extra-package veux-usbc-pd \
    --extra-package veux-aw8624-feedbackd \
    --extra-package veux-gps
```

The USB-PD option packages `tcpm`, `tcpci` and `tcpci_rt1711h` from that kernel
build and rejects modules with a mismatched release. The haptics option adds
the AW8624 udev rule and places the development account named `user` in the
`input` group. If you selected a different account, add it to `input` after
installation from that account's shell with `sudo addgroup "$USER" input`.
Plasma/feedbackd itself is still a separate desktop dependency.

The `veux-gps` package enables raw GPS/NMEA reporting through ModemManager.
GNSS fixes have appeared on-device, but they have also disappeared or reported
inconsistent positions; assisted GPS MSB setup fails on the tested modem. Treat
location as experimental and unverified for accuracy. This package does not
provide modem firmware or fix the modem's assistance-data path.

Define this shell function in the same terminal:

```sh
pmb() {
    pmbootstrap -c "$PWD/work/pmbootstrap-systemd.cfg" \
        -w "$PWD/work/pmbootstrap" -p "$PWD/work/pmaports" "$@"
}
pmb init
```

During initialization select the edge channel, vendor `xiaomi`, device
`veux-mainline`, and service manager `systemd`. Use `none` for the minimal
USB-and-SSH profile in these commands. See [desktop options](#8-desktop-and-other-hardware)
if you want a graphical session. Choose your own username, timezone, and
locale, and use that username in the SSH examples below.

Set/check the essential settings and build:

```sh
pmb config device xiaomi-veux-mainline
pmb config service_manager systemd
pmb config ui none
pmb config extra_packages openssh,agetty,unudhcpd,iproute2,kmod
pmb config ssh_keys True
pmb build linux-xiaomi-veux-mainline device-xiaomi-veux-mainline
```

Enter host sudo and phone account passwords interactively when prompted; do
not put passwords in commands. `ssh_keys=True` uses the host keys selected by
pmbootstrap; check the prompts if you want a particular public key installed.
Do not install `veux-development-sudo` for this minimal profile: that optional
package gives every phone user passwordless sudo.

Package download availability and the upstream repositories can change. The
rootfs steps above are a prepared workflow, not a completed clean-machine
installation test of this public repository. If a package fails, inspect
`pmb log` before proceeding. Do not flash a phone with an unfinished rootfs.

## 4. Write the removable microSD

The initramfs expects an **unencrypted ext4 root on partition 2 of an MMC
device**, with `/usr/lib/systemd/systemd` or `/sbin/init` present. Let
pmbootstrap create the normal two-partition layout. Do not use
`--single-partition`, full-disk encryption, or an internal-UFS installation.

Identify the removable card by model, size and transport:

```sh
lsblk -o NAME,PATH,SIZE,MODEL,TRAN,MOUNTPOINTS
```

On the development PC the card is `/dev/mmcblk0`. This name is **not universal**;
confirm it on your own PC. Use the whole disk, not `/dev/mmcblk0p1` or `p2`.
Unmount any card partitions shown as mounted before continuing; for example,
run `sudo umount /dev/mmcblk0p1` and `sudo umount /dev/mmcblk0p2` if those
partitions are mounted. Do not unmount unrelated disks.

**The next command erases and repartitions the selected card.** With the
confirmed removable card at `/dev/mmcblk0`, build the rootfs and install it
directly using the systemd configuration prepared above:

```sh
pmbootstrap -c "$PWD/work/pmbootstrap-systemd.cfg" \
    -w "$PWD/work/pmbootstrap" -p "$PWD/work/pmaports" \
    install --disk /dev/mmcblk0 --no-recommends --filesystem ext4
sync
lsblk -f /dev/mmcblk0
```

In the terminal where you defined `pmb`, the equivalent shorter command is:

```sh
pmb install --disk /dev/mmcblk0 --no-recommends --filesystem ext4
```

pmbootstrap handles partitioning, formatting and installing the rootfs. There
is no separate `dd` step with this method. It may request host sudo and the
phone account password interactively. Confirm that the finished card has a
second partition containing the ext4 root, then eject it cleanly and insert
it into the phone. Installing the card does not flash the phone's kernel;
continue with the boot-image steps below.

If you already have a separate systemd pmbootstrap profile outside this repo,
the same operation has this form (replace the config path):

```sh
pmbootstrap -c /path/to/pmbootstrap-systemd.cfg install --disk /dev/mmcblk0
```

That existing config must already select the correct device, kernel, systemd
and package inputs. Keep its APK cache if desired; avoid sharing built-package
repositories with different signing keys. Do not accidentally use the default
pmbootstrap profile or a downstream device profile.

For an image file instead of writing the card directly, use this alternative:

```sh
pmb install --no-recommends --no-split --no-sparse --filesystem ext4
mkdir -p out/rootfs
pmb export --no-install "$PWD/out/rootfs"
```

This alternative only creates/exports an image; it does not install the card.
The direct `--disk` method above is the recommended path in this guide.

## 5. Package Linux boot images

Use the AArch64 rootfs chroot left by `pmb install`. With the work directory
from section 3, its path is `work/pmbootstrap/chroot_rootfs_xiaomi-veux-mainline`.
To build the images before writing a card, run `pmb install --no-recommends
--no-image` to populate that chroot without creating or writing a disk image.

```sh
python3 tools/package-boot.py --build work/build \
    --rootfs work/pmbootstrap/chroot_rootfs_xiaomi-veux-mainline \
    --output out/boot
(cd out/boot && sha256sum -c SHA256SUMS)
```

This produces `boot.img`, `vendor_boot.img`, `dtbo.img`, the packaged DTB,
`SHA256SUMS`, and a manifest. `boot.img` uses the locally built kernel, the
scripts under `initramfs/`, and BusyBox, musl, and `unudhcpd` from the generated
rootfs. `vendor_boot.img` uses the packaged DTB and an empty vendor ramdisk.
The tool compiles the ordered no-op overlays from `dtbo/` and sets the board
selection and ramoops values used by the development images. Only the three
`.img` files are flashed. The packaged DTB is already inside `vendor_boot.img`.

For optional early firmware, add `--firmware-dir inputs/firmware` to the
packaging command. Use the same `qcom/` layout as `/lib/firmware`. For GPU,
audio, and modem support, the tool includes `qcom/a630_sqe.fw` and the supplied
`a615_zap`, `adsp`, and `ipa_fws` `.mdt`, `.elf`, and `.bNN` files under
`qcom/xiaomi/veux/`. Use
matching firmware from your own local sources and keep complete split sets
together. This option does not download firmware or copy the rest of the rootfs.

To enable experimental Venus video, add the complete Veux firmware set from
your own stock firmware to `inputs/firmware/qcom/xiaomi/veux/`: `venus.mdt`,
`venus.b00` through `venus.b10`, and `venus.b19`. Run the same command with
`--firmware-dir inputs/firmware` and a new output directory. With all files
present, the packager includes them in the initramfs and enables the Venus
node in `vendor_boot.img`. Without the set, the default images keep Venus
disabled. Use a fresh build directory, or enable `CONFIG_V4L_MEM2MEM_DRIVERS=y`
and `CONFIG_VIDEO_QCOM_VENUS=y` in an existing build before packaging.

After booting the matching images, check `dmesg` for Venus firmware and HFI
initialization and use `v4l2-ctl --list-devices` to find the decoder. This
configuration uses a fixed 133 MHz operating point. Decode and encode support
on these images still need device testing.

The packager refuses to overwrite an existing output directory. Choose
another `--output` path for subsequent builds. This locally generated image
path has not been boot-tested on a phone. Keep a working slot-B fallback
before attempting the installation below.

## 6. Flash slot A

Before flashing, confirm that your bootloader is already unlocked and that
your phone can boot Android from slot B. Back up your personal data. Bootloader
unlocking can erase user data and is outside this guide.

If USB debugging is already enabled in your running Android installation,
this read-only command reports which slot that installation booted from:

```sh
adb shell getprop ro.boot.slot_suffix
```

`_b` confirms Android is running from slot B. `_a` means you are running
Android from slot A. Verify that Android actually boots from slot B before
flashing over slot A. See the [Android A/B slot documentation](https://source.android.com/docs/core/ota/ab#partition-selection-slots).

Keep a way to restore `boot_a`, `vendor_boot_a`, and `dtbo_a` before replacing
them. Use your own existing backups, or keep the matching stock fastboot ROM
if your slot A uses stock Android. Match the ROM to your model, region, and
installed Android build. These are recovery files for the partitions you will
overwrite. The build commands above use none of them.

Enter the bootloader manually using your established device method. If Android
and ADB are available, `adb reboot bootloader` is another option. Check the
connection and current slot:

```sh
fastboot devices
fastboot getvar product
fastboot getvar current-slot
```

Confirm this is your `veux` device and slot B is the preserved fallback. Only
then run these commands yourself, checking each command succeeds:

```sh
fastboot flash boot_a out/boot/boot.img
fastboot flash vendor_boot_a out/boot/vendor_boot.img
fastboot flash dtbo_a out/boot/dtbo.img
fastboot set_active a
fastboot reboot
```

Do not flash `super`, `userdata`, modem partitions or slot B. Do not use a
generic `pmbootstrap flasher flash_rootfs` command: this workflow boots the
rootfs from microSD. Do not relock the bootloader with development images.

The phone should start the kernel, create USB serial/NCM networking, wait for
the microSD root and enter systemd automatically. With the minimal `none`
profile, check USB serial and SSH for the boot result even if the screen is
blank.

## 7. Connect and confirm boot

The phone's USB address is `172.16.42.1`; the host normally receives
`172.16.42.2`. Find the host's USB interface with `ip -br link`. If DHCP did not
configure it, replace the placeholder and configure the host side:

```sh
USB_IF=REPLACE_WITH_HOST_USB_INTERFACE
sudo ip link set "$USB_IF" up
sudo ip address replace 172.16.42.2/24 dev "$USB_IF"
ssh user@172.16.42.1
```

Replace `user` with the account created by pmbootstrap. Verify the host-key
fingerprint when connecting; after an intentional reinstall, remove a stale
entry with `ssh-keygen -R 172.16.42.1` only after confirming the device identity.

Run **on the phone**:

```sh
uname -a
cat /etc/os-release
findmnt /
ip -br address
systemctl --failed
sudo journalctl -b -p warning
```

The root filesystem should be on the card. Preserve the actual kernel release
and journal when diagnosing problems. A matching kernel release and successful
SSH connection verify the minimal boot, not Wi-Fi, camera or call audio.

If SSH is unavailable but USB serial appears, open `/dev/ttyACM0` using a serial
terminal at 115200 baud. Use the actual device name reported by the host.
Only one terminal should read the serial port at a time. The initramfs keeps a
recovery shell when it cannot mount the card; inspect `/run/mainline-init.log`,
`dmesg`, `/dev/mmcblk*p2` and `/sys/kernel/debug/devices_deferred` there.

## 8. Desktop and other hardware

**Plasma Mobile works on the configured Veux development phone.** KWin runs
on the DRM display and uses the Adreno 619 through Mesa Freedreno for hardware
compositing. Vulkan has also been tested with Turnip. On the tested GPU speed
bin 177, the GPU scales from 266 to 840 MHz. Other bins keep the 266 MHz
operating point. See the [hardware status](../README.md#status) for the current
limits.

In pmbootstrap, `plasma-mobile` selects the Plasma Mobile packages and `phosh`
selects the Phosh packages. The boot images in this guide start the
`mainline-bringup.target` systemd target, so a desktop also needs a service that
starts the session. For Plasma Mobile, the existing `veux-plasma-autostart`
recipe provides that service. It expects Mesa, matching GPU firmware, and
your desktop account (`User=user` in the shipped unit). The minimal staging
command does not build that package. Phosh is available to try and remains
unverified on this mainline build.

- Wi-Fi/modem need matching device firmware, ath10k assets, QRTR,
  RMTFS/TFTP, NetworkManager/ModemManager and their service configuration.
- Stereo speaker playback uses the AW88261 route in the board DTS and the
  `veux-audio-bringup` R3 package. The package checks the kernel-notes
  fingerprint before loading its external module bundle. The module archive,
  reset helper and proprietary amplifier ACF firmware are separate inputs;
  microphone, earpiece and call routing remain unverified.
- USB-PD uses separately packaged TCPM/TCPCI modules. The board advertises
  fixed 5 V/2 A and 9 V/2 A profiles, and the SYV690 input limit follows the
  negotiated contract up to 2 A. A 9 V/2 A contract was observed on-device.
  Xiaomi 67 W HyperCharge is not implemented.
- AW8624 haptics use the `veux-aw8624-feedbackd` udev package so feedbackd can
  recognize the vibrator and the active user session can access it. Install the
  desktop's feedbackd service separately; the haptics package does not install
  Plasma.
- The IR blaster uses the built-in SPI driver. With `ir-ctl` available on the
  phone, use `sudo ir-ctl -d /dev/lirc0 --features` to check that the device
  supports transmission. To test a real remote command, point the top edge of
  the phone at the appliance and send a pulse file for its model with
  `sudo ir-ctl -d /dev/lirc0 --send=remote.raw`. LED emission was observed on
  the development phone. A response from an appliance has yet to be recorded.

The minimal staging command prepares checksummed sources for its kernel/device
packages. Optional USB-PD and haptics packages can be staged with the flags
above. Other full-profile packages may have generated firmware or module inputs
that this tool does not prepare; do not add them to `extra_packages` until
those inputs are available. Full desktop/radio/audio provisioning remains
unfinished.

## 9. Troubleshooting and rollback

| Symptom | First action |
|---|---|
| Wrong kernel archive hash | Obtain the pinned Linux archive |
| Missing BusyBox, musl or `unudhcpd` | Run `pmb install` and point `--rootfs` at the AArch64 device chroot |
| Patch fails | Use a fresh directory and exact archive; do not apply on a downstream kernel |
| APKBUILD missing local source | Use the minimal staging tool; do not select full firmware/audio templates |
| No USB device after boot | Return to fastboot; check all three slot-A images came from the same output |
| Initramfs shell / no root mount | Check the card has ext4 root on partition 2 and an init executable |
| SSH refuses connection | Check USB IP configuration, account keys and serial/journal output |
| No Plasma | Expected for UI `none`; desktop setup is separate |
| Boot loop | Stop retrying new changes and restore the verified slot-A image set |

### Switch between Linux and Android

On the maintainer's verified setup, slot A boots Linux from microSD and slot B
boots the phone's original Xiaomi HyperOS 1 installation. With both slots
already working on your phone, enter fastboot and select the slot you want to
boot. These commands select a slot and reboot using its existing images.

To boot **HyperOS 1 (slot B)**, run:

```sh
fastboot set_active b
fastboot reboot
```

To boot **Linux (slot A)**, insert the prepared microSD and run:

```sh
fastboot set_active a
fastboot reboot
```

The slot must already have a bootable installation. To restore a known-good
Linux slot A, flash its matching saved `boot.img`, `vendor_boot.img` and
`dtbo.img` to their `*_a` partitions, then select A. Keep each image set
together.

## Validation of this guide's tooling

The kernel and modules built from the pinned archive and public patch series.
Packaging with an existing pmbootstrap device rootfs passed checks of both
boot containers, their ramdisks, the embedded DTB, and all four output hashes.
The generated DTBO matched the previously booted one byte for byte. A complete
hardware boot with the new images and a fresh rootfs remains unverified.
