# SPDX-License-Identifier: MIT
from pathlib import Path
import shutil, subprocess, tempfile
src = Path(__file__).resolve().parent
vk = Path("src/freedreno/vulkan")
with tempfile.TemporaryDirectory() as td:
    t = Path(td)
    shutil.copy(vk/"er16_tiling.h",t)
    shutil.copy(src/"er16_tile_oracle.inc",t)
    for gen in (7,8):
        s = (src/"test_er16_tiles.py").read_text().replace("A8XX=8","A7XX=7,A8XX=8").replace("c.info.chip=7","c.info.chip=6")
        (t/"tiles.py").write_text(s.replace("{8,32,16416","{%d,32,16416"%gen))
        subprocess.run(["python3",str(t/"tiles.py"),".","--sanitize"],check=True)
    s=(src/"test_modes.cpp").read_text().replace("assert(!er11_hdr_resume(&p,1920,1080,n));","assert(hit==er11_hdr_resume(&p,1920,1080,n));")
    (t/"modes.cpp").write_text(s)
    for test in [t/"modes.cpp",src/"test_er19.cpp"]:
        subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror","-O2","-fsanitize=undefined","-fno-sanitize-recover=all","-Iinclude","-I"+str(vk),str(test),"-o",str(t/"check")],check=True)
        subprocess.run([str(t/"check")],check=True)
