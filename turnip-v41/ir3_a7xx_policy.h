/* SPDX-License-Identifier: MIT */
#ifndef IR3_A7XX_POLICY_H
#define IR3_A7XX_POLICY_H
#include <stdbool.h>
static inline unsigned
ir3_a7xx_gcm_pressure(unsigned gen, unsigned reg_vec4)
{
   /* 4 scalars/vec4; 2x threadsize; 4 wave pairs. */
   return gen == 7 ? reg_vec4 / 2 : 0;
}
static inline bool
ir3_a7xx_use_gcm(unsigned gen, bool internal, bool compute_or_frag, int override)
{
   return gen == 7 && !internal && compute_or_frag && override == -1;
}
static inline unsigned
ir3_a7xx_prefetch_passes(unsigned gen)
{
   return gen == 7 ? 2 : 1;
}
static inline bool
ir3_a7xx_prefetch_visit(unsigned passes, unsigned priority, bool top_level)
{
   return passes == 1 || top_level == (priority == 0);
}
#endif
