// SPDX-License-Identifier: MIT
#include "gow49.h"
#include <cassert>
int main(){
 for(unsigned p=0;p<=100;++p)
 for(unsigned s=0;s<=256;++s)
 for(unsigned t=0;t<=256;++t) {
    using gow49::depth64;
    assert(depth64(5,p,s,t,16,16)==p);
    assert(depth64(1,p,s,t,15,16)==p);
    assert(depth64(1,p,s,t,16,15)==p);
    unsigned expected=p;
    if(s && t && p && p<=5 && s*4>t*5)expected=1;
    if(s && t && p>=95 && p<100 && t*4>s*5)expected=99;
    assert(depth64(1,p,s,t,16,16)==expected);
 }
}
