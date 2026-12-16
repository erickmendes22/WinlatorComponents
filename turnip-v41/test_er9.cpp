// SPDX-License-Identifier: MIT
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <er8.h>
#include <er_push.h>

struct Entry {
   VkDescriptorType descriptor_type;
   size_t src_offset;
   unsigned dst_offset, dst_stride, descriptor_count;
   bool immutable_samplers, copy_immutable_samplers;
};
struct Template { unsigned entry_count; Entry entry[64]; };
int main()
{
   std::mt19937 rng(904);
   er8_run plan[64];
   char payload[64*32]{};
   const VkDescriptorType types[] = { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
      VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
      VK_DESCRIPTOR_TYPE_SAMPLER };
   unsigned ops = 0, wide = 0;
   for (unsigned round = 0; round < 20000; ++round) {
      Template t{};
      t.entry_count = 1 + rng()%64;
      unsigned pos=0, src=0;
      const unsigned ssbo = round%2 ? 32 : 16;
      uint32_t ref[2048]{}, out[2048]{};
      for (unsigned i=0; i<t.entry_count; ++i) {
         auto type = i && rng()%3 ? t.entry[i-1].descriptor_type : types[rng()%4];
         unsigned size = type == types[0] ? ssbo : 16;
         t.entry[i] = {type,src,pos,size,1,false,false};
         for (unsigned j=0; j<size; ++j)
            ref[pos+j] = (i+1)*32+j;
         pos += size;
         src += er8_stride(type);
         wide += size==32;
      }
      const unsigned bytes = pos*4;
      assert(er_full_push(&t,bytes,ssbo));
      assert(!er_full_push(&t,bytes+64,ssbo));
      assert(!er_full_push(&t,bytes-64,ssbo));
      unsigned n = er8_collect(plan,t.entry,t.entry_count);
      assert(n>0 && n<=t.entry_count);
      unsigned k = 0;
      er8_encode(plan,n,out,payload,
         [&](VkDescriptorType type,uint32_t *dst,const void *data) {
            assert(k<t.entry_count);
            auto &e=t.entry[k];
            assert(e.descriptor_type==type && dst==out+e.dst_offset);
            assert(data==payload+e.src_offset);
            for (unsigned j=0; j<e.dst_stride; ++j)
               dst[j]=(k+1)*32+j;
            ++k;
         });
      assert(k==t.entry_count && memcmp(ref,out,sizeof(out))==0);
      ops += k;
      auto &bad=t.entry[rng()%k];
      const auto saved=bad;
      bad.dst_offset+=16; assert(!er_full_push(&t,bytes,ssbo)); bad=saved;
      bad.dst_stride+=16; assert(!er_full_push(&t,bytes,ssbo)); bad=saved;
      bad.descriptor_count=2; assert(!er_full_push(&t,bytes,ssbo)); bad=saved;
      bad.copy_immutable_samplers=true; assert(!er_full_push(&t,bytes,ssbo)); bad=saved;
      bad.immutable_samplers=true; assert(!er_full_push(&t,bytes,ssbo));
   }
   for(unsigned i=0; i<100000; ++i) {
      const uint32_t done = rng() & INT32_MAX;
      assert(!er9_poll_done(done,done+1));
      assert(!er9_poll_done(UINT32_MAX,done));
      assert(!er9_poll_done(0,done));
      assert(!er9_poll_done(done,0));
      if (done) assert(er9_poll_done(done,done));
      if (done>1) assert(er9_poll_done(done,done-1));
   }
   // Only use a confirmed retirement, never the most recent submission.
   for(unsigned repeats: {0u,1u,3u}) {
      uint32_t cache=0;
      unsigned reads=0;
      for(unsigned done=1;done<=10000;done++) {
         for(unsigned i=0;i<=repeats+1;i++) {
            const unsigned target=done+(i==repeats+1);
            bool success=er9_poll_done(cache,target);
            if(!success) {
               ++reads;
               cache=done;
               success=target<=done;
            }
            assert(success==(target<=done));
         }
      }
      assert(reads==20000);
      printf("ER9 model: %u duplicate polls per completion, %u/%u reads retained\n",
             repeats,reads,(repeats+2)*10000);
   }
   // Compare the state reached after every bind against a full replay.
   bool prior=false, off[2]{};
   unsigned observed[6]{}, reference[6]{};
   unsigned skipped=0;
   for (unsigned i=0; i<200000; ++i) {
      bool full = (rng()%12 == 0);
      bool eligible = !full && (rng()%5 != 0);
      bool empty = rng()%5 != 0;
      bool reuse = er9_reuse_placeholders(eligible,empty,prior);
      assert(!reuse || (empty && eligible));
      for (unsigned j=0; j<4; ++j) {
         reference[j]=empty ? 0 : 1+rng()%1024;
         if (!reuse) observed[j]=reference[j];
      }
      skipped += 4*reuse;
      for (unsigned j=0; j<2; ++j) {
         bool dirty = full || (rng()%3 != 0);
         if (dirty) reference[4+j]=(rng()%3) ? 0 : 1+rng()%1024;
         bool emit = er8_emit_load(!full,dirty,reference[4+j]==0,off[j]);
         if (emit) observed[4+j]=reference[4+j];
         skipped += dirty && !emit;
      }
      assert(!memcmp(observed,reference,sizeof(reference)));
   }
   // The plain encoder, not the run encoder, handles uniform buffers.
   Template u{};
   u.entry_count=1;
   u.entry[0]={VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,0,0,16,1,false,false};
   assert(er_full_push(&u,64,32) && !er8_collect(plan,u.entry,1));
   u.entry[0]={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,0,0,32,1,false,false};
   assert(!er_full_push(&u,128,16) && !er_full_push(&u,128,0));
   assert(er_full_push(&u,128,32));
   printf("ER9: 200000 state transitions passed, %u group emissions skipped in model\n",skipped);
   printf("ER9: %u writes, %u wide SSBOs, 100000 completed timestamp cases passed\n",ops,wide);
}
