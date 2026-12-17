// SPDX-License-Identifier: GPL-2.0-or-later
#include <atomic>
#include <thread>
#include <memory>
#include <time.h>
#include "er223_read.h"
#include "elden_record_queue.h"
struct Back {struct {int layout,access_mask,pl_stage;}state{1,2,3};std::vector<int> subresource_states;};
struct Image {bool scene_proxy{};struct {bool storage{},render_target{};}usage;struct {struct{bool is_depth{};}props;} info;Back *backing;uint64_t tick{};};
struct Chunk {Chunk* queue_next{};unsigned count{},id{};bool Empty(){return !count;} unsigned Size(){return count*1024;}};
using Q=EldenCpu::RecordQueue<Chunk>;
static double clockms(clockid_t id){timespec t;clock_gettime(id,&t);return t.tv_sec*1000.+t.tv_nsec*1e-6;}
[[gnu::noinline]] static bool ordinary(Image& im){return Elden223::SameNativeRead(im,1,3,2);}
static void test() {
 for(unsigned m=0;m<256;++m){
   Back b{}; Image i{};i.backing=&b;i.scene_proxy=m&1;i.usage.storage=m&2;i.usage.render_target=m&4;i.info.props.is_depth=m&8;
   if(m&16)b.subresource_states.push_back(1);
   if(m&32)b.state.layout=0;
   if(m&64)b.state.access_mask=4;
   if(m&128)b.state.pl_stage=9;
   assert(Elden223::SameNativeRead(i,1,3,2)==(m==0));
 }
}
struct Res {double cpu,wait;uint64_t hash;};
static Res replay(bool fast,bool tiles,int frames,unsigned diversity) {
 Q q;std::vector<std::unique_ptr<Chunk>> full;
 std::unique_ptr<Chunk> cur=q.Acquire();
 std::vector<Case> cs;
 for(unsigned j=0;j<diversity;++j)cs.push_back(make(j%3?1280:4096,j%3?720:4096,131072+j*4096,96));
 double worker=0;uint64_t hash=0;unsigned ordinal=0;
 std::thread rec([&]{
   auto t=clockms(CLOCK_THREAD_CPUTIME_ID);
   q.Run([&](Chunk& c){
     assert(c.id==ordinal++);
     if(c.id%3==0){
       auto& z=cs[(c.id/3)%cs.size()];Physical ph{&z.info};tu_device dev{&ph};
       if(tiles)tu_framebuffer_init_tiling_config(&z.fb,&dev,&z.pass);
       else er16_oracle_init(&z.fb,&dev,&z.pass);
       hash+=z.fb.tiling[0].tile0.width+z.fb.tiling[1].vsc.pipe_config[0];
     }
     c.count=0;
   });worker=clockms(CLOCK_THREAD_CPUTIME_ID)-t;
 });
 std::array<Back,256> b{};std::array<Image,256> images{};
 for(unsigned i=0;i<256;i++){images[i].backing=&b[i];images[i].usage.storage=i%29==0;}
 uint64_t checks=0;double wait=0;
 auto t=clockms(CLOCK_THREAD_CPUTIME_ID);
 for(int f=0;f<frames;++f){
   for(unsigned i=0;i<690;i++){
     for(unsigned k=0;k<(i<453?2u:1u);++k){
       Image* live[4];bool hit=fast;
       for(unsigned j=0;j<4;++j){auto& im=images[(f+i*13+k*7+j)%256];live[j]=&im;hit=hit&&Elden223::SameNativeRead(im,1,3,2);}
       for(auto* im:live){im->tick=i;checks+=hit||ordinary(*im);}
     }
     cur->id=f*690+i;cur->count=1;q.Publish(full,cur);
   }
   double a=clockms(CLOCK_MONOTONIC);q.Drain();wait+=clockms(CLOCK_MONOTONIC)-a;
 }
 double cpu=clockms(CLOCK_THREAD_CPUTIME_ID)-t;q.Close();rec.join();assert(ordinal==frames*690u);
 return {(cpu+worker)/frames,wait/frames,hash+checks};
}
int main(){
 test();puts("PASS 256 native-read states");
 for(unsigned d:{4u,16u,64u}) {
   std::array<std::array<double,9>,4> cpu{},wait{};
   for(unsigned n=0;n<9;n++){
     uint64_t ref=0;
     for(unsigned k=0;k<4;k++){
       unsigned x=(n+k)%4;
       auto r=replay(x&1,x&2,120,d);
       if(k==0)ref=r.hash;else assert(ref==r.hash);
       cpu[x][n]=r.cpu;wait[x][n]=r.wait;
     }
   }
   for(unsigned k=0;k<4;k++){
    std::sort(cpu[k].begin(),cpu[k].end());std::sort(wait[k].begin(),wait[k].end());
    printf("layouts=%u mode=%u cpu=%.4f ms drain=%.4f ms\n",d,k,cpu[k][4],wait[k][4]);
   }
 }
}
