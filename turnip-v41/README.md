# Turnip V41 Patched A7xx Boost

Candidate Android KGSL driver, not yet device-benchmarked. Pins StevenMXZ/Adreno-Tools-Drivers v27-r4 recipe bd4d551b3bc41a97efe6f54c8314678f3ed32540 and Mesa da3f9ea9b11fc3cf1967a4893a6a78d284652d52.

The original V41 Patched stack is retained. New runtime gates select A7xx only: scalar 32-bit absolute shuffle with uniform source becomes broadcast; a simple oversized command stream is released after three consecutive small recordings. Neither changes exposed GPU features or intentionally changes A8xx behavior. No blanket mesh/wave32 enablement, register overrides, or unsafe cache changes. The memory policy is intended to reduce retained allocations, not guaranteed FPS.

Credits: Mesa/Freedreno contributors, StevenMXZ, Nikolay Nadorichev and maxjivi05 (Droid-Deck/Drivers shuffle broadcast), xlulx (Droid-Deck/Drivers command stream trim). Mesa file licenses and upstream recipe licenses remain applicable. Source reproduction: exact Mesa revision, recipe archive and full Mesa diff are supplied by CI. The overlay and integration scripts are GPL-3.0-or-later.

Validation required: A730/A740/A750, subgroup shuffle CTS, CS reset and alternating render workloads, matched frame-time distributions, memory, render correctness, A8xx control. Hardware gains are unmeasured.

The A7xx gen1 compatibility overrides from StevenMXZ's original A7xx variant are also restored, without modifying Gen8 profiles. Full original recipe archive, Mesa base archive and staged patch are supplied as corresponding source. The reset accounting uses the current BO mapping, not the last IB start, so finalized command streams are eligible.
