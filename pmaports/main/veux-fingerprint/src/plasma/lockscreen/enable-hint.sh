#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
set -eu

path=/usr/share/plasma/shells/org.kde.plasma.mobileshell/contents/lockscreen/LockScreenContent.qml
patchfile=/usr/share/veux-fingerprint/fingerprint-hint.patch
backupdir=/var/lib/veux-fingerprint/lockscreen

if [ "$(id -u)" -ne 0 ] || [ "$#" -gt 1 ]; then
    echo "Usage: sudo veux-fingerprint-lockscreen [--restore]" >&2
    exit 2
fi
case ${1:-} in
    ''|--restore) ;;
    *) echo "Unknown option: $1" >&2; exit 2 ;;
esac
test -f "$path"

umask 077
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
file=$work/LockScreenContent.qml
patch_page() {
    patch --batch --forward --fuzz=0 "$file" "$patchfile" >/dev/null
}
if [ "${1:-}" = --restore ]; then
    test -f "$backupdir/original.qml"
    cp "$backupdir/original.qml" "$file"
    patch_page
    cmp -s "$file" "$path" || {
        echo 'The installed page has changed. Reinstall plasma-mobile to restore its page.' >&2
        exit 1
    }
    install -m 0644 "$backupdir/original.qml" "$path"
    rm -- "$backupdir/original.qml"
else
    cp "$path" "$file"
    patch_page || {
        echo 'The lock-screen page is already patched or differs from the supported Plasma page.' >&2
        exit 1
    }
    install -d -m 0700 "$backupdir"
    test ! -e "$backupdir/original.qml" || {
        echo 'A lock-screen backup already exists. Review it before applying this patch again.' >&2
        exit 1
    }
    install -m 0600 "$path" "$backupdir/original.qml"
    install -m 0644 "$file" "$path"
fi
