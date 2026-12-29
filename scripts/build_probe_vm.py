"""VM adaptation of build_probe.py: stage the pudding board and generate headers.

The repo's build_probe.py also compiles probe_test.c / touch_test.c / probe.c, which are not
published in the repository; everything else (board staging, tools/boards.py checks,
tools/gen_headers.py, synaptics-range.patch, out/ headers and probe-status.json) is the same.
"""
import hashlib, io, json, os, shutil, subprocess as sp, sys, tarfile, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
HYPER = Path(os.environ.get('HYPER', str(HERE / 'hyper-90a5447'))).resolve()
REV = '90a544760a37cfb5e649c827c1db924e9218054b'
OUT = HERE / 'out'


def run(args, *, cwd=HERE, data=None, expect=0):
    proc = sp.run(args, cwd=cwd, input=data, stdout=sp.PIPE, stderr=sp.PIPE,
                  env={**os.environ, 'PYTHONDONTWRITEBYTECODE': '1', 'HAKIOS_DEVICES': '', 'KCONFIG_FRAGMENTS': ''})
    if proc.returncode != expect:
        raise SystemExit(f'{args[0]} exited {proc.returncode}\n' + (proc.stdout + proc.stderr).decode(errors='replace')[-3000:])
    return (proc.stdout + proc.stderr).decode(errors='replace').strip()


def require(condition, text):
    if not condition:
        raise SystemExit(text)


def main():
    require(run(['git', '-C', str(HYPER), 'rev-parse', 'HEAD']) == REV, 'unexpected ios-hyper revision')
    archive = sp.check_output(['git', '-C', str(HYPER), 'archive', '--format=tar', REV])
    stage = Path(tempfile.mkdtemp(prefix='pudding-board-', dir=HYPER.parent))
    print('Board staging', stage, flush=True)
    with tarfile.open(fileobj=io.BytesIO(archive), mode='r:') as tar:
        require(tar.pax_headers.get('comment') == REV, 'archive version mismatch')
        tar.extractall(stage, filter='data')
    boardtool = [sys.executable, '-B', 'tools/boards.py']
    collision = run(boardtool + ['--devices', str(HERE / 'devices'), 'check'], cwd=stage, expect=1)
    require('0xfc800000' in collision and 'popsicle' in collision and 'pudding' in collision,
            'unexpected collision diagnostic: ' + collision)
    dts = stage / 'arch/arm64/boot/dts'
    donor = (dts / 'popsicle').resolve()
    require(donor == stage / 'arch/arm64/boot/dts/popsicle' and not (stage / 'donor-popsicle').exists(), 'unexpected board path')
    donor.rename(stage / 'donor-popsicle')
    shutil.copytree(HERE / 'devices/pudding', dts / 'pudding')
    checks = [run(boardtool + ['check'], cwd=stage), run(boardtool + ['list'], cwd=stage)]
    require('pudding' in checks[1] and 'popsicle' not in checks[1], 'wrong boards')
    gen = stage / 'build/boards'
    checks.append(run([sys.executable, '-B', 'tools/gen_headers.py', 'bringup', str(HERE / 'diagnostic.config')], cwd=stage))
    for filename in ('platforms.h', 'board_table.h', 'user_boards.h'):
        table = (gen / filename).read_text()
        require('pudding' in table and 'popsicle' not in table, f'unexpected table: {filename}')
    driver = stage / 'drivers/board/synaptics.c'
    require(hashlib.sha256(driver.read_bytes()).hexdigest() == 'b7a4662a60838a47dee32af3497aadb09af8124b1ff2206c044542f12832ee40', 'unexpected Synaptics source')
    delta = (HERE / 'synaptics-range.patch').read_bytes().replace(b'\r\n', b'\n')
    penv = {**os.environ, 'GIT_CEILING_DIRECTORIES': str(stage.parent)}
    for action in (['--check'], [], ['--reverse', '--check']):
        proc = sp.run(['git', 'apply', *action, '-'], cwd=stage, input=delta, stdout=sp.PIPE, stderr=sp.PIPE, env=penv)
        require(proc.returncode == 0, 'synaptics-range.patch: ' + proc.stderr.decode(errors='replace')[-500:])
    report = {'hyper': REV, 'stage': str(stage), 'expected_conflict': collision, 'checks': checks,
              'phone_execution': False, 'vm_adaptation': 'probe_test.c/touch_test.c/probe.c not in repo: tests skipped'}
    OUT.mkdir(exist_ok=True)
    for path in (gen / 'platforms.h', gen / 'board_table.h', gen / 'kconfig.h', gen / 'user_boards.h'):
        shutil.copyfile(path, OUT / path.name)
    (OUT / 'probe-status.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
