#!/usr/bin/env python3
"""Read-only, device-specific Mac preflight. Run only with all other clients stopped."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import sys

SERIAL = 'f39ff1d'
TIMEOUT = 10
EXPECTED = (
    ('product', 'pudding'),
    ('is-userspace', 'no'),
    ('current-slot', 'b'),
    ('partition-size:boot_b', 100663296),
    ('unlocked', 'yes'),
    ('current-slot', 'b'),
)


def read(fb, *args):
    # No shell, retry, device reboot or write. The timeout is only for reads.
    print('+', fb, *args, flush=True)
    try:
        p = subprocess.run([fb, *args], stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, timeout=TIMEOUT)
    except subprocess.TimeoutExpired as e:
        print((e.output or b'').decode(errors='replace'), flush=True)
        raise ValueError('read timed out. Check that the process exited before reconnecting.') from e
    output = p.stdout.decode(errors='replace')
    print(output, end='' if output.endswith('\n') else '\n', flush=True)
    if p.returncode or re.search(r'FAILED|waiting for|fastboot: error:', output, re.I):
        raise ValueError('transport, missing device or command failure')
    return output


def probe(fb):
    read(fb, '--version')
    lines = read(fb, 'devices', '-l').splitlines()
    devices = [line.split()[:2] for line in lines if line.strip()]
    if devices != [[SERIAL, 'fastboot']]:
        raise ValueError('expected only the known Xiaomi bootloader endpoint')
    for key, expected in EXPECTED:
        response = read(fb, '-s', SERIAL, 'getvar', key)
        matches = re.findall(r'^[ \t]*(?:\(bootloader\)[ \t]*)?' + re.escape(key)
                             + r':[ \t]*(\S+)[ \t]*\r?$', response, re.M | re.I)
        if len(matches) != 1:
            raise ValueError('missing or ambiguous response for ' + key)
        value = matches[0].lower()
        if key == 'partition-size:boot_b':
            value = int(value, 16 if value.startswith('0x') else 10)
        if value != expected:
            raise ValueError('unexpected ' + key + ', expected ' + str(expected))
    print('Read checks passed. Installed boot_b contents and any prior flash remain unknown.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('fastboot', help='path to the official platform-tools fastboot binary')
    args = parser.parse_args()
    path = shutil.which(args.fastboot)
    if not path:
        parser.error('fastboot executable not found')
    try:
        probe(str(Path(path).resolve()))
    except (ValueError, OSError) as exc:
        sys.exit('STOP. ' + str(exc))
