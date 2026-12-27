# SPDX-License-Identifier: MIT
"""Generate a host A/B test from the actual ER8 access + stage functions."""
from pathlib import Path
d = Path('src/freedreno/vulkan')
h = (d/'tu_cmd_buffer.h').read_text()
c = (d/'tu_cmd_buffer.cc').read_text()

def cut(s, a, b):
    start = s.index(a)
    return s[start:s.index(b,start)]

print(r'''
#include <vulkan/vulkan_core.h>
#include <chrono>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>
enum chip { A6XX=6, A7XX, A8XX };
struct Caps { int chip=8; struct {bool has_subpass_fence=true,ubwc_coherency_quirk=false;} props; };
struct Pdev { Caps *info; };
struct tu_device { Pdev *physical_device; };
#define BITMASK_ENUM(T) unsigned
#define MIN2(a,b) std::min(a,b)
#define MAX2(a,b) std::max(a,b)
#define u_foreach_bit64(b,v) for(uint64_t bits=(v),b=0; bits && ((b=__builtin_ctzll(bits)),true); bits&=bits-1)
struct tu_cache_state { unsigned flush_bits,pending_flush_bits; };
''')
for name in ('tu_cmd_access_mask','tu_stage','tu_cmd_flush_bits'):
    print(cut(h,'enum '+name+' {','\n};')+'\n};')
print(cut(c, 'template <chip CHIP>\nvoid\ntu_flush_for_access(', 'TU_GENX(tu_flush_for_access)'))
print(cut(c,'static bool\nfilter_read_access(', 'static void\ntu_render_pass_state_merge(').rstrip().removesuffix('template <chip CHIP>').replace('return mask;', 'return tu_cmd_access_mask(mask);'))
print(cut(c,'static inline bool\ner11_simple_dependency(', 'VKAPI_ATTR void VKAPI_CALL\ntu_CmdPipelineBarrier2('))
print(r'''
// Only one plain VkMemoryBarrier2 outside a render pass, no extension.
__attribute__((noinline)) static void baseline(tu_device *dev,tu_cache_state *cache,
                             const VkDependencyInfo *info, bool gm, bool sparse) {
   auto &b=info->pMemoryBarriers[0];
   auto src=sanitize_src_stage(b.srcStageMask),dst=sanitize_dst_stage(b.dstStageMask);
   auto a=vk2tu_access(b.srcAccessMask,0,src,false,gm,sparse);
   auto z=vk2tu_access(b.dstAccessMask,0,dst,false,gm,sparse);
   tu_flush_for_access<A8XX>(dev,cache,a,z);
   tu_flush_for_stage<A8XX>(dev,cache,vk2tu_src_stage(dev,src),vk2tu_dst_stage(dev,dst),false);
}
__attribute__((noinline)) static bool fast(tu_device *dev,tu_cache_state *cache,
                              const VkDependencyInfo *info,bool gm) {
   return er11_simple_dependency(dev,cache,info,gm);
}
int main() {
   Caps props; Pdev p{&props}; tu_device dev{&p};
   std::mt19937_64 rng(418);
   VkMemoryBarrier2 b{};
   VkDependencyInfo info{};
   info.memoryBarrierCount=1;
   info.pMemoryBarriers=&b;
   unsigned n=0;
   for (int kind=0;kind<3;kind++) {
      info.dependencyFlags=kind?VK_DEPENDENCY_BY_REGION_BIT:0;
      b.srcStageMask=kind==1?VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT:
         VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
      b.srcAccessMask=kind==1?VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT:VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
      b.dstStageMask=b.srcStageMask;
      b.dstAccessMask=b.srcAccessMask|(kind==1?VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT:VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
      if (!kind) {
         b.dstStageMask=VK_PIPELINE_STAGE_2_PRE_RASTERIZATION_SHADERS_BIT|VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT|
                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
         b.srcAccessMask=b.dstAccessMask=0;
      }
      for (unsigned i=0;i<262144;i++) {
         if (!kind) {
            // Unsupported stages must leave both masks untouched for Mesa.
            b.srcStageMask=rng() | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                                   VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
            tu_cache_state rejected{unsigned(rng()&65535),i&65535}, saved=rejected;
            assert(!fast(&dev,&rejected,&info,i&65536));
            assert(rejected.flush_bits==saved.flush_bits &&
                   rejected.pending_flush_bits==saved.pending_flush_bits);
            auto allowed=b.dstStageMask | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT |
                         VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
            b.srcStageMask=(rng() & allowed) | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
         }
         tu_cache_state x{unsigned(rng()&65535),i&65535}, y=x;
         baseline(&dev,&x,&info,i&65536,i&131072);
         assert(fast(&dev,&y,&info,i&65536));
         assert(x.flush_bits==y.flush_bits && x.pending_flush_bits==y.pending_flush_bits);
         n++;
      }
      if (!kind) b.srcStageMask=VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT|VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
      tu_cache_state t{};
      auto run=[&](bool use_fast){
         auto start=std::chrono::steady_clock::now();
         for(unsigned j=0;j<65536;j++) {
            t.pending_flush_bits=j;
            asm volatile(""::"r"(&t),"r"(&info):"memory");
            if(!use_fast||!fast(&dev,&t,&info,false))baseline(&dev,&t,&info,false,false);
            asm volatile(""::"r"(&t):"memory");
         }
         return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/65536;
      };
      double a[15],z[15];
      for(int i=0;i<15;i++) {
         if(i&1) {a[i]=run(false);z[i]=run(true);}
         else {z[i]=run(true);a[i]=run(false);}
      }
      std::sort(a,a+15);std::sort(z,z+15);
      printf("CPU dependency %d ns generic=%.3f specialized=%.3f\n",kind,a[7],z[7]);
      props.props.ubwc_coherency_quirk=true;
      assert(!fast(&dev,&t,&info,false));
      props.props.ubwc_coherency_quirk=false;
      info.bufferMemoryBarrierCount=1;
      assert(!fast(&dev,&t,&info,false));
      info.bufferMemoryBarrierCount=0;
      b.pNext=&info;
      assert(!fast(&dev,&t,&info,false));
      b.pNext=nullptr;
      b.dstAccessMask|=VK_ACCESS_2_MEMORY_WRITE_BIT;
      assert(!fast(&dev,&t,&info,false));
   }
   printf("PASS %u reference flush and pending masks\n",n);
}
''')
