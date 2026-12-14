#pragma once
#include "hard10_batch_base_mode.hpp"
#include <algorithm>
#include <cstdint>
#include <immintrin.h>
#include <stdexcept>
#include <type_traits>
namespace pango::full_row2 {
using U=std::uint32_t;using D=std::uint64_t;
constexpr U INF=0xffffffffU;
struct Key {U source_cell,source_port,target_cell,target_port,F;};
struct Column {const std::uint16_t* joined;const std::uint16_t* suffix;D base;U suffix_min;};
// Current-row references to immutable owner storage, not cached query answers.
struct Prepared {Column column[2];Key key;std::uint8_t direction;bool verify,scalar;};
static_assert(sizeof(Prepared)<=96&&std::is_trivially_copyable<Prepared>::value,"bounded full Row2 transport");
inline unsigned minimum_scalar(const Column&c){
    unsigned best=65535;
    for(unsigned w=0;w<40;++w)if(c.suffix[w]!=65535)
        best=std::min(best,unsigned(c.joined[w]>>6)+c.suffix[w]);
    return best;
}
__attribute__((target("avx2"),always_inline))
inline unsigned minimum_avx2(const Column&c){
    const auto a=_mm256_adds_epu16(_mm256_srli_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(c.joined)),6),
                                  _mm256_loadu_si256(reinterpret_cast<const __m256i*>(c.suffix)));
    const auto b=_mm256_adds_epu16(_mm256_srli_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(c.joined+16)),6),
                                  _mm256_loadu_si256(reinterpret_cast<const __m256i*>(c.suffix+16)));
    // Exactly8 tail lanes, with no read past the original40 values.
    const auto tail=_mm_adds_epu16(_mm_srli_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(c.joined+32)),6),
                                  _mm_loadu_si128(reinterpret_cast<const __m128i*>(c.suffix+32)));
    auto result=_mm256_min_epu16(a,b);
    result=_mm256_min_epu16(result,_mm256_inserti128_si256(_mm256_set1_epi16(-1),tail,0));
    const auto small=_mm_min_epu16(_mm256_castsi256_si128(result),_mm256_extracti128_si256(result,1));
    return unsigned(_mm_extract_epi16(_mm_minpos_epu16(small),0));
}
inline U cap_value(const Prepared&p,U lower,U threshold,bool scalar){
    if(lower==INF||lower<p.key.F||threshold<lower)
        throw std::runtime_error("full Row2 original finite L/F and H contract");
    if(threshold==lower)return threshold; // U>=Gold>=L, not observed missing U.
    D best=threshold;
    for(const auto&c:p.column)if(c.joined&&c.base+D(c.suffix_min)<best){
        const unsigned v=scalar?minimum_scalar(c):minimum_avx2(c);
        if(v!=65535)best=std::min(best,c.base+D(v));
    }
    if(best<lower)throw std::runtime_error("full physical Row2 cap below certified lower");
    return U(best); // best<=u32 threshold; complete sums were64-bit.
}
inline U cap_value(const Prepared&p,U lower,U threshold){return cap_value(p,lower,threshold,p.scalar);}
#if R212_HARD10_TRUE_INTERVAL_LIFT
struct UncensoredValue {U value=INF;bool has_U=false;};
enum class IntervalCase : U {MissingU=0,LZero=1,PositiveZeroWidth=2,LZeroZeroWidth=3,FinitePositiveWidth=4};
struct IntervalResult {UncensoredValue full;U p0=0,star=INF,output=0;IntervalCase kind=IntervalCase::MissingU;};
static_assert(sizeof(UncensoredValue)<=8 && sizeof(IntervalResult)<=32,"bounded full-U/fixed-rule stack results");
inline UncensoredValue full_value(const Prepared&p,bool scalar){
    // No H or L enters this search. A column may only be rejected against the
    // best complete physical value already found, never a prediction threshold.
    const D absent=~D(0);D best=absent;
    for(const auto&c:p.column)if(c.joined&&c.base+D(c.suffix_min)<best){
        const unsigned v=scalar?minimum_scalar(c):minimum_avx2(c);
        if(v!=65535)best=std::min(best,c.base+D(v));
    }
    if(best==absent)return {};
    if(best>=INF)throw std::runtime_error("uncensored full Row2 finite u32 path total");
    return {U(best),true};
}
inline IntervalResult fixed_interval(U lower,U H,UncensoredValue full){
    if(lower==INF||H<lower||full.has_U!=(full.value!=INF))
        throw std::runtime_error("fixed interval finite L/H and explicit full-U availability");
    if(full.has_U&&full.value<lower)throw std::runtime_error("uncensored full Row2 upper below certified L");
    IntervalResult r;r.full=full;r.p0=full.has_U?std::min(H,full.value):H;r.output=r.p0;
    if(!full.has_U)return r; // no fabricated finite interval
    const U upper=full.value;
    if(lower==0){r.kind=upper==0?IntervalCase::LZeroZeroWidth:IntervalCase::LZero;return r;}
    if(lower==upper){r.kind=IntervalCase::PositiveZeroWidth;r.star=lower;return r;}
    const D denominator=D(lower)+upper,t=D(lower)*(upper-lower);
    if(t>=(D(1)<<62)||denominator>=(D(1)<<33))throw std::runtime_error("fixed interval u64 safe-domain proof");
    const D a=D(lower)+t/denominator,remainder=t%denominator;
    const D star=a+(remainder>upper); // tie r==U chooses the lower integer
    if(star<lower||star>upper)throw std::runtime_error("fixed interval star outside true interval");
    r.star=U(star);r.output=std::max(r.p0,r.star);r.kind=IntervalCase::FinitePositiveWidth;return r;
}
inline IntervalResult interval_value(const Prepared&p,U lower,U H){
    if(lower==INF||lower<p.key.F||H<lower)throw std::runtime_error("full Row2 original finite L/F and H contract");
    return fixed_interval(lower,H,full_value(p,p.scalar));
}
inline void interval_rule_selfcheck(){
    const auto check=[](U L,U Uvalue,U H,U wanted){
        if(fixed_interval(L,H,{Uvalue,true}).output!=wanted)throw std::runtime_error("fixed interval integer/tie selfcheck");};
    check(1,4,1,1);check(2,4,2,2);check(2,5,2,3);check(100,200,100,133);
    check(0,4,2,2);check(0,0,0,0);check(INF-1,INF-1,INF-1,INF-1);
    check(2147483647U,4294967294U,2147483647U,2863311529U);
    if(fixed_interval(2,7,{}).output!=7)throw std::runtime_error("fixed interval missing-U passthrough");
}
#endif
// Explicit QA only: real48-element arrays give the forbidden next8 lanes
// smaller canaries. A third unmasked YMM load would fail these exact tests.
inline void value_kernel_selfcheck(){
    alignas(32) std::uint16_t h[48]{},q[48]{};
    const auto expect=[&](unsigned value){const Column c{h,q,0,0};
        if(minimum_scalar(c)!=value||minimum_avx2(c)!=value)
            throw std::runtime_error("full Row2 value-kernel tail/unsigned/INF selfcheck");};
    std::fill(h,h+40,std::uint16_t((592U<<6)|39U));std::fill(q,q+40,std::uint16_t(859));expect(1451);
    Prepared p{};p.column[0]={h,q,D(INF)-900U,859U};
    if(cap_value(p,0,INF-1U,true)!=INF-1U||cap_value(p,0,INF-1U,false)!=INF-1U)
        throw std::runtime_error("full Row2 complete64-bit total selfcheck");
    std::fill(q,q+40,std::uint16_t(65535));expect(65535);
    h[39]=0;q[39]=0;expect(0); // only the final real tail lane is finite
    std::fill(h,h+40,std::uint16_t(0));std::fill(q,q+40,std::uint16_t(0));expect(0);
}
}
