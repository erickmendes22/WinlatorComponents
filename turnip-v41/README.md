# Turnip V41 Patched A7xx Boost R5

Pinned StevenMXZ V41 Patched recipe v27-r4 bd4d551b3bc41a97efe6f54c8314678f3ed32540, Mesa da3f9ea9b11fc3cf1967a4893a6a78d284652d52. Original licenses and credits included in corresponding source. All R4 GCM, prefetch-order and independent instruction-cache policy changes are removed, restoring the original compiler and render policy. The A7xx Gen1 compatibility overrides from the original A7xx recipe remain.

## Evidence

R4 logs 19/20, matched work at 720p on A750: heavy 32.10 vs R3 31.88 flips/s, light 79.55 vs 78.53, intermediate 62.35 vs 62.20. Differences are small, and the prior session in log 20 ended with ErrorDeviceLost. R4 modified 958–979 of the first 2048 GCM-tested shaders in each session, without demonstrated corresponding GPU savings. Exact cause of device loss is not known.

TLOU's Vulkan compute pipeline creation requests subgroup size 64, and BindResources uses push descriptors when supported. The driver originally emits a static shader-state IB even for redundant compute pipeline binds. Its full push descriptor path always allocates GPU memory and encodes/copies buffer descriptors. R5 addresses these two paths, not speculative shader scheduling.

## Changes

- A7xx only: skip a repeated compute shader-state IB after an eligible direct dispatch, when the shader and load-state identity, main command cursor, IB entry count and BO counts match exactly. Exclude predication, render passes/suspended chains, stale/debug/writeable states, ray intersection, oversized shaders, indirect and unaligned dispatches. Secondary command execution and reset invalidate reuse. Descriptor emission, all dispatches and barriers remain original.
- A7xx compute only: reuse a previous immutable full, ordered single-element buffer-only push descriptor allocation when the exact layout, set, address and encoded range match for all bindings. Eight-binding limit. Preserve normal descriptor binding and invalidation. Partial writes, arrays, images, inline uniforms, dynamic offsets, extension chains and template updates fall back. No GPU-produced content is cached.
- Bounded aggregate counters every 1024 ended command buffers: eligible push candidates, actual hits, bytes avoided, binds skipped, and recorded IB dwords avoided. These count actual command/descriptor savings, not FPS or GPU time.

## Validation

Patch anchors and git apply --check passed on the locally reconstructed V41 source; exact-key and cursor mismatch unit tests passed with UBSan. The workflow repeats tests, builds the Android ARM64 ICD and validates ELF and root-only installer contents using the existing NDK cache. Neither complete device stability nor FPS gains can be claimed before on-device validation. Compare with original V41 under identical workloads, and inspect R5 hit counters. No changes to hardware capability advertisements, shader semantics, GPU cache policy or A8xx execution paths.
