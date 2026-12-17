# Turnip V41 Elden Ring ER11

Reconstructed from ER8 build 23 (0bc216af9ac2846bd6b539c310a0cfee1edee306).
The recipe checks SHA-256 of the ER8 inputs before applying er11.patch.
ER9 and ER10 are excluded. The KGSL wait implementation is identical to ER8.

* A8xx directly packs the five graphics set-zero dwords including invalidation.
  Simple shared constants use the final linked pipeline classification.
* Direct dispatches with no embedded descriptor data emit constants in the
  main command stream. Identical CS driver parameters within one recording
  share an immutable upload. Every load packet and barrier is retained.
* Eligible single-sample fragment shaders with stalls or NOPs get a second
  post-RA schedule on compilation. Both candidates use the same NIR. Keep
  the trial only if it reduces static cost within the resource checks in
  er11_ir3.h. Cold shader compilation can cost more. No FPS is inferred.
* Inspect ER11 cmd and ER11 IR3 per-thread counters. Compare repeated warm
  runs on the same emulator version, rendering settings and route.
  Offline A830/A840 tests exercise synthetic NIR, not game frames.

## Original ER8 notes

Experimental Android A8xx build based on ER7 (55bf2dd) and Mesa da3f9ea.
The ER7 trial schedule helped some synthetic shaders but was unused in
the sampled game shaders. ER8 keeps the ER6 shader path and ER7's
three-target G-buffer and LRZ checks. It removes the extra shader compile
and the per-draw MRT logging. Resolution, precision, sampling policy,
barriers and shadow alpha tests are unchanged.

## What to measure

* Ordered, complete 64-byte-slot graphics templates can group adjacent
  inputs by type. The grouped path needs eight or more entries and
  at least three entries per run on average. Short and alternating
  templates keep the flat loop. Both paths read fresh payloads in order.
  Unsupported layouts still use the previous path. A complete set-zero
  push with no dynamic or inline data updates the binding directly.
* Incremental updates omit repeated disables of an already disabled
  descriptor prefetch group. Full state restores, live groups, base
  updates and cache invalidations are still emitted.
* Short KGSL command lists start in the submit allocation and grow on
  demand. WAIT_ALL can use one kernel wait for resolved timestamps on
  the same queue and context, retaining the absolute deadline. Mixed
  states and ambiguous timestamp ranges use the original wait loop.

Log counters are cumulative per thread. ER8 thread reports planned
template uses, fast set-zero binds and empty-load-skips (three dwords
per group). ER8 KGSL reports coalesced waits on the first hit and at
4096 boundaries. These count work avoided, not time saved.

## Build and compare

Run the GitHub Actions workflow on turnip-v41-elden-ring-er8. It applies
er8.patch directly after er6.patch. Historical ER7 shader trial files
are unused. The host tests cover descriptor traversal, disabled state
transitions, timestamp wraparound and fallbacks as well as the previous
MRT, NIR, render-mode and FDL tests.

Install the driver artifact ZIP with meta.json and libvulkan_freedreno.so
at the root. Keep ER7 installed for rollback. Warm each build on the same
save, camera path, settings and thermal conditions. Check shadows, foliage,
lighting and stability before comparing CPU time per frame, p99, GPU
work excluding inter-submit gaps, and the gaps separately. Compare
windows with similar draw counts. No on-device gains are assumed.
