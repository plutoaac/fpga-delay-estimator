#pragma once
// With R212_NARROW_MUL=1 every 256-bit integer multiply becomes two 128-bit ones with the same result. On Skylake-family
// servers a 256-bit multiply counts as a heavy instruction: the core drops to a lower turbo level and stays there for about
// 2 ms, so one per tile keeps the whole program, kernel work included, at that level. 128-bit multiplies do not trigger it.
// A local Tiger Lake core has no such levels, so only the evaluation machine can show the gain. Include before any use.
#ifndef R212_NARROW_MUL
#define R212_NARROW_MUL 0
#endif
#if R212_NARROW_MUL
#include <immintrin.h>
namespace pango::c100mul {
#define R212_NARROW_MUL_OP(name,narrow) \
    __attribute__((target("avx2"),always_inline)) inline __m256i name(__m256i a,__m256i b) { \
        return _mm256_inserti128_si256(_mm256_castsi128_si256(narrow(_mm256_castsi256_si128(a),_mm256_castsi256_si128(b))), \
                                       narrow(_mm256_extracti128_si256(a,1),_mm256_extracti128_si256(b,1)),1); \
    }
R212_NARROW_MUL_OP(madd_epi16,_mm_madd_epi16)
R212_NARROW_MUL_OP(maddubs_epi16,_mm_maddubs_epi16)
R212_NARROW_MUL_OP(mullo_epi16,_mm_mullo_epi16)
R212_NARROW_MUL_OP(mullo_epi32,_mm_mullo_epi32)
R212_NARROW_MUL_OP(mulhi_epu16,_mm_mulhi_epu16)
R212_NARROW_MUL_OP(mul_epu32,_mm_mul_epu32)
#undef R212_NARROW_MUL_OP
}
#define _mm256_madd_epi16(a,b) pango::c100mul::madd_epi16((a),(b))
#define _mm256_maddubs_epi16(a,b) pango::c100mul::maddubs_epi16((a),(b))
#define _mm256_mullo_epi16(a,b) pango::c100mul::mullo_epi16((a),(b))
#define _mm256_mullo_epi32(a,b) pango::c100mul::mullo_epi32((a),(b))
#define _mm256_mulhi_epu16(a,b) pango::c100mul::mulhi_epu16((a),(b))
#define _mm256_mul_epu32(a,b) pango::c100mul::mul_epu32((a),(b))
#endif
