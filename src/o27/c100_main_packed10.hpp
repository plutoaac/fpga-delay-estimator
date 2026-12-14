#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <immintrin.h>
#include "c100_gather.hpp"
namespace pango::c100mainpacked10 {
inline constexpr std::size_t kRows=1038752U,kTargets=288U,kRowBytes=360U,kRowWords=90U;
inline constexpr std::size_t kMainBytes=kRows*kRowBytes,kInnerBytes=130470912U;
inline constexpr std::size_t kArenaBytes=kMainBytes+kInnerBytes+64U,kArenaWords=kArenaBytes/4U;
inline constexpr std::size_t kAnchorRows=640640U,kAnchorBytes=kAnchorRows*290U+64U;
static_assert(kMainBytes==373950720U && kArenaBytes==504421696U && kAnchorBytes==185785664U,"one fixed main_packed10 layout");
static_assert(kTargets*10U==kRowBytes*8U && kArenaBytes<0x40000000U,"main_packed10 token extent");
inline std::size_t anchor_offset(unsigned sc,int dy,int dx) {
    const unsigned x=dx<0?unsigned(dx+59):20U+unsigned(dx-40);
    return ((std::size_t(sc)*77U+unsigned(dy+38))*40U+x)*290U;
}
// Rows contain real u32 objects initialized to zero once before monotonic TC writes.
inline void put(std::uint32_t* row,unsigned tc,std::uint32_t value) {
    if(value<289U || value>1312U)throw std::runtime_error("main_packed10 complete public range exceeded");
    value-=289U;
    const unsigned bit=10U*tc,word=bit>>5U,shift=bit&31U;
    row[word]|=value<<shift;
    if(shift>22U)row[word+1U]|=value>>(32U-shift);
}
inline std::uint32_t read_aligned(const std::uint32_t* row,unsigned tc) {
    const unsigned bit=10U*tc,word=bit>>5U,shift=bit&31U;
    const auto low=row[word]>>shift;
    return ((shift>22U?(low|(row[word+1U]<<(32U-shift))):low)&1023U)+289U;
}
// Normal consume reads one complete u32 via byte-view memcpy. The final TC
// reaches two neighbour bytes; they are initialized before ready/public queries.
inline std::uint32_t read(const std::uint8_t* row,unsigned tc) {
    std::uint32_t word;
    std::memcpy(&word,row+tc+(tc>>2U),4U);
    return ((word>>((tc&3U)<<1U))&1023U)+289U;
}
__attribute__((target("avx2"),always_inline))
inline __m256i gather8(const std::uint32_t* data,__m256i row,__m256i tc,__m256i mask) {
    tc=_mm256_and_si256(tc,mask);row=_mm256_and_si256(row,mask);
    const auto shift=_mm256_slli_epi32(_mm256_and_si256(tc,_mm256_set1_epi32(3)),1);
    const auto index=_mm256_and_si256(mask,_mm256_add_epi32(row,_mm256_add_epi32(tc,_mm256_srli_epi32(tc,2))));
    const auto word=_mm256_mask_i32gather_epi32(_mm256_setzero_si256(),reinterpret_cast<const int*>(data),index,mask,1);
    return _mm256_and_si256(mask,_mm256_add_epi32(_mm256_and_si256(
        _mm256_srlv_epi32(word,shift),_mm256_set1_epi32(1023)),_mm256_set1_epi32(289)));
}
struct ExactAnchor {std::uint32_t key,low,high;};
static_assert(sizeof(ExactAnchor)==12U,"exact original uint32 anchor pair");
inline const ExactAnchor& find_exception(const std::vector<ExactAnchor>& items,std::uint32_t key) {
    const auto found=std::lower_bound(items.begin(),items.end(),key,[](const ExactAnchor& a,std::uint32_t k){return a.key<k;});
    if(found==items.end() || found->key!=key)throw std::runtime_error("main_packed10 missing complete natural anchor exception");
    return *found;
}
inline std::uint32_t pair_value(std::uint32_t low,std::uint32_t high,unsigned mode) {
    if(mode==7U)return low;
    if(mode==0U)return high;
    if(low==0xffffffffU || high==0xffffffffU)return 0xffffffffU;
    const std::uint64_t delta=high>low?std::uint64_t(high)-low:0U;
    const auto value=std::uint64_t(high)+std::uint64_t(mode)*delta;
    return value>=0xffffffffU?0xffffffffU:std::uint32_t(value);
}
}
