#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Authenticated FPC1542 enrollment for the veux TOD driver.

The fprintd daemon owns the D-Bus/polkit authorization and the FpPrint store.
This helper uses the root-only Linux-owned Gatekeeper credential and exports a
single opaque database to the path supplied by the driver. It prints only
status lines; template bytes never enter stdout/stderr.
"""
import fcntl
import json
import os
import pwd
import signal
import stat
import subprocess
import sys
import time

PREFIX = "/usr/libexec/veux-fingerprint"
STATE = "/var/lib/veux-fingerprint"
CLEANUP = "native_enrol_cleanup=OK"
SUCCESS = "native_enrol=OK single_finger_database=1"

child = None
supplicant = None
cancelled = False
lock_fd = -1


def fail(message: str, status: int = 1) -> int:
    print(message, file=sys.stderr, flush=True)
    return status


def supplicant_running() -> bool:
    for entry in os.scandir("/proc"):
        if not entry.name.isdigit():
            continue
        try:
            exe = os.readlink(f"/proc/{entry.name}/exe")
        except OSError:
            continue
        if exe.endswith("/qsee-supplicant-rpmb"):
            return True
    return False


def start_supplicant():
    global supplicant
    if supplicant_running():
        print("rpmb_supplicant=reused", flush=True)
        return True
    supplicant = subprocess.Popen(
        [f"{PREFIX}/qsee-supplicant-rpmb", "--serve-authenticated",
         "--state-dir", f"{STATE}/rpmb-state"],
        stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL)
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        if supplicant.poll() is not None:
            print("rpmb_supplicant=failed", file=sys.stderr, flush=True)
            return False
        time.sleep(0.05)
    print("rpmb_supplicant=ready", flush=True)
    return True


def stop_supplicant():
    global supplicant
    if supplicant is None:
        return
    if supplicant.poll() is None:
        supplicant.terminate()
        try:
            supplicant.wait(timeout=5)
        except subprocess.TimeoutExpired:
            supplicant.kill()
            supplicant.wait()
    supplicant = None


def cancel(_signum, _frame):
    global cancelled
    cancelled = True
    if child is not None and child.poll() is None:
        try:
            child.send_signal(signal.SIGTERM)
        except ProcessLookupError:
            pass


def main() -> int:
    global child, lock_fd
    if os.geteuid() != 0 or len(sys.argv) != 4 or sys.argv[1] != "--enrol":
        return fail("usage (root): native_enrol.py --enrol LINUX_USERNAME DATABASE", 2)
    username, database = sys.argv[2], sys.argv[3]
    try:
        user = pwd.getpwnam(username)
    except KeyError:
        return fail("native_enrol=FAILED unknown_user", 2)
    try:
        owner = json.loads(open(f"{STATE}/owner.json", encoding="utf-8").read())
        uid = int(owner["gatekeeper_uid"])
        if (owner["username"] != username or owner["linux_uid"] != user.pw_uid
                or not 1000 <= user.pw_uid <= 65535 or uid != (0x60000000 | user.pw_uid)):
            return fail("native_enrol=FAILED account_not_configured", 2)
    except (OSError, KeyError, ValueError, TypeError):
        return fail("native_enrol=FAILED provision_account_first", 2)
    if user.pw_name != username or not os.path.isabs(database):
        return fail("native_enrol=FAILED invalid_target", 2)
    if os.path.lexists(database):
        return fail("native_enrol=FAILED output_exists", 2)
    parent = os.path.dirname(database) or "/"
    try:
        info = os.stat(parent)
    except OSError:
        return fail("native_enrol=FAILED output_parent", 2)
    if not stat.S_ISDIR(info.st_mode):
        return fail("native_enrol=FAILED output_parent", 2)

    os.makedirs(STATE, mode=0o700, exist_ok=True)
    lock_fd = os.open(f"{STATE}/operation.lock", os.O_RDWR | os.O_CREAT | os.O_CLOEXEC | os.O_NOFOLLOW, 0o600)
    try:
        fcntl.flock(lock_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        return fail("native_enrol=FAILED busy=1", 1)

    signal.signal(signal.SIGTERM, cancel)
    signal.signal(signal.SIGINT, cancel)

    handle_fd = -1
    input_fd = -1
    rc = 1
    try:
        handle_fd = os.open(f"{STATE}/credential.handle",
                            os.O_RDONLY | os.O_CLOEXEC | os.O_NOFOLLOW)
        input_fd = os.open(f"{STATE}/credential.input",
                           os.O_RDONLY | os.O_CLOEXEC | os.O_NOFOLLOW)
        if not start_supplicant():
            raise RuntimeError("RPMB listener failed")
        env = dict(os.environ, FPC_HAPTIC="0", PYTHONUNBUFFERED="1")
        child = subprocess.Popen(
            [sys.executable, f"{PREFIX}/authorize_oem.py", "--enrol", database,
             str(uid), str(handle_fd), str(input_fd)],
            pass_fds=(handle_fd, input_fd), stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, errors="replace", bufsize=1, env=env)
        assert child.stdout is not None
        for line in child.stdout:
            print(line.rstrip("\r\n"), flush=True)
        rc = child.wait()
        child = None
        if cancelled:
            rc = 1
    except (OSError, RuntimeError) as error:
        print(f"native_enrol=FAILED {error}", file=sys.stderr, flush=True)
        rc = 1
    finally:
        if child is not None and child.poll() is None:
            child.terminate()
            try:
                child.wait(timeout=5)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait()
        stop_supplicant()
        if handle_fd >= 0:
            os.close(handle_fd)
        if input_fd >= 0:
            os.close(input_fd)
        if lock_fd >= 0:
            os.close(lock_fd)
        print(CLEANUP, flush=True)

    if rc == 0 and os.path.isfile(database):
        info = os.stat(database)
        if stat.S_ISREG(info.st_mode) and info.st_size > 0 and (info.st_mode & 0o777) == 0o600:
            print(SUCCESS, flush=True)
            return 0
    print(f"native_enrol=FAILED runtime_rc={rc}", file=sys.stderr, flush=True)
    return 1


if __name__ == "__main__":
    sys.exit(main())
