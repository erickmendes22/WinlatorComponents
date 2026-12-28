// SPDX-License-Identifier: MIT
#pragma once
namespace gow78 {
static const ir3_shader_variant* finish(Scope&p,const ir3_shader_variant*v,ir3_compiler*c,const ir3_shader_key*k){
 if(!v||c->gen!=8)return v;
 for(auto&r:p.records){
   if(r.result!=v||r.shader_id!=v->shader_id)continue;
   r.opt.gow78=r.mode; r.opt.gow79=r.late;
   auto*s=ir3_shader_from_nir(c,r.n,&r.opt);
   r.n=nullptr;
   auto*alt=ir3_shader_create_variant(s,k,false);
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
}
