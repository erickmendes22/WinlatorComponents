#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
from pathlib import Path
import subprocess,sys
root=Path(sys.argv[1]).resolve()
here=Path(__file__).resolve().parent
subprocess.run(["git","apply","--check",str(here/"r5.patch")],cwd=root,check=True)
subprocess.run(["git","apply",str(here/"r5.patch")],cwd=root,check=True)
(root/"src/freedreno/vulkan/tu_a7xx_r5.h").write_bytes((here/"tu_a7xx_r5.h").read_bytes())
print("R5 exact-state rebind and immutable full buffer push descriptor overlay applied.")
