#!/usr/bin/env python3
import json, sys, zipfile, hashlib, struct
from pathlib import Path
recipe, out = map(Path,sys.argv[1:])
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
meta["packageVersion"] = "ER5"
meta["name"] = "Turnip V41 Elden Ring ER5"
meta["description"] = "Mesa da3f9ea V41 Patched Gen7/8. Elden Ring ER5: full graphics push templates, MRT, dual color and small atlas resumes, profiled render passes and batched draw state with ER1 vertex and storage optimizations."
target = out / "Turnip_V41_Elden_Ring_ER5.zip"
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
