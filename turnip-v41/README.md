# Turnip V41 Elden Ring ER9 candidate

Changes against ER8, commit 0bc216af9ac2846bd6b539c310a0cfee1edee306.
The build remains on turnip-v41-elden-ring-er8. This candidate passed the host replay and synthetic scenario threshold.
Actual GPU time, wait duration and image quality require Android testing.

* A8xx push templates can write the final allocation when every byte is
  covered in order. Storage buffers can use two descriptors. Uniform
  buffers retain the original flat encoder. Partial updates keep the
  earlier contents, including after a completed direct push.
* Prepack immutable graphics groups using the normal Mesa encoder. Match
  complete register sequences at creation. Hash collisions only evict an
  entry and no ID is reused. Omit repeated identical register groups or
  unused HS/DS/GS placeholders in eligible primary render passes.
  Only retain a program across a direct draw with identical VS, binning
  VS, FS, VPC and configuration and no intervening command. Full restores,
  real stage changes, descriptor updates and invalidations remain.
* The ER9 thread line includes immutable, reg-words and programs. These
  count matching groups, their payload words and complete program reuses.
  groups-skipped separately counts placeholder and empty state elision.
* Nonblocking KGSL polls can reuse a confirmed completed timestamp in the
  same live queue context. No wait on pending work is shortened. Each new
  context starts with an empty cache. Disable the cache before wraparound.
* No VRS override or change to shaders, resolution, precision, depth tests,
  barriers, or sampling policy.

The ER9 thread counters show direct pushes, fallbacks, bytes written directly
and additional groups omitted. Each group is three command dwords. The
retired-poll-hits counter measures repeated polls answered from cached
retirement. Counters are per thread. They cannot be converted directly to
milliseconds.

The existing build script applies er9.patch after er8.patch and header
installation. It replays the ER8 and ER9 tests against the patched headers.
Use bench_er9.cpp to compare host writes with cached RAM and model encoders.
Keep Android validation separate. Check cold start, warm runs, scene changes,
shadows, particles and save transitions. For paired tests keep resolution,
device, game build, save and camera path fixed and alternate run order.
Report active GPU time and inter-submit gaps separately.

## Synthetic testing

The host replay extracts both bind paths with stand-in BO addresses.
It checks state and packet lengths after 200,000 transitions. The
synthetic time estimate varies the fraction of graphics time on command
processing, payload sizes, indirect-buffer costs, and effective coverage.
The projected gain varies significantly with those assumptions. The
benchmark is not a hardware timing or a guarantee of frame-rate changes.
The KGSL test distinguishes repeat polls from waits on unfinished work.
