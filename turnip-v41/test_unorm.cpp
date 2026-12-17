// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>

static void check(float x)
{
   // Reference sanitizes before the blend-disabled UNORM conversion.
   float a = std::isnan(x) ? 0.0f : std::clamp(x, 0.0f, 1.0f);
   // NIR fsat uses minNum(maxNum(x, 0), 1), including signaling NaNs.
   float b = !(x > 0) ? 0.0f : x < 1 ? x : 1.0f;
   if (a != b) std::abort();
   for (int range : {3,255,1023})
      if (std::lrint(a*range) != std::lrint(b*range)) std::abort();
   // sRGB transfer is applied to identical clamped RGB inputs.
   auto srgb = [](float q) {
      return std::lrint(255.0 * (q<=0.0031308f ? q*12.92 : 1.055*std::pow(q,1.0/2.4)-0.055));
   };
   if (srgb(a) != srgb(b)) std::abort();
}

int main()
{
   uint32_t x=17;
   for (unsigned i=0; i<(1u<<22); ++i) {
      x ^= x<<13; x ^= x>>17; x ^= x<<5;
      float y;
      std::memcpy(&y,&x,sizeof(y));
      check(y);
   }
   for (float y : {0.0f,-0.0f,INFINITY,-INFINITY,NAN,-NAN,0.0031308f,1.0f})
      check(y);
   for (int r : {3,255,1023}) for(int i=0;i<r;++i) {
      float y=(i+0.5f)/r;
      check(y);
      check(std::nextafter(y,-INFINITY));
      check(std::nextafter(y,INFINITY));
   }
   puts("UNORM and sRGB reference: 4194304 FP32 patterns, 8 edges and 3843 rounding cases passed");
}
