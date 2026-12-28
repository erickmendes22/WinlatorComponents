// Offline state builder. No driver path enables these variants implicitly.
#pragma once
#include <cstdint>
#include <array>
#include <limits>
#include "registers/adreno/adreno_common.xml.h"
#include "registers/adreno/a6xx_enums.xml.h"
#include "registers/adreno/a7xx_enums.xml.h"
#include "registers/adreno/a8xx_enums.xml.h"
#include "registers/adreno/adreno_pm4.xml.h"
#include "registers/adreno/a6xx.xml.h"
namespace wire84 {
struct Fetch {unsigned set,index,stride,bytes,kind;};
struct Slice {
 uint64_t va,allocation,offset,range;
 bool vertexReadable,stable,privatePrefix;
};
struct Draw {
 bool chip840,matchingPipeline,vertexStateFree,visibleToVFD,provenRange;
 int64_t lo,hi; // effective index range, AFTER baseVertex. No CPU read of an index buffer here.
};
struct Packet {uint64_t address;uint32_t size,stride,instr,step;};
struct State {unsigned count;std::array<Packet,12> stream;};
enum class Result {ok,unsupported,identity,ordering,indices,descriptor,layout,bounds,prefix,alignment,format};
template<class Resolve,class Supported>
Result build(const Draw&d,const Fetch*plan,unsigned count,Resolve get,Supported supports,State&out){
 if(!d.chip840||!d.vertexStateFree||!plan||!count||count>12)return Result::unsupported;
 if(!d.matchingPipeline)return Result::identity;
 if(!d.visibleToVFD)return Result::ordering;
 if(!d.provenRange||d.lo<0||d.hi<d.lo||d.hi>INT32_MAX)return Result::indices;
 State tmp{};tmp.count=count;
 for(unsigned i=0;i<count;i++){
  auto a=plan[i];Slice b{};
  if(a.set||a.index>=128||!get(a.index,b)||!b.stable||!b.vertexReadable||!b.va||!b.range||
     b.allocation>UINT64_MAX-b.va||b.offset>=b.allocation||b.range>b.allocation-b.offset)return Result::descriptor;
  if(a.kind>8)return Result::layout;
  bool xy=a.kind==5||a.kind==6,z=a.kind==7||a.kind==8,xyz=a.kind==3||a.kind==4,pack=a.kind==1||a.kind==2,scaled=a.kind&&!(a.kind&1);
  if(xy||z){if(a.stride!=6||a.bytes!=(xy?4u:2u))return Result::layout;}
  else if(xyz?(a.stride!=6||a.bytes!=8):(a.stride!=a.bytes||!a.bytes||a.bytes%4||a.bytes>16||(pack&&a.bytes!=4)))return Result::layout;
  uint64_t end=uint64_t(d.hi)*a.stride;
  uint64_t prefix=xyz?2:0;
  // Original vec2 fetch rounds down to a dword. VFD reads 8 bytes from id*6-2.
  uint64_t original=(end&~uint64_t(3))+(xy||z?8:a.bytes);
  if(end>UINT32_MAX||original>b.range||end+a.bytes>b.range+prefix||b.range>UINT32_MAX-prefix)return Result::bounds;
  if(xyz&&(b.offset<2||(!d.lo&&!b.privatePrefix)))return Result::prefix;
  if((b.va+b.offset)&3)return Result::alignment;
  static constexpr a6xx_format raw[]={FMT6_32_UINT,FMT6_32_32_UINT,FMT6_32_32_32_UINT,FMT6_32_32_32_32_UINT};
  a6xx_format fmt=xy?FMT6_16_16_UINT:z?FMT6_16_UINT:xyz?FMT6_16_16_16_16_UINT:pack?FMT6_10_10_10_2_UINT:raw[a.bytes/4-1];
  uint64_t address=b.va+b.offset-prefix+(z?4:0);
  if(!supports(fmt,scaled,address,a.stride))return Result::format;
  uint32_t instr=A6XX_VFD_FETCH_INSTR_INSTR_IDX(i)|A6XX_VFD_FETCH_INSTR_INSTR_FORMAT(fmt)|
      A6XX_VFD_FETCH_INSTR_INSTR_UNK30|(scaled?A6XX_VFD_FETCH_INSTR_INSTR_FLOAT:0);
  tmp.stream[i]={address,uint32_t(b.range+prefix-(z?4:0)),a.stride,instr,1};
 }
 out=tmp;return Result::ok;
}
}

namespace wire85 {
using namespace wire84;
struct Attr{
 Fetch a;
 unsigned origin=0,offset=0,field=0;
};
struct Key{
 std::array<uint8_t,32> shader{},layout{},pipeline{};
 uint64_t ir3key=0;
 uint32_t passVersion=85,mode=0;
 // layout must cover the whole ordered attribute list and the guards.
 bool operator==(const Key&)const=default;
};
struct Plan{
 Key key{};unsigned count=0;
 Attr attrs[12]{};
 unsigned flagsSlot=0,flagsOffset=0;
};
// Non-owning view valid for this draw only. The producer binds the token
// to the draw, stage and pipeline. Never fall back to a live descriptor.
struct FrozenWords {
 const uint32_t* data;
 uint32_t count,slot;
 uint64_t token;
 bool operator()(unsigned index,unsigned offset,uint64_t draw,unsigned&value)const{
   if(!data||!token||draw!=token||index!=slot||index>=128||
      (offset&3)||offset/4>=count)return false;
   value=data[offset/4];
   return true;
 }
};
struct Run{
 Draw draw;
 uint32_t firstInstance,instanceCount;
 bool direct,normalOrdering;
 uint64_t token;
 Key key;
};
struct State85{
 unsigned count=0,bindings=0;
 Packet slot[12]{};
 uint32_t decode[12]{};
};
template<class Resolve,class Snapshot,class Supports>
Result apply(const Plan&plan,const Run&run,Resolve get,Snapshot word,Supports supports,State85&out){
 if(!plan.count||plan.count>12||run.key.passVersion!=85||!run.key.mode||!(run.key==plan.key))return Result::identity;
 auto d=run.draw;
 if(!run.direct||!run.instanceCount||!run.normalOrdering||!run.token||!d.chip840||!d.vertexStateFree)return Result::unsupported;
 if(!d.matchingPipeline)return Result::identity;
 if(!d.visibleToVFD)return Result::ordering;
 if(!d.provenRange||d.lo<0||d.hi<d.lo||d.hi>INT32_MAX)return Result::indices;
 uint64_t top=uint64_t(run.firstInstance)+run.instanceCount-1;
 if(top>UINT32_MAX)return Result::indices;
 struct Memo{unsigned src,at,value;};
 Memo mem[13]{};unsigned used=0;
 auto frozen=[&](unsigned src,unsigned at,unsigned&v){
   if(src>=128||at>4092||(at&3))return false;
   for(unsigned i=0;i<used;i++)if(mem[i].src==src&&mem[i].at==at){v=mem[i].value;return true;}
   Slice s{};
   if(!get(src,s)||!s.stable||s.offset>s.allocation||s.range>s.allocation-s.offset||s.range<at+4u||
      !word(src,at,run.token,v))return false;
   mem[used++]={src,at,v};return true;
 };
 unsigned flagMode=plan.key.mode>>28;
 if(flagMode>3)return Result::layout;
 if(flagMode==1||flagMode==2){
  unsigned f;
  if(!frozen(plan.flagsSlot,plan.flagsOffset,f))return Result::descriptor;
  if(bool(f&32)!=(flagMode==1))return Result::layout;
 }
 State85 tmp{};tmp.count=plan.count;
 for(unsigned i=0;i<plan.count;i++){
  const auto&t=plan.attrs[i];const auto&a=t.a;
  Packet dst{};unsigned field=0;
  if(a.set||a.index>=128)return Result::layout;
  if(a.kind>=5&&a.kind<=8&&flagMode!=1)return Result::layout;
  if(a.kind<9){
   State u{};auto r=build(d,&a,1,get,supports,u);
   if(r!=Result::ok)return r;
   dst=u.stream[0];
  }else{
   Slice b{};
   if(!get(a.index,b)||!b.va||!b.stable||!b.vertexReadable||!b.range||b.range>UINT32_MAX||
      b.allocation>UINT64_MAX-b.va||b.offset>b.allocation||b.range>b.allocation-b.offset)return Result::descriptor;
   uint64_t address=b.va+b.offset;
   if(address&3u)return Result::alignment;
   if(a.kind==9){
    if(a.stride!=104||!a.bytes||a.bytes>16||a.bytes%4||t.field>104-a.bytes||t.field%4)return Result::layout;
    unsigned bias=0;
    if(!frozen(t.origin,t.offset,bias))return Result::descriptor;
    uint64_t advance=uint64_t(bias)*104;
    if(advance+top*104+t.field+a.bytes>b.range)return Result::bounds;
    constexpr a6xx_format fmt[]={FMT6_32_UINT,FMT6_32_32_UINT,FMT6_32_32_32_UINT,FMT6_32_32_32_32_UINT};
    auto type=fmt[a.bytes/4-1];
    if(!supports(type,false,address+advance+t.field,a.stride))return Result::format;
    field=t.field;
    dst={address+advance,uint32_t(b.range-advance),104,A6XX_VFD_FETCH_INSTR_INSTR_FORMAT(type)|
      A6XX_VFD_FETCH_INSTR_INSTR_UNK30|A6XX_VFD_FETCH_INSTR_INSTR_INSTANCED,1};
   }else if(a.kind==10){
    if(a.bytes!=a.stride||(a.bytes!=4&&a.bytes!=8))return Result::layout;
    if((uint64_t(d.hi)+1)*a.stride>b.range)return Result::bounds;
    auto type=a.bytes==4?FMT6_16_16_UINT:FMT6_16_16_16_16_UINT;
    if(!supports(type,false,address,a.stride))return Result::format;
    dst={address,uint32_t(b.range),a.stride,A6XX_VFD_FETCH_INSTR_INSTR_FORMAT(type)|A6XX_VFD_FETCH_INSTR_INSTR_UNK30,1};
   }else return Result::layout;
  }
  // Group 104-byte matrix rows in a single physical binding, retaining every attribute.
  unsigned binding=0;
  for(;binding<tmp.bindings;binding++){
   auto&q=tmp.slot[binding];
   if(q.address==dst.address&&q.stride==dst.stride&&q.size==dst.size&&q.step==dst.step&&
      !((q.instr^dst.instr)&A6XX_VFD_FETCH_INSTR_INSTR_INSTANCED))break;
  }
  if(binding==tmp.bindings)tmp.slot[tmp.bindings++]=dst;
  tmp.decode[i]=dst.instr|A6XX_VFD_FETCH_INSTR_INSTR_IDX(binding)|A6XX_VFD_FETCH_INSTR_INSTR_OFFSET(field);
 }
 out=tmp;return Result::ok;
}
}
