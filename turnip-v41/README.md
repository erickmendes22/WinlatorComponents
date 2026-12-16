# Turnip V41 Elden Ring ER7

This experimental A8xx driver builds on ER6 (3518a68c) and pinned Mesa da3f9ea.
It retains ER6's 1x lowering, dead color export elimination, LRZ policy and
atlas render mode. It does not force VRS, change resolution, relax barriers
or turn off alpha-tested shadows.

For eligible fixed 1x D16 and three-target G-buffer shaders with demote, it
compiles an alternative IR3 schedule on a cache miss. This favors ready
alpha dependencies and simplifies repeated demote predicates. The trial
can use half color exports only when the source was already half with
optional zero/one channels. The shader cache key includes specialization.

ER7 mask=ff is the colorless path. Mask 18 is hexadecimal and denotes
unused targets 3 and 4. Values separated by / are base and trial stats,
except total which counts accepted and tried variants per thread and group.
Only used=1 selects the trial. The installed variant retains the ER6
sample and depth constraints. The extra compile can increase cold starts.

The exact 3+2 G-buffer shape uses three SP/RB destinations with identity
mapping. For dynamic blend state the LRZ partial-write check counts the
three actual attachments when all are written by the bound shader with
full masks. Discard still prohibits LRZ writes on its own draw.
ER7 MRT 5->3 and full3 log per-thread state emission and classification.

The workflow checks NIR, IR3, descriptor handling and FDL encoding.
The synthetic ER6/ER7 A830 and A840 comparison uses host compilation.
Instruction positions and modeled stalls are static metrics. Check GPU
times and image quality on the same save and camera after warming both
drivers, separating inter-submit gaps from the GPU workloads.
Install the ZIP containing meta.json and libvulkan_freedreno.so at the root.
