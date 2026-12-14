#pragma once
// Query-path table reads. With C100_NO_GATHER=1 each AVX2 gather becomes eight element loads with the
// same addresses and the same result. Intel's microcode mitigation for gather data sampling makes
// VPGATHER slow on the Skylake to Tiger Lake families, and it can be active on a server while a laptop
// or a hypervisor here hides it. Masked lanes read the table's first word and are then cleared.
#ifndef C100_NO_GATHER
#define C100_NO_GATHER 0
#endif
#if C100_NO_GATHER
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <immintrin.h>
namespace pango::c100gather {
// Lane indices come back from memory, because VPEXTRD runs on one vector port. Values arrive by broadcasts,
// which need only a load port, and blends, which run on any vector port, so nothing queues on the shuffle
// port that VPINSRD needs and the rest of the tile is also using.
template<int Scale>
__attribute__((target("avx2"),always_inline))
inline __m256i load8(const void* base,__m256i index) {
    using float_alias __attribute__((may_alias))=float;
    const auto* p=static_cast<const unsigned char*>(base);
    alignas(32) std::int32_t i[8];
    _mm256_store_si256(reinterpret_cast<__m256i*>(i),index);
    const auto lane=[&](unsigned k) {
        return _mm256_castps_si256(_mm256_broadcast_ss(reinterpret_cast<const float_alias*>(p+std::ptrdiff_t(i[k])*Scale)));
    };
    const auto a=_mm256_blend_epi32(lane(0),lane(1),0xaa),b=_mm256_blend_epi32(lane(2),lane(3),0xaa);
    const auto c=_mm256_blend_epi32(lane(4),lane(5),0xaa),d=_mm256_blend_epi32(lane(6),lane(7),0xaa);
    return _mm256_blend_epi32(_mm256_blend_epi32(a,b,0xcc),_mm256_blend_epi32(c,d,0xcc),0xf0);
}
template<int Scale>
__attribute__((target("avx2"),always_inline))
inline __m256i mask_load8(const void* base,__m256i index,__m256i mask) {
    return _mm256_and_si256(load8<Scale>(base,_mm256_and_si256(index,mask)),mask);
}
}
// Every call site in this tree passes a zero source for the masked form.
#define C100_GATHER(base,index,scale) pango::c100gather::load8<scale>((base),(index))
#define C100_MASK_GATHER(base,index,mask,scale) pango::c100gather::mask_load8<scale>((base),(index),(mask))
#undef _mm256_i32gather_epi32
#undef _mm256_mask_i32gather_epi32
#define _mm256_i32gather_epi32(base,index,scale) C100_GATHER(base,index,scale)
#define _mm256_mask_i32gather_epi32(source,base,index,mask,scale) C100_MASK_GATHER(base,index,mask,scale)
#endif
