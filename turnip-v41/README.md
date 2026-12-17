# Turnip V41 Elden Ring ER11

Reconstructed from ER8 build 23 (0bc216af9ac2846bd6b539c310a0cfee1edee306).
The recipe verifies the ER8 inputs before applying the ER11 patches.
ER9 and ER10 are excluded. The KGSL wait implementation is identical to ER8.

* A8xx directly packs the five graphics set-zero dwords including invalidation.
  Simple shared constants use the final linked pipeline classification.
* Direct dispatches with no embedded descriptor data emit constants in the
  main command stream. Identical CS driver parameters within one recording
  share an immutable upload. Every load packet and barrier is retained.
* The first alternate IR3 schedule was rejected in all 44 synthetic trials in
  run 50004524148. The driver compiles each variant once.
* A840 (0x44050a31) has an optional FP32 export pass for the single-sample,
  unblended, normalized 3+2 G-buffer. After scalarization it folds NaN-to-zero
  selects into saturation on live color lanes. It checks actual output uses
  to preserve reads and shared values. Compact cutouts can use Mesa value
  numbering on repeated texture bindings and late ALU selection on short
  conditionals. The A830 retains its existing export path because the offline
  issue-plus-stall cost rose in five secondary cases.
* Fixed-offset SSBO reads retain ER8 vectorization. Combining separated
  constant loads competed with contiguous vec4 runs and could add a load.
  Vertex SSBO loads also keep the original grouping. The linked comparison
  caught longer schedules or more estimated stalls in 16 permutations.
* Single-sample A840 D16 shadow cutouts use value numbering on both sides
  of resource lowering. For one or two texture samples, only inputs
  on long dependency chains retain priority after register allocation.
  With three samples inputs can fill outstanding SS/SY delays. A shader
  with an explicit depth output stays on the regular path. Compact G-buffer cutouts move the final demote
  to merge edges when only PHIs and a boolean negation intervene.
  Their scheduler may expose one additional live scalar to fill idle slots.
  The post-RA scheduler also lets ready texture instructions compete with
  barycentric inputs on these split cutouts. The dependency graph, sync
  flag computation and hard delay checks remain intact. Later input
  consumption may delay release of varying storage on the hardware.
  Two-sample cutouts matching the same tail keep the original predicate
  and pre-RA scheduling. They use only the post-RA ready-list ordering.
  Straight-line opaque G-buffer shaders with at most three samples and
  four buffer bindings can use the normalized export fold.
* The vertex pass is restricted to the A840 layouts above, with no
  tessellation, geometry, texture operations, loops or transform feedback.
  Select conversion keeps the existing compiler checks on speculative reads.
* Autotune stores the first CPU record separately and subsequent records
  in pages of eight. Pointers remain stable during growth.
* On final destruction of an autotune batch, up to 16 entries share one
  allocator lock. GPU completion, reusable command buffers and timing queries
  retain the same lifetime. History and heap cleanup stay outside this lock.
  On A8xx, batches of at least eight records use one monotonic clock
  sample for history eviction. Entries released together can tie in
  eviction order. Each history reference still gets a release decrement.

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

* Short 720p dual HDR resumes with both colors preserved and a loaded
  D32S8 target without a depth or stencil store use direct rendering.
  Existing ER8 decisions run first. This covers the 9 through 16 draw gap.
* A8xx keeps the Mesa mode-selection draw. After convergence to 99% or
  more in one direction it times one in eight winning draws on average
  and all challengers. Explicit game timestamps, preemption tracking and
  less certain modes are untouched. No VRS or precision change.

## Combined replay and CPU controls

See the [reproduction instructions](tests/er11/README.md) for the
combined replay, post-RA shadow comparison and both CPU controls.
The current estimate uses the same exposure as run 49. Across four
windows the central active GPU savings are 0.810 to 0.880 ms.
The queue timings receive no GPU, KGSL or ordered-signal credit.

## Offline checks

The Linux artifact includes er11_ir3. With no arguments it checks generated
NIR and compiles synthetic cases for A830 and A840. For trusted local files
the A840 probe supports these calls.

```sh
./er11_ir3 color.frag.spv
./er11_ir3 --depth shadow.frag.spv
./er11_ir3 --pairs draw.vert.spv draw.frag.spv
./er11_ir3 --depth --pairs shadow.vert.spv shadow.frag.spv
```

The paired mode links the two stages through nir_opt_varyings_bulk.
The fixture assumes set zero, individual read-only SSBOs and separate
textures and samplers. It uses a synthetic resource layout. Keep all
game inputs local. To include vectorization differences, relink the
fixture with the ER8 ir3_nir.c and compare its sel=0 with the new sel=1.

The local comparison includes 205 G-buffer and 47 depth fragment modules.
A separate run covers 252 linked G-buffer pairs and 50 linked D16 pairs.
The reconstructed [private replay](validation/README.md) found fewer
instruction slots in at least one stage of 84 of the 302 pairs.
Across pairs the VS slot sum fell from 78660 to 78142 and the FS sum from
98109 to 95748. These counts weight each permutation once. They are static
compiler statistics and include both sides of conditional branches.

The forecast weights seven linked fragment labels by their per-window
ER8 durations. It uses the smaller of the fractional instruction reduction
and the reduction including soft delays. The central scenario assumes
half of each label's time responds proportionally. The same time is
excluded from LRZ savings. Vertex savings and CPU record allocation have
no additional time credit because the profile lacks separate durations.

## Before packaging

Run python3 turnip-v41/estimate.py for the ER8 workload projection.
An Android test package requires at least 1 ms of projected active GPU
savings per frame and positive CPU savings in every central window.
The aggregate SS + SY delay estimate must also decrease across the seven
linked fragment groups. This is a static compiler metric. Frame rate,
frame interval and the ER8 queue timings remain diagnostic outputs. The low and high scenarios are sensitivity
checks. The model prints the current source digest and recomputes on
every push. Keep the assumptions synchronized with the patch. Do not
use the forecast as device data. Host tests run even below target and
build.sh checks the estimate again before the Android recipe.

The ER8 reference uses four complete windows of at least 1800 draws
per frame and 90 G-buffer segments per sample. The central assumptions
are deliberately explicit in estimate.py. They represent scenarios
for unknown coverage and cost, not measurements on an Adreno. The
CPU reduction can only recover existing idle time. No savings are
assigned to the unchanged KGSL wait and submit path.

## After packaging

Use python3 turnip-v41/performance.py LOG locally for a separate check
of actual performance. Use the same version, resolution, warmed route
and settings. Do not commit device logs. Device results are optional for
packaging. A missing profile blocks a measured claim, never a forecast.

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
