# Turnip V41 Elden Ring ER10

Android A8xx build on top of ER9 (6f2a6a8), pinned Mesa da3f9ea.
Use the two-file install ZIP. The separate source artifact contains
the base archive, combined Mesa diff, recipe, tests and checksums.

## ER10 decisions

* Keep ER4 and ER6 direct rendering hits. Only extend their misses.
  Match actual view formats and sizes, including D32S8 paired with two
  B10G11R11 colors and the six-image G-buffer. Limit additions to 32
  draws (G-buffer), 16 (dual HDR) or 48 (stored D16 atlas subrect up
  to 2048 squared). Exclude clears, real resolves, feedback, multiple
  views and latency overrides. Dynamic rendering reserves unused resolve
  slots. Count only entries with real attachments.
* Use static channel masks and unused locations in the pipeline cache key.
  Preserve alpha when blending. Keep the existing 1x sample lowering and
  use Mesa's control-flow and dependency checks for conditional discards.
  Only request extra mediump packing for complete unblended RGBA8 UNORM
  exports with exact half-representable values. Check halfOutputs on
  merged-register devices, where max_half_reg alone is misleading.
* Deduplicate identical translations of adjacent buffer barrier scopes
  within the same dependency. All stage waits, pending flushes, image
  barriers, timestamps and dispatches remain. A standalone timestamp
  can preserve the previous compute bind snapshot in the same stream.
* Reuse confirmed retirement for timed waits on the same live KGSL
  context, with the ER9 wrap guard. No additional polling. Earlier
  ordered-signal times include sleep and cannot be added to GPU time.

## Validation

The workflow applies er10.patch after the ER9 source and ER6 NIR fixtures
are installed. It runs the driver policy, descriptor, packet and real
Mesa NIR tests before Android packaging. No device FPS is predicted by
the host tests. ER10 extra SYSMEM counts only additional decisions.
ER10 FS reports modified shaders, trimmed stores, exact output hints
and selected branches. The counters are per thread. A zero is valid.
Compare the same warm save, device, patch set and path in alternating
order. Check shadows, vegetation, color edges and post-processing.
Separate inter-submit gaps from sampled GPU work and measure FPS
from frame stats. Compare similar draws, binds and segments per frame.
