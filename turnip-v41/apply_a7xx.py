#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
from pathlib import Path
import hashlib
import re
import subprocess
import sys

root = Path(sys.argv[1]).resolve()
here = Path(__file__).resolve().parent
for name, expected in {
    "tu_gen78_r6.h": "dcc553de8822cd49efa73daae82ecc429f41bcd73876e3a97d8e0ca4170ff33a",
    "test_r6.cc": "45b0dc488fd443891542555ea6866b09365c758815eecc45c636189c6adbe0a2",
}.items():
    assert hashlib.sha256((here / name).read_bytes()).hexdigest() == expected, name

# The sole performance intervention is the R5/R6 compute rebind path.
# Require original V41 descriptor and FDL code to remain byte-for-byte
# unchanged by our overlay, including the original memset.
patch = here / "r9.patch"
allowed = ["src/freedreno/vulkan/tu_cmd_buffer.h",
           "src/freedreno/vulkan/tu_cmd_buffer.cc"]
p = patch.read_text()
assert re.findall(r"^--- a/(.+)$", p, re.M) == allowed
assert re.findall(r"^\+\+\+ b/(.+)$", p, re.M) == allowed
protected = ["src/freedreno/vulkan/tu_descriptor_set.cc",
             "src/freedreno/vulkan/tu_descriptor_set.h",
             "src/freedreno/fdl/fd6_view.cc",
             "src/freedreno/fdl/freedreno_layout.h",
             "src/freedreno/fdl/meson.build"]
before = {name: hashlib.sha256((root / name).read_bytes()).hexdigest()
          for name in protected}
subprocess.run(["git", "apply", "--check", str(patch)], cwd=root, check=True)
subprocess.run(["git", "apply", str(patch)], cwd=root, check=True)
(root / "src/freedreno/vulkan/tu_gen78_r6.h").write_bytes(
    (here / "tu_gen78_r6.h").read_bytes())
for name, expected in before.items():
    assert hashlib.sha256((root / name).read_bytes()).hexdigest() == expected, name
    print("R9 original V41 unchanged:", name, expected)
assert "a7xx_push" not in (root / allowed[0]).read_text()
assert "tu_a7xx_push_key_build" not in (root / allowed[1]).read_text()
print("R9: only proven Gen7/8 compute rebind; original V41 SSBO encoder and initialization; no push cache.")
