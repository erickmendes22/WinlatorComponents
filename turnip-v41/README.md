# Turnip V41 Elden Ring ER6

This test driver builds on ER5 (7ac22aa0), Mesa da3f9ea and the pinned V41 Android recipe.
It retains the ER5 descriptor and vertex paths. Gen8 pipelines with fixed 1x sampling,
normal sample locations and inactive alpha-to-coverage can use Mesa's single-sample
lowering. Output pruning is limited to missing color exports with known mappings.
The compiler can move eligible demotes through Mesa's SSA pass before IR3 scheduling.
All three choices participate in the shader cache key.

The profiled render mode selector recognizes resumed D16 atlas subrectangles by
the image view, including partial areas whose framebuffer ends below 4096. It
also tests short resumed 720p MRT and dual passes. Clear, resolve, MSAA and
long passes stay on the previous decision path. LRZ, ordering, cache flushes,
texture filtering, fragment rates and output precision retain the ER5 policy.

Run the ER6 workflow to build the Android driver and run native Mesa NIR,
eligibility, FDL and descriptor checks. Install the driver ZIP with meta.json
and libvulkan_freedreno.so in its root. Do not install the source archive.
Compare ER5 and ER6 on the same save, camera and device after shader warmup.
Record GPU profile, inter-submit gaps, per-pass timings, draws and KGSL load.
ER6 direct and ER6 FS counters are per recording or compiler thread. An FS cache
hit skips compilation and need not print any shader diagnostics. Synthetic
tests establish behavior only. Timing requires Adreno hardware.
