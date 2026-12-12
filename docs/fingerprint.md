# Fingerprint on Veux

This optional setup connects the FPC1542 reader to `fprintd` through a dedicated
libfprint TOD build. The standard system libfprint remains installed. The
Plasma package adds a Fingerprints page, a lock-screen status hint, and
haptic feedback. One Linux account can enroll one finger. Keep password
unlock available while testing this setup.

## Build the packages and boot images

Follow the [boot guide](boot-guide.md) through kernel build and pmbootstrap
initialization. Start from a fresh build directory so the kernel includes
`CONFIG_TEE_QSEECOM=y`. Use Plasma Mobile and systemd for this setup. From
the repository root, stage and build the optional packages:

```sh
python3 tools/stage-minimal-rootfs.py --aports work/pmaports --build work/build \
    --extra-package veux-fingerprint --extra-package veux-aw8624-feedbackd
pmb config ui plasma-mobile
pmb config extra_packages openssh,agetty,unudhcpd,iproute2,kmod,veux-fingerprint-plasma
pmb build linux-xiaomi-veux-mainline veux-aw8624-feedbackd veux-fingerprint device-xiaomi-veux-mainline
```

The fingerprint APKBUILD produces `veux-fingerprint` and
`veux-fingerprint-plasma` from source. Use `pmb install` as described in the
boot guide. When packaging the slot-A boot images, add `--enable-fingerprint`
to `tools/package-boot.py`. The fingerprint setup depends on Gatekeeper,
which needs RPMB on the internal UFS device. This option enables the UFS host
and PHY configured by patch 0018. Keep the Linux root filesystem on microSD and
leave the Android partitions unmounted. Keep your prior slot-A images for
rollback.

## Set up the reader

1. Supply `fpctzapp64.mdt` and `fpctzapp64.b00` through `fpctzapp64.b07`
   from the phone's own stock firmware. Place the complete signed set in
   `/lib/firmware/` on the **Linux root filesystem** with root ownership.
   The backend also needs the stock `keymaster64` app available in QSEE.
2. From the regular Linux account that will use fingerprints, run
   `sudo /usr/libexec/veux-fingerprint/provision.py "$USER"` once. This
   creates a separate Linux Gatekeeper credential through authenticated
   RPMB and stores its handle and random input in a root-only directory.
3. Open **System Settings → Fingerprint** and enroll a finger. Use the
   normal fprintd authorization prompt. Verify the enrolled finger and
   confirm a different finger is rejected before trying lock-screen unlock.
4. To show the live status on the Plasma Mobile lock screen, run
   `sudo veux-fingerprint-lockscreen`. This applies a small patch to the
   supported Plasma Mobile lock-screen page and keeps a backup. Use
   `sudo veux-fingerprint-lockscreen --restore` to revert it. A package
   upgrade can restore the stock page. The helper checks whether the patch
   applies to the installed version before changing it.

The Plasma package provides `fingerprint-auth` for the distribution's
`kde-fingerprint` PAM service. The separate `kde` password stack stays
available for normal password unlock. Use a fresh Linux root filesystem to
evaluate this package if you already have another fingerprint setup.
