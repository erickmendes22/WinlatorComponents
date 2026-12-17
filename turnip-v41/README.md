# Turnip V41 Elden Ring ER11

Reconstructed from ER8 build 23 (0bc216af9ac2846bd6b539c310a0cfee1edee306).
The recipe checks SHA-256 of the ER8 inputs before applying er11.patch.
ER9 and ER10 are excluded. The KGSL wait implementation is identical to ER8.

* A8xx directly packs the five graphics set-zero dwords including invalidation.
  Simple shared constants use the final linked pipeline classification.
* Direct dispatches with no embedded descriptor data emit constants in the
  main command stream. Identical CS driver parameters within one recording
  share an immutable upload. Every load packet and barrier is retained.
* The alternate IR3 schedule was rejected in all 44 synthetic trials in
  run 50004524148. The driver uses the ER8 compiler without a second trial.

* A8xx defers vertex buffer packets to the next draw. It tracks changed
  slots through partial binds, including null buffers. On data changes, only active slots
  are encoded. Initial draws, unknown layouts and layout-only expansions use the dense mask.
  Stride changes remain independent. Every new stream is immutable.
* Direct vertex parameter uploads cover the union of the constant and UBO
  ranges. Reuse checks the exact bytes and length within a recording.
  The driver always emits the original load packets. Counters report
  VFD words, equivalent dense words per generated stream, and VS uploads.

* A8xx dual-view buffer descriptors share their address calculation and
  the ER8 FDL format words. Complete graphics pushes can use their final
  allocation after ordered byte coverage is proved for every entry.
  Partial pushes and layout transitions retain the ER8 restoration path.
  CPU tests compare each entire pair with both original FDL encodings.

* A8xx static blend state now checks for the exact 3+2 G-buffer already
  handled by the ER8 dynamic path. Both the pipeline and actual subpass
  must match. Incomplete color writes, late depth, feedback and resolves
  retain the conservative classification. Existing LRZ safety checks remain.
  The static-mrt-matches counter counts eligibility, not GPU time saved.

## Performance checks

On ordinary pushes, --host-tests runs the CPU tests and checks the three
changed C++ translation units against generated Mesa headers. It bypasses
NDK preparation, driver linking, packaging and uploads. The Android job needs a current
performance.json and either a manual dispatch or a change to that file. Do not commit device logs. Run
`python3 turnip-v41/performance.py LOG` locally to inspect the intervals.
Use --export only with a matching logged source fingerprint. An independent
pre-release benchmark can supply the same aggregate fields checked by
performance.py. The source digest prevents reusing a previous result
after the code changes. Never use synthetic test fixtures as evidence.

The heavy-scene sample is based on the ER8 route at 720p. Use identical
settings, the same emulator version, and the same warmed route for each
comparison. The check requires three or more windows with at least 1,800
draws per frame and 90 G-buffer segments per sample. A high-draw window
missing its profile blocks approval. Every qualifying window must have
valid samples, zero compiles, at least 60 FPS, a sampled interval at most
16.67 ms, ordered-signal below 0.30 ms/frame and vkQueueSubmit below 90 us.
Review frame-time tails separately. Window averages alone cannot guarantee
that every frame meets the budget. Static counters and projections are
insufficient for release.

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
