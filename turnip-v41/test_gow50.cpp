// SPDX-License-Identifier: MIT
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <random>
int main() {
    std::mt19937 rng(0x5040);
    unsigned rounds=0, values=0;
    for(unsigned mask=0;mask<4096;mask++) {
        unsigned x=mask;
        unsigned n=0;
        std::array<uint32_t,64> input{},base{},opt{};
        for(auto &v:input)v=rng();
        base=opt=input;
        while(x) {
            assert(n<12);
            const auto selected=__builtin_ctz(x);
            const auto v=rng();
            for(unsigned i=0;i<64;i++) {
                if(n==i)base[i]=v;
                if(i<12 && n==i)opt[i]=v;
            }
            assert(base==opt);
            x&=~(1u<<selected);n++;
        }
        assert(n==unsigned(__builtin_popcount(mask)));
        for(unsigned j=0;j<n;j++) {
            auto a=base[0],b=opt[0];
            for(unsigned i=1;i<64;i++)if(j==i)a=base[i];
            for(unsigned i=1;i<12;i++)if(j==i)b=opt[i];
            assert(a==b);
            rounds++;
        }
    }
    for(unsigned width:{80u,96u})for(unsigned trial=0;trial<1024;trial++){
        std::array<unsigned,64> ids{},out{},ref{};
        std::array<std::array<uint32_t,96>,64> table{};
        uint64_t live=0;
        for(unsigned j=0;j<64;j++){
            live|=uint64_t(rng()%2)<<j;
            for(auto& x:table[j])x=rng();
            ids[j]=trial<256?(trial+j)%128:trial<512?rng():rng()%8;
            auto x=table[j][0];
            for(unsigned i=1;i<8;i++)if(i==ids[j])x=table[j][i];
            if(ids[j]>=8)for(unsigned i=8;i<width;i++)if(i==ids[j]&&!(width==96&&i==17))x=table[j][i];
            out[j]=x;
        }
        while(live) {
            auto idx=ids[__builtin_ctzll(live)];
            for(unsigned j=0;j<64;j++)if((live>>j&1)&&ids[j]==idx){
                auto x=table[j][0];
                for(unsigned i=1;i<width;i++)if(i==idx&&!(width==96&&i==17))x=table[j][i];
                ref[j]=x;
                assert(ref[j]==out[j]);
                live^=uint64_t(1)<<j;values++;
            }
        }
    }
    for(unsigned table:{0xf5u,0xa0u,0xeeu,0x44u})for(unsigned lane=0;lane<128;lane++) {
        auto bit=table==0xf5||table==0xa0?1u:2u;
        auto side=table==0xf5||table==0xee?bit:0u;
        assert(((lane&~3u)|((table>>((lane&3)*2))&3))==((lane&bit)==side?lane:(lane^bit)));
    }
    std::printf("PASS 4096 masks, %u loop iterations, %u active lane selections, 512 quad mappings\n",rounds,values);
}
