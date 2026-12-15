#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
from pathlib import Path
import hashlib
import subprocess
import sys

root=Path(sys.argv[1]).resolve()
here=Path(__file__).resolve().parent
checks={
    "r6.patch":"359731bf3ef08d4e9580b2bc0d7b7599b253f3ca75585a6d7a2ef946f73d03e9",
    "tu_gen78_r6.h":"dcc553de8822cd49efa73daae82ecc429f41bcd73876e3a97d8e0ca4170ff33a",
    "test_r6.cc":"45b0dc488fd443891542555ea6866b09365c758815eecc45c636189c6adbe0a2",
    "fd6_ssbo_equivalence_test.cc":"50a433685c0cfbd0ba8ff1551c83dd45fe7ae664ad591b47ad688e4080dd03fc",
}
for name, expected in checks.items():
    assert hashlib.sha256((here/name).read_bytes()).hexdigest()==expected, name
subprocess.run(["git","apply","--check",str(here/"r6.patch")],cwd=root,check=True)
subprocess.run(["git","apply",str(here/"r6.patch")],cwd=root,check=True)
(root/"src/freedreno/vulkan/tu_gen78_r6.h").write_bytes((here/"tu_gen78_r6.h").read_bytes())
(root/"src/freedreno/fdl/fd6_ssbo_equivalence_test.cc").write_bytes((here/"fd6_ssbo_equivalence_test.cc").read_bytes())
print("R6: Gen7/8 exact rebind, specialized SSBO encoder, zero-hit cache removed.")
