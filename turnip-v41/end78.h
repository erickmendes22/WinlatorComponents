// SPDX-License-Identifier: MIT
#pragma once
namespace gow78 {
static const ir3_shader_variant* original_finish(Scope&p,const ir3_shader_variant*v,ir3_compiler*c,const ir3_shader_key*k){
 if(!v||c->gen!=8)return v;
 for(auto&r:p.records){
   if(r.result!=v||r.shader_id!=v->shader_id)continue;
   r.opt.gow78=r.mode; r.opt.gow79=r.late;
   auto*s=ir3_shader_from_nir(c,r.n,&r.opt);
   r.n=nullptr;
   auto*seed=p.mode83?nir_shader_clone(nullptr,s->nir):nullptr;
   auto*alt=ir3_shader_create_variant(s,k,false);
   if(seed&&alt)p.seeds83.push_back({alt,alt->shader_id,seed,r.opt,0,0});
   else if(seed)ralloc_free(seed);
   ir3_shader_destroy(s);
   if(alt && pipe77::safe(v,alt)){
      ralloc_free(const_cast<ir3_shader_variant*>(v));
      return alt;
   }
   if(alt)ralloc_free(alt);
   break;
 }
 return v;
}

static const ir3_shader_variant* finish(Scope&p,const ir3_shader_variant*in,ir3_compiler*c,const ir3_shader_key*k){
 const auto*v=original_finish(p,in,c,k);
 if(!v||!p.mode83||c->gen!=8)return v;
 for(auto&r:p.seeds83){
   if(r.result!=v||r.shader_id!=v->shader_id)continue;
   auto opt=r.opt;
   if(p.mode83<256)gow83::tune83(opt,p.mode83,v);
   opt.gow79=(opt.gow79&0xffffu)|(p.mode83<<16);
   auto*s=ir3_shader_from_nir(c,r.n,&opt);
   r.n=nullptr;
   if(!s)return v;
   auto*alt=ir3_shader_create_variant(s,k,false);
   ir3_shader_destroy(s);
   if(alt&&pipe77::safe(v,alt)&&alt->constlen<=v->constlen&&
      (!v->binning||(alt->binning->constlen<=v->binning->constlen&&
       v->binning->bin&&alt->binning->bin&&
       v->binning->info.sizedwords==alt->binning->info.sizedwords&&
       !memcmp(v->binning->bin,alt->binning->bin,4ull*v->binning->info.sizedwords)))){
      static std::atomic<unsigned> reports{0};
      if(reports.fetch_add(1,std::memory_order_relaxed)<12)
         fprintf(stderr,"GOW83 IR3 selected stage=%u policy=%u\n",unsigned(v->type),p.mode83);
      ralloc_free(const_cast<ir3_shader_variant*>(v));
      return alt;
   }
   if(alt)ralloc_free(alt);
   break;
 }
 return v;
}
}
