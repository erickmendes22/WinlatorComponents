# SPDX-License-Identifier: MIT
"""Extract the real queue lock, tests, error branches and epilogues. Stub Vulkan/KGSL."""
import sys,subprocess,tempfile
from pathlib import Path
s=Path(sys.argv[1]).read_text()
def between(txt,start,end):
    a=txt.index(start)
    return txt[a:txt.index(end,a+len(start))]
sparse=between(s,'\nqueue_submit_sparse(', '\nstatic VkResult\nqueue_submit(')
normal=between(s,'\nqueue_submit(', '\nVkResult\ntu_queue_init(')
common=r"""
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <cstdio>
using VkResult=int;
constexpr int VK_SUCCESS=0,VK_ERROR_OUT_OF_HOST_MEMORY=-1;
struct tu_cmd_buffer { int vk,trace; };
struct tu_u_trace_submission_data {};
struct Device { int submit_mutex=0, submit_count=0, timeline_cond=0, trace_context=0;
                struct {int alloc;} vk{}; } d;
struct Queue { Device *device; } q{&d};
struct Req { void *command_buffers=nullptr; unsigned command_buffer_count=0;
             int waits=0,wait_count=0,signals=0,signal_count=0; } v;
static int failure,finished,freed;
static tu_cmd_buffer *dynamic_buffer=nullptr;
void mtx_lock(int *m){assert(*m==0);++*m;}
void mtx_unlock(int *m){assert(*m==1);--*m;}
int tu_insert_dynamic_cmdbufs(Device*,tu_cmd_buffer*** out,unsigned*){
    if(failure==1) return -2;
    *out=&dynamic_buffer;
    return 0;
}
void *tu_submit_create(Device *p){return failure==2?nullptr:p;}
int resolve_vis_stream_patchpoints(...){return failure==3?-3:0;}
int resolve_cb_control_patchpoints(...){return failure==4?-4:0;}
int tu_queue_submit(...){assert(d.submit_mutex);return failure==5?-5:0;}
void tu_submit_finish(Device*,void *p){
#ifndef BASELINE
    assert(!d.submit_mutex);
#endif
    assert(p);++finished;
}
void u_cnd_monotonic_broadcast(int *p){assert(!d.submit_mutex);++*p;}
void u_trace_context_process(int*,bool){}
void vk_free(int*,void* p){assert(p==&dynamic_buffer);++freed;}
bool u_trace_has_points(int*){return false;}
"""
args='auto *device=&d;auto *queue=&q;auto *vk_submit=&v;\n'
sp='int sparse(){'+args+between(sparse,'   mtx_lock','   for (uint32_t i')+sparse[sparse.index('   VkResult result =\n      tu_queue_submit'):]
nm='int normal(){'+args+'bool u_trace_enabled=false;int dump_cmds=0;\n'+between(normal,'   mtx_lock','   if (has_trace_points)')+between(normal,'   result =\n      tu_queue_submit','   tu_debug_bos_print_stats')+normal[normal.index('   device->submit_count++;'):]
main=r"""
int main(){
    int faults=0;
    for (int sparse_mode : {0,1}) {
        for(failure=0;failure<=5;failure++){
            if(sparse_mode && failure && failure!=2 && failure!=5) continue;
            d={};finished=freed=0;
            int result=sparse_mode?sparse():normal();
            if(d.submit_mutex) ++faults;
            std::printf("sparse=%d failure=%d result=%d locked=%d\n",
                        sparse_mode,failure,result,d.submit_mutex);
#ifndef BASELINE
            assert(result==(failure==1?-2:failure==2?-1:-failure));
            assert(!d.submit_mutex);
            assert(d.submit_count==!failure && d.timeline_cond==!failure);
            assert(finished==(failure!=1 && failure!=2));
            assert(freed==(!sparse_mode && failure!=1));
#endif
        }
    }
    std::printf("locked exits=%d\n",faults);
}
"""
with tempfile.TemporaryDirectory() as td:
    out=Path(td)/'test'
    subprocess.run(['g++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all','-include','initializer_list','-x','c++','-o',str(out),*sys.argv[2:],'-'],input=common+sp+nm+main,text=True,check=True)
    subprocess.run([out],check=True)
