#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
RECIPE="$(cd "$1" && pwd)"
export MESA_COMMIT=da3f9ea9b11fc3cf1967a4893a6a78d284652d52
export VARIANT=a8xx-patched
export BOOST_ROOT="$ROOT"
TURNIP_SOURCE_ID="$(cd "$ROOT" && python3 -B -c 'from performance import fingerprint; print(fingerprint())')"
export TURNIP_SOURCE_ID
export BOOST_OUTPUT="$ROOT/dist"
mkdir -p "$BOOST_OUTPUT"
test "$(git -C "$RECIPE" rev-parse HEAD)" = bd4d551b3bc41a97efe6f54c8314678f3ed32540
MODE="${2:-release}"
case "$MODE" in
    --host-tests) ;;
    --gow73) export ER16_DIAGNOSTIC=0 ;;
    --profile) export ER16_DIAGNOSTIC=1 ;;
    release) python3 "$ROOT/estimate.py" --release ;;
    *) exit 2 ;;
esac
python3 - "$RECIPE/build_turnip.sh" "$MODE" <<'PY'
import sys
from pathlib import Path
p = Path(sys.argv[1])
s = p.read_text()
old = "    apply_variant_patches\n    apply_android_ndk_fixes\n    build_android\n"
new = '''    apply_variant_patches
    apply_android_ndk_fixes
    test "$(git rev-parse HEAD)" = "$MESA_COMMIT"
    python3 -B "$REPO_ROOT/patches/a7xx/apply_a7xx_gen1_quirks.py"
    python3 -B "$BOOST_ROOT/apply_a7xx.py" "$PWD"
    python3 -B "$BOOST_ROOT/apply_r8.py" "$PWD"
    c++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined -I"$PWD/src/freedreno/vulkan" "$BOOST_ROOT/test_r8.cc" -o "$BOOST_OUTPUT/test-r8"
    "$BOOST_OUTPUT/test-r8" | tee "$BOOST_OUTPUT/r8-equivalence.txt"
    python3 -B "$BOOST_ROOT/apply_elden.py" "$PWD"
    python3 -B "$BOOST_ROOT/apply_er5.py" "$PWD/src/freedreno/vulkan"
    c++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined -I"$PWD/src/freedreno/vulkan" "$BOOST_ROOT/test_elden.cc" -o "$BOOST_OUTPUT/test-elden"
    "$BOOST_OUTPUT/test-elden"
    git apply "$BOOST_ROOT/er6.patch"
    git apply "$BOOST_ROOT/er8.patch"
    c++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$PWD/include" "$BOOST_ROOT/test_er8.cpp" -o "$BOOST_OUTPUT/test-er8"
    "$BOOST_OUTPUT/test-er8" | tee "$BOOST_OUTPUT/er8-test.txt"
    c++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined -I"$PWD/include" "$BOOST_ROOT/test_er7_mrt.cpp" -o "$BOOST_OUTPUT/test-er7-mrt"
    "$BOOST_OUTPUT/test-er7-mrt" | tee "$BOOST_OUTPUT/er7-mrt.txt"
    cp "$BOOST_ROOT"/{er8.h,er7_mrt.h} src/freedreno/vulkan/
    cp "$BOOST_ROOT"/er6_{pass,nir}.h src/freedreno/vulkan/
    cp "$BOOST_ROOT/test_er6_nir.cpp" src/freedreno/vulkan/
    # Exact ER8 build 23 inputs, before applying the ER11 delta.
    sha256sum -c <<'ER8_INPUTS'
cabf2cd653f3f1f806734b20b9ef1a2766e000b2e3b6d809b72cd147bc92a597  src/freedreno/vulkan/tu_autotune.h
7c46d0f566870165d1405244420c4b5603fdac9eb7892d703aff168fec322d76  src/freedreno/ir3/ir3_nir.c
462c752432fbff8afb959fbfac419c4e30b8cfb2663e95a978ff36717ae5bf61  src/freedreno/vulkan/er8.h
5b98d32963f1ad838ac2cc85fccb36d06d6885f0a727b7b5b1271a341a56be5d  src/freedreno/vulkan/er_push.h
b01b261178405b5f1860e1ba7394d8419687f406fe0ca89bc29cceafaf5608d8  src/freedreno/vulkan/tu_cmd_buffer.cc
630ef5f850514038971147482839acf14fb7c42c632a5431c139d8ace03b23d1  src/freedreno/vulkan/tu_cmd_buffer.h
c4376ca8a085cfcfc949c254f75ce4c76d58ef9902dd120368c3257c58918c37  src/freedreno/vulkan/tu_descriptor_set.cc
3769d62873ef92df6501e9b1b35e717c7b57eb6ee636db803ec0ef4d37041c46  src/freedreno/vulkan/tu_knl_kgsl.cc
87379ec00a2c5b155d5d8e2eecdd3c2feeb7432ac3e4a15599b3763bd5e5cb69  src/freedreno/vulkan/tu_pipeline.cc
2a182bf3cf22baaedd1947554b75ba5853c41c762fe395052e4e6521753f594d  src/freedreno/vulkan/tu_pipeline.h
58b95d17a44d48b3fdd22cf652e8842083da2d4033b8ee16c10544e317ffc264  src/freedreno/vulkan/tu_queue.h
5f21cc2fa75a3189aaaf76e24b7c52c33663361842f56ebee1a0b1dac1fbf85a  src/freedreno/vulkan/test_er6_nir.cpp
6344d34de094a5410f289e984e451c4e841f3421fcb5566a6e8c4aeaf6809853  src/freedreno/vulkan/tu_autotune.cc
79ca219a6bb30706d5802783dd7d0a21391641fa1e7cf8fdbeab150fb8c99b3a  src/freedreno/vulkan/tu_query_pool.cc
8eb3749a38ed65de4581ba89d9c7d588a03f158e2eab742c7bafe854804d6805  src/freedreno/vulkan/tu_shader.cc
fade6a9370f2e970ccfc9eed03c3e0fb3e00f9f96c8ace2219b66b9e46652e2b  src/freedreno/vulkan/tu_shader.h
1b31ea27a34554b81037c27534851ea0768f017ff875e7967229ea7899e7f027  src/freedreno/ir3/ir3_postsched.c
6b9d06d94cb73a5922c779b78cb60cf917bd285e4613a0730f3523f53de5503b  src/freedreno/ir3/ir3_shader.h
50a433685c0cfbd0ba8ff1551c83dd45fe7ae664ad591b47ad688e4080dd03fc  src/freedreno/fdl/fd6_ssbo_equivalence_test.cc
ER8_INPUTS
    git apply --check "$BOOST_ROOT/er11.patch"
    git apply "$BOOST_ROOT/er11.patch"
    git apply "$BOOST_ROOT/er11-release.patch"
    git apply "$BOOST_ROOT/er11-sat.patch"
    git apply "$BOOST_ROOT/er11-next.patch"
    git apply "$BOOST_ROOT/er11-tail.patch"
    git apply "$BOOST_ROOT/er11-link.patch"
    git apply "$BOOST_ROOT/er11-pages.patch"
    git apply "$BOOST_ROOT/er11-vertex.patch"
    git apply "$BOOST_ROOT/er11-issue.patch"
    git apply "$BOOST_ROOT/er11-history.patch"
    git apply "$BOOST_ROOT/er11-two.patch"
    git apply "$BOOST_ROOT/er11-depth.patch"
    git apply "$BOOST_ROOT/er11-address.patch"
    git apply "$BOOST_ROOT/er12-submit.patch"
    git apply "$BOOST_ROOT/er13.patch"
    git apply "$BOOST_ROOT/er14.patch"
    git apply "$BOOST_ROOT/er14-five.patch"
    git apply "$BOOST_ROOT/er15.patch"
    git apply "$BOOST_ROOT/er16-tiling.patch"
    git apply "$BOOST_ROOT/gow53.patch"
    python3 -B "$BOOST_ROOT/apply_gow47.py"
    python3 -B "$BOOST_ROOT/apply_gow49.py"
    cp "$BOOST_ROOT/er16_tiling.h" src/freedreno/vulkan/
    if [[ "${ER16_DIAGNOSTIC:-0}" == 1 ]]; then
        sed -i '1i#define ER16_PROFILE 1' src/freedreno/vulkan/er16_tiling.h
    fi
    python3 -B "$BOOST_ROOT/test_er16_tiles.py" "$PWD" --sanitize
    python3 -B "$BOOST_ROOT/test_er16_tiles.py" "$PWD" | tee "$BOOST_OUTPUT/tiles16.txt"
    cp "$BOOST_ROOT"/{er15.h,er15_poll.h} src/freedreno/vulkan/
    python3 -B "$BOOST_ROOT/tests/er15/run.py" "$PWD" --sanitize
    python3 -B "$BOOST_ROOT/tests/er15/run.py" "$PWD" | tee "$BOOST_OUTPUT/cpu15.txt"
    cp "$BOOST_ROOT"/{er13_shader.h,er13_hints.h} src/freedreno/ir3/
    cp "$BOOST_ROOT/er11_address.h" src/freedreno/ir3/
    cp "$BOOST_ROOT/er11_release.h" src/freedreno/vulkan/
    c++ -std=c++17 -O3 -Wall -Wextra -Werror -pthread "$BOOST_ROOT/test_submit.cpp" -o "$BOOST_OUTPUT/test-submit"
    "$BOOST_OUTPUT/test-submit" | tee "$BOOST_OUTPUT/submit-test.txt"
    c++ -std=c++17 -O3 -Wall -Wextra -Werror -pthread "$BOOST_ROOT/test_release.cpp" -o "$BOOST_OUTPUT/test-release"
    "$BOOST_OUTPUT/test-release" | tee "$BOOST_OUTPUT/release-test.txt"
    cp "$BOOST_ROOT"/{test_er11_ir3.cpp,er11_sat.h,er11_address.h,er13_shader.h} src/freedreno/vulkan/
    c++ -O2 -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined "$BOOST_ROOT/test_unorm.cpp" -o "$BOOST_OUTPUT/test-unorm"
    "$BOOST_OUTPUT/test-unorm" | tee "$BOOST_OUTPUT/unorm.txt"
    python3 "$BOOST_ROOT/test_dependency.py" > "$BOOST_OUTPUT/test-dep.cpp"
    c++ -O3 -std=c++17 -I"$PWD/include" "$BOOST_OUTPUT/test-dep.cpp" -o "$BOOST_OUTPUT/test-dep"
    "$BOOST_OUTPUT/test-dep" | tee "$BOOST_OUTPUT/dep-test.txt"
    c++ -O3 -std=c++17 -Wall -Wextra -Werror -I"$PWD/include" -I"$PWD/src/freedreno/vulkan" "$BOOST_ROOT/test_runs.cpp" -o "$BOOST_OUTPUT/test-runs"
    "$BOOST_OUTPUT/test-runs" | tee "$BOOST_OUTPUT/runs-test.txt"
    c++ -O2 -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$PWD/include" -I"$PWD/src/freedreno/vulkan" "$BOOST_ROOT/test_modes.cpp" -o "$BOOST_OUTPUT/test-modes"
    "$BOOST_OUTPUT/test-modes" | tee "$BOOST_OUTPUT/modes-test.txt"
    c++ -O2 -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$PWD/include" -I"$PWD/src/freedreno/vulkan" "$BOOST_ROOT/test_static_mrt.cpp" -o "$BOOST_OUTPUT/test-static-mrt"
    "$BOOST_OUTPUT/test-static-mrt" | tee "$BOOST_OUTPUT/static-mrt-test.txt"
    sed -i "s/ER11 source=/ER15 source=/;s/ER11 cmd set0=/ER15 cmd set0=/;s/ER11_SOURCE_ID/$TURNIP_SOURCE_ID/" src/freedreno/vulkan/tu_cmd_buffer.cc
    c++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$PWD/src/freedreno/vulkan" "$BOOST_ROOT/test_er11.cpp" -o "$BOOST_OUTPUT/test-er11"
    "$BOOST_OUTPUT/test-er11" | tee "$BOOST_OUTPUT/er11-test.txt"
    c++ -O2 -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$PWD/src/freedreno/vulkan" "$BOOST_ROOT/test_vfd.cpp" -o "$BOOST_OUTPUT/test-vfd"
    "$BOOST_OUTPUT/test-vfd" | tee "$BOOST_OUTPUT/vfd-test.txt"
    cat >> src/freedreno/vulkan/meson.build <<'MESON'

if not meson.is_cross_build()
  executable('er11_ir3', 'test_er11_ir3.cpp',
    link_with: libfreedreno_ir3,
    link_args: ld_args_build_id,
    dependencies: [idep_libir3decode, idep_mesautil, idep_nir, idep_vtn],
    include_directories: [inc_freedreno, inc_include, inc_src],
    build_by_default: false)
  executable('er6_nir_test', 'test_er6_nir.cpp',
    dependencies: [idep_mesautil, idep_nir],
    include_directories: [inc_include, inc_src],
    build_by_default: false)
endif
MESON
    c++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined "$BOOST_ROOT/test_er6.cc" -o "$BOOST_OUTPUT/test-er6"
    "$BOOST_OUTPUT/test-er6" | tee "$BOOST_OUTPUT/er6-test.txt"
    git diff --check
    git add -A
    git diff --cached --binary > "$BOOST_OUTPUT/mesa.patch"
    test -s "$BOOST_OUTPUT/mesa.patch"
    # Compile and run the real Mesa FDL encoder test on the CI host.
    # No Vulkan device or Android device is needed for bitwise equivalence.
    meson setup "$BOOST_OUTPUT/host-fdl" "$PWD" --buildtype=release -Db_ndebug=false -Dplatforms= -Dgallium-drivers= -Dvulkan-drivers=freedreno -Dfreedreno-kmds=kgsl -Dopengl=false -Dgles1=disabled -Dgles2=disabled -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dllvm=disabled -Dvideo-codecs=
    ninja -C "$BOOST_OUTPUT/host-fdl" src/freedreno/fdl/fd6_ssbo_equivalence
    "$BOOST_OUTPUT/host-fdl/src/freedreno/fdl/fd6_ssbo_equivalence" | tee "$BOOST_OUTPUT/fdl-equivalence.txt"
    ninja -C "$BOOST_OUTPUT/host-fdl" src/freedreno/vulkan/er6_nir_test
    "$BOOST_OUTPUT/host-fdl/src/freedreno/vulkan/er6_nir_test" | tee -a "$BOOST_OUTPUT/er6-test.txt"
    ninja -C "$BOOST_OUTPUT/host-fdl" src/freedreno/vulkan/er11_ir3
    cp "$BOOST_OUTPUT/host-fdl/src/freedreno/vulkan/er11_ir3" "$BOOST_OUTPUT/"
    "$BOOST_OUTPUT/er11_ir3" | tee "$BOOST_OUTPUT/ir3-export.txt"
    build_android
'''
assert s.count(old) == 1, "Exact V41 main hook missing"
if sys.argv[2] == "--host-tests":
    # No NDK, no shared library, no Android package. Request individual
    # translation units only, to check generated register headers and ABI.
    start = s.index('    if [ ! -d "$WORKDIR/$NDKVER" ]; then')
    end = s.index('    rm -rf "$WORKDIR/mesa"', start)
    s = s[:start] + s[end:]
    s = s.replace("    package_driver\n", "", 1)
    new = new.replace("    build_android\n", """
    host="$BOOST_OUTPUT/host-fdl"
    (cd "$host" && python3 "$BOOST_ROOT/offline_link.py")
    ninja -C "$host" -t targets all > "$host/targets.txt"
    for unit in tu_cmd_buffer tu_pipeline tu_shader tu_descriptor_set tu_autotune tu_queue tu_knl_kgsl tu_util ir3_nir; do
        target=$(awk -F: -v name="$unit" '$1 ~ ("/" name "[.]cc?[.]o$") {print $1; exit}' "$host/targets.txt")
        test -n "$target"
        ninja -C "$host" "$target"
    done
    echo "PASS host validation only"
""")
    assert "    build_android" not in new and "    package_driver" not in s[s.index("main() {"):]
p.write_text(s.replace(old, new, 1))
PY
bash -n "$RECIPE/build_turnip.sh"
(cd "$RECIPE" && bash build_turnip.sh)
if [[ "$MODE" == --host-tests ]]; then
    test -z "$(find "$RECIPE/turnip_workdir" "$BOOST_OUTPUT" -name 'libvulkan_freedreno.so' -o -name 'Turnip*.zip')"
    exit 0
fi
python3 "$ROOT/package.py" "$RECIPE/turnip_workdir" "$BOOST_OUTPUT" "$MODE"
git -C "$RECIPE" archive --format=tar.gz HEAD > "$BOOST_OUTPUT/recipe-original.tar.gz"
git -C "$RECIPE/turnip_workdir/mesa" archive --format=tar.gz HEAD > "$BOOST_OUTPUT/mesa-base.tar.gz"
cp "$ROOT/apply_a7xx.py" "$ROOT/build.sh" "$ROOT/package.py" "$ROOT/README.md" "$ROOT/tu_gen78_r6.h" "$ROOT/test_r6.cc" "$ROOT/fd6_ssbo_equivalence_test.cc" "$ROOT/r6.patch" "$ROOT/r8.patch" "$ROOT/tu_gen78_r8.h" "$ROOT/apply_r8.py" "$ROOT/test_r8.cc" "$BOOST_OUTPUT/"

cp "$ROOT"/{gow83.h,gow78.h,end78.h,late79.h,gow66.h,gow66_table.h,gow66_range.h,imply66.h,end66.h,gow65_vote.h,interval65.h,rel65.h,cross65.h,share65.h,rank65.h,discard65.h,vec65.h,quad65.h,gow_timing.h,gow55.h,gow60.h,gow61.h,gow62.h,gow53.h,gow53.patch,test_gow53.cpp,gow51.h,gow50.h,selector.h,quad50.h,test_gow50.cpp,gow49.h,apply_gow49.py,test_gow49.cpp,apply_gow47.py,apply_elden.py,apply_er5.py,er_push.h,tu_elden.h,test_elden.cc,er6.patch,er6_pass.h,er6_nir.h,test_er6.cc,test_er6_nir.cpp,er8.patch,er8.h,er7_mrt.h,test_er7_mrt.cpp,test_er8.cpp,er11.patch,er11-release.patch,er11-sat.patch,er11-next.patch,er11-tail.patch,er11-link.patch,er11-pages.patch,er11-vertex.patch,er11-issue.patch,er11-history.patch,er11-two.patch,er11-depth.patch,er11-address.patch,er12-submit.patch,er13.patch,er14.patch,er14-five.patch,er15.patch,er16-tiling.patch,er16_tiling.h,er16_tile_oracle.inc,test_er16_tiles.py,er15.h,er15_poll.h,er13_shader.h,er13_hints.h,test_submit.cpp,er11_address.h,offline_link.py,er11_release.h,test_release.cpp,test_er11_ir3.cpp,er11_sat.h,test_unorm.cpp,test_er11.cpp,test_vfd.cpp,test_static_mrt.cpp,test_modes.cpp,test_runs.cpp,test_dependency.py,estimate.py,performance.py,test_performance.py} "$BOOST_OUTPUT/"
(cd "$BOOST_OUTPUT" && sha256sum -c SHA256SUMS)
