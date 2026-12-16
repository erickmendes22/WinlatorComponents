// SPDX-License-Identifier: MIT
// Original bind path replayed with synthetic group IDs and mock BO addresses.
#include <er8.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <random>
#include <vector>
#define ARRAY_SIZE(a) (sizeof(a)/sizeof(*(a)))
#define u_foreach_bit(i,m) for(unsigned bits=(m), i; bits && ((i=__builtin_ctz(bits)),true);bits&=bits-1)
#define util_bitcount(m) __builtin_popcount(m)
constexpr bool TU_BREADCRUMBS_ENABLED=false;
constexpr int SR_NONE=0, CP_SET_DRAW_STATE=10, TU_DYNAMIC_STATE_COUNT=13;
enum {TU_DRAW_STATE_PROGRAM_CONFIG,TU_DRAW_STATE_VS,TU_DRAW_STATE_VS_BINNING,
TU_DRAW_STATE_HS,TU_DRAW_STATE_DS,TU_DRAW_STATE_GS,TU_DRAW_STATE_GS_BINNING,
TU_DRAW_STATE_FS,TU_DRAW_STATE_VPC,TU_DRAW_STATE_PRIM_MODE_GMEM,TU_DRAW_STATE_DYNAMIC};
enum {MESA_SHADER_TESS_CTRL, MESA_SHADER_TESS_EVAL, MESA_SHADER_GEOMETRY};
struct Dev {Dev *physical_device=this,*info=this; unsigned chip=8,empty_tcs=0,empty_tes=0,empty_gs=0;bool dbg_renderpass_stomp_cs=false;};
struct tu_cs {uint32_t *cur,*end;bool writeable;unsigned cond_stack_depth;};
struct tu_draw_state {uint64_t iova;unsigned size;bool writeable;};
struct Program{
 tu_draw_state config_state,vs_state,vs_binning_state,hs_state,ds_state,gs_state,
 gs_binning_state,fs_state,vpc_state;
 bool uses_ray_intersection;
};
struct tu_pipeline {
 Program program;
 struct {tu_draw_state state_gmem;} prim_order;
 tu_draw_state dynamic_state[13];
 unsigned shaders[3],set_state_mask;
 er9_reg_table er9_regs;
 uint32_t er9_bind[69];
};
struct Cmd {
 Dev *device;tu_cs draw_cs;
 struct {VkCommandBufferLevel level;}vk;
 struct {bool pass=true;int suspend_resume=0;bool predication_active=false,er9_empty_stages=false;
 unsigned er9_groups=0,er9_immutable=0,er9_words=0,er9_programs=0,pipeline_draw_states=0;
 const tu_pipeline *er9_prev=nullptr;const uint32_t *er9_after_draw=nullptr;
 tu_draw_state dynamic_state[13]{};
 } state;
};
static void tu_cs_init_external(tu_cs*c,Dev*,uint32_t *p,uint32_t*e,int,bool){*c={p,e,false,0};}
static void tu_cs_begin(tu_cs*){}
static void tu_cs_reserve_space(tu_cs *cs,unsigned n){assert(cs->end-cs->cur>=n);}
static void tu_cs_end(tu_cs*c){assert(c->cur==c->end);}
static void tu_cs_emit_array(tu_cs*c,const uint32_t*p,int n){memcpy(c->cur,p,4*n);c->cur+=n;}
static void tu_cs_emit_pkt7(tu_cs*c,int,unsigned n){assert(n!=0);*c->cur++=n;}
static void tu_cs_emit_draw_state(tu_cs*c,unsigned group,tu_draw_state s){
 *c->cur++=group | (s.size<<8);*c->cur++=s.iova;*c->cur++=s.iova>>32;
}
#include "emitter.h"
static Dev dev;
static std::mt19937 rng(6413);
static constexpr unsigned sizes[]={24,28,21,5,6,5,0,62,67,2,20,3,10,4,5,7,2,2,10,14,15,2,6};
static constexpr unsigned masks[]={0x1000|0x600|0x6c|0x100,0x1000|0x600|0x6c|0x100|0x10,0x1000|0x600|0x6c|0x100|0x10|0x80};
struct Step{uint32_t values[16];tu_pipeline p;bool full,intervening;};
static std::vector<Step> trace;
static uint32_t buf[256];
static void make(unsigned n,unsigned resets,unsigned scenario,bool fuzz){
 trace.clear();trace.resize(n);
 unsigned id[23]{};
 for(unsigned i=0;i<n;++i){
   auto &s=trace[i];auto &p=s.p;auto &g=p.program;
   s.full=i==0 || (i*resets/n != (i-1)*resets/n);
   s.intervening=rng()%100<20;
   const bool same=rng()%100 < (5+scenario*20);
   p.set_state_mask=fuzz?rng()%8192:masks[scenario];
   if(fuzz&&rng()%6==0) p.shaders[rng()%3]=1;
   if(fuzz&&rng()%10==0)g.uses_ray_intersection=true;
   for(unsigned k=0;k<23;++k){
      unsigned match=35+scenario*25;
      if(k==8) match=25+scenario*25;
      if(k==9||k==22||k==17) match=99;
      if(k==3||k==4||k==5||k==6)id[k]=p.shaders[0]+p.shaders[1]+p.shaders[2];
      else if(!i || ((k<3||k==7)?!same:(k==8&&same?false:rng()%100>=match)))id[k]=i+1;
   }
   auto block=[&](unsigned k,int key=-1){
      unsigned nwords=sizes[k];
      if(!nwords)return tu_draw_state{};
      uint64_t addr=(uint64_t(k+1)<<32) + ((key<0?id[k]:i+1)*1024u);
      uint32_t words[128]{};
      words[0]=0x40000000|(k<<8)|(nwords-1);
      words[nwords-1]=id[k];
      if(key>=0){s.values[key]=id[k];p.er9_regs.record(key,words,nwords);}
      return tu_draw_state{addr,nwords,false};
   };
   g.config_state=block(0,15);g.vs_state=block(1);g.vs_binning_state=block(2);
   g.hs_state=block(3);g.ds_state=block(4);g.gs_state=block(5);g.gs_binning_state={};
   g.fs_state=block(7);g.vpc_state=block(8,13);p.prim_order.state_gmem=block(9,14);
   u_foreach_bit(j,p.set_state_mask) p.dynamic_state[j]=block(j+10,j);
   prepare(&p);
 }
}
struct Cost{long groups=0,words=0,fetches=0;};
static uint64_t payload(unsigned g,uint64_t addr){
 if(!addr) return 0;
 if(g==0||g>=8){
   const auto &t=trace[(uint32_t(addr)/1024)-1].p.er9_regs;
   unsigned k=g==0?15:g==8?13:g==9?14:g-10;
   assert(t.mask&(1u<<k));return trace[(uint32_t(addr)/1024)-1].values[k]+1;
 }
 return addr;
}
static void apply(const uint32_t*b,const uint32_t*end,std::array<uint64_t,23>&states,Cost&cost){
 if(b==end)return;
 assert(*b && *b%3==0 && unsigned(end-b)==*b+1);
 cost.words++;
 for(auto p=b+1;p<end;p+=3){
   unsigned g=*p&255u;assert(g<23);
   unsigned words=*p>>8;uint64_t addr=p[1]+(uint64_t(p[2])<<32);
   states[g]=payload(g,addr);
   cost.groups++;cost.words+=3;
   if(g!=2 && g!=6 && words) {cost.words+=words;cost.fetches++;}
 }
}
static void check(bool fuzz,Cost&orig,Cost&opt){
 Cmd a{},b{};a.device=b.device=&dev;
 std::array<uint64_t,23> x{},y{};
 for(auto &s:trace){
   auto *p=&s.p;
   if(s.full){a.state={};b.state={};x={};y={};}
   if(fuzz&&rng()%3==0){
      unsigned k=rng()%13;
      b.state.dynamic_state[k].iova=123;
      x[10+k]=y[10+k]=123;
   }
   if(fuzz){
      b.state.predication_active=rng()%15==0;
      b.state.suspend_resume=rng()%15==0;
      b.vk.level=rng()%15?VK_COMMAND_BUFFER_LEVEL_PRIMARY:VK_COMMAND_BUFFER_LEVEL_SECONDARY;
   }
   a.draw_cs={buf,buf+128,false,0}; b.draw_cs={buf+128,buf+256,false,0};
   b.state.er9_after_draw=s.intervening?nullptr:b.draw_cs.cur;
   emit<false>(&a,p,p->set_state_mask);
   emit<true>(&b,p,p->set_state_mask);
   apply(buf,a.draw_cs.cur,x,orig);apply(buf+128,b.draw_cs.cur,y,opt);
   assert(x==y);

 }
}
template<bool fast> static double timer(){
 Cmd a{};a.device=&dev;
 auto start=std::chrono::steady_clock::now();
 for(unsigned run=0;run<32;run++)
 for(auto &s:trace){
   if(s.full){a.state.er9_prev=&s.p;a.state.er9_empty_stages=true;a.state.pipeline_draw_states=s.p.set_state_mask;u_foreach_bit(k,s.p.set_state_mask)a.state.dynamic_state[k]=s.p.dynamic_state[k];continue;}
   a.draw_cs={buf,buf+128,false,0};
   a.state.er9_after_draw=s.intervening?nullptr:buf;
   emit<fast>(&a,&s.p,s.p.set_state_mask);
   asm volatile("" ::: "memory");
 }
 return std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/32;
}
int main(){
 er9_reg_table r{};uint32_t raw[]={0x70000001,3,0x40000003,5};
 r.record(0,raw,2);r.record(1,raw+2,2);r.record(2,raw,0);assert(!r.mask);
 for(unsigned j=0;j<100;j++){Cost a,b;make(2000,100+j,j%3,true);check(true,a,b);}
 fprintf(stderr,"200000 register transitions and packet lengths passed\n");
 for(unsigned sc=0;sc<3;sc++){
   Cost a,b;
   for(unsigned i=0;i<50;i++){make(1027,296,sc,false);check(false,a,b);}
   std::array<double,31> delta{};
   for(unsigned i=0;i<31;i++){
      double t1,t2;
      if(i%2){t1=timer<false>();t2=timer<true>();}else{t2=timer<true>();t1=timer<false>();}
      delta[i]=t1-t2;
   }
   std::sort(delta.begin(),delta.end());
   printf("%u %ld %ld %ld %ld %ld %ld %.2f %.2f %.2f\n",sc,a.words/50,b.words/50,a.groups/50,b.groups/50,a.fetches/50,b.fetches/50,delta[15],delta[7],delta[23]);
 }
}
