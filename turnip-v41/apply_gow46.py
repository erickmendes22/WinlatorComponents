from pathlib import Path
root = Path('src/freedreno/vulkan')
def edit(file, before, after):
    path=root/file
    s=path.read_text()
    assert s.count(before)==1, before
    path.write_text(s.replace(before,after))
h='tu_cmd_buffer.h'
c='tu_cmd_buffer.cc'
edit(h,'#include "er11.h"','#include "er11.h"\n#include "gow46.h"')
edit(h,'   er11_params er11_last, er11_vs_last;', '''   er11_params er11_last, er11_vs_last;
   gow46_packet gow46_shared;
   uint32_t gow46_hits, gow46_words;''')
edit(c,'''      const unsigned n = shared_consts->dwords;
      tu_cs_memory mem;''','''      const unsigned n = shared_consts->dwords;
      const unsigned gow_reg = SP_SHARED_CONSTANT_GFX_REG(CHIP, shared_consts->lo_dwords).reg;
      const uint32_t gow_header = pm4_pkt4_hdr(gow_reg, n);
      const auto *gow_words = cmd->push_constants + shared_consts->lo_dwords;
      auto &last_gow = cmd->state.gow46_shared;
      if (cmd->state.er11_simple && gow46_equal(last_gow, gow_header, gow_words, n)) {
         ++cmd->state.gow46_hits;
         cmd->state.gow46_words += n+1;
         return {last_gow.iova, uint16_t(n + 1), last_gow.writeable};
      }
      tu_cs_memory mem;''')
edit(c,'''      const unsigned reg = SP_SHARED_CONSTANT_GFX_REG(CHIP, shared_consts->lo_dwords).reg;
      er11_shared(mem.map, pm4_pkt4_hdr(reg, n),
                  cmd->push_constants + shared_consts->lo_dwords, n);''','''      er11_shared(mem.map, gow_header, gow_words, n);
      gow46_store(last_gow, gow_header, gow_words, n, mem.iova, mem.writeable);''')
edit(c,'         shared += cmd_buffer->state.er11_simple;',r'''         shared += cmd_buffer->state.er11_simple;
         static thread_local uint64_t gow_hits, gow_words;
         gow_hits += cmd_buffer->state.gow46_hits;
         gow_words += cmd_buffer->state.gow46_words;
         if ((buffers & 1023) == 0)
            fprintf(stderr,"GOW46 constants allocated=%llu reused=%llu wordsSaved=%llu\n",
                    (unsigned long long)shared, (unsigned long long)gow_hits,
                    (unsigned long long)gow_words);''')
