#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Exercise actual Turnip functions with mocked allocation and KGSL boundaries."""
from pathlib import Path
import argparse, subprocess, tempfile

here=Path(__file__).resolve().parent
root=here.parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("mesa", type=Path, help="Patched Mesa source after er15.patch")
parser.add_argument("--sanitize",action="store_true")
parser.add_argument("--cc",default="g++")
args=parser.parse_args()
v=args.mesa/'src/freedreno/vulkan'
def fn(name,start):
    s=(v/name).read_text()
    assert s.count(start)==1,start
    i=s.index(start)
    return s[i:s.index('\n}',i)+2]+'\n'
with tempfile.TemporaryDirectory() as folder:
    tmp=Path(folder)
    units=[fn("tu_cs.cc","static struct tu_bo *\ntu_cs_current_bo("),
           fn("tu_cs.cc","VkResult\ntu_cs_alloc("),
           fn("tu_cmd_buffer.cc","template <unsigned Align>\nstatic inline VkResult\ner15_alloc("),
           fn("tu_knl_kgsl.cc","static inline bool\ntimestamp_cmp("),
           fn("tu_knl_kgsl.cc","static VkResult\nkgsl_poll_timestamp("),
           fn("tu_knl_kgsl.cc","static VkResult\nwait_timestamp_safe(")]
    (tmp/'units.inc').write_text(''.join(units))
    extra=['-fsanitize=undefined,address','-fno-omit-frame-pointer','-no-pie','-DVERIFY_ONLY'] if args.sanitize else []
    subprocess.run([args.cc,'-O3','-std=c++17','-fno-lto','-pthread','-Wall','-Wextra',
                    '-Werror','-Wno-missing-field-initializers','-I'+str(root),'-I'+str(tmp),
                    *extra,here/'cpu.cpp','-o',tmp/'bench'],check=True)
    subprocess.run([tmp/'bench'],check=True)
