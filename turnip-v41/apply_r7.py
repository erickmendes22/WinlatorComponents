#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
from pathlib import Path
import hashlib, subprocess, sys
root = Path(sys.argv[1]).resolve()
here = Path(__file__).resolve().parent
for name, expected in {
    "r7.patch": "7c190c7f7b95e9a4b2dd7e86fd78f04f3c57b6b4e40fb59ddc061d4961980fef",
    "test_r7.cc": "52c39da8c1e33afc3b6e96f0368a5bbcea399d565076d287854fa6b770d22100",
}.items():
    assert hashlib.sha256((here / name).read_bytes()).hexdigest() == expected, name
subprocess.run(["git", "apply", "--check", str(here / "r7.patch")], cwd=root, check=True)
subprocess.run(["git", "apply", str(here / "r7.patch")], cwd=root, check=True)
print("R7 graphics program proof, plain push writes, identical direct dispatch payload applied")
