# veux Linux

Mainline Linux development sources for Xiaomi Redmi Note 11 Pro 5G
(`veux`, Qualcomm SM6375 / Snapdragon 695), based on Linux 7.3.

**This project was developed heavily using AI, including OpenAI Codex.**
AI tools contributed substantially to the code, kernel patches, hardware
investigation, debugging and documentation, under the owner's direction.
AI-generated changes may contain mistakes; hardware verification is incomplete.

This repository contains the [kernel patch series](patches/README.md), the
captured kernel configuration in `configs/veux.config`, initramfs sources,
and postmarketOS package recipes. Local worklogs, device dumps, firmware,
compiled modules and boot images are excluded.

## Status

Results refer to the development phone and its configured rootfs. They do not
mean every feature is enabled by a fresh minimal installation.

| Component | Status | Limits / remaining work |
|---|---|---|
| Boot / systemd | Working | microSD root; experimental installation |
| Display / Plasma Mobile | Working | Verified on the development phone |
| Touchscreen | Working | Goodix GT9896; full multitouch and resume coverage pending |
| GPU | Working on the tested device | Accelerated Plasma and Vulkan, with six operating points from 266 to 840 MHz on speed bin 177 |
| Hardware video (Venus) | Experimental | Requires Veux firmware. Codec compatibility and performance need device testing with this build. |
| USB | Working | Serial console and USB networking; host/OTG unverified |
| microSD | Working | Root filesystem boots from partition 2 |
| Internal UFS | Partial | Not an installation target; reliable access unverified |
| Battery | Working | Capacity, voltage, current, temperature and UPower telemetry |
| Charging | Partial | Standard fixed USB-PD reached 9 V/2 A (18 W contract); Xiaomi 67 W HyperCharge unsupported |
| Wi-Fi | Working | Association and internet observed; startup/recovery needs wider testing |
| Modem / SIM | Working with one SIM | Second SIM untested: its position shares the microSD slot used by the rootfs |
| Calls | Working signalling | User confirms calls work; call audio integration remains unfinished |
| SMS | Working | User confirmed; tested with one SIM |
| Cellular data | Unverified | End-to-end data connection not confirmed |
| Speaker output | Working | Stereo AW88261 speaker playback confirmed; earpiece and call routes unverified |
| Earpiece / microphones | Unfinished | Capture and call routing not verified |
| Power / volume buttons | Regression reported | Volume buttons currently unresponsive on the latest build; older event captures do not verify this kernel |
| CPU frequency / temperature | Partial | Source support present; complete thermal/throttling validation pending |
| Cameras | Not working | Main sensor ID read times out; no capture |
| Haptics | Working | Continuous FF_RUMBLE confirmed on device; one-second cap; no RAM/streamed effects |
| Bluetooth | Unverified | Pairing and audio path not tested |
| GNSS | Experimental | Modem NMEA and intermittent fixes observed, but reported positions are inconsistent and accuracy is unverified; `agps-msb` setup fails |
| Motion / light / proximity sensors | Unverified | Drivers and userspace integration pending |
| IR blaster | Transmission verified | The SPI driver exposed `/dev/lirc0` and the LED emitted during an `ir-ctl` send on the development phone. Appliance response still needs a test. |
| Fingerprint | Experimental | Optional FPC1542 packages provide enrollment, verification, and Plasma Mobile integration for one finger. See the [fingerprint guide](docs/fingerprint.md). |
| NFC | Unverified | Mainline operation needs confirmation |

## Known bugs

- The development phone (GPU speed bin 177) reached all six operating points.
  A five-minute Vulkan run held 840 MHz without a reset, and manual thermal
  cooling states capped and restored the clock. Other speed bins keep the
  266 MHz operating point. The GX voltage floor is fixed, and extended
  suspend/resume and stress testing are pending.
- Camera capture does not work.
- Venus runs at a fixed 133 MHz for now. It requires the Veux firmware set
  described in the [boot guide](docs/boot-guide.md#5-package-linux-boot-images).
- GNSS sometimes reports a 2D/3D fix, then loses it or reports a position far
  from the expected area. Assisted GPS MSB setup fails on the tested setup;
  reliable positioning is unverified. Do not rely on this for navigation. See
  the GNSS note in the [boot guide](docs/boot-guide.md).
- The volume buttons are reported unresponsive on the latest build. An older
  `evtest` capture showed correct key events, but the current input path has not
  been rechecked.
- Call audio, microphone capture, earpiece routing and full fast charging are
  unfinished. Cellular data is not verified end to end.
- Only one SIM has been tested. The second SIM position shares the microSD
  slot, which is occupied by the Linux root filesystem, so dual-SIM operation
  cannot be tested with the current storage setup.

## Installation guide

See [the boot guide](docs/boot-guide.md) for prerequisites, kernel preparation,
microSD rootfs creation, boot image packaging, slot-A flashing and rollback.
Build the boot images locally from the kernel build and the pmbootstrap rootfs.
The generated images still need a hardware boot test.

## Kernel sources

Use the exact Linux release archive identified in the patch documentation.
`tools/prepare-kernel.py` verifies it and applies `patches/series`; `build.sh`
builds the kernel, DTB and modules using the captured configuration.

The [boot guide](docs/boot-guide.md) covers staging the minimal rootfs packages,
installing directly to microSD with `pmbootstrap install --disk`, packaging
images with `tools/package-boot.py`, and flashing slot A. Full-feature recipes
that refer to firmware or module bundles still require those inputs locally.

## Credits and AI involvement

**This project has been developed heavily with AI tools, including OpenAI
Codex, under the repository owner's direction.** AI tools contributed source
changes, investigation, debugging, build tooling and documentation. The owner
provides the hardware, directs development and performs device tests.

The project builds on Linux and work by its upstream maintainers, Qualcomm,
Xiaomi and the postmarketOS community. Device wiring was compared with captured
stock Android device-tree data and Qualcomm/Xiaomi downstream kernel sources.
Original copyright, authorship and SPDX notices are retained in the source.
The downstream Android port is not included.

See [LICENSE](LICENSE) and the [licensing and provenance review](LICENSING.md).
**Our original code, scripts and documentation use GPL-2.0-only.** Imported
source retains its existing license and attribution. GPL, MIT and
BSD license texts are included under `LICENSES/`. Firmware is not included or
licensed by this repository; redistribution rights for external firmware and
generated binary images remain unverified.
