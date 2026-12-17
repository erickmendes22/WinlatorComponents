// SPDX-License-Identifier: MIT
#include "er11_lrz.h"
#include <cassert>
#include <cstdio>
struct FS {
   unsigned outputs_count=3;
   bool dual_src_blend, has_kill, no_earlyz, writes_smask, writes_pos, writes_stencilref;
   struct { unsigned slot, regid; } outputs[3];
};
struct RP {
   bool custom_resolve=false;
   unsigned color_attachment_count=5;
   VkFormat depth_attachment_format=VK_FORMAT_D32_SFLOAT_S8_UINT;
   VkFormat color_attachment_formats[5]={VK_FORMAT_A2B10G10R10_UNORM_PACK32,
      VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_SRGB,VK_FORMAT_UNDEFINED,VK_FORMAT_UNDEFINED};
};
struct SP {
   unsigned samples=1, input_count=0, resolve_count=0, unresolve_count=0;
   bool resolve_depth_stencil=false, feedback_loop_color=false, feedback_loop_ds=false;
   bool raster_order_attachment_access=false;
   unsigned multiview_mask=0;
};
int main() {
   unsigned accepted=0, checked=0;
   for(unsigned flags=0;flags<64;flags++) {
      for(unsigned k=0;k<512;k++) {
         FS fs{};
         fs.dual_src_blend=flags&1; fs.has_kill=flags&2;
         fs.no_earlyz=flags&4; fs.writes_smask=flags&8;
         fs.writes_pos=flags&16; fs.writes_stencilref=flags&32;
         for(unsigned i=0;i<3;i++) fs.outputs[i]={3+((k>>(3*i))&7),i*4};
         const bool ok=er11_opaque_exports(&fs,4,252);
         for(unsigned target=4;target<=6;target++) {
            if(ok) assert(!flags && (fs.outputs[0].slot==target ||
               fs.outputs[1].slot==target || fs.outputs[2].slot==target));
         }
         accepted+=ok;
         fs.outputs[1].regid=252;
         assert(!er11_opaque_exports(&fs,4,252));
         fs.outputs[1].regid=4; fs.outputs_count=2;
         assert(!er11_opaque_exports(&fs,4,252));
         ++checked;
      }
   }
   assert(accepted==6);
   SP sp{};
   RP rp{};
   assert(!er11_live_three_rt(rp,static_cast<SP*>(nullptr)));
   for(unsigned x=0;x<(1u<<16);x++) {
      sp.samples=(x&1)?2:1; sp.input_count=x&2; sp.resolve_count=x&4;
      sp.unresolve_count=x&8; sp.resolve_depth_stencil=x&16;
      sp.feedback_loop_color=x&32; sp.feedback_loop_ds=x&64;
      sp.raster_order_attachment_access=x&128; sp.multiview_mask=x&256;
      rp=RP{}; rp.custom_resolve=x&512;
      if(x&1024) rp.depth_attachment_format=VK_FORMAT_UNDEFINED;
      for(unsigned i=0;i<5;i++)
         if(x&(2048u<<i)) rp.color_attachment_formats[i]=VK_FORMAT_R16_SFLOAT;
      assert(er11_live_three_rt(rp,&sp)==(x==0));
      rp.color_attachment_count=3;
      assert(!er11_live_three_rt(rp,&sp));
      ++checked;
   }
   printf("PASS %u static MRT shader and subpass cases, six legal export orders\n",checked);
}
