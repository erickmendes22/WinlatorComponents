// SPDX-License-Identifier: MIT
#include <cassert>
#include <cstdio>
#include <random>
#include "er10.h"
#include "er8.h"
struct View { struct { VkExtent2D extent; } vk; };
struct Attachment {
   VkFormat format;
   unsigned samples, clear_mask;
   bool will_be_resolved, load, store;
};
struct Resolve { unsigned attachment; };
struct Pass {
   unsigned subpass_count, attachment_count;
   bool has_fdm, has_msrtss;
   struct {
      unsigned samples, resolve_count, unresolve_count, multiview_mask;
      bool feedback_loop_color, feedback_loop_ds, raster_order_attachment_access, custom_resolve;
      unsigned fsr_attachment;
      Resolve *resolve_attachments;
   } subpasses[1];
   Attachment attachments[6];
};
int main()
{
   Pass p{};
   p.subpass_count = 1;
   auto &s = p.subpasses[0];
   s.samples = 1;
   s.fsr_attachment = VK_ATTACHMENT_UNUSED;
   Resolve r[5];
   for (auto &e : r) e.attachment = VK_ATTACHMENT_UNUSED;
   s.resolve_attachments = r;
   View v{{{1280,720}}};
   View *views[] = {&v,&v,&v,&v,&v,&v};
   auto check = [&](unsigned n) { return er10_extra_direct(&p, views, n, 1280,720); };
   const VkFormat fmt[] = {VK_FORMAT_A2B10G10R10_UNORM_PACK32,VK_FORMAT_R8G8B8A8_UNORM,
      VK_FORMAT_R8G8B8A8_SRGB,VK_FORMAT_D32_SFLOAT_S8_UINT,VK_FORMAT_R8G8_UNORM,
      VK_FORMAT_R16G16B16A16_SFLOAT};
   for (unsigned i=0;i<6;++i) p.attachments[i]={fmt[i],1,0,false,true,i<2};
   for (unsigned id=1;id<=4;++id) {
      p.attachment_count = id==1 ? 4 : id==2 ? 6 : id==3 ? 3 : 1;
      s.resolve_count = id<=2 ? 5 : id==3 ? 2 : 0;
      if (id==3) {
         p.attachments[0].format=p.attachments[1].format=VK_FORMAT_B10G11R11_UFLOAT_PACK32;
         p.attachments[1].store=false;
         p.attachments[2].format=fmt[3];
      }
      if (id==4) {
         v.vk.extent={4096,4096};
         p.attachments[0].format=VK_FORMAT_D16_UNORM;
         assert(!er10_extra_direct(&p,views,32,4096,4096));
      }
      unsigned max=id<=2 ? 32 : id==3 ? 16 : 48;
      for (unsigned d=0;d<80;++d) assert(check(d)==(d>=5 && d<=max ? id : 0));
      if (s.resolve_count) {
         r[0].attachment=0; assert(!check(10)); r[0].attachment=VK_ATTACHMENT_UNUSED;
      }
      for (unsigned i=0;i<p.attachment_count;++i) {
         auto &a=p.attachments[i];
         a.clear_mask=1; assert(!check(10)); a.clear_mask=0;
         a.samples=4; assert(!check(10)); a.samples=1;
         views[i]=nullptr; assert(!check(10)); views[i]=&v;
         auto f=a.format; a.format=VK_FORMAT_R32_UINT; assert(!check(10)); a.format=f;
      }
      p.attachments[0].load=false; assert(!check(10)); p.attachments[0].load=true;
      s.feedback_loop_color=true; assert(!check(10)); s.feedback_loop_color=false;
      s.custom_resolve=true; assert(!check(10)); s.custom_resolve=false;
      s.multiview_mask=1; assert(!check(10)); s.multiview_mask=0;
      assert(check(10)==id);
   }
   for(unsigned m=0;m<16;++m) {
      assert(er10_channels(VK_FORMAT_B10G11R11_UFLOAT_PACK32,m,false)==(m&7));
      assert(er10_channels(VK_FORMAT_R8G8_UNORM,m,false)==(m&3));
      assert(er10_channels(VK_FORMAT_R8G8_UNORM,m,true)==15);
   }
   std::mt19937_64 rng(77);
   for(unsigned i=0;i<100000;++i) {
      VkBufferMemoryBarrier2 b{};
      b.srcAccessMask=rng(); b.dstAccessMask=rng();
      b.srcStageMask=rng(); b.dstStageMask=rng();
      auto a=b;
      assert(er10_same_buffer_scope(a,b,true,true));
      assert(!er10_same_buffer_scope(a,b,true,false));
      a.srcAccessMask ^= 1ull << (i%64);
      assert(!er10_same_buffer_scope(a,b,false,false));
      a=b; a.dstStageMask ^= 1ull << (i%64);
      assert(!er10_same_buffer_scope(a,b,false,false));
      a=b; a.pNext=&b;
      assert(!er10_same_buffer_scope(a,b,false,false));
      const uint32_t done=rng()&INT32_MAX;
      assert(!er9_poll_done(done,done+1) && !er9_poll_done(UINT32_MAX,done));
      if(done) assert(er9_poll_done(done,done));
   }
   puts("ER10 OK: four render families, 320 draw boundaries, sparse/dynamic resolves, masks, 100000 barrier and retirement trials");
}
