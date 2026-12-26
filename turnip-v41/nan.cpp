#include <initializer_list>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
static void check(uint32_t raw) {
 float f;
 memcpy(&f,&raw,4);
 const uint32_t a=(raw&0x7fffffffu)>0x7f800000u ? 0:raw;
 const float g=f!=f ? 0.f:f;
 uint32_t b; memcpy(&b,&g,4);
 assert(a==b);
}
int main(){
 for(unsigned i=0;i<0x800000u;i++)for(uint32_t s:{0u,0x80000000u}){
    check(s|i);check(s|0x7f800000u|i);check(s|0x7f000000u|i);check(s|0x3f000000u|i);
 }
 puts("67108864 cases PASS");
}
