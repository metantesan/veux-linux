#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Provision one local account through the stock Gatekeeper TA."""

import fcntl
import json
import os
from pathlib import Path
import pwd
import stat
import subprocess
import sys
import tempfile
import time

STATE = Path('/var/lib/veux-fingerprint')
BIN = Path('/usr/libexec/veux-fingerprint')


def store_new(path, data):
    with path.open('xb') as output:
        output.write(data)
        output.flush()
        os.fsync(output.fileno())


def provision(username):
    account = pwd.getpwnam(username)
    if not 1000 <= account.pw_uid <= 65535:
        raise ValueError('Choose a regular local account')
    uid = 0x60000000 | account.pw_uid
    firmware = Path('/lib/firmware')
    for suffix in ('mdt', *(f'b{i:02}' for i in range(8))):
        path = firmware / f'fpctzapp64.{suffix}'
        if not path.is_file() or not path.stat().st_size:
            raise ValueError(f'Missing signed stock firmware: {path}')

    os.umask(0o077)
    STATE.mkdir(mode=0o700, exist_ok=True)
    info = STATE.lstat()
    if not stat.S_ISDIR(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o077:
        raise ValueError(f'Expected a root-owned private directory at {STATE}')

    flags = os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW | os.O_CLOEXEC
    with os.fdopen(os.open(STATE / 'operation.lock', flags, 0o600), 'r+b') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        owner = STATE / 'owner.json'
        handle_path = STATE / 'credential.handle'
        input_path = STATE / 'credential.input'
        pending = STATE / 'provisioning.pending'
        if any(os.path.lexists(p) for p in (owner, handle_path, input_path, pending)):
            raise ValueError('An account or a previous provisioning attempt already exists')

        with tempfile.TemporaryFile() as logs:
            listener = subprocess.Popen(
                [BIN / 'qsee-supplicant-rpmb', '--serve-authenticated',
                 '--state-dir', STATE / 'rpmb-state'],
                stdin=subprocess.DEVNULL, stdout=logs, stderr=logs)
            try:
                deadline = time.monotonic() + 8
                while listener.poll() is None and time.monotonic() < deadline:
                    if b'event=veux_rpmb_listeners_ready' in os.pread(logs.fileno(), 8192, 0):
                        break
                    time.sleep(0.05)
                else:
                    raise ValueError('The authenticated RPMB listener did not start')

                store_new(pending, b'Gatekeeper provisioning started\n')
                secret = os.urandom(64)
                with os.fdopen(os.memfd_create('veux-fpc-input'), 'w+b') as source, \
                     os.fdopen(os.memfd_create('veux-fpc-handle'), 'w+b') as target:
                    source.write(secret)
                    source.seek(0)
                    subprocess.run([BIN / 'qsee-gatekeeper', '--new-credential', str(uid),
                                    str(source.fileno()), str(target.fileno())],
                                   pass_fds=(source.fileno(), target.fileno()), check=True,
                                   timeout=60)
                    target.seek(0)
                    handle = target.read(59)
                if len(handle) != 58:
                    raise ValueError('Gatekeeper returned an unexpected handle size')

                store_new(handle_path, handle)
                store_new(input_path, secret)
                store_new(owner, (json.dumps({'username': account.pw_name,
                                             'linux_uid': account.pw_uid,
                                             'gatekeeper_uid': uid}) + '\n').encode())
                pending.unlink()
            finally:
                if listener.poll() is None:
                    listener.terminate()
                    try:
                        listener.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        listener.kill()
                        listener.wait()
    print(f'Fingerprint enrollment is ready for {account.pw_name}')


if __name__ == '__main__':
    if os.geteuid() != 0 or len(sys.argv) != 2:
        sys.exit('Usage: sudo /usr/libexec/veux-fingerprint/provision.py USERNAME')
    try:
        provision(sys.argv[1])
    except (OSError, KeyError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(f'Fingerprint provisioning failed: {error}')
