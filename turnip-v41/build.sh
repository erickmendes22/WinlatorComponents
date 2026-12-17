#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
RECIPE="$(cd "$1" && pwd)"
export MESA_COMMIT=da3f9ea9b11fc3cf1967a4893a6a78d284652d52
export VARIANT=a8xx-patched
export BOOST_ROOT="$ROOT"
export BOOST_OUTPUT="$ROOT/dist"
mkdir -p "$BOOST_OUTPUT"
test "$(git -C "$RECIPE" rev-parse HEAD)" = bd4d551b3bc41a97efe6f54c8314678f3ed32540
python3 - "$RECIPE/build_turnip.sh" <<'PY'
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
    cp "$BOOST_ROOT"/{er8.h,er7_mrt.h} src/freedreno/vulkan/
    git apply "$BOOST_ROOT/er9.patch"
    cp "$BOOST_ROOT"/er6_{pass,nir}.h src/freedreno/vulkan/
    cp "$BOOST_ROOT/test_er6_nir.cpp" src/freedreno/vulkan/
    git apply --check "$BOOST_ROOT/er10.patch"
    git apply "$BOOST_ROOT/er10.patch"
    for test in er8 er9 er10; do
        cp "$BOOST_ROOT/test_$test.cpp" "$BOOST_OUTPUT/replay-$test.cpp"
        c++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$PWD/src/freedreno/vulkan" -I"$PWD/include" "$BOOST_OUTPUT/replay-$test.cpp" -o "$BOOST_OUTPUT/test-$test"
        "$BOOST_OUTPUT/test-$test" | tee "$BOOST_OUTPUT/$test-test.txt"
    done
    c++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=undefined -I"$PWD/include" "$BOOST_ROOT/test_er7_mrt.cpp" -o "$BOOST_OUTPUT/test-er7-mrt"
    "$BOOST_OUTPUT/test-er7-mrt" | tee "$BOOST_OUTPUT/er7-mrt.txt"
    python3 "$BOOST_ROOT/extract_er9.py" src/freedreno/vulkan "$BOOST_OUTPUT/emitter.h"
    c++ -std=c++17 -O3 -Wall -Wextra -Werror -I"$BOOST_OUTPUT" -I"$PWD/src/freedreno/vulkan" -I"$PWD/include" "$BOOST_ROOT/test_er9_stream.cpp" -o "$BOOST_OUTPUT/test-stream"
    "$BOOST_OUTPUT/test-stream" | tee "$BOOST_OUTPUT/er9-stream.txt"
    cat >> src/freedreno/vulkan/meson.build <<'MESON'

if not meson.is_cross_build()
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
    build_android
'''
assert s.count(old) == 1, "Exact V41 main hook missing"
p.write_text(s.replace(old, new, 1))
PY
bash -n "$RECIPE/build_turnip.sh"
(cd "$RECIPE" && bash build_turnip.sh)
python3 "$ROOT/package.py" "$RECIPE/turnip_workdir" "$BOOST_OUTPUT"
git -C "$RECIPE" archive --format=tar.gz HEAD > "$BOOST_OUTPUT/recipe-original.tar.gz"
git -C "$RECIPE/turnip_workdir/mesa" archive --format=tar.gz HEAD > "$BOOST_OUTPUT/mesa-base.tar.gz"
cp "$ROOT/apply_a7xx.py" "$ROOT/build.sh" "$ROOT/package.py" "$ROOT/README.md" "$ROOT/tu_gen78_r6.h" "$ROOT/test_r6.cc" "$ROOT/fd6_ssbo_equivalence_test.cc" "$ROOT/r6.patch" "$ROOT/r8.patch" "$ROOT/tu_gen78_r8.h" "$ROOT/apply_r8.py" "$ROOT/test_r8.cc" "$BOOST_OUTPUT/"

cp "$ROOT"/{apply_elden.py,apply_er5.py,er_push.h,tu_elden.h,test_elden.cc,er6.patch,er6_pass.h,er6_nir.h,test_er6.cc,test_er6_nir.cpp,er8.patch,er8.h,er7_mrt.h,test_er7_mrt.cpp,test_er8.cpp,er9.patch,test_er9.cpp,bench_er9.cpp,test_er9_stream.cpp,extract_er9.py,er10.patch,test_er10.cpp} "$BOOST_OUTPUT/"
(cd "$BOOST_OUTPUT" && sha256sum -c SHA256SUMS)
