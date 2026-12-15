#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
from pathlib import Path
import hashlib, subprocess, sys
root=Path(sys.argv[1]).resolve()
here=Path(__file__).resolve().parent
for name, expected in {
    "r8.patch":"a733e2007b413f4b2efce33bca5c0597f3696097020cadc69bfc35d9fcbbd93a",
    "tu_gen78_r8.h":"b06de2b761aa8ddeb58d4e71ee785eda92ac3e358c9ca9575b3fdc19bdcdebe3",
    "test_r8.cc":"218d10bf4d04d6a1c55078eafc9137f4016ace913a62648f582775aa89a4ce62",
}.items():
    assert hashlib.sha256((here/name).read_bytes()).hexdigest()==expected, name
subprocess.run(["git","apply","--check",str(here/"r8.patch")],cwd=root,check=True)
subprocess.run(["git","apply",str(here/"r8.patch")],cwd=root,check=True)
(root/"src/freedreno/vulkan/tu_gen78_r8.h").write_bytes((here/"tu_gen78_r8.h").read_bytes())
print("R8: classified push templates, internal descriptor bind, substream allocation")
