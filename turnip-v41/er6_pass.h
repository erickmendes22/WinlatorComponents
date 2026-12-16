// SPDX-License-Identifier: MIT
#pragma once

// All callers require one layer and a normal single subpass with no resolves.
// Use image-view extent, independent of the offset of the render rectangle.
static inline unsigned
er6_resume(unsigned gen, unsigned draws, unsigned w, unsigned h,
           unsigned attachments, bool d16, unsigned loaded, unsigned stored,
           unsigned samples, bool clear)
{
   if (gen != 8 || samples != 1 || draws < 5 || clear || loaded != attachments)
      return 0;
   if (attachments == 1 && d16 && w == 4096 && h == 4096 && draws <= 24)
      return 1;
   if (w != 1280 || h != 720 || d16)
      return 0;
   if ((attachments == 3 || attachments == 4) && stored >= 3 && draws <= 40)
      return 2;
   if (attachments == 2 && stored >= 1 && draws <= 12)
      return 3;
   return 0;
}
