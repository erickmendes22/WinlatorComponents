# Reproducing the ER11 host tests

The files in this directory do not change the Android gate. Use Linux x86-64, Python 3.12 and GCC with C++17.
Run commands from the repository root. No game inputs belong in CI or Git.

```sh
V=turnip-v41/validation
python3 -B "$V/check.py"
g++ -std=c++17 -O3 -Wall -Wextra -Werror -pthread "$V/queue.cpp" -o /tmp/er11-queue
/tmp/er11-queue > /tmp/er11-queue.csv
/tmp/er11-queue --paged > /tmp/er11-paged.csv
```

The reconstructed two-thread test has one outstanding request. A worker
creates and destroys one shared batch per request. It uses either individual
allocations with per-owner locks or er11_entries and er11_release_owners.
With --paged both sides use the same pages and owner locks. The only
change is release of the history handles. For at least eight entries,
the candidate reads the eviction clock once and updates the last-use
timestamp with a relaxed atomic maximum before each release decrement.
Each eighth record owns a simulated allocation. Single-entry batches use
the destructor fallback. The CSV reports worker CPU inside the batch and
end-to-end round-trip wall time in microseconds per request. They overlap.
There are 64 warmups and 2048 requests per round. Compare five alternating
rounds at each size. Timing is informational. A faster synthetic workload
does not establish any KGSL, vkQueueSubmit or frame time improvement.

## Private A840 replay

Use only trusted input. The host compiler ingests SPIR-V directly. It does
not sandbox the shader compiler. Use a throwaway directory outside Git.
Get er11_ir3 and ir3-static.tar.gz from the same current host run. Preserve a copy
of ir3_nir.c after the 19 ER8 input checks in build.sh and before er11.patch.
Use the fully patched ER11 Mesa source tree for the headers. Install the
zlib and zstd development libraries. Relinking replaces ir3_nir.c.o in the
same host dependency closure. This is a controlled ER8 reference, not a
complete historical driver. Run 50031179681 provides the optional previous
er11_ir3. Restore execute permission after downloading artifacts.

```sh
V=turnip-v41/validation
python3 -B "$V/relink.py" /path/to/patched/mesa /path/to/er8_nir.c ir3-static.tar.gz /tmp/fixtures
python3 -B "$V/replay.py" /path/to/cache.zip /tmp/fixtures/er8_ref ./er11_ir3 /tmp/replay \
    --check-local /tmp/fixtures/er11_local --previous /path/to/48/er11_ir3
python3 -B "$V/check.py" /tmp/replay
```

The reader supports one ARM64 v8 native-center1 cache layout. It joins
the stage hashes to the 64-bit HashCombine of program and permutation.
It sorts by module names and weights each distinct key pair once, even
when two permutations contain identical code. Linked D16 has no stencil.
Isolated zero-color modules include other depth formats as a stress test.
No inference about the active shader path for those formats follows.

The reference uses sel=0. Candidates use sel=1. The optional local check
compares every emitted field for both selections. The CSV reports anonymous
case numbers, counts and static estimates. The per-snapshot check is valid
only for the same sorted input population. It checks seven model groups
including the preamble debit. Estimate inputs must be reviewed after any
cache change. The score of slots plus ss_wait and sy_wait is a compiler
proxy. Always inspect more_wait separately. Never convert it to time.

For run 49 on the recovered snapshot, the two reference links and both candidate
runs agreed on 302 pairs and 252 isolated modules. There were 84 shorter
pairs, 218 ties, 12 with a higher delay estimate alone and none with
higher combined cost, more spills or fewer waves. Run 49 versus 48
saved 518 VS slots in 8 pairs. All eight also improved in FS against the
reference. The previous 88-pair count and 78674 VS baseline could not be
reproduced. The replay gives 78660 VS slots before and 78142 after.
Differences in the old local reference cannot be attributed without its
original binaries and per-case output. The seven FS model inputs agree.

## Inspecting 1x sampling and color output claims

Run `python3 -B "$V/audit_io.py" /path/to/cache.zip /tmp/replay/pairs.csv`.
This inspects direct SPIR-V decorations only. Unsupported grouped and member
IO layouts stop the test. For this snapshot 138 G-buffer and 50 D16 pairs
declare SampleId. The local relink checks the NIR immediately after the
1x pass and aborts if any sample input qualifier, ID, position or sample
interpolator remains. This checks the specialized fixture. It cannot tell
how often the real pipeline selects that specialization.

All 252 G-buffer pairs omit locations 3 and 4. Both fixtures produce three
fragment exports per pair. All 50 D16 pairs have a kill chain and no color
declaration. One declares FragDepth and needs that export. Never remove
a depth output or a coverage test merely because a pass lacks color.


## Split cutout scheduling after run 52

The scheduler comparison uses run 49 as the previous candidate. Relink the
current bundle for both controls so the post-RA object is identical. Only
sel=1 sets cutout_samples. The local replay reduced FS slots in 14 linked
pairs and nine standalone modules. No wait estimate grew against run 49.
At that step ten linked cases retained higher estimated waits against
the ER8 control. Allowing the post-RA pass to rank two-sample cutouts
shortens six more linked and six more standalone cases. Eight linked
cases retain higher waits than ER8. Keep the original demote in place
for two samples. The split variant yielded 124 estimated wait slots
on the fourth model group, compared with 84 without the split.

## Shadow scheduling

The D16 pass uses the same safe cutout budget after lowering. A sweep
on the same cache favored a dependency threshold of 16 for one or two
samples. Thresholds 14 and 18 gave the same aggregate improvement there.
The three-sample path instead checks outstanding delays. Among the 50
linked D16 pairs, 48 get shorter code compared with run 55. Among the
47 isolated zero-color probes, 41 get shorter code. Neither set saw a
higher wait estimate, additional spills, lower waves or more registers
against that run. The sweep is in-sample and cannot predict a device
timing or generalization to other caches. Static delays do not model
the effect of releasing varying storage later.
