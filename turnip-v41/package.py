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
meta["packageVersion"] = "ER15"
meta["name"] = "Turnip V41 Elden Ring ER15"
meta["description"] = "Mesa da3f9ea V41 Patched. Elden Ring ER15 for A8xx: Command allocation and confirmed KGSL polls. Direct graphics packets, inline compute constants and immutable compute uploads. IR3 combined loads and normalized G-buffer exports. Original precision and resolution."
if profile:
    assert b"GOW47 MRT5" in binary
    assert b"GOW47 IR3 compute" in binary
    assert b"GOW45 profile tiles=" in binary
    assert b"GOW49 fix1 target" in binary and b"GOW49 timing" in binary and b"GOW49 compute" in binary
    assert b"GOW50 NIR comparisons=" in binary
    assert b"GOW53 schedule=" in binary
    assert b"GOW54 UBWC" in binary
    assert b"GOW55 UCHE" in binary and b"GOW55 NIR policy=" in binary
    assert b"GOW61 compiler" in binary and b"GOW62 compiler" in binary
    meta.update(packageVersion="GOW63", name="Turnip V41 GOW2018 R63 G8",
                description="Mesa da3f9ea A8xx ER16, R61 scheduling retained; R62 guarded FS/CS arithmetic reduction and cheap branch elimination; R63 drops the GOW61 IR3 backend candidate 38 seen immediately before the offline warmup SIGSEGV. Device-wide KGSL UBWC counters when available. Preserves FP32 math, all attachments, HDR A and the R50 submission path.")
target = out / ("Turnip_V41_GOW2018_R63.zip" if profile else "Turnip_V41_Elden_Ring_ER11.zip")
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
