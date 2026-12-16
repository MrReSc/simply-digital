# SPDX-FileCopyrightText: 2026 MrReSc
# SPDX-License-Identifier: Apache-2.0

"""Run watch logic with the installed Pebble headers and a simulated clock."""

from ast import literal_eval
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'


def main():
    cache = BUILD / 'c4che/emery_cache.py'
    if not cache.exists():
        raise SystemExit('Run pebble build before the watchface tests.')
    emulator = shutil.which('qemu-arm') or shutil.which('qemu-arm-static')
    if not emulator:
        raise SystemExit('Install QEMU user mode for ARM (qemu-arm or qemu-arm-static).')

    # Use the compiler and platform selected by the last build, including non-default SDKs.
    sdk = {}
    for line in cache.read_text().splitlines():
        key, _, value = line.partition(' = ')
        if key in ('CC', 'PEBBLE_SDK_PLATFORM', 'DEFINES'):
            sdk[key] = literal_eval(value)

    with tempfile.TemporaryDirectory(dir=BUILD) as work:
        binary = Path(work) / 'watchface_test.elf'
        # QEMU user mode uses an application CPU. rdimon provides console output and exit status.
        subprocess.run([
            *sdk['CC'], '-std=c99', '-mcpu=cortex-a9', '--specs=rdimon.specs',
            '-Os', '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections',
            '-Wall', '-Werror', '-D_TIME_H_', '-Dtime_t=long',
            *['-D' + define for define in sdk['DEFINES']],
            '-I' + sdk['PEBBLE_SDK_PLATFORM'] + '/include', '-Ibuild/include', '-Ibuild/emery',
            'tests/watchface_test.c', 'build/src/message_keys.auto.c', '-o', binary,
        ], cwd=ROOT, check=True)
        subprocess.run([emulator, binary], check=True, timeout=10)


if __name__ == '__main__':
    main()
