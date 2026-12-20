#!/usr/bin/env python3
import json, sys, zipfile, hashlib, struct
from pathlib import Path
profile = sys.argv[3:] == ['--profile']
recipe, out = map(Path,sys.argv[1:3])
candidates = list(recipe.rglob("Turnip_*A8xx-Patched.zip"))
assert len(candidates)==1, candidates
with zipfile.ZipFile(candidates[0]) as z:
    assert z.testzip() is None
    names = z.namelist()
    libs = [n for n in names if n.endswith("libvulkan_freedreno.so")]
    metas = [n for n in names if n.endswith("meta.json")]
    assert len(libs)==len(metas)==1
    binary = z.read(libs[0])
    meta = json.loads(z.read(metas[0]))
assert binary[:6] == b'\x7fELF\x02\x01'
assert struct.unpack_from('<HH',binary,16) == (3,183)
assert meta["driverVersion"] == "Vulkan 1.4.370", meta
assert "da3f9ea9b11fc3cf1967a4893a6a78d284652d52" in meta["description"], meta
assert b"libc.so.6\x00" not in binary
assert b"ER15 cmd set0=" in binary and b"ER11 IR3 use=" not in binary
assert all(marker not in binary for marker in (b"ER9 thread", b"ER9 KGSL", b"ER10 KGSL", b"ER10 FS", b"ER10 extra"))
if profile:
    assert b"ER16 profile tiles=" in binary
assert b"ER20 %s %s depth=" in binary
meta.update(packageVersion="ER20", name="Turnip V41 Elden Ring ER20 A7xx A8xx",
            description="Mesa da3f9ea. Unified Adreno 7xx and 8xx. Default SYSMEM on eligible A830 and A831 passes. Adaptive A7xx and other supported A8xx. Sampled pass telemetry.")
# Keep the paths consumed by the existing CI jobs.
target = out / ("Turnip_V41_Elden_Ring_ER16-profile.zip" if profile else "Turnip_V41_Elden_Ring_ER11.zip")
with zipfile.ZipFile(target,"w",zipfile.ZIP_DEFLATED) as z:
    z.writestr("meta.json",json.dumps(meta,indent=2))
    z.writestr("libvulkan_freedreno.so",binary)
with zipfile.ZipFile(target) as z:
    assert z.testzip() is None
    assert set(z.namelist()) == {"meta.json","libvulkan_freedreno.so"}
    install = out / "install"
    install.mkdir(exist_ok=True)
    for name in z.namelist():
        (install / name).write_bytes(z.read(name))
(out / "SHA256SUMS").write_text(hashlib.sha256(target.read_bytes()).hexdigest()+"  "+target.name+"\n")
print(target)
