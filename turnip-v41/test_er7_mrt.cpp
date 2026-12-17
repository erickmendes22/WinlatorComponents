// SPDX-License-Identifier: MIT
#include <cassert>
#include <cstdio>
#include "er7_mrt.h"
struct Blend {
   unsigned attachment_count = 5;
   unsigned color_write_enables = 31;
   bool logic_op_enable = false;
   struct { unsigned write_mask; bool blend_enable; } attachments[5] = {};
};
struct Map { unsigned color_map[5] = {0,1,2,3,4}; };
struct Pass {
   unsigned color_attachment_count = 5;
   VkFormat color_attachment_formats[5] = {
      VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_R8G8B8A8_UNORM,
      VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_UNDEFINED, VK_FORMAT_UNDEFINED };
   VkFormat depth_attachment_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
   bool custom_resolve = false;
};
int main()
{
   Blend cb;
   Map cal;
   Pass rp;
   auto ok = [&]() { return er7_three_rt(&cb,&cal,&rp,false,false); };
   unsigned full = 0;
   for (unsigned i=0; i<32; ++i) {
      cb.color_write_enables=i;
      for (unsigned m=0; m<4096; ++m) {
         for (unsigned j=0; j<3; ++j)
            cb.attachments[j].write_mask=(m>>(4*j))&15;
         assert(ok());
         bool all = (i&7)==7 && m==4095;
         assert(er7_full_rgbas(&cb)==all);
         full+=all;
      }
   }
   assert(full==4);
   for (unsigned i=0;i<5;++i) {
      auto fmt=rp.color_attachment_formats[i];
      rp.color_attachment_formats[i]=VK_FORMAT_R16G16_UNORM;
      assert(!ok());
      rp.color_attachment_formats[i]=fmt;
      cal.color_map[i]=255;
      assert(!ok());
      cal.color_map[i]=i;
   }
   assert(!er7_three_rt(&cb,&cal,&rp,true,false));
   assert(!er7_three_rt(&cb,&cal,&rp,false,true));
   cb.logic_op_enable=true; assert(!ok()); cb.logic_op_enable=false;
   rp.custom_resolve=true; assert(!ok()); rp.custom_resolve=false;
   for(unsigned i=0;i<3;++i) {
      cb.attachments[i].blend_enable=true; assert(!ok());
      cb.attachments[i].blend_enable=false;
   }
   rp.color_attachment_count=3; assert(!ok());
   rp.color_attachment_count=5;
   auto five = [&]{return er14_five_rt(&cb,&cal,&rp,false,false);};
   assert(!five());
   rp.color_attachment_formats[3]=VK_FORMAT_R8G8_UNORM;
   rp.color_attachment_formats[4]=VK_FORMAT_R16G16B16A16_SFLOAT;
   assert(five() && !ok());
   for (unsigned i=0;i<5;++i) {
      auto fmt=rp.color_attachment_formats[i];
      rp.color_attachment_formats[i]=VK_FORMAT_UNDEFINED;
      assert(!five());
      rp.color_attachment_formats[i]=fmt;
      cal.color_map[i]=(i+1)%5;
      assert(!five());
      cal.color_map[i]=i;
      cb.attachments[i].blend_enable=true;
      assert(!five());
      cb.attachments[i].blend_enable=false;
   }
   assert(!er14_five_rt(&cb,&cal,&rp,true,false));
   assert(!er14_five_rt(&cb,&cal,&rp,false,true));
   cb.logic_op_enable=true; assert(!five()); cb.logic_op_enable=false;
   rp.custom_resolve=true; assert(!five()); rp.custom_resolve=false;
   assert(five());
   puts("ER7 MRT: 131072 write states plus topology, remap, blending, coverage and resolve guards passed");
}
