# Turnip V41 Patched A7xx/A8xx Boost R6

Pinned StevenMXZ V41 Patched recipe v27-r4 bd4d551b3bc41a97efe6f54c8314678f3ed32540, Mesa da3f9ea9b11fc3cf1967a4893a6a78d284652d52. Same branch and NDK cache as R5. Mesa/Freedreno and original StevenMXZ credits and licenses retained in the corresponding source archive.

## R5 evidence
Three distinct A750 TLOU sessions (logs 21/22) have no recorded ErrorDeviceLost. Last counters: 747137/836938, 1509099/1736161, 1868723/2037041 compute binds skipped; 34368302, 69418554, 85961258 estimated IB dwords avoided. The push-cache had zero hits in 234970 candidates. Matched heavy scene R4 32.10 vs R5 35.40 FPS, light 79.55 vs 85.60. These are A750 results, not A8xx benchmarks; the counter is recorded state size plus indirect packet size, not physical bandwidth.

## R6
- Preserve the exact R5 state/cursor proof and Gen7 eligibility, including resets, stale state, indirect/unaligned dispatch, predication, oversized shaders, ray intersection, secondary buffers and graphics invalidation exclusions.
- Extend it to standard direct compute on Gen8, excluding emulated half-wave shaders and forced concurrent binning. Mesh emulation marks compute program stale in the original driver, so it cannot reuse an invalidated state. Preserve Gen8 SP_CS_BINDLESS_INVALIDATE and all descriptor invalidation, synchronization, dispatch, KGSL alias, mesh and instruction-cache workarounds. No cross-generation register overrides.
- Remove the zero-hit push descriptor reuse cache entirely, including its overhead and counters.
- Specialize SSBO encoding for R8/R16/R32_UINT on Gen7 and Gen8: constant format words generated once by the original encoder, compile-time element widths, and unchanged dynamic address/range/emulation encoding. Remove the duplicate whole-descriptor zero fill for non-null Gen7/8 SSBOs; FDL still initializes every descriptor. Null and generic-format paths preserved. Gen6 uses the generic encoder.
- Log Gen7 and Gen8 separately, actual skipped binds and logical dwords avoided.

## Validation
Local exact-key and generation tests passed with UBSan. The complete 17-hunk patch applied to the reconstructed V41 source, and resulting modified files matched. The CI checks the exact locally tested patch and test hashes, repeats unit tests, and builds/runs a native Mesa FDL differential test (480000 full 64-byte comparisons across Gen6/7/8, format/size/address variations and both emulation modes). It then compiles the Android driver and validates the installer. Native equivalence and Android build are pending at commit time. Hardware stability, Gen8 gain and R6 incremental gain have not been measured.

## R7 (A7xx/A8xx)
R6 remains intact. Elite logs V41 vs R6 show 59.55 vs 60.30 FPS in comparable heavy windows, CPU recorder 9.47 vs 8.52ms/flip; 1,291,366 of 1,469,195 compute binds skipped. Stage A command CPU remains the bottleneck (about 15.32ms/flip) and is upstream of Vulkan recording, so a separate emulator optimization is needed to directly reduce it.

R7 skips the ten static graphics program groups only after a successful direct draw in the same primary command buffer, with exact program/pass/subpass, both stream cursors and draw counter, no pending graphics program/dynamic state, no RT, tessellation, FDM, multiview, writable groups, predication, secondary command execution, debug or suspended rendering. VS/FS-only pipelines qualify. Static/dynamic state application, descriptors, shader constants, synchronization, A8xx quirks and R6 compute proof remain. Plain push writes resolve the override handle once and use the existing encoders and offsets for exact non-dynamic non-immutable bindings; all other writes fall back. Direct compute packet payload is written in bulk with exactly the original words and debug fallback. Separate graphics bind/skip/logical dword counters.

Local patch application against reconstructed R6 and UBSan exact-state tests passed. CI repeats R6 real FDL bitwise tests, R7 exact-state tests and Android compilation. No device stability or R7 FPS gain claimed yet. Compare on unchanged emulator APK first; do not combine driver and emulator changes in the same A/B test.
