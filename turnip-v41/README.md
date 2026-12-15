# Turnip V41 Patched A7xx/A8xx Boost R9 (R5 recovery baseline)

Pinned StevenMXZ V41 Patched recipe v27-r4 bd4d551b3bc41a97efe6f54c8314678f3ed32540, Mesa da3f9ea9b11fc3cf1967a4893a6a78d284652d52. Same branch, build recipe and NDK cache. Mesa/Freedreno and original StevenMXZ credits/licenses retained in corresponding source archive.

## Motivation
Logs 21-24: R5 vs R6 on A750, heavy 36.25 vs 36.45 FPS, light 85.60 vs 84.05 FPS (narrower matched light subset 84.77 vs 83.87). Recorder CPU heavy 11.77 vs 10.36 ms/frame, but frame time barely changed; several queue/dependency waits increased. These correlations do not isolate the cause. R6 on A830 showed compute rebind eligibility working (1,291,366/1,469,195 binds skipped), no observed device loss in the compared sessions. R7/R8 were reverted for lack of gains/regressions.

## R9 scope
Return to the R5 behavior plus two changes already requested: remove the zero-hit push descriptor cache and retain Gen8 extension of compute rebind elimination. The exact compute portion of the successfully compiled R6 patch is preserved verbatim, except the diagnostic version string. It includes the R5 identity/cursor proof, existing Gen8 exclusions and reset/invalidation paths. No new GPU heuristics, no command reordering, no new synchronization changes.
- Revert both R6 SSBO specializations: original generic FDL encoder and original descriptor-wide memset on all generations.
- No R7 or R8 overlays.
- Keep original V41 A8xx-specific patches and original Gen1 compatibility fixes.
- Keep bounded per-generation compute bind counters.
- Do not alter TLOU APK.

## Validation
The source overlay is restricted to tu_cmd_buffer.h/.cc plus the unchanged tested rebind helper. CI verifies the original descriptor and FDL files byte-for-byte before/after the overlay, checks no zero-hit push cache remains, runs the unchanged R6 UBSan exact-key/generation eligibility tests, applies the patch against the pinned V41 source, compiles Android ARM64 and validates the installer. No new FDL equivalence run is required because that encoder is restored and checked unchanged. This build isolates removal of the two SSBO changes as a group relative to R6. It does not establish which of those changes caused the observed differences. A subsequent one-at-a-time test, only if warranted, can separate their effects. No on-device performance or stability claim before measurement.
