# Turnip V41 Patched A7xx Boost R4

Pinned original StevenMXZ V41 Patched recipe v27-r4 bd4d551b3bc41a97efe6f54c8314678f3ed32540, Mesa da3f9ea9b11fc3cf1967a4893a6a78d284652d52. Same branch. Credits: Mesa/Freedreno and StevenMXZ; original licenses/credits included in source artifact. This revision restores original V41 command stream, GPU synchronization, shader shuffle lowering and buffer lifetimes (removes R1/R3 custom changes). Original A7xx gen1 compatibility override retained.

## Evidence
R3 logs 17/18: A750 at 903MHz, same 720p. Heavy 31.88 FPS, 2124-2143 draw calls/frame, 1478-1500 dispatches/frame, 26.49ms command CPU/frame. R1 31.97 FPS and R2 31.83 FPS. Light 78.93 FPS vs R1 78.10. No DeviceLost found in the two R3 sessions; this is not a general stability guarantee. Recorder cost decreased but total frame cost did not. R1/R2/R3 overlays are removed to isolate actual shader optimization. No prior measured FPS increase is claimed.

The original V41 adds Gen8 profile helper functions but there are no call sites using the new efficiency/latency/profile helpers in this pinned tree. A8xx virtual IB alias and required half subgroup size patches are hardware/feature-specific. On A750, preamble-based shader const loads and descriptor prefetch already exist. Copying Gen8 register sizes or forcing wave32/latencies would be unsafe.

## R4 changes
* IR3: enable existing NIR global code motion with weak value numbering once after the initial canonical optimization loop on non-internal A7xx compute/fragment shaders. Respects explicit GCM override. Pressure limit derived from the existing physical register file (48 scalar live components on A750) to target four double-wave pairs. Normal register allocator and hardware limits remain authoritative. This can reduce repeated ALU/address work in loops; no precise arithmetic or synchronization changes.
* IR3: prioritize descriptor prefetch candidates outside nested control flow; then consider other candidates using existing budget, validation and rematerialization logic. A6xx/A8xx traversal remains original. This is a selection heuristic, not guaranteed memory reduction.
* A750 shadPS4: turn on the Mesa-supported independent I-cache-miss mode only for the emulator's exact Vulkan application profile (confirmed in vk_platform.cpp). Mesa already guards the register bit by has_independent_icache_miss (A750 family). Upstream notes divergent instruction-fetch workloads can benefit while uniform misses can regress; no global enablement. This is a hardware-specific performance candidate.
* Low-volume stderr counter of actual GCM changed/tested shaders at powers of two. No per-draw logging.

## Validation
All 8 edit anchors checked on the reconstructed successful V41/R1 source. Local C policy tests (UBSan) passed: pressure limits, generation/stage gates, explicit overrides and prefetch traversal. CI repeats policy tests and compiles the real Android driver using the same cached NDK, checks ELF and root-only installer ZIP. These tests do not demonstrate actual generated instruction counts, GPU timing, image correctness, device stability or FPS improvement. Compare same scenes and normalized work with the original V41, monitor driver-loss and first/second run shader caches. The diagnostic counter measures changes to NIR, not saved GPU instructions.
