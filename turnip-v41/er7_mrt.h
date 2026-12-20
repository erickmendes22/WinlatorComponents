// SPDX-License-Identifier: MIT
#pragma once
#include <vulkan/vulkan_core.h>

// Only the two *trailing* absent attachments. Preserve all real locations.
// Do not infer an unused attachment from the current write mask.
template <typename Blend, typename Map, typename Pass>
static inline bool
er7_three_rt(const Blend *cb, const Map *cal, const Pass *rp,
             bool coverage, bool alpha_one)
{
   if (!cb || cb->attachment_count != 5 || !rp || rp->color_attachment_count != 5 ||
       !cal || cb->logic_op_enable || coverage || alpha_one || rp->custom_resolve ||
       rp->depth_attachment_format != VK_FORMAT_D32_SFLOAT_S8_UINT ||
       rp->color_attachment_formats[0] != VK_FORMAT_A2B10G10R10_UNORM_PACK32 ||
       rp->color_attachment_formats[1] != VK_FORMAT_R8G8B8A8_UNORM ||
       rp->color_attachment_formats[2] != VK_FORMAT_R8G8B8A8_SRGB ||
       rp->color_attachment_formats[3] != VK_FORMAT_UNDEFINED ||
       rp->color_attachment_formats[4] != VK_FORMAT_UNDEFINED)
      return false;
   for (unsigned i = 0; i < 5; ++i)
      if (cal->color_map[i] != i)
         return false;
   for (unsigned i = 0; i < 3; ++i)
      if (cb->attachments[i].blend_enable)
         return false;
   return true;
}

template <typename Blend>
static inline bool
er7_full_rgbas(const Blend *cb)
{
   if ((cb->color_write_enables & 7u) != 7u)
      return false;
   for (unsigned i = 0; i < 3; ++i)
      if (cb->attachments[i].write_mask != 15)
         return false;
   return true;
}

// All five attachments stay live. Only the first four are normalized.
template <typename Blend, typename Map, typename Pass>
static inline bool
er14_five_rt(const Blend *cb, const Map *cal, const Pass *rp,
             bool coverage, bool alpha_one)
{
   if (!cb || cb->attachment_count != 5 || !rp || rp->color_attachment_count != 5 ||
       !cal || cb->logic_op_enable || coverage || alpha_one || rp->custom_resolve ||
       rp->depth_attachment_format != VK_FORMAT_D32_SFLOAT_S8_UINT ||
       rp->color_attachment_formats[0] != VK_FORMAT_A2B10G10R10_UNORM_PACK32 ||
       rp->color_attachment_formats[1] != VK_FORMAT_R8G8B8A8_UNORM ||
       rp->color_attachment_formats[2] != VK_FORMAT_R8G8B8A8_SRGB ||
       rp->color_attachment_formats[3] != VK_FORMAT_R8G8_UNORM ||
       rp->color_attachment_formats[4] != VK_FORMAT_R16G16B16A16_SFLOAT)
      return false;
   for (unsigned i = 0; i < 5; ++i)
      if (cal->color_map[i] != i)
         return false;
   for (unsigned i = 0; i < 5; ++i)
      if (cb->attachments[i].blend_enable)
         return false;
   return true;
}

// GOW: normalized 0..2, float 3..4. No remapping or blending.
template <typename Blend, typename Map, typename Pass>
static inline bool
gow47_mrt(const Blend *cb, const Map *cal, const Pass *rp,
             bool coverage, bool alpha_one)
{
   if (!cb || cb->attachment_count != 5 || !rp || rp->color_attachment_count != 5 ||
       !cal || cb->logic_op_enable || coverage || alpha_one || rp->custom_resolve ||
       rp->depth_attachment_format != VK_FORMAT_D32_SFLOAT_S8_UINT ||
       rp->color_attachment_formats[0] != VK_FORMAT_R8G8B8A8_UNORM ||
       rp->color_attachment_formats[1] != VK_FORMAT_A2B10G10R10_UNORM_PACK32 ||
       rp->color_attachment_formats[2] != VK_FORMAT_R8G8B8A8_UNORM ||
       rp->color_attachment_formats[3] != VK_FORMAT_R16G16B16A16_SFLOAT ||
       rp->color_attachment_formats[4] != VK_FORMAT_R16G16_SFLOAT)
      return false;
   for (unsigned i = 0; i < 5; ++i)
      if (cal->color_map[i] != i)
         return false;
   for (unsigned i = 0; i < 5; ++i)
      if (cb->attachments[i].blend_enable)
         return false;
   return true;
}
