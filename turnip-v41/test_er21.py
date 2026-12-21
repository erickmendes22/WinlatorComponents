# SPDX-License-Identifier: MIT
from pathlib import Path
import sys,subprocess,tempfile
root=Path(__file__).resolve().parent
vk=Path('src/freedreno/vulkan')
s=(vk/'tu_autotune.cc').read_text()
plan=(vk/'tu_pass.cc').read_text()
orig=(Path(sys.argv[1])/'er17-planner.inc').read_text()
assert orig.replace('tu_render_pass_gmem_config(', 'er17_render_pass_gmem_config(') in plan
assert 'if (phys_dev->info->chip == 7) {\n      er17_render_pass_gmem_config(pass, phys_dev);' in plan
assert 'observe_er20' not in s and 'er20_sample' not in s
assert 'chip_id == 0x43051401' not in (vk/'tu_pipeline.cc').read_text()
assert s.index('if (rp_state->sysmem_single_prim_mode)') < s.index('   auto early_return_mode =')
hook=s[s.index('      const algorithm mode ='):s.index('      return config_t(mode,')]
# Reuse the Mesa decision fixture, replacing its expectations for ER21.
scope={'__file__':str(root/'test_er20.py')}
exec((root/'test_er20.py').read_text().split('import os\nwith tempfile')[0],scope)
src=scope['src'].replace('PROFILED,PREFER_GMEM','DEFAULT,PROFILED,PREFER_GMEM')
src=src[:src.index('er20::Sampler rng;')]+src[src.index(' unsigned checks=0;'):]
src=src.replace('0x43051401u,','0x07010000u,0x43020000u,0x43020100u,0x07030002u,0x07030001u,0x43030b00u,0x43050a01u,0x43051401u,0x43051701u,').replace('chip==0x43051401','chip<0x44000000')
a=src.index('  auto r=run(')
b=src.index('  if(r && !f)',a)
src=src[:a]+'''  unsigned gen=info.chip, id=chip;
'''+hook+'''
  bool sys=gen==7 || chip==0x44050000 || chip==0x44050001 || chip==0x44050100;
  assert(mode==(sys?algorithm::PREFER_SYSMEM:algorithm::PROFILED));
  auto r=run({mode,bool(f&2048)},&st,&dev,&p,&fb,&rp);
  if(sys)assert(r==1);
  else if(f)assert(!r);
  if(gen==7)assert(run({algorithm::DEFAULT,false},&st,&dev,&p,&fb,&rp)==0);
'''+src[b:]
src=src[:src.index(' assert(hits==')]+''' assert(hits==((info.chip==7||er20::target(chip))?60u:20u));
'''+src[src.index(' }}\nprintf("passed'):]
pipe=(vk/'tu_pipeline.cc').read_text()
fs=(vk/'tu_shader.cc').read_text()
a=pipe.index('fs.er11_sat_exports = er20_three')
b=pipe.index(';',a)+1
a1=fs.index('if (stage == MESA_SHADER_FRAGMENT && key->er11_sat_exports')
b1=fs.index('er11_opt_cutout(nir);',a1)
assert fs.count('!er20::target(uint32_t(dev->physical_device->dev_id.chip_id))')==2
src=src.replace('unsigned checks=0;', '''
for(unsigned chip_id: {0x44050000u,0x44050001u,0x44050100u,0x44050a31u,0x44051431u,0x44030000u})
for(unsigned f=0;f<8;f++) {
   bool er20_three=f&1;
   struct {bool er11_sat_exports;} fs{};
   '''+pipe[a:b]+'''
   Gpu::Info info{8}; Gpu gpu{&info,{chip_id}};Device device{&gpu};auto *dev=&device;
   struct N {struct {struct {bool uses_discard;} fs;}info;} n{};
   auto *nir=&n;nir->info.fs.uses_discard=f&2;
   auto *key=&fs;
   constexpr int MESA_SHADER_FRAGMENT=1;
   int stage=!!(f&4);
   bool enabled=false;
   '''+fs[a1:b1]+'''enabled=true;
   assert(enabled==bool(stage && er20_three && chip_id!=0x44030000 &&
      (chip_id==0x44050a31 || chip_id==0x44051431 || (chip_id==0x44050100 && (f&2)))));
}
unsigned checks=0;''')
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'er21'
    subprocess.run(['c++','-O2','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all','-Iinclude','-Isrc/freedreno/vulkan','-x','c++','-','-o',str(exe)],input=src,text=True,check=True)
    subprocess.run([str(exe)],check=True)

# Compile the generated shader key, including the real stage guards.
key = 'keys[MESA_SHADER_VERTEX].er11_vertex_opt ='
assert pipe.count(key) == 1
vs = pipe.split(key, 1)[1].split(';', 1)[0]
start=fs.index('if (nir->info.stage == MESA_SHADER_VERTEX && key->er11_vertex_opt &&')
gate=fs[start:fs.index('NIR_PASS(_, nir, er11_vertex_select);',start)]
check = """
#include "er19.h"
#include "er20.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
enum { MESA_SHADER_VERTEX, MESA_SHADER_TESS_CTRL, MESA_SHADER_TESS_EVAL, MESA_SHADER_GEOMETRY };
int main() {
   for(unsigned gen : {7u,8u}) for(unsigned mode=0; mode<4; mode++) {
      struct Info { unsigned chip; } info{gen};
      struct Gpu { Info *info; } gpu{&info};
      struct Dev { Gpu *physical_device; } device{&gpu};
      struct N { struct { int stage; } info; } shader{{int(mode&1)}};
      struct Key { bool er11_vertex_opt; } k{bool(mode&2)};
      auto *dev=&device; auto *nir=&shader; auto *key=&k;
      bool ran=false;
""" + gate + """ran=true;
      assert(ran==(gen==8 && mode==2));
   }
   unsigned cases=0, changed=0, fragment_keys=0;
   unsigned ids[]={0x44050000,0x44050001,0x44050100,0x44050a21,0x44050a31,
                   0x44051431,0x44010000,0x44010200,0x44030000,0x44030a00,
                   0x44030a20,0x44041430};
   for (unsigned chip_id : ids) for (unsigned mask=0; mask<16; ++mask)
   for (unsigned pass=0; pass<3; ++pass) {
      bool stage_infos[4]={bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)};
      bool er20_three=pass==1;
      struct {bool er11_sat_exports, er11_shadow_opt;} fs={false,pass==2};
""" + pipe[a:b] + """
      bool vertex=""" + vs + """;
      bool a830=chip_id==0x44050000 || chip_id==0x44050001;
      bool old_frag=er20_three && (!er19::small8(chip_id) || er20::target(chip_id));
      bool frag=old_frag && !a830;
      bool before=mask==1 && (old_frag || pass==2);
      assert(fs.er11_sat_exports==frag && vertex==before);
      fragment_keys+=fs.er11_sat_exports!=old_frag;
      if (a830) {
         assert(!fs.er11_sat_exports);
         if (er20_three && mask==1) assert(vertex);
      }
      ++cases;
      changed+=before!=vertex;
   }
   assert(changed==0 && fragment_keys==32);
   printf("ER22 V3: %u cases, %u vertex changes, %u fragment key changes vs original ER22\\n",cases,changed,fragment_keys);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'vertex'
    subprocess.run(['c++','-std=c++17','-O2','-Wall','-Werror','-fsanitize=undefined',
                    '-fno-sanitize-recover=all','-Isrc/freedreno/vulkan','-x','c++',
                    '-','-o',str(exe)],input=check,text=True,check=True)
    subprocess.run([str(exe)],check=True)
