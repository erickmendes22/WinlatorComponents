from pathlib import Path
import tempfile, subprocess
here=Path(__file__).resolve().parent
p=Path('src/freedreno/vulkan/tu_autotune.cc').read_text()
snip=p[p.index('   bool can_early_return ='):p.index('   if (can_early_return && early_return_mode)')]
mock=(here/'test_modes.cpp').read_text().split('#include "er11_pool.h"')[0].replace('struct Pass {','struct Pass { unsigned gmem_pixels[2]={0,0};')
src=(mock+'''
#include "er19.h"
#include "er20.h"
#include <cstdlib>
static const char *os_get_option(const char *key){return getenv(key);}
#include <optional>
enum class algorithm {PROFILED,PREFER_GMEM,PREFER_SYSMEM};
enum class mod_flag {BIG_GMEM,PREEMPT_OPTIMIZE};
enum class render_mode {GMEM,SYSMEM};
struct Config {algorithm choice;bool preempt;
bool test(mod_flag f){return f==mod_flag::PREEMPT_OPTIMIZE && preempt;}
bool is_enabled(algorithm a){return choice==a;}};
struct View {struct {struct{unsigned width,height;}extent;}vk;};
struct State {bool per_layer_render_area; View **attachments;};
struct Gpu {struct Info{unsigned chip;} *info; struct {uint64_t chip_id;}dev_id;};
struct Device {Gpu *physical_device;};
struct Fb{unsigned layers;};struct Rp{unsigned drawcall_count;};
int run(Config config, State*cmd_state,Device*device,Pass*pass,Fb*framebuffer,Rp*rp_state){
'''+snip+'''
(void)early_return_reason;
return !early_return_mode?0:(*early_return_mode==render_mode::SYSMEM?1:2);}
int main(){
er20::Sampler rng;
 er20::Stats stats;
 unsigned n=0;
 for(unsigned i=0;i<1048576;i++) n+=rng.take();
 assert(n>31500 && n<34000);
 for(unsigned i=0;i<256;i++)
    assert(stats.add(i%2,i%3,11,192,256)==(i==255));
 assert(stats.cell[0][0].passes==43 && stats.cell[1][1].passes==42);
 stats.flush(true);
 assert(stats.total==0 && !stats.cell[1][1].ticks);
 assert(er20::group(0,true)==0 && er20::group(3,true)==1 && er20::group(1,false)==2);
 unsigned checks=0;
for(unsigned chip: {0x43051401u,0x44050000u,0x44050001u,0x44050100u,0x44050a21u,0x44050a31u,0x44051431u}){
 Gpu::Info info{chip==0x43051401?7u:8u};Gpu gpu{&info,{chip}};Device dev{&gpu};
 for (unsigned h: {360,480,540,720,900,1080}){
 unsigned w=(h*16+8)/9; View v{}; v.vk.extent={w,h};
 unsigned hits=0;
 for(unsigned d=5;d<=64;d++) for(unsigned f=0;f<4096;f++){
  View*views[]={&v,&v,f&1?nullptr:&v};State st{bool(f&2),views};
  Pass p{};p.gmem_pixels[0]=w*h/2;p.has_fdm=f&4;p.has_msrtss=f&8;
  auto &s=p.subpasses[0];s.multiview_mask=f&16;s.feedback_loop_color=f&32;
  s.samples=f&64?4:1;s.resolve_count=f&128;s.input_count=f&256;
  p.attachments[0].clear_mask=f&512; Fb fb{f&1024?2u:1u};Rp rp{d};
  auto r=run({algorithm::PROFILED,bool(f&2048)},&st,&dev,&p,&fb,&rp);
  if (er20::target(chip) && !getenv("TU_AUTOTUNE_ALGO")) assert(r==1);
  else if(f)assert(!r);
  if(r && !f)hits++;
  assert(run({algorithm::PREFER_GMEM,false},&st,&dev,&p,&fb,&rp)==2);
  assert(run({algorithm::PREFER_SYSMEM,false},&st,&dev,&p,&fb,&rp)==1);
  checks++;
 }
 assert(hits==(info.chip==7?12u:er20::target(chip)?(getenv("TU_AUTOTUNE_ALGO")?36u:60u):20u));

 }}
printf("passed %u x3\\n",checks);
}
''')

import os
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/"test20"
    subprocess.run(["c++","-O2","-fsanitize=undefined","-fno-sanitize-recover=all","-std=c++17","-Iinclude","-Isrc/freedreno/vulkan","-x","c++","-","-o",str(exe)],input=src,text=True,check=True)
    env=os.environ.copy()
    env.pop("TU_AUTOTUNE_ALGO",None)
    subprocess.run([str(exe)],env=env,check=True)
    subprocess.run([str(exe)],env=dict(env,TU_AUTOTUNE_ALGO="profiled"),check=True)

# Compile both production shader predicates, isolating the three-RT gate.
pipeline=Path("src/freedreno/vulkan/tu_pipeline.cc").read_text()
a=pipeline.index("         fs.er11_sat_exports = er20_three")
b=pipeline.index(";",a)+1
c=pipeline.index("            (fs.er11_sat_exports || fs.er11_shadow_opt ||",b)
d=pipeline.index("&&\n            stage_infos",c)
code = """
#include "er19.h"
#include "er20.h"
#include <cassert>
int main() {
  unsigned ids[]={0x44050000,0x44050001,0x44050100,0x44010000,0x44010200,
     0x44030000,0x44050a31,0x44051431,0x44050a21,0x44041430,0x44030a00,0x44030a20};
  for(unsigned i=0;i<12;i++) for(unsigned j=0;j<4;j++){
    unsigned chip_id=ids[i];
    bool er20_three=j&1;
    struct {bool er11_sat_exports,er11_shadow_opt;} fs={false,bool(j&2)};
""" + pipeline[a:b] + "\n    bool vertex="+pipeline[c:d]+""";
    assert(fs.er11_sat_exports == (i>=6 && er20_three));
    assert(vertex == (fs.er11_shadow_opt || ((i<3 || i>=6) && er20_three)));
  }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/"shader20"
    subprocess.run(["c++","-std=c++17","-Wall","-Werror","-Isrc/freedreno/vulkan","-x","c++","-","-o",str(exe)],input=code,text=True,check=True)
    subprocess.run([str(exe)],check=True)
