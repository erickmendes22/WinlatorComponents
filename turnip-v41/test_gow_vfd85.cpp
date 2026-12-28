#include <bit>
#include <cassert>
#include <cstdint>
static inline uint32_t fui(float f){return std::bit_cast<uint32_t>(f);}
#include "gow_vfd85.h"

int main() {
    using namespace wire85;
    Plan p{};
    p.key.mode=1;
    p.count=3;
    for(unsigned i=0;i<p.count;i++)
        p.attrs[i]={{0,1,104,16,9},4,4,i*16};
    Run r{{true,true,true,true,true,0,100},2,4,true,true,17,p.key};
    uint32_t data[]={0,3};
    FrozenWords word{data,2,4,17};
    auto resolve=[](unsigned slot,Slice& dst){
        dst={0x100000,4096,0,4096,true,true,false};
        return slot==1||slot==4;
    };
    auto format=[](auto,bool,uint64_t,unsigned){return true;};
    State85 out{};
    auto check=[&]{return apply(p,r,resolve,word,format,out);};
    assert(check()==Result::ok&&out.bindings==1&&out.count==3);
    const auto address=out.slot[0].address;
    assert(address==0x100000+3*104);
    for(unsigned i=0;i<3;i++)assert(((out.decode[i]>>5)&4095)==16*i);
    word.token++;
    assert(check()==Result::descriptor);
    word.token--;
    word.count=1;
    assert(check()==Result::descriptor);
    word.count=2;
    word.slot=3;
    assert(check()==Result::descriptor);
    word.slot=4;
    data[1]=UINT32_MAX;
    assert(check()==Result::bounds);
    r.draw.visibleToVFD=false;
    assert(check()==Result::ordering);
    assert(out.slot[0].address==address&&out.bindings==1);
}
