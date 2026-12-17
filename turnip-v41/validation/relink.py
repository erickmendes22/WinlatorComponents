#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Link reference and candidate fixtures against a trusted Actions host bundle."""
import argparse
import hashlib
from pathlib import Path
import shlex
import subprocess
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BASE_SHA = '7c46d0f566870165d1405244420c4b5603fdac9eb7892d703aff168fec322d76'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('mesa', type=Path, help='ER11 patched Mesa source tree')
    p.add_argument('er8_nir', type=Path, help='unmodified ER8 ir3_nir.c')
    p.add_argument('bundle', type=Path, help='ir3-static.tar.gz from this revision')
    p.add_argument('output', type=Path)
    args = p.parse_args()
    if hashlib.sha256(args.er8_nir.read_bytes()).hexdigest() != BASE_SHA:
        p.error('incorrect ER8 ir3_nir.c')
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        out = Path(d)
        with tarfile.open(args.bundle, 'r:gz') as tar:
            tar.extractall(out, filter='data')
        (out/'mesa').symlink_to(args.mesa.resolve(), target_is_directory=True)
        (out/'er8_nir.c').write_bytes(args.er8_nir.read_bytes())
        flags = [x for x in shlex.split((out/'host.flags').read_text()) if not x.startswith('-std=')]
        flags += ['-O2', '-ffunction-sections', '-fdata-sections']
        def run(cmd):
            subprocess.run(cmd, cwd=out, check=True)
        # Instrument the test copy only. Leave the production input digest intact.
        src = (ROOT/'test_er11_ir3.cpp').read_text()
        anchor = '#include "er6_nir.h"'
        if src.count(anchor) != 1 or src.count('er6_center_fs(') != 2:
            p.error('review the fixture before instrumenting it')
        src = src.replace(anchor, anchor+'\n#include "validation/check_center.h"')
        (out/'checked.cpp').write_text(src.replace('er6_center_fs(', 'checked_center_fs('))
        run(['g++', '-std=c++17', '-I'+str(ROOT), '-c', 'checked.cpp',
             '-o', 'test.o', *flags])
        # Never depend on archive search order to choose the baseline.
        run(['ar', 'd', 'host.a', 'ir3_nir.c.o'])
        for name, src in [('er8_ref', 'er8_nir.c'),
                          ('er11_local', 'mesa/src/freedreno/ir3/ir3_nir.c')]:
            run(['gcc', '-std=gnu11', '-Imesa/src/freedreno/ir3', '-Igenerated/src/freedreno/ir3',
                 '-c', src, '-o', 'nir.o', *flags])
            run(['g++', '-Wl,--gc-sections', 'test.o', 'nir.o', 'host.a',
                 '-lz', '-lzstd', '-lm', '-pthread', '-ldl', '-o', args.output.resolve()/name])


if __name__ == '__main__':
    main()
