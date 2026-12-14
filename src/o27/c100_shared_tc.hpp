#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <immintrin.h>
#include "c100_gather.hpp"

#ifndef C100_HORIZONTAL_HALF_BAND
#define C100_HORIZONTAL_HALF_BAND 0
#endif
#if C100_HORIZONTAL_HALF_BAND != 0 && C100_HORIZONTAL_HALF_BAND != 1
#error "C100_HORIZONTAL_HALF_BAND must be 0 or 1"
#endif
#ifndef C100_HORIZONTAL_COEFF
#define C100_HORIZONTAL_COEFF 0
#endif
#if C100_HORIZONTAL_COEFF != 0 && C100_HORIZONTAL_COEFF != 1
#error "C100_HORIZONTAL_COEFF must be 0 or 1"
#endif
#if C100_HORIZONTAL_COEFF && !C100_HORIZONTAL_HALF_BAND
#error "R170 requires C100_HORIZONTAL_HALF_BAND=1"
#endif
#ifndef C100_COEFF16_BIASED
#define C100_COEFF16_BIASED 0
#endif
#if C100_COEFF16_BIASED != 0 && C100_COEFF16_BIASED != 1
#error "C100_COEFF16_BIASED must be 0 or 1"
#endif
#if C100_COEFF16_BIASED && (!C100_HORIZONTAL_HALF_BAND || !C100_HORIZONTAL_COEFF)
#error "R212 requires the original stored59 coefficient profile"
#endif

#ifndef C100_MAIN_PACKED10
#define C100_MAIN_PACKED10 0
#endif
#if C100_MAIN_PACKED10 != 0 && C100_MAIN_PACKED10 != 1
#error "C100_MAIN_PACKED10 must be0 or1"
#endif
#if C100_MAIN_PACKED10 && (!C100_HORIZONTAL_HALF_BAND || !C100_HORIZONTAL_COEFF || !C100_COEFF16_BIASED)
#error "main_packed10 requires stored59 shared TC and original biased C16"
#endif
// Growth classes of far.bin (2*XN + 1 + 20*zones). The fused far words hold up to 139.
#ifndef C100_FAR_CLASSES
#define C100_FAR_CLASSES 117
#endif
namespace pango::c100sharedtc {
inline constexpr unsigned kSources=208,kTargets=288,kHubs=160;
inline constexpr int kQueryX=119,kBandX=C100_HORIZONTAL_HALF_BAND?59:119,kBandY=50,kInner=16,kEdgeFirst=39;
inline constexpr unsigned kQueryColumns=239,kColumns=2*kBandX+1;
inline constexpr unsigned kReadColumns=(kColumns+15)/16*16,kPaddedX=(kColumns+31)/32*32;
inline constexpr unsigned kInnerSide=33,kInnerPaddedX=48,kEdgePhases=12;
inline constexpr unsigned kMainColumns=C100_MAIN_PACKED10?79U:kColumns;
inline constexpr int kMainRadius=C100_MAIN_PACKED10?39:kBandX;
inline constexpr unsigned kMainPerSource=77*kMainColumns-kInnerSide*kInnerSide,kMainRowBytes=C100_MAIN_PACKED10?360U:290U,kInnerRowBytes=576;
inline constexpr std::size_t kProducerMainRows=std::size_t(kSources)*(77U*kColumns-kInnerSide*kInnerSide);
inline constexpr std::size_t kRemovedMainRows=C100_MAIN_PACKED10?640640U:0U;
inline constexpr std::size_t kMainRows=std::size_t(kSources)*kMainPerSource;
inline constexpr std::size_t kSharedRows=std::size_t(kSources)*2*kEdgePhases*kColumns;
inline constexpr std::size_t kInnerRows=std::size_t(kSources)*kInnerSide*kInnerSide;
inline constexpr std::size_t kOuterSlots=std::size_t(kSources)*101*kColumns;
inline constexpr std::size_t kMainBytes=kMainRows*kMainRowBytes;
inline constexpr std::size_t kInnerBytes=kInnerRows*kInnerRowBytes;
inline constexpr std::size_t kArenaBytes=kMainBytes+kInnerBytes+64;
inline constexpr unsigned kFarBlockBytes=(C100_FAR_CLASSES*2+kColumns+1)&~1U;
inline constexpr std::size_t kFarBytes=std::size_t(kSources)*2*kEdgePhases*kTargets*kFarBlockBytes+64;
inline constexpr std::size_t kClipBytes=std::size_t(kHubs)*kPaddedX;
inline constexpr std::size_t kOuterTileBytes=std::size_t(kTargets)*kPaddedX;
inline constexpr std::size_t kOuterScratchBytes=kClipBytes+kOuterTileBytes;
inline constexpr std::size_t kInnerScratchValues=std::size_t(kTargets)*kInnerPaddedX;
inline constexpr std::size_t kInnerScratchBytes=2*kInnerScratchValues;
// Bound the known producer base/vector/local payload separately from buffers.
// Actual compiler frame/allocator/process accounting belongs to the job guard.
inline constexpr std::size_t kLocalPayloadReserve=2048,kSmallPayloadLimit=262144;
inline constexpr unsigned kAbsent=0x7f00U;
inline constexpr std::uint32_t kSharedTag=0x80000000U,kResolved=0xffffffffU;
#if C100_HORIZONTAL_HALF_BAND
inline constexpr std::uint32_t kExtensionTag=0x40000000U;
static_assert(kMainRows==(C100_MAIN_PACKED10?1038752U:1679392U) && kSharedRows==594048U && kInnerRows==226512U,"main and untouched edge/inner domains");
static_assert(kOuterSlots==2499952U && kMainRows+kRemovedMainRows+kSharedRows+kInnerRows==kOuterSlots,"R168 coverage");
static_assert(kMainBytes==(C100_MAIN_PACKED10?373950720U:487023680U) && kInnerBytes==130470912U && kArenaBytes==(C100_MAIN_PACKED10?504421696U:617494656U),"fixed main_packed10 or original C8 arena");
static_assert(C100_FAR_CLASSES!=105 || (kFarBlockBytes==330 && kFarBytes==474439744U),"R168 FAR layout");
static_assert(kArenaBytes<kExtensionTag && std::size_t(kSources)*101*kQueryColumns<kExtensionTag,"R168 token domains");
static_assert(kReadColumns==128 && kPaddedX==128 && kOuterScratchBytes==57344U && kInnerScratchBytes==27648U,"R168 scratch");
#if C100_HORIZONTAL_COEFF
inline constexpr unsigned kCoefficientRows=kSources*101U*2U*10U;
inline constexpr std::size_t kCoefficientValues=std::size_t(kCoefficientRows)*kTargets;
#if C100_COEFF16_BIASED
inline constexpr std::size_t kCoefficientTailValues=8U;
inline constexpr std::size_t kCoefficientStorageValues=kCoefficientValues+kCoefficientTailValues;
inline constexpr std::size_t kCoefficientDataBytes=2U*kCoefficientValues;
inline constexpr std::size_t kCoefficientBytes=2U*kCoefficientStorageValues;
#else
inline constexpr std::size_t kCoefficientBytes=4U*kCoefficientValues;
#endif
// high=0,slope=65535 cannot occur because max(high-low,0)<=high.
// In contrast, 0xffffffff is a valid packed coefficient, not an escape.
inline constexpr std::uint32_t kCoefficientEscape=0xffff0000U;
#if C100_COEFF16_BIASED
static_assert(kCoefficientRows==420160U && kCoefficientValues==121006080U &&
              kCoefficientDataBytes==242012160U && kCoefficientBytes==242012176U,"R212 typed C16 extent");
#else
static_assert(kCoefficientRows==420160U && kCoefficientValues==121006080U && kCoefficientBytes==484024320U,"R170 coefficients");
#endif
static_assert(std::uint64_t(kCoefficientRows)*8U<kExtensionTag,"R170 coefficient token range");
#endif
#else
static_assert(kMainRows==3601312U && kSharedRows==1193088U && kInnerRows==226512U,"R130 domains");
static_assert(kMainRows+kRemovedMainRows+kSharedRows+kInnerRows==kOuterSlots && kOuterSlots==5020912U,"R130 coverage");
static_assert(kMainBytes==1044380480U && kInnerBytes==130470912U && kArenaBytes==1174851456U,"R130 arena");
static_assert(kArenaBytes<kSharedTag && kMainBytes<(std::size_t(1)<<30),"R130 token range");
static_assert(kOuterScratchBytes==114688U && kInnerScratchBytes==27648U,"R130 scratch");
#endif

struct BuildStats {
    std::uint64_t main_rows=0,shared_rows=0,inner_rows=0,shadow_rows=0;
    std::uint64_t outer_values=0,outer_padded_values=0,outer_relax=0,outer_stored_values=0;
    std::uint64_t inner_values=0,inner_padded_values=0,inner_relax=0,inner_init_vectors=0;
    std::uint64_t edge_base_checks=0,edge_base_max=0;
    std::uint64_t outer_scratch_bytes=0,inner_scratch_bytes=0,small_payload_bytes=0;
    std::uint64_t local_proposal_vector_updates=0;
};

inline constexpr bool inner(int dx,int dy) {
    return dx>=-kInner && dx<=kInner && dy>=-kInner && dy<=kInner;
}
inline constexpr bool edge(int dy) { return dy>=kEdgeFirst || dy<=-kEdgeFirst; }
// Preconditions: canonical sc/dx/dy; main excludes both inner and edge.
inline constexpr unsigned main_rank(int dx,int dy) {
    const int before=dy+16<0?0:dy+16>33?33:dy+16;
    const int hole=(dy>=-16 && dy<=16 && dx>16)?33:0;
    return unsigned((dy+38)*int(kMainColumns)+dx+kMainRadius-33*before-hole);
}
inline constexpr std::uint32_t main_offset(unsigned sc,int dx,int dy) {
    return static_cast<std::uint32_t>((std::size_t(sc)*kMainPerSource+main_rank(dx,dy))*kMainRowBytes);
}
inline constexpr std::uint32_t inner_offset(unsigned sc,int dx,int dy) {
    return static_cast<std::uint32_t>(kMainBytes+
        ((std::size_t(sc)*kInnerSide+unsigned(dy+16))*kInnerSide+unsigned(dx+16))*kInnerRowBytes);
}
inline constexpr std::uint32_t edge_index(unsigned sc,int dx,int dy) {
    const unsigned sign=dy<0?1U:0U,phase=unsigned((dy<0?-dy:dy)-kEdgeFirst);
    return static_cast<std::uint32_t>(((std::size_t(sc)*2+sign)*kEdgePhases+phase)*kColumns+unsigned(dx+kBandX));
}
#if C100_HORIZONTAL_COEFF
inline constexpr unsigned coefficient_row(unsigned sc,int dy,unsigned negative,unsigned phase) {
    return (sc*101U+unsigned(dy+50))*20U+negative*10U+phase;
}
inline constexpr std::size_t coefficient_index(std::uint32_t token,unsigned tc) {
    return std::size_t((token&~kExtensionTag)>>3U)*kTargets+tc;
}
#endif
inline constexpr std::uint32_t row_token(unsigned sc,int dx,int dy) {
#if C100_HORIZONTAL_HALF_BAND
    if(dx < -kBandX || dx > kBandX
#if C100_MAIN_PACKED10
       || (!edge(dy) && (dx < -39 || dx > 39))
#endif
      ) {
#if C100_HORIZONTAL_COEFF
        const unsigned a=unsigned(dx<0?-dx:dx),phase=a%10U;
        const unsigned steps=
#if C100_MAIN_PACKED10
            a<50U?7U:
#endif
            (a-50U-phase)/10U;
        return kExtensionTag|(coefficient_row(sc,dy,unsigned(dx<0),phase)<<3U)|steps;
#else
        return kExtensionTag|((sc*101U+unsigned(dy+50))*kQueryColumns+unsigned(dx+kQueryX));
#endif
    }
#endif
    return inner(dx,dy)?inner_offset(sc,dx,dy):
        edge(dy)?kSharedTag|edge_index(sc,dx,dy):main_offset(sc,dx,dy);
}
#if C100_HORIZONTAL_HALF_BAND
inline constexpr bool extended(std::uint32_t token) { return (token&0xc0000000U)==kExtensionTag; }
struct Extension { std::uint32_t low,high; unsigned steps; };
// Only full-domain external dx tokens reach this function. Both resulting
// rows lie in the stored band, and never require a second extension.
inline constexpr Extension extension(std::uint32_t token) {
    const unsigned payload=token&~kExtensionTag;
#if C100_HORIZONTAL_COEFF
    const unsigned row=payload>>3U,ysc=row/20U,b=50U+row%10U;
    const unsigned sc=ysc/101U;
    const int dy=int(ysc%101U)-50,sign=(row%20U)>=10U?-1:1;
    return {row_token(sc,sign*int(b-10U),dy),row_token(sc,sign*int(b),dy),payload&7U};
#else
    const unsigned ysc=payload/kQueryColumns;
    const int dx=int(payload%kQueryColumns)-kQueryX,dy=int(ysc%101U)-50;
    const unsigned sc=ysc/101U,a=unsigned(dx<0?-dx:dx),b=50U+a%10U;
    const int sign=dx<0?-1:1;
    return {row_token(sc,sign*int(b-10U),dy),row_token(sc,sign*int(b),dy),(a-b)/10U};
#endif
}
inline std::uint32_t extend_value(std::uint32_t low,std::uint32_t high,unsigned steps) {
    if(low==kResolved || high==kResolved)return kResolved;
    const std::uint64_t slope=high>low?std::uint64_t(high)-low:0;
    const std::uint64_t result=std::uint64_t(high)+std::uint64_t(steps)*slope;
    return result>=kResolved?kResolved:static_cast<std::uint32_t>(result);
}
#if C100_HORIZONTAL_COEFF
inline std::uint32_t pack_coefficient(std::uint32_t low,std::uint32_t high) {
    if(low==kResolved || high>65535U)return kCoefficientEscape;
    const std::uint32_t slope=high>low?high-low:0U;
    return (slope<<16U)|high;
}
inline std::uint32_t coefficient_value(std::uint32_t packed,unsigned steps) {
    // Valid nonescape data, steps1..6: result<=7*65535, so no saturation
    // occurs and this equals R168's widened extension exactly.
    return static_cast<std::uint32_t>(std::uint64_t(packed&65535U)+std::uint64_t(steps)*(packed>>16U));
}
#if C100_COEFF16_BIASED
inline constexpr std::uint16_t kCoefficient16Escape=0xffffU;
inline constexpr unsigned kCoefficient16HighBias=656U,kCoefficient16DeltaBias=72U;
enum Coefficient16Reason : unsigned {
    C16_ENCODED,C16_OLD_INVALID,C16_H_BELOW,C16_H_ABOVE,C16_D_BELOW,C16_D_ABOVE,C16_RESERVED,C16_REASON_COUNT
};
inline constexpr unsigned coefficient16_reason(std::uint32_t low,std::uint32_t high) {
    if(low==kResolved || high>65535U)return C16_OLD_INVALID;
    if(high<656U)return C16_H_BELOW;
    if(high>1679U)return C16_H_ABOVE;
    const auto delta=high>low?high-low:0U;
    if(delta<72U)return C16_D_BELOW;
    if(delta>135U)return C16_D_ABOVE;
    return (((delta-72U)<<10U)|(high-656U))==65535U?C16_RESERVED:C16_ENCODED;
}
inline constexpr std::uint16_t coefficient16_pack(std::uint32_t low,std::uint32_t high) {
    return coefficient16_reason(low,high)!=C16_ENCODED?kCoefficient16Escape:
        static_cast<std::uint16_t>(((high-low-72U)<<10U)|(high-656U));
}
inline constexpr std::uint32_t coefficient16_high(std::uint16_t code) {return 656U+(std::uint32_t(code)&1023U);}
inline constexpr std::uint32_t coefficient16_delta(std::uint16_t code) {return 72U+(std::uint32_t(code)>>10U);}
inline constexpr std::uint32_t coefficient16_value(std::uint16_t code,unsigned step) {
#if C100_MAIN_PACKED10
    if(step==7U)return coefficient16_high(code)-coefficient16_delta(code);
#endif
    return coefficient16_high(code)+step*coefficient16_delta(code);
}
__attribute__((target("avx2"),always_inline))
inline __m256i coefficient16_gather8(const std::uint16_t* data,__m256i index,__m256i mask) {
    return _mm256_and_si256(_mm256_mask_i32gather_epi32(_mm256_setzero_si256(),
        reinterpret_cast<const int*>(data),index,mask,2),_mm256_set1_epi32(65535));
}
__attribute__((target("avx2"),always_inline))
inline void coefficient16_store8(std::uint16_t* out,__m256i codes) {
    // All lanes must be nonnegative0..65535, including positive65535 escapes.
    // SSE packing of the two128-bit halves preserves the original lane order.
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out),_mm_packus_epi32(
        _mm256_castsi256_si128(codes),_mm256_extracti128_si256(codes,1)));
}
__attribute__((target("avx2"),always_inline))
inline __m256i coefficient16_load8(const std::uint16_t* in) {
    return _mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(in)));
}
__attribute__((target("avx2"),always_inline))
inline __m256i coefficient16_value8(__m256i code,__m256i step) {
    const auto high=_mm256_add_epi32(_mm256_and_si256(code,_mm256_set1_epi32(1023)),_mm256_set1_epi32(656));
    const auto delta=_mm256_add_epi32(_mm256_srli_epi32(code,10),_mm256_set1_epi32(72));
#if C100_MAIN_PACKED10
    step=_mm256_sub_epi32(step,_mm256_and_si256(_mm256_cmpeq_epi32(step,_mm256_set1_epi32(7)),_mm256_set1_epi32(8)));
#endif
    return _mm256_add_epi32(high,_mm256_madd_epi16(delta,step)); // Both fit 16 signed bits.
}
static_assert(coefficient16_pack(584U,656U)==0U && coefficient16_value(0U,1U)==728U &&
              coefficient16_pack(1543U,1678U)==65534U && coefficient16_value(65534U,6U)==2488U &&
              coefficient16_reason(1544U,1679U)==C16_RESERVED && coefficient16_pack(1544U,1679U)==65535U &&
              coefficient16_reason(kResolved,1000U)==C16_OLD_INVALID &&
              coefficient16_reason(0U,kResolved)==C16_OLD_INVALID &&
              coefficient16_reason(1001U,1000U)==C16_D_BELOW,"R212 exact normal/escape boundary algebra");
static_assert(2U*(kCoefficientValues-1U)+4U<=kCoefficientBytes,"R212 last TC287 widened gather has real tail");
#endif
#endif
#endif
inline constexpr bool shared(std::uint32_t token) { return token!=kResolved && (token&kSharedTag)!=0; }
inline constexpr std::uint32_t shared_index(std::uint32_t token) { return token&~kSharedTag; }
inline std::uint32_t read_u16(const std::uint8_t* p) { return unsigned(p[0])|(unsigned(p[1])<<8U); }
inline void write_u16(std::uint8_t* p,std::uint16_t v) { p[0]=std::uint8_t(v);p[1]=std::uint8_t(v>>8U); }

// Complete outer q tile from the original already-clipped bytes. Real Arc
// minima guarantee q<=255; value255 is data, not an escape or absent result.
template<class Incoming>
#if defined(__GNUC__) || defined(__clang__)
__attribute__((target("avx2")))
#endif
void construct_outer(std::uint8_t* tile,const std::uint8_t* clipped,
                     const Incoming* incoming,const std::uint16_t* minimum,BuildStats& stats) {
    for(unsigned tc=0;tc<kTargets;++tc) {
        __m256i best[kPaddedX/32];
        for(auto& v:best)v=_mm256_set1_epi8(-1);
        const auto& list=incoming[tc];unsigned real=0;
        for(unsigned i=0;i<list.count;++i) {
            if(list.delay[i]==65535U)continue;
            ++real;
            const unsigned relative=unsigned(list.delay[i])-minimum[tc];
            const auto delay=_mm256_set1_epi8(static_cast<char>(relative));
            const auto* values=clipped+std::size_t(list.hub[i])*kPaddedX;
            for(unsigned x=0;x<kPaddedX;x+=32)
                best[x/32]=_mm256_min_epu8(best[x/32],_mm256_adds_epu8(
                    _mm256_loadu_si256(reinterpret_cast<const __m256i*>(values+x)),delay));
        }
        for(unsigned x=0;x<kPaddedX;x+=32)
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(tile+std::size_t(tc)*kPaddedX+x),best[x/32]);
        stats.outer_relax+=std::uint64_t(real)*(kPaddedX/32);
    }
    stats.outer_values+=std::uint64_t(kTargets)*kColumns;
    stats.outer_padded_values+=std::uint64_t(kTargets)*kPaddedX;
}

// Exact original dense inner semantics, including finite missing weight L.
// min_h sat(T_h+L) may include real hubs: their smaller real Arc term dominates
// this extra candidate. Thus common absent initialization + real relax is exact.
template<bool CaptureProposal=false,class Incoming,class RowFn>
#if defined(__GNUC__) || defined(__clang__)
__attribute__((target("avx2")))
#endif
void construct_inner(std::uint16_t* tile,const std::uint16_t* minima,
                     const Incoming* incoming,RowFn row,BuildStats& stats,std::uint16_t* proposals=nullptr) {
    const auto absent=_mm256_set1_epi16(static_cast<short>(kAbsent));
    for(unsigned tc=0;tc<kTargets;++tc) {
        auto* best=tile+std::size_t(tc)*kInnerPaddedX;
        [[maybe_unused]] __m256i proposal0=_mm256_set1_epi16(255),proposal1=proposal0;
        for(unsigned x=0;x<kInnerPaddedX;x+=16)
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(best+x),_mm256_adds_epu16(
                _mm256_loadu_si256(reinterpret_cast<const __m256i*>(minima+x)),absent));
        const auto& list=incoming[tc];unsigned real=0;
        for(unsigned i=0;i<list.count;++i) {
            if(list.delay[i]==65535U)continue;
            ++real;
            const auto delay=_mm256_set1_epi16(static_cast<short>(list.delay[i]));
            const auto* values=row(list.hub[i]);
            for(unsigned x=0;x<kInnerPaddedX;x+=16) {
                const auto candidate=_mm256_adds_epu16(
                    _mm256_loadu_si256(reinterpret_cast<const __m256i*>(values+x)),delay);
                const auto previous=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(best+x));
                const auto minimum=_mm256_min_epu16(previous,candidate);
                if constexpr(CaptureProposal) {
                    if(x<32) {
                        // A strict decrease identifies a real member. Equal ties
                        // retain the earlier slot; equal-to-initial stays no-hint.
                        const auto changed=_mm256_xor_si256(_mm256_cmpeq_epi16(previous,minimum),_mm256_set1_epi16(-1));
                        auto& hint=x==0?proposal0:proposal1;
                        hint=_mm256_blendv_epi8(hint,_mm256_set1_epi16(static_cast<short>(i)),changed);
                    }
                }
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(best+x),minimum);
            }
        }
        if constexpr(CaptureProposal) {
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(proposals+std::size_t(tc)*32),proposal0);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(proposals+std::size_t(tc)*32+16),proposal1);
            stats.local_proposal_vector_updates+=std::uint64_t(real)*2;
        }
        stats.inner_relax+=std::uint64_t(real)*(kInnerPaddedX/16);
        stats.inner_init_vectors+=kInnerPaddedX/16;
    }
    stats.inner_values+=std::uint64_t(kTargets)*kInnerSide;
    stats.inner_padded_values+=std::uint64_t(kTargets)*kInnerPaddedX;
}
} // namespace pango::c100sharedtc
