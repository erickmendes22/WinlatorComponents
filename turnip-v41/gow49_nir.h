// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"

namespace gow49 {
static inline nir_alu_instr *alu49(nir_def *d, nir_op op) {
   if (!d || d->num_components!=1 || d->bit_size!=32 ||
       nir_def_instr(d)->type!=nir_instr_type_alu) return nullptr;
   auto *a=nir_instr_as_alu(nir_def_instr(d));
   return a->op==op?a:nullptr;
}
// A 64-thread group on A8xx with >=64 lanes. Each invocation indexes
// one 4-byte word by the population of the low 64 bits of SubgroupLtMask.
static inline bool lane49(nir_def *offset) {
   auto *sh=alu49(offset,nir_op_ishl);
   if (!sh || !nir_src_is_const(sh->src[1].src) ||
       nir_src_as_uint(sh->src[1].src)!=2) return false;
   auto *add=alu49(sh->src[0].src.ssa,nir_op_iadd);
   if (!add) return false;
   auto *x=alu49(add->src[0].src.ssa,nir_op_bit_count);
   auto *y=alu49(add->src[1].src.ssa,nir_op_bit_count);
   if (!x || !y || x->src[0].src.ssa!=y->src[0].src.ssa ||
       x->src[0].swizzle[0]+y->src[0].swizzle[0]!=1) return false;
   auto *mask=x->src[0].src.ssa;
   return mask->bit_size==32 && nir_def_instr(mask)->type==nir_instr_type_intrinsic &&
          nir_instr_as_intrinsic(nir_def_instr(mask))->intrinsic==nir_intrinsic_load_subgroup_lt_mask;
}
static inline unsigned local49(nir_shader *s, unsigned wave) {
   if (wave<64 || s->info.stage!=MESA_SHADER_COMPUTE || s->info.workgroup_size_variable ||
       s->info.workgroup_size[0]!=64 || s->info.workgroup_size[1]!=1 ||
       s->info.workgroup_size[2]!=1 || s->info.shared_size>1024) return 0;
   nir_intrinsic_instr *stores[4]{},*loads[4]{};
   auto *impl=nir_shader_get_entrypoint(s);
   nir_def *address=nullptr;
   unsigned ns=0,nl=0;
   nir_foreach_block(b,impl) {
      nir_foreach_instr(ins,b) {
         if (ins->type==nir_instr_type_call || ins->type==nir_instr_type_deref) return 0;
         if (ins->type!=nir_instr_type_intrinsic) continue;
         auto *i=nir_instr_as_intrinsic(ins);
         switch(i->intrinsic) {
         case nir_intrinsic_bindless_image_store:
         case nir_intrinsic_bindless_resource_ir3:
         case nir_intrinsic_load_base_workgroup_id:
         case nir_intrinsic_load_local_invocation_id:
         case nir_intrinsic_load_ssbo:
         case nir_intrinsic_load_subgroup_lt_mask:
         case nir_intrinsic_load_workgroup_id:
         case nir_intrinsic_read_first_invocation:
         case nir_intrinsic_load_push_constant:
         case nir_intrinsic_load_ubo:
         case nir_intrinsic_load_const_ir3: continue;
         case nir_intrinsic_load_shared:
         case nir_intrinsic_store_shared: break;
         default: return 0;
         }
         const bool store=i->intrinsic==nir_intrinsic_store_shared;
         const unsigned base=nir_intrinsic_base(i);
         auto *off=i->src[store?1:0].ssa;
         if (i->num_components!=1 || nir_intrinsic_access(i)!=0 ||
             base%256 || base>=1024 || base+256>s->info.shared_size ||
             (address && address!=off) || b->cf_node.parent->type!=nir_cf_node_function) return 0;
         address=off;
         unsigned k=base/256;
         if (store) {
            if (stores[k] || nir_intrinsic_write_mask(i)!=1 || i->src[0].ssa->bit_size!=32 ||
                i->src[0].ssa->num_components!=1) return 0;
            stores[k]=i;
            ns++;
         } else {
            if (loads[k] || i->def.bit_size!=32 || !stores[k]) return 0;
            loads[k]=i;
            nl++;
         }
      }
   }
   if (!((ns==4 && nl==3) || (ns==2 && nl==1)) || !lane49(address)) return 0;
   nir_metadata_require(impl,nir_metadata_dominance);
   for (unsigned k=0;k<4;k++) if (loads[k] &&
       !nir_block_dominates(stores[k]->instr.block,loads[k]->instr.block)) return 0;
   for (unsigned k=0;k<4;k++) {
      if (loads[k]) nir_def_replace(&loads[k]->def,stores[k]->src[0].ssa);
      if (stores[k]) nir_instr_remove(&stores[k]->instr);
   }
   s->info.shared_size=0;
   nir_progress(true,impl,nir_metadata_control_flow);
   nir_opt_dce(s);
   return ns+nl;
}

static inline unsigned texture49(nir_shader *s) {
   if (s->info.stage!=MESA_SHADER_FRAGMENT || s->info.fs.uses_fbfetch_output ||
       s->info.fs.color_is_dual_source) return 0;
   unsigned tex=0,lod=0,query=0,mask=0;
   nir_foreach_block(block,nir_shader_get_entrypoint(s)) {
      nir_foreach_instr(ins,block) {
         if (ins->type==nir_instr_type_tex) {
            switch(nir_instr_as_tex(ins)->op) {
            case nir_texop_tex: tex++;break;
            case nir_texop_txl: lod++;break;
            case nir_texop_lod: query++;break;
            default: return 0;
            }
         }
         if (ins->type!=nir_instr_type_intrinsic) continue;
         auto *i=nir_instr_as_intrinsic(ins);
         if (i->intrinsic!=nir_intrinsic_store_output) continue;
         auto loc=nir_intrinsic_io_semantics(i).location;
         if (loc<FRAG_RESULT_DATA0 || loc>FRAG_RESULT_DATA4 ||
             !nir_src_is_const(i->src[1]) || nir_src_as_uint(i->src[1])!=0 ||
             nir_intrinsic_write_mask(i)!=(loc==FRAG_RESULT_DATA4?3u:15u)) return 0;
         mask|=1u<<(loc-FRAG_RESULT_DATA0);
      }
   }
   if (mask!=31) return 0;
   unsigned span=0;
   if (tex==22 && lod==1 && !query) span=8;
   if (tex==26 && lod==7 && query==1) span=64;
   if (tex==27 && lod==1 && !query) span=96;
   if (tex==5 && !lod && !query) span=256;
   if (!span || !nir_opt_group_loads(s,nir_group_all,span)) return 0;
   return span;
}
}
