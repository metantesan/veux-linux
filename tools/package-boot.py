#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build the veux slot-A images from a kernel build and a pmbootstrap rootfs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PAGE_SIZE = 4096
CMDLINE = (
    'rdinit=/init console=tty0 fbcon=nodefer printk.time=1 panic=10 '
    'clk_ignore_unused pd_ignore_unused regulator_ignore_unused usbcore.autosuspend=-1 '
    'pstore.backend=ramoops pstore.compress=none pstore.kmsg_bytes=65536 '
    'sysrq_always_enabled=1 printk.always_kmsg_dump=1 quiet splash loglevel=4 '
    'msm.gpu_manual_init=0'
)
MUSL = 'ld-musl-aarch64.so.1'
LIBC = 'libc.musl-aarch64.so.1'
FIRMWARE = re.compile(
    r'qcom/(?:a630_sqe\.fw|xiaomi/veux/(?:a615_zap|adsp|ipa_fws)\.(?:mdt|elf|b[0-9]{2}))'
)
VENUS_FIRMWARE = frozenset(
    f'qcom/xiaomi/veux/venus.{suffix}'
    for suffix in ('mdt', *(f'b{i:02}' for i in range(11)), 'b19')
)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def align(data):
    return data + b'\0' * (-len(data) % PAGE_SIZE)


def read_input(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root) or not path.is_file():
        raise ValueError(f'Missing file inside {root}: {relative}')
    return path


def check_runtime(path, interpreter, libraries):
    with path.open('rb') as binary:
        header = binary.read(20)
    if len(header) != 20 or header[:6] != b'\x7fELF\x02\x01' or header[18:20] != b'\xb7\x00':
        raise ValueError(f'Expected a little-endian AArch64 ELF: {path}')
    info = subprocess.check_output(['readelf', '-W', '-l', '-d', path], text=True,
                                   env={**os.environ, 'LC_ALL': 'C'})
    interpreters = re.findall(r'Requesting program interpreter: ([^\]]+)', info)
    needed = re.findall(r'\(NEEDED\).*\[([^\]]+)\]', info)
    if interpreters != interpreter or needed != libraries:
        raise ValueError(f'Unexpected runtime dependencies in {path}; use the pmbootstrap AArch64 rootfs')


def ramdisks(build, rootfs, firmware, temporary):
    loader = read_input(rootfs, f'lib/{MUSL}')
    check_runtime(loader, [], [])
    paths = {f'lib/{MUSL}': loader, 'init': ROOT / 'initramfs/init'}
    for binary in ('busybox', 'unudhcpd'):
        path = read_input(rootfs, f'usr/bin/{binary}')
        check_runtime(path, [f'/lib/{MUSL}'], [LIBC])
        paths[f'bin/{binary}'] = path
    for script in ('mainline-shell', 'mainline_continue_boot', 'mainline-usb-net.openrc',
                   'mainline-systemd-setup'):
        paths[f'bin/{script}'] = ROOT / 'initramfs' / script

    firmware_files = {}
    if firmware is not None:
        for directory in ('qcom', 'qcom/xiaomi/veux'):
            for path in sorted((firmware / directory).glob('*')):
                relative = path.relative_to(firmware).as_posix()
                if FIRMWARE.fullmatch(relative) or relative in VENUS_FIRMWARE:
                    firmware_files[relative] = read_input(firmware, relative)
        if not firmware_files:
            raise ValueError(f'No supported early firmware files found in {firmware}')
        if VENUS_FIRMWARE.intersection(firmware_files):
            missing = VENUS_FIRMWARE.difference(firmware_files)
            if missing:
                raise ValueError(f'Incomplete Veux Venus firmware: missing {", ".join(sorted(missing))}')
    paths.update({f'lib/firmware/{name}': path for name, path in firmware_files.items()})

    directories = {Path(name) for name in ('dev', 'etc', 'proc', 'sys')}
    for name in paths:
        directories.update(parent for parent in Path(name).parents if parent != Path('.'))
    entries = [f'dir /{path} 0755 0 0' for path in sorted(directories)]
    entries += ['nod /dev/console 0600 0 0 c 5 1',
                f'slink /lib/{LIBC} {MUSL} 0777 0 0',
                'slink /bin/sh busybox 0777 0 0']
    (temporary / 'build-info').write_text(
        f'veux mainline SD boot\n{(build / "include/config/kernel.release").read_text()}'
    )
    entries.append('file /etc/mainline-build build-info 0644 0 0')
    hashes = {}
    for index, (name, path) in enumerate(sorted(paths.items())):
        data = path.read_bytes()
        (temporary / str(index)).write_bytes(data)
        mode = '0644' if name.startswith('lib/firmware/') else '0755'
        entries.append(f'file /{name} {index} {mode} 0 0')
        if name.startswith('lib/firmware/'):
            hashes[name.removeprefix('lib/firmware/')] = digest(data)

    def compress(name, entries):
        (temporary / name).write_text(''.join(f'{entry}\n' for entry in entries))
        archive = subprocess.check_output([build / 'usr/gen_init_cpio', '-t', '0', name], cwd=temporary)
        return subprocess.check_output(['lz4', '-l', '-9', '-c'], input=archive)

    return compress('initramfs.list', entries), compress('vendor.list', []), hashes


def board_dtb(build, temporary, enable_venus, enable_fingerprint):
    dtb = temporary / 'sm6375-xiaomi-veux.dtb'
    dtb.write_bytes((build / 'arch/arm64/boot/dts/qcom' / dtb.name).read_bytes())
    compatible = subprocess.check_output(['fdtget', '-t', 's', dtb, '/', 'compatible'], text=True)
    if 'xiaomi,veux' not in compatible.split():
        raise ValueError('Expected the Xiaomi veux board DTB')
    subprocess.check_output(['fdtget', '-p', dtb, '/__symbols__'])
    # The bootloader selects the board by these SoC/board IDs.
    for node, prop, values in (
        ('/', 'qcom,msm-id', ('1fb', '10000', '242', '10000')),
        ('/', 'qcom,board-id', ('0', '0')),
        ('/reserved-memory/ramoops@d0000000', 'console-size', ('100000',)),
        ('/reserved-memory/ramoops@d0000000', 'pmsg-size', ('0',)),
    ):
        subprocess.run(['fdtput', '-t', 'x', dtb, node, prop, *values], check=True)
    enable = []
    if enable_venus:
        enable.append('venus')
    if enable_fingerprint:
        enable += ['ufs_mem_hc', 'ufs_mem_phy']
    for symbol in enable:
        node = subprocess.check_output(['fdtget', '-t', 's', dtb, '/__symbols__', symbol],
                                        text=True).strip()
        subprocess.run(['fdtput', '-t', 's', dtb, node, 'status', 'okay'], check=True)
    return dtb.read_bytes()


def dtbo_image():
    # Android DT table v0. Keep all 16 loader entries in the validated order.
    overlays = [subprocess.check_output(['dtc', '-@', '-I', 'dts', '-O', 'dtb',
                                         ROOT / f'dtbo/noop-{index:02}.dtso'])
                for index in range(16)]
    layout = struct.Struct('>8I')
    offset = layout.size * (1 + len(overlays))
    payload = bytearray()
    entries = bytearray()
    for overlay in overlays:
        entries += layout.pack(len(overlay), offset + len(payload), 0, 0, 0, 0, 0, 0)
        payload += align(overlay)
    header = layout.pack(0xd7b7ab1e, offset + len(payload), layout.size, layout.size,
                         len(overlays), layout.size, PAGE_SIZE, 0)
    return header + entries + payload


def package(build, rootfs, firmware, output, enable_fingerprint=False):
    if output.exists():
        raise ValueError('Output already exists; choose a fresh directory')
    config = (build / '.config').read_bytes()
    config_lines = config.splitlines()
    for setting in (b'CONFIG_BLK_DEV_INITRD=y', b'CONFIG_RD_LZ4=y'):
        if setting not in config_lines:
            raise ValueError(f'Kernel config requires {setting.decode()}')
    if enable_fingerprint and b'CONFIG_TEE_QSEECOM=y' not in config_lines:
        raise ValueError('Fingerprint requires CONFIG_TEE_QSEECOM=y')
    image = (build / 'arch/arm64/boot/Image').read_bytes()
    if image[56:60] != b'ARMd' or struct.unpack_from('<Q', image, 8)[0] != 0x80000:
        raise ValueError('Expected an uncompressed ARM64 Image with text offset 0x80000')
    with tempfile.TemporaryDirectory(prefix='veux-boot-') as name:
        temporary = Path(name)
        ramdisk, vendor_ramdisk, firmware_hashes = ramdisks(build, rootfs, firmware, temporary)
        enable_venus = VENUS_FIRMWARE.issubset(firmware_hashes)
        if enable_venus and b'CONFIG_VIDEO_QCOM_VENUS=y' not in config_lines:
            raise ValueError('Veux Venus firmware requires CONFIG_VIDEO_QCOM_VENUS=y')
        dtb = board_dtb(build, temporary, enable_venus, enable_fingerprint)
    # Keep the header versions and loader defaults of the booted veux image.
    boot_header = struct.Struct('<8s9I1536sI')
    boot = boot_header.pack(b'ANDROID!', len(image), len(ramdisk), 0x1c00009c,
                            boot_header.size, 0, 0, 0, 0, 4, b'', 0)
    vendor_header = struct.Struct('<8s5I2048sI16sIIQ')
    vendor = vendor_header.pack(b'VNDRBOOT', 3, PAGE_SIZE, 0x8000, 0x1000000,
                                len(vendor_ramdisk), CMDLINE.encode('ascii'), 0x100, b'',
                                vendor_header.size, len(dtb), 0x1f00000)
    files = {'boot.img': align(boot) + align(image) + align(ramdisk),
             'vendor_boot.img': align(vendor) + align(vendor_ramdisk) + align(dtb),
             'dtbo.img': dtbo_image(), 'sm6375-xiaomi-veux.dtb': dtb}
    if len(files['boot.img']) >= 128 * 1024**2 - 65536 or len(files['vendor_boot.img']) >= 96 * 1024**2 - 65536:
        raise ValueError('Image exceeds the development partition size limit')
    output.mkdir(parents=True)
    for name, data in files.items():
        (output / name).write_bytes(data)
    (output / 'SHA256SUMS').write_text(''.join(
        f'{digest(data)}  {name}\n' for name, data in sorted(files.items())))
    (output / 'manifest.json').write_text(json.dumps({
        'kernel_release': (build / 'include/config/kernel.release').read_text().strip(),
        'ramdisk_sha256': digest(ramdisk),
        'vendor_ramdisk_sha256': digest(vendor_ramdisk),
        'config_sha256': digest(config),
        'early_firmware_sha256': firmware_hashes,
        'venus_enabled': enable_venus,
        'fingerprint_ufs_enabled': enable_fingerprint,
        'hardware_tested': False,
    }, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rootfs', type=Path, required=True, help='pmbootstrap AArch64 rootfs chroot')
    parser.add_argument('--firmware-dir', type=Path, help='optional local directory with qcom/ firmware')
    parser.add_argument('--enable-fingerprint', action='store_true',
                        help='enable the internal UFS host and PHY for fingerprint RPMB access')
    parser.add_argument('--build', type=Path, default=ROOT / 'work/build')
    parser.add_argument('--output', type=Path, default=ROOT / 'out/boot')
    args = parser.parse_args()
    try:
        package(args.build.resolve(), args.rootfs.resolve(),
                args.firmware_dir.resolve() if args.firmware_dir else None, args.output,
                args.enable_fingerprint)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'{error}\n')
    print(f'Packaged {args.output}. Hardware boot validation is pending.')


if __name__ == '__main__':
    main()
