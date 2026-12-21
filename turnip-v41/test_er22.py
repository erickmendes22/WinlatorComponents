# SPDX-License-Identifier: MIT
from pathlib import Path
import subprocess, sys, tempfile
vk=Path('src/freedreno/vulkan')
root=Path(__file__).resolve().parent
out=Path(sys.argv[1])
s=(vk/'tu_autotune.cc').read_text()
old=(out/'er16-mode.inc').read_text()
prev=(out/'er21-mode.inc').read_text()
assert 'if (bucketed)' in s and '(bucketed ? 4 : 3)' in s
assert 'if (!er22_original(gpu->info->chip,' in s
assert 'sysmem_probability = PROBABILITY_MID' in s
assert 'original ? ((framebuffer->width == 1280' in s
assert 'early_return_reason = "ER19 short resume"' in s
scope={'__file__':str(root/'test_er20.py')}
exec((root/'test_er20.py').read_text().split('import os\nwith tempfile')[0],scope)
src=scope['src'].split('int main()')[0]
src=src.replace('struct Fb{unsigned layers;}', 'struct Fb{unsigned layers,width,height;}')
src=src.replace('View **attachments;', 'View **attachments; struct {struct {unsigned width,height;} extent;}render_areas[1];')
src=src.replace('int run(',s[s.index('static inline bool er22_original'):s.index('}',s.index('static inline bool er22_original'))+1]+'\nint run(')
for label,t in [('old',old),('prev',prev)]:
    body=t[t.index('   bool can_early_return ='):t.index('   if (can_early_return && early_return_mode)')]
    if label=='old':
        h=(vk/'er11_modes.h').read_text()
        hdr=h[h.index('template<class Pass>'):h.index('// Keep the exact')]
        src+=hdr.replace('er11_hdr_resume','old_hdr').replace('w < 320 || h < 180 || w <= h','w != 1280 || h != 720')
        body=body.replace('er11_hdr_resume','old_hdr')
    src+=src[src.index('int run('):src.index('   bool can_early_return =')].replace('int run(', 'int '+label+'(')+body+'''
return !early_return_mode?0:(*early_return_mode==render_mode::SYSMEM?1:2);}
'''
src+="""
int main(){
 unsigned n=0,changed=0;
 for(unsigned id:{0x43051401u,0x43030b00u,0x44050000u,0x44050001u,0x44050100u,
                  0x44050a21u,0x44050a31u,0x44051431u,0x44041430u,0x44010200u}){
   bool restore=id==0x44050a21 || id==0x44050a31 || id==0x44051431;
   Gpu::Info info{id<0x44000000?7u:8u}; Gpu gpu{&info,{0xffff00000000ull|id}}; Device dev{&gpu};
   assert(er22_original(info.chip,uint32_t(gpu.dev_id.chip_id))==restore);
   for(unsigned h:{360,480,540,720,900,1080,4096})
   for(unsigned d=5;d<=48;d++)
   for(unsigned b=0;b<256;b++){
      unsigned w=h==4096?h:(16*h+8)/9;
      View v{}; v.vk.extent={w,h};View*views[]={&v,&v,&v};
      State st{bool(b&1),views};st.render_areas[0].extent={b&2?w/2:w,h};
      Pass p{};p.gmem_pixels[0]=w*h/2;
      p.attachment_count=h==4096?1:3;
      if(h==4096)p.attachments[0].format=VK_FORMAT_D16_UNORM;
      p.attachments[0].clear_mask=b&4;p.attachments[0].load=!(b&8);
      p.attachments[2].store=!(b&16);
      p.subpasses[0].resolve_count=b&32;
      Fb fb{b&64?2u:1u,w,h};Rp rp{d};
      for(auto mode:{algorithm::PROFILED,algorithm::PREFER_GMEM,algorithm::PREFER_SYSMEM}){
         Config cfg{mode,bool(b&128)};
         int r=run(cfg,&st,&dev,&p,&fb,&rp);
         int ref=(restore?old:prev)(cfg,&st,&dev,&p,&fb,&rp);
         assert(r==ref);
         if(restore && r!=prev(cfg,&st,&dev,&p,&fb,&rp))changed++;
         n++;
      }
   }
 }
 assert(changed>0);
 printf("ER22: %u comparisons, %u restored decisions\\n",n,changed);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'er22'
    subprocess.run(['c++','-O2','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all','-Iinclude','-Isrc/freedreno/vulkan','-x','c++','-','-o',str(exe)],input=src,text=True,check=True)
    subprocess.run([str(exe)],check=True)
