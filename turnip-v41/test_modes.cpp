// SPDX-License-Identifier: MIT
#include "er11_modes.h"
#include "tu_elden.h"
#include "er6_pass.h"
#include <cassert>
#include <cstdio>
struct Index { unsigned attachment; };
struct SP {
   unsigned samples=1, color_count=2, multiview_mask=0, input_count=0;
   unsigned resolve_count=0, unresolve_count=0, resolve_depth_stencil=0;
   bool custom_resolve=false, feedback_loop_color=false, feedback_loop_ds=false;
   bool raster_order_attachment_access=false;
   Index color_attachments[2]={{0},{1}}, depth_stencil_attachment={2};
};
struct Target {
   VkFormat format=VK_FORMAT_B10G11R11_UFLOAT_PACK32;
   bool load=true, store=true, store_stencil=false;
   unsigned clear_mask=0, samples=1;
};
struct Pass {
   unsigned attachment_count=3, subpass_count=1;
   bool has_fdm=false, has_msrtss=false;
   SP subpasses[1]{};
   Target attachments[3]{};
};
#include "er11_pool.h"
#include <cstring>

static void check_pool()
{
   unsigned records = 0, owners = 0;
   for (unsigned n = 1; n <= 128; n++) {
      for (unsigned fallback = 0; fallback < 3; fallback++) {
         er11_rp_pool pool;
         alignas(64) uint8_t bytes[136*64];
         memset(bytes, 0xff, sizeof(bytes));
         unsigned used = 0, allocations = 0;
         uint8_t *saved[128]{};
         for (unsigned i = 0; i < n; i++) {
            uint8_t *p = nullptr;
            uint64_t address = 0;
            if (!pool.take(address, p, 64)) {
               const unsigned count = fallback == 1 || (fallback == 2 && i%3) ? 1 : pool.slots();
               p = bytes + used * 64;
               address = 0x100020000ull + used * 64;
               pool.seed(address,p,64,count);
               used += count;
               ++allocations;
            }
            assert(address == 0x100020000ull + i*64 && p == bytes + i*64);
            saved[i] = p;
            memset(p,int(i),64);
         }
         for (unsigned i=0; i<n; ++i)
            for (unsigned j=0; j<64; ++j)
               assert(saved[i][j]==i);
         assert(used>=n && used-n<=7);
         if (!fallback) {
            assert(allocations == 1+(n+6)/8);
            records += n;
            owners += allocations;
         }
         if (fallback==1) assert(allocations == n);
      }
   }
   printf("PASS 384 batch lifetimes including allocation fallback, %u slots in %u reservations without fallback\n",records,owners);
}

int main() {
   check_pool();
   unsigned accepted=0, additional=0, checked=0, skipped=0;
   for(unsigned n=0;n<=40;++n) for(unsigned flags=0;flags<32768;++flags) {
      Pass p;
      auto &s=p.subpasses[0];
      auto &z=p.attachments[2];
      z.format=VK_FORMAT_D32_SFLOAT_S8_UINT; z.store=flags&1;
      z.load=!(flags&2); z.store_stencil=flags&4;
      s.feedback_loop_color=flags&8; s.input_count=flags&16;
      s.multiview_mask=flags&32; s.resolve_count=flags&64;
      p.has_fdm=flags&128; p.has_msrtss=flags&256;
      p.attachments[0].load=!(flags&512);
      p.attachments[1].store=!(flags&1024);
      p.attachments[0].clear_mask=flags&2048;
      if(flags&4096) p.attachments[1].format=VK_FORMAT_R32_SFLOAT;
      if(flags&8192) s.color_attachments[0].attachment=VK_ATTACHMENT_UNUSED;
      if(flags&16384) s.depth_stencil_attachment.attachment=1;
      bool hit=er11_hdr_resume(&p,1280,720,n);
      assert(hit==(!flags && n>=5 && n<=16));
      assert(!er11_hdr_resume(&p,1920,1080,n));
      if(hit) {
         ++accepted;
         if (!er_direct_class(8,1280,720,1,n,2,3,1280,720) &&
             !er6_resume(8,n,1280,720,3,false,3,2,1,false))
            ++additional;
      }
      ++checked;
   }
   assert(accepted==12 && additional==8);
   for(unsigned probability=0; probability<=100; ++probability) {
      for(unsigned r=0;r<800;++r) {
         const bool skip=er11_skip_internal_timer(probability,r);
         if (skip) {
            ++skipped;
            assert(probability<=1 || probability>=99);
            assert((r%100<probability)==(probability>=99));
         }
         if (r<100) assert(!skip);
      }
   }
   assert(skipped==2786);
   printf("PASS %u HDR candidates, 8 new draw counts, 80800 autotune cases, %u omitted timers\n",checked,skipped);
}
