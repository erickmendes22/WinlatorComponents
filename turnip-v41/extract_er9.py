import sys
from pathlib import Path
d=Path(sys.argv[1])
def between(s,a,b):
 i=s.index(a)
 return s[i:s.index(b,i)]
a=(d/'tu_cmd_buffer.cc').read_text()
b=(d/'tu_pipeline.cc').read_text()
t=between(a,'      const bool eligible = cmd->device->physical_device->info->chip == 8 &&\n         cmd->vk.level','\n   } else {\n      // The next full restore')
p=between(b,'      tu_cs packed;','      record(TU_DYNAMIC_STATE_COUNT + 2')
old=between(t+'    ','         tu_cs_emit_draw_state(cs, TU_DRAW_STATE_PROGRAM_CONFIG, pipeline->program.config_state);','\n      }   ')
old=old.replace('if (!reuse) {','{').replace('if (!skip_vpc)','').replace('if (!skip_prim)','').replace('packet_mask','set_state_mask')
Path(sys.argv[2]).write_text('static void prepare(tu_pipeline *p) {\n'+p.replace('builder->device','nullptr')+'}\n'+'''template<bool fast>
__attribute__((noinline)) static void emit(Cmd *cmd,const tu_pipeline *pipeline,uint32_t set_state_mask){
   auto *cs=&cmd->draw_cs;
   if constexpr(fast) {
'''+t+'''
   }else{
      tu_cs_emit_pkt7(cs, CP_SET_DRAW_STATE, 3 * (10 + util_bitcount(set_state_mask)));
'''+old+'''
   }
   cmd->state.pipeline_draw_states=set_state_mask;
   u_foreach_bit(i,set_state_mask) cmd->state.dynamic_state[i]=pipeline->dynamic_state[i];
}
''')
