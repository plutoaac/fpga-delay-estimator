#pragma once
#include "distribution_diagnostics.hpp"
#include "hard10_batch_base_mode.hpp"
#if R212_HARD10_FULL_ROW2_UNARY
#include "physical_row2_unary_api.hpp"
#endif
#if R212_HARD10_TINY12_TARGET_CAP
#include "target_min_prepared.hpp"
#endif
#include <cstdint>
#include <memory>
namespace pango {class Architecture;namespace fast43 {
struct RowCapResult {std::uint32_t output=0,cap=0,spine=0,first=0,last=0,prefix=0,middle=0,line=0,suffix=0;bool improved=false;
#if R212_DISTRIBUTION_COUNTS
    std::uint64_t column_tests=0,column_pruned=0,row_tests=0,row_pruned=0,middle_reads=0,finite_candidates=0;
#endif
};
class RowCap {
    struct Impl;std::unique_ptr<Impl> p_;
public:
    explicit RowCap(const Architecture&a);~RowCap();
    RowCap(const RowCap&)=delete;RowCap&operator=(const RowCap&)=delete;
    RowCapResult apply(unsigned scell,unsigned sport,unsigned tcell,unsigned tport,unsigned F,std::uint32_t precap)const;
#if R212_HARD10_FULL_ROW2_UNARY
    full_row2::Prepared prepare_full(full_row2::Key)const;
    RowCapResult apply_full(const full_row2::Prepared&,std::uint32_t H)const;
    void verify_full(const full_row2::Prepared&,std::uint32_t lower,std::uint32_t H,std::uint32_t output)const;
#if R212_HARD10_TRUE_INTERVAL_LIFT
    void verify_interval(const full_row2::Prepared&,std::uint32_t lower,std::uint32_t H,const full_row2::IntervalResult&)const;
#endif
#endif
#if R212_HARD10_CHEAP_SPINE_CAP
    std::uint32_t cheap_upper(unsigned scell,unsigned sport,unsigned tcell,unsigned tport,unsigned F)const;
#if R212_HARD10_CHEAP_U_TMIN
    std::uint32_t cheap_cap_at(unsigned scell,unsigned sport,unsigned tcell,unsigned tport,unsigned F,std::uint32_t threshold)const;
#endif
#endif
#if R212_HARD10_TINY12_TARGET_CAP
    struct TargetAudit {RowCapResult target,full;};
#if R212_HARD10_TINY12_TARGET_FEATURE
    target_min_prepared::Prepared prepare_target_for_features(target_min_prepared::Key)const;
    TargetAudit verify_target_features(const target_min_prepared::Prepared&,target_min_prepared::Key,
        std::uint32_t lower,std::uint32_t target_upper,std::uint32_t output,std::uint32_t&QA_cheap)const;
#endif
    target_min_prepared::Prepared prepare_target_with_cheap(target_min_prepared::Key,std::uint32_t&upper)const;
    TargetAudit verify_target_cap(const target_min_prepared::Prepared&,target_min_prepared::Key,
        std::uint32_t lower,std::uint32_t tiny,std::uint32_t output,std::uint32_t cheap)const;
#endif
    void report()const;
};
}}
