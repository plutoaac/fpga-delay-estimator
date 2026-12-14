#pragma once
#include <cstdint>
#include <stdexcept>
#include <type_traits>
namespace pango::target_min_prepared {
// Same immutable cache, final byte addresses. F is needed for the normal L/F
// check; there are no raw endpoint/QA keys in this ordinary40-byte record.
struct Key {std::uint32_t source_cell,source_port,target_cell,target_port,F;};
struct Prepared {
    const std::uint8_t* address[2];
    std::uint64_t base[2];
    std::uint32_t mandatory;
    std::uint8_t shift[2];
    bool verify; // Uses existing padding: still40B, no ordinary raw keys.
};
static_assert(sizeof(Prepared)<=40&&std::is_trivially_copyable<Prepared>::value,"bounded final target-min plan");
struct Result {std::uint32_t value;std::uint8_t evaluated,reads,pruned,missing,floor_skipped;};
inline Result consume(const Prepared&p,std::uint32_t lower,std::uint32_t H,bool force=false){
    if(lower<p.mandatory||lower==0xffffffffU||H<lower)
        throw std::runtime_error("prepared target-min original L/H/F contract");
    Result r{};r.value=H;
    if(H==lower&&!force){r.floor_skipped=1;return r;}
    r.evaluated=1;std::uint64_t best=H;
    for(unsigned s=0;s<2;++s){const auto*bytes=p.address[s];
        if(!bytes){++r.missing;continue;}
        if(p.base[s]>=best){++r.pruned;continue;}
        const auto delta=((std::uint32_t(bytes[0])|(std::uint32_t(bytes[1])<<8))>>p.shift[s])&1023U;
        ++r.reads;const auto candidate=p.base[s]+delta;if(candidate<best)best=candidate;
    }
    if(best<lower)throw std::runtime_error("prepared target-min cap below original L");
    r.value=std::uint32_t(best);return r;
}
#if R212_HARD10_TINY12_TARGET_FEATURE
inline std::uint32_t representable_upper(const Prepared&p,std::uint32_t lower){
    // INF threshold observes the complete representable target family, never
    // prediction-censored availability. >=INF totals remain unrepresentable.
    // Valid prepared bases are sums of original u32 terms, hence safe in u64.
    return consume(p,lower,0xffffffffU,true).value;
}
#endif
}
