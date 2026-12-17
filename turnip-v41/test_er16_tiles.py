#!/usr/bin/env python3
"""Compile exact tiling code from the patched Mesa source, with only type/register stubs.
No Vulkan GPU, no driver-call frequency or hardware-time claim.
"""
import sys, pathlib, tempfile, subprocess, os
root = pathlib.Path(sys.argv[1])
s = (root/'src/freedreno/vulkan/tu_util.cc').read_text()
head = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include <strings.h>
#include "er16_tiling.h"
#define MAX2(a,b) std::max(a,b)
#define MIN2(a,b) std::min(a,b)
#define MIN3(a,b,c) std::min<size_t>({a,b,c})
#define DIV_ROUND_UP(a,b) (((a)+(b)-1)/(b))
#define ROUND_DOWN_TO(a,b) ((a)/(b)*(b))
#define ARRAY_SIZE(x) (sizeof(x)/sizeof((x)[0]))
static uint32_t align(uint32_t a,uint32_t b){return (a+b-1)&~(b-1);}
static size_t util_align_npot(size_t a,size_t b){return DIV_ROUND_UP(a,b)*b;}
static bool util_is_aligned(uint32_t a,uint32_t b){return a%b==0;}
#define A6XX_VSC_PIPE_CONFIG_REG_X(x) (((x)&1023u)<<0)
#define A6XX_VSC_PIPE_CONFIG_REG_Y(x) (((x)&1023u)<<10)
#define A6XX_VSC_PIPE_CONFIG_REG_W(x) (((x)&63u)<<20)
#define A6XX_VSC_PIPE_CONFIG_REG_H(x) (((x)&63u)<<26)
#define CP_SET_BIN_DATA5_0_VSC_SIZE(x) (((x)&63u)<<16)
enum { FORCEBIN=1,NOBIN=2,NO_BIN_MERGING=4,A8XX=8 };
static unsigned debug=0; static bool tu_debug_notifier=false;
#define TU_DEBUG(x) (debug & x)
struct VkExtent2D {uint32_t width,height; bool operator==(const VkExtent2D&)const=default;};
enum tu_gmem_layout { TU_GMEM_LAYOUT_FULL,TU_GMEM_LAYOUT_AVOID_CCU,TU_GMEM_LAYOUT_COUNT };
struct tu_vsc_config {
   VkExtent2D tile_count,pipe0,pipe_count;
   bool binning_possible,binning_useful;
   uint32_t pipe_config[32],pipe_sizes[32];
   bool operator==(const tu_vsc_config&) const=default;
};
struct tu_tiling_config {
   VkExtent2D tile0;bool possible;tu_vsc_config vsc,fdm_offset_vsc;
   bool operator==(const tu_tiling_config&) const=default;
};
struct tu_framebuffer {
   uint32_t width,height,layers,max_tile_w_constraint,max_tile_h_constraint,initd_divisor;
   tu_tiling_config tiling[12];
};
struct Info {unsigned chip,tile_align_h,tile_max_w,tile_max_h,num_vsc_pipes; struct{bool has_bin_mask;}props;};
struct Physical {const Info *info;};struct tu_device {const Physical *physical_device;};
struct tu_render_pass {uint32_t gmem_pixels[2],tile_align_w,min_cpp,num_views;bool has_fdm;};
'''
chunks = [s[s.index('static void\ntu_tiling_config_update_tile_layout'):s.index('static void\ntu_tiling_config_divide_tile')],
          s[s.index('static void\ntu_tiling_config_update_pipe_layout'):s.index('const struct tu_tiling_config *\ntu_framebuffer_get_tiling_config')]]
# Mesa's C-style ~0 -> unsigned initialization uses its compiler flags; convert only this literal.
oracle = (pathlib.Path(__file__).parent/'er16_tile_oracle.inc').read_text()
init = s[s.index('static void\ntu_framebuffer_init_tiling_config_uncached'):s.index('/* For a single layer')]
oracle += init.replace('tu_framebuffer_init_tiling_config_uncached','er16_oracle_init').replace('tu_tiling_config_update_tile_layout','er16_oracle_tile_layout')
src = head + (''.join(chunks) + oracle).replace('{ ~0, ~0 }','{ ~0u, ~0u }') + r'''
struct Case {tu_framebuffer fb;tu_render_pass pass;Info info;unsigned flags;bool notifier;};
static volatile uint64_t sink;
static const Case make(unsigned w,unsigned h,unsigned pixels,unsigned alignw=96) {
   return {{w,h,1,~0u,~0u,0,{}},{{pixels,pixels*3/4},alignw,2,0,false},
           {8,32,16416,16384,32,{true}},0,false};
}
static void one(const Case &c, bool check) {
   auto a=c.fb,b=c.fb;
   Physical ph{&c.info};tu_device dev{&ph};
   debug=c.flags;tu_debug_notifier=c.notifier;
   tu_framebuffer_init_tiling_config(&a,&dev,&c.pass);
   er16_oracle_init(&b,&dev,&c.pass);
   if(check) {
     assert(a.initd_divisor==b.initd_divisor);
     for(unsigned i=0;i<12;++i) assert(a.tiling[i]==b.tiling[i]);
   }
}
template<bool cached>
static double run(const std::vector<Case>& cs,int reps) {
   auto a=cs[0].fb;
   uint64_t sum=0;
   auto start=std::chrono::steady_clock::now();
   for(int i=0;i<reps;++i) {
     for(const auto &c:cs) {
        a.width=c.fb.width;a.height=c.fb.height;a.layers=c.fb.layers;
        a.max_tile_w_constraint=c.fb.max_tile_w_constraint;
        a.max_tile_h_constraint=c.fb.max_tile_h_constraint;
        Physical ph{&c.info};tu_device dev{&ph};
        debug=c.flags;tu_debug_notifier=c.notifier;
        if constexpr(cached) tu_framebuffer_init_tiling_config(&a,&dev,&c.pass);
        else er16_oracle_init(&a,&dev,&c.pass);
        sum+=a.tiling[0].tile0.width + a.tiling[1].vsc.pipe_config[0];
     }
   }
   sink=sum;
   return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/(reps*cs.size());
}
int main(int argc,char**) {
   std::mt19937 rng(1921);
   std::vector<Case> cases;
   for(int i=0;i<12000;++i) {
      auto c=make(1+rng()%8192,1+rng()%8192,65536+rng()%1048576,
                  std::array<unsigned,4>{32,64,96,192}[rng()%4]);
      if(i%7==0)c.pass.gmem_pixels[i%2]=0;
      if(i%11==0)c.fb.layers=2;
      if(i%13==0)c.pass.num_views=3;
      if(i%17==0)c.pass.has_fdm=true;
      if(i%19==0)c.flags=FORCEBIN;
      if(i%23==0)c.flags=NOBIN;
      if(i%29==0)c.notifier=true;
      if(i%31==0)c.fb.max_tile_w_constraint=256;
      if(i%37==0)c.fb.max_tile_h_constraint=512;
      if(i%41==0)c.info.chip=7;
      if(i%43==0)c.info.tile_align_h=64;
      if(i%47==0)c.info.num_vsc_pipes=16;
      if(i%53==0)c.info.tile_max_w=1024;
      if(i%59==0)c.info.tile_max_h=2048;
      one(c,true);one(c,true);cases.push_back(c);
   }
   for(int i=0;i<60000;++i) one(cases[rng()%cases.size()],true);
   puts("PASS: 84000 complete configurations (including cache hits, bypasses, collisions), all 12 layouts and divisor marker equal");
   if(argc>1)return 0;
   for(unsigned count:{1u,4u,8u,16u,64u,256u}) {
     std::vector<Case> frame;
     for(unsigned n=0;n<256;++n) {
        unsigned j=n%count;
        if(count<64)frame.push_back(make(j%3==0?4096:1280,j%3==0?4096:720,
                                       (j%4+1)*131072,64u+32*(j%2)));
        else frame.push_back(make(j%3==0?4096:1280+j*3,j%3==0?4096:720+j,131072+j*4096,96));
     }
     std::array<double,9> ref{},cand{},gain{};
     for(unsigned i=0;i<ref.size();++i) {
        if(i%2){cand[i]=run<true>(frame,160);ref[i]=run<false>(frame,160);}
        else {ref[i]=run<false>(frame,160);cand[i]=run<true>(frame,160);}
        gain[i]=ref[i]-cand[i];
     }
     std::sort(ref.begin(),ref.end());std::sort(cand.begin(),cand.end());std::sort(gain.begin(),gain.end());
     printf("%3u scenario layouts: %.2f -> %.2f ns/config; paired median delta %.2f ns; 256 configs %.4f ms (synthetic)\n",count,ref[4],cand[4],gain[4],gain[4]*256/1e6);
   }
}
'''
with tempfile.TemporaryDirectory() as td:
    p=pathlib.Path(td)/'test.cpp';p.write_text(src)
    exe=pathlib.Path(td)/'test'
    flags=['-std=gnu++20','-O2','-Wall','-Wextra','-Wno-unused-parameter','-Wno-missing-field-initializers','-Wno-ignored-qualifiers']
    if '--sanitize' in sys.argv: flags += ['-fsanitize=undefined','-fno-sanitize-recover=all']
    subprocess.run([os.environ.get('CXX','c++'),*flags,'-I'+str(pathlib.Path(__file__).parent.resolve()),str(p),'-o',str(exe)],check=True)
    subprocess.run([str(exe)]+(['--verify'] if '--sanitize' in sys.argv else []),check=True)
