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
    python3 -B "$BOOST_ROOT/r3_overlay.py" "$PWD"
    git diff --check
    git add -A
    git diff --cached --binary > "$BOOST_OUTPUT/mesa.patch"
    test -s "$BOOST_OUTPUT/mesa.patch"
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
cp "$ROOT/apply_a7xx.py" "$ROOT/build.sh" "$ROOT/package.py" "$ROOT/README.md" "$ROOT/r3_overlay.py" "$ROOT/tu_a7xx_cache.h" "$ROOT/test_cache.cc" "$BOOST_OUTPUT/"
