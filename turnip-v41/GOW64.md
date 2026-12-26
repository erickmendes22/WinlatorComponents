# GOW2018 R64 experimental Android driver

The source baseline is GOW62 f9acf2ab3cd49c7ecd89550ce97efee96bd9170f.
The offline search excludes unstable profile 38. The APK is unchanged.

The driver keeps the fixed GOW47 format and blending checks, skips the
unused B and A lanes of the two-component velocity target, and propagates
proven lower bounds to normalized stores only. It removes unused generic
VS-only exports and compares grouped CS selectors with the original IR3
variant using the existing R62 eligibility checks.

## Synthetic test scope

The R62 host compiler for A840 was used on generated NIR. The joint model
scales non-overlapping MRT, depth and indirect compute intervals by the
relative changes of compiler costs. Work55 stage shares limit the depth
and compute terms. No submission gaps or CPU waits enter this calculation.
No raw user logs are included.

All nine original workload and draw-count combinations passed 1 ms at p10
and median after the new normalized export bound pass. The smallest p10
was 2.2023 ms. An additional equal mix of the original fragment fixture,
negative offsets and RG-only writes gave a minimum p10 of 1.6589 ms.
The mixed medium fixture had a synthetic median of 2.1472 ms across 380
samples and 2.5490 ms across the nested 29 heavy samples.

These are idealized synthetic potentials. The results depend strongly on
the input expressions. In particular, ordinary unknown shader inputs
cannot be folded like a proven saturated coordinate expression. The
distribution in the actual game and conversion to GPU time are unknown.
The 1 ms synthetic threshold does not establish 1 ms on a device.
