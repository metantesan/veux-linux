#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Run one authenticated FPC1542 1:1 verification for the veux TOD driver."""
import fcntl
import os
import signal
import stat
import subprocess
import sys
import time

PREFIX = "/usr/libexec/veux-fingerprint"
STATE = "/var/lib/veux-fingerprint"
CLEANUP = "oem_runtime_cleanup=OK"
VIBRATE = f"{PREFIX}/veux-vibrate"

child = None
supplicant = None
cancelled = False
lock_fd = -1


def emit(text: str, error: bool = False) -> None:
    print(text, file=sys.stderr if error else sys.stdout, flush=True)


def vibrate(milliseconds: int) -> None:
    try:
        subprocess.run([VIBRATE, str(milliseconds)],
                       stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, timeout=2)
    except (OSError, subprocess.TimeoutExpired):
        pass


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
        emit("rpmb_supplicant=reused")
        return True
    supplicant = subprocess.Popen(
        [f"{PREFIX}/qsee-supplicant-rpmb", "--serve-authenticated",
         "--state-dir", f"{STATE}/rpmb-state"],
        stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL)
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        if supplicant.poll() is not None:
            emit("rpmb_supplicant=failed", True)
            return False
        time.sleep(0.05)
    emit("rpmb_supplicant=ready")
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
    args = sys.argv[1:]
    if args and args[0] == "--ufs-rpmb-authenticated":
        args = args[1:]
    if os.geteuid() != 0 or len(args) not in (2, 3) or args[0] != "--match-single":
        emit("usage (root): oem_runtime.py --ufs-rpmb-authenticated "
             "--match-single DATABASE [UPDATED_DATABASE]", True)
        return 2
    database = args[1]
    updated = args[2] if len(args) == 3 else None
    if not os.path.isfile(database):
        emit("oem_runtime=FAILED database_missing", True)
        return 2
    if updated is not None and os.path.lexists(updated):
        emit("oem_runtime=FAILED updated_exists", True)
        return 2

    os.makedirs(STATE, mode=0o700, exist_ok=True)
    lock_fd = os.open(f"{STATE}/operation.lock", os.O_RDWR | os.O_CREAT | os.O_CLOEXEC | os.O_NOFOLLOW, 0o600)
    try:
        fcntl.flock(lock_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        emit("oem_runtime=BUSY", True)
        return 1

    signal.signal(signal.SIGTERM, cancel)
    signal.signal(signal.SIGINT, cancel)
    rc = 1
    try:
        if not start_supplicant():
            raise RuntimeError("RPMB listener failed")
        command = [f"{PREFIX}/fpc1542-client", "--match-single", database]
        if updated is not None:
            command.append(updated)
        env = dict(os.environ, FPC_HAPTIC="0", PYTHONUNBUFFERED="1")
        child = subprocess.Popen(
            command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, errors="replace",
            bufsize=1, env=env)
        assert child.stdout is not None
        for line in child.stdout:
            text = line.rstrip("\r\n")
            emit(text)
            if text.startswith("READY finger_irq_armed=down"):
                vibrate(400)
            elif text.startswith("match_result=matched"):
                vibrate(200)
            elif text.startswith("match_result=not_matched"):
                vibrate(300)
            elif text.startswith("match_result=inconclusive"):
                vibrate(120)
        rc = child.wait()
        child = None
        if cancelled:
            rc = 1
    except (OSError, RuntimeError) as error:
        emit(f"oem_runtime=FAILED {error}", True)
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
        if lock_fd >= 0:
            os.close(lock_fd)
        emit(CLEANUP)
    return rc


if __name__ == "__main__":
    sys.exit(main())
