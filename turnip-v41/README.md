# Turnip V41 Patched A7xx/A8xx Boost R12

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

## R8 (Gen7/8)
Log 25: R7 has 0 skipped graphics binds out of 4,424,002; compute rebind elimination still works (1,353,878/1,525,294). Matched heavy windows R6 36.45 vs R7 35.30 flips/s. Revert the complete R7 overlay and build directly on R6. No claim that the zero-hit graphics proof alone caused the regression.

TLOU's real descriptor path uses VkDescriptorUpdateTemplate for the compact buffer and mixed cases. The log reports about 98% packed compute and about 74% packed/mixed graphics; those bypass the plain push write shortcut from R7. Classify push templates once at creation: storage-only or plain single-element. Traverse original entries in original order with the same exact R6 buffer/image/sampler encoders; arrays, dynamic/inline/RT/immutable sampler and unknown types use the original loop. No cached descriptor contents, no removed GPU state or barriers. Call the original internal descriptor bind directly for Gen7/8 compute/graphics using the exact original wrapper arguments. Avoid redundant substream reserve_space call when sufficient space exists, and reuse the already selected BO for offset. OOM, growth and reset unchanged. Bounded template class counters in original R6 report.

The heavy scene uses direct rendering after physics handoff, with the parallel draw-pipe disabled and command CPU still ~26ms/flip. The previous separate TLOU queue watermark patch is NOT relevant to that heavy path and is not part of this driver. No APK changes. A driver cannot directly optimize application-side SRT, resource resolution and pipeline lookup. Preserve the R6 baseline for isolated comparisons.

Local ASan/UBSan tests: 20,000 randomized entry-order/offset equivalence cases using mock encoders, including overlapping destinations, and generic fallback tests. This proves helper traversal, not actual GPU execution. CI repeats real R6 FDL descriptor parity and R8 helper tests and builds the Android ICD. No hardware or FPS claim yet.

## R11
Rebuild R8 from pinned Mesa and the original recipe, then assemble and link
fast.S using GNU AArch64 binutils. The plain path handles 0, 2, 3, 6 and
mixed storage type 7 with the original generation-specific SSBO writer.
Fallback restores the original context before invoking the generic path.
Standalone storage and synchronization stay unchanged. R9 is historical.
The ELF transformation is specific to this exact R8 revision. Reject any
unexpected hash, address, instruction, load alignment or output mismatch.
No prebuilt driver is used as a CI input. The recipe also publishes the
Mesa patch, source archives, assembly, verification scripts and checksums.

## R12
For nonzero storage addresses in mixed templates, call the original generation's
format-13 encoder directly when the device requests just that one descriptor.
Keep the full writer for null and extended formats. The recipe retains the
apply_r11.py filename and checks the new code length, SHA-256 and both branch
targets. The standalone storage loop, compiler and queue ordering are unchanged.
