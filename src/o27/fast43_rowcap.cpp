// Only the existing physical Row2 owner. No model descriptor, One2 owner,
// One2 geometry context, or model preparation is constructed or called.
#include "fast43_rowcap.hpp"
#include "pango_graph.hpp"
#include "p32_identity.hpp"
#include "minijson.hpp"
#include "sha256.hpp"
#define ROW2_CAPSULE_EXTERNAL_JSON_SHA_HEADERS 1
#include "r212_metadata_adapter.hpp"
#if R212_HARD10_FULL_ROW2_UNARY
#include "physical_row2_unary.hpp"
#endif
#if R212_HARD10_TINY12_TARGET_CAP
#include "physical_target_min_unary.hpp"
#endif
#include <ctime>
#include <iostream>
namespace pango {namespace fast43 {
struct RowCap::Impl {
    double startup_cpu=0;
    row2_capsule::Capsule capsule;
#if R212_HARD10_FULL_ROW2_UNARY
    row2_capsule::PrefixUnary unary;
    mutable std::uint64_t unary_verified=0;
#endif
#if R212_HARD10_TINY12_TARGET_CAP
    row2_capsule::TargetMinUnary target_min;
    mutable std::uint64_t target_verified=0;
#if R212_HARD10_TINY12_TARGET_FEATURE
    mutable std::uint64_t target_feature_QA_cheap_calls=0;
#endif
#endif
    mutable row2_capsule::Counts counts;
    mutable std::uint64_t calls=0,improved=0;
#if R212_HARD10_CHEAP_SPINE_CAP
    mutable std::uint64_t cheap_calls=0,cheap_finite=0;
#if R212_HARD10_CHEAP_U_TMIN
    mutable std::uint64_t threshold_calls=0,threshold_lower_pruned=0,threshold_unavailable=0,threshold_T_reads=0;
#endif
#endif
    static row2_capsule::Capsule build(const Architecture&a,double&seconds){
        const auto at=std::clock();auto result=row2_capsule::build_from_r212(a,p32identity::ports);
        seconds=double(std::clock()-at)/CLOCKS_PER_SEC;return result;
    }
    explicit Impl(const Architecture&a):capsule(build(a,startup_cpu))
#if R212_HARD10_FULL_ROW2_UNARY
        ,unary(a,capsule)
#endif
#if R212_HARD10_TINY12_TARGET_CAP
        ,target_min(a,capsule)
#endif
    {
#if R212_HARD10_CHEAP_U_TMIN
        static_assert(sizeof(Impl)<=16384,"bounded RowCap private metadata with threshold counters");
        std::cerr<<"[cheap-U-threshold-startup] enabled=1 fixed_candidates=2 new_table_bytes=0 normal_active="<<!R212_HARD10_FULL_ROW2_UNARY
                 <<" private_impl_bytes="<<sizeof(Impl)<<" returns_capped_output_not_U=1\n";
#endif
#if R212_HARD10_CHEAP_SPINE_CAP
        std::cerr<<"[hard10-cheapcap-startup] enabled=1 endpoint_argmin_bytes="<<capsule.cheap_argmin_bytes()
                 <<" endpoint_argmin_capacity_bytes="<<capsule.cheap_argmin_capacity_bytes()
                 <<" candidates_max=2 T_reads_max=2 new_sssp=0 full_Row2_search=0 normal_active="
                 <<((!R212_HARD10_FULL_ROW2_UNARY||R212_HARD10_TINY12_FULL_CAP)&&!R212_HARD10_TINY12_TARGET_FEATURE)<<'\n';
#endif
        const auto&s=capsule.build_stats();
        std::cerr<<"[fast43-rowcap-startup] cpu_seconds="<<startup_cpu<<" numeric_bytes="<<capsule.numeric_bytes()
            <<" numeric_capacity_bytes="<<capsule.numeric_capacity_bytes()<<" auxiliary_bytes="<<capsule.auxiliary_bytes()
            <<" cost_build_cpu_seconds="<<s.cost_build_cpu<<" pack_cpu_seconds="<<s.pack_cpu
            <<" transient_owned_capacity="<<s.transient_owned_capacity<<" transient_graph_peak="<<s.graph_peak
            <<" transient_queue_peak="<<s.queue_peak<<" startup_sssp_runs="<<s.sssp_runs
            <<" retained_P_Q=0 retained_predecessors=0 retained_public_Arch=0 second_R212_Architecture=0 spines=2 lanes=40\n";
    }
};
RowCap::RowCap(const Architecture&a):p_(std::make_unique<Impl>(a)){}
RowCap::~RowCap()=default;
#if R212_HARD10_CHEAP_SPINE_CAP
std::uint32_t RowCap::cheap_upper(unsigned scell,unsigned sport,unsigned tcell,unsigned tport,unsigned F)const{
    auto&i=*p_;const auto upper=i.capsule.cheap_upper({scell,tcell,sport,tport,F});
    ++i.cheap_calls;i.cheap_finite+=upper!=column_transfer::COST_INF;return upper;
}
#if R212_HARD10_CHEAP_U_TMIN
std::uint32_t RowCap::cheap_cap_at(unsigned scell,unsigned sport,unsigned tcell,unsigned tport,unsigned F,std::uint32_t threshold)const{
    auto&i=*p_;const auto result=i.capsule.cheap_cap_at({scell,tcell,sport,tport,F},threshold);
    ++i.threshold_calls;i.threshold_lower_pruned+=result.lower_pruned;
    i.threshold_unavailable+=result.unavailable;i.threshold_T_reads+=result.T_reads;
    return result.output;
}
#endif
#endif
RowCapResult RowCap::apply(unsigned scell,unsigned sport,unsigned tcell,unsigned tport,unsigned F,std::uint32_t precap)const{
    auto&i=*p_;const row2_capsule::Query q{scell,tcell,sport,tport,F};const auto r=i.capsule.cap(q,precap);
#if R212_DISTRIBUTION_COUNTS
    ++i.calls;i.improved+=r.improved;i.counts.column_tests+=r.counts.column_tests;i.counts.column_pruned+=r.counts.column_pruned;
    i.counts.row_tests+=r.counts.row_tests;i.counts.row_pruned+=r.counts.row_pruned;i.counts.middle_reads+=r.counts.middle_reads;i.counts.finite_candidates+=r.counts.finite_candidates;
#endif
    RowCapResult out;out.output=r.output;out.improved=r.improved;
#if R212_DISTRIBUTION_COUNTS
    out.column_tests=r.counts.column_tests;out.column_pruned=r.counts.column_pruned;
    out.row_tests=r.counts.row_tests;out.row_pruned=r.counts.row_pruned;
    out.middle_reads=r.counts.middle_reads;out.finite_candidates=r.counts.finite_candidates;
#endif
    if(r.improved){const auto&c=r.improving_choice;out.cap=c.cost;out.spine=c.spine;out.first=c.first;out.last=c.last;out.prefix=c.prefix;out.middle=c.middle;out.line=c.line;out.suffix=c.suffix;}
    // Unimproved means censored at precap, not has_U=false/unreachable.
    return out;
}
#if R212_HARD10_FULL_ROW2_UNARY
full_row2::Prepared RowCap::prepare_full(full_row2::Key key)const{return p_->unary.prepare(key);}
RowCapResult RowCap::apply_full(const full_row2::Prepared&p,std::uint32_t H)const{
    const auto r=p_->unary.choice(p,H);RowCapResult out;out.output=H;out.improved=r.has_U;
    if(r.has_U){const auto&c=r.choice;out.output=out.cap=c.cost;out.spine=c.spine;out.first=c.first;out.last=c.last;
        out.prefix=c.prefix;out.middle=c.middle;out.line=c.line;out.suffix=c.suffix;}return out;
}
void RowCap::verify_full(const full_row2::Prepared&p,std::uint32_t lower,std::uint32_t H,std::uint32_t output)const{
    row2_capsule::need(full_row2::cap_value(p,lower,H,true)==output&&full_row2::cap_value(p,lower,H,false)==output,
        "full Row2 scalar/AVX2 value equality");
    const auto actual=apply_full(p,H);const auto&k=p.key;
    row2_capsule::CapResult expected;
    const row2_capsule::Query query{k.source_cell,k.target_cell,k.source_port,k.target_port,k.F};
    if(H<column_transfer::COST_INF)expected=p_->capsule.cap(query,H);
    else{const auto full=p_->capsule.full(query);expected.output=H;
        if(full.has_U&&full.choice.cost<H){expected.output=full.choice.cost;expected.improved=true;expected.improving_choice=full.choice;}}
    row2_capsule::need(actual.output==output&&expected.output==output&&actual.improved==expected.improved,
        "full Row2 unary/literal strict-threshold equality");
    if(actual.improved){const auto&c=expected.improving_choice;
        row2_capsule::need(std::tie(actual.cap,actual.spine,actual.first,actual.last,actual.prefix,actual.middle,actual.line,actual.suffix)==
            std::tie(c.cost,c.spine,c.first,c.last,c.prefix,c.middle,c.line,c.suffix),"full Row2 complete canonical Choice equality");}
    ++p_->unary_verified; // Actual reference calls, not old enumeration counters.
}
#if R212_HARD10_TRUE_INTERVAL_LIFT
void RowCap::verify_interval(const full_row2::Prepared&p,std::uint32_t lower,std::uint32_t H,const full_row2::IntervalResult&r)const{
    const auto scalar=full_row2::full_value(p,true),vector=full_row2::full_value(p,false);
    const auto&k=p.key;const auto literal=p_->capsule.full({k.source_cell,k.target_cell,k.source_port,k.target_port,k.F});
    row2_capsule::need(scalar.has_U==r.full.has_U&&vector.has_U==r.full.has_U&&scalar.value==r.full.value&&vector.value==r.full.value&&
        literal.has_U==r.full.has_U&&(!literal.has_U||literal.choice.cost==r.full.value),"uncensored scalar/AVX2/literal full-U equality");
    const auto choice=apply_full(p,column_transfer::COST_INF);
    row2_capsule::need(choice.improved==literal.has_U&&choice.output==r.full.value,"uncensored cached Choice availability/value");
    if(literal.has_U){const auto&c=literal.choice;
        row2_capsule::need(std::tie(choice.cap,choice.spine,choice.first,choice.last,choice.prefix,choice.middle,choice.line,choice.suffix)==
            std::tie(c.cost,c.spine,c.first,c.last,c.prefix,c.middle,c.line,c.suffix),"uncensored complete canonical Choice equality");}
    const std::uint32_t p0=literal.has_U?std::min(H,literal.choice.cost):H;
    row2_capsule::need(r.p0==p0&&full_row2::cap_value(p,lower,H,true)==p0&&full_row2::cap_value(p,lower,H,false)==p0,
        "new p0 equals unchanged35ba capped scalar/AVX2 value");
    // Independent integer decision: compare endpoint relative risks of floor
    // and ceil by cross products, with strict preference and tie-to-lower.
    std::uint32_t expected=p0,star=column_transfer::COST_INF;
    auto kind=full_row2::IntervalCase::MissingU;
    if(literal.has_U){const std::uint64_t L=lower,U=literal.choice.cost;
        row2_capsule::need(U>=L&&p0>=L&&p0<=U,"literal valid true interval");
        if(!L)kind=U==0?full_row2::IntervalCase::LZeroZeroWidth:full_row2::IntervalCase::LZero;
        else if(L==U){kind=full_row2::IntervalCase::PositiveZeroWidth;star=lower;}
        else{kind=full_row2::IntervalCase::FinitePositiveWidth;
            const auto a=L+(L*(U-L))/(L+U);const bool take_up=(a+1-L)*U<(U-a)*L;
            star=std::uint32_t(a+take_up);expected=std::max(p0,star);}
    }
    row2_capsule::need(r.kind==kind&&r.star==star&&r.output==expected,"fixed integer relative-risk rule and special cases");
    ++p_->unary_verified;
}
#endif
#endif
#if R212_HARD10_TINY12_TARGET_CAP
#if R212_HARD10_TINY12_TARGET_FEATURE
target_min_prepared::Prepared RowCap::prepare_target_for_features(target_min_prepared::Key k)const{
    return p_->target_min.prepare_for_features({k.source_cell,k.target_cell,k.source_port,k.target_port,k.F});
}
RowCap::TargetAudit RowCap::verify_target_features(const target_min_prepared::Prepared&p,target_min_prepared::Key k,
        std::uint32_t lower,std::uint32_t upper,std::uint32_t output,std::uint32_t&QA_cheap)const{
    auto&i=*p_;row2_capsule::need(p.verify&&i.target_min.verify_enabled(),"schema4 old cheap is explicit QA only");
    QA_cheap=i.capsule.cheap_upper({k.source_cell,k.target_cell,k.source_port,k.target_port,k.F});
    ++i.target_feature_QA_cheap_calls;
    const auto proof=verify_target_cap(p,k,lower,output,output,QA_cheap);
    const auto expected=proof.target.improved?proof.target.cap:column_transfer::COST_INF;
    row2_capsule::need(upper==expected&&output>=lower&&(upper==column_transfer::COST_INF||output<=upper),
        "schema4 real representable target feature and same-U clamp");
    return proof;
}
#endif
target_min_prepared::Prepared RowCap::prepare_target_with_cheap(target_min_prepared::Key k,std::uint32_t&upper)const{
    auto&i=*p_;const auto p=i.target_min.prepare_with_cheap({k.source_cell,k.target_cell,k.source_port,k.target_port,k.F},upper);
    ++i.cheap_calls;i.cheap_finite+=upper!=column_transfer::COST_INF;return p;
}
RowCap::TargetAudit RowCap::verify_target_cap(const target_min_prepared::Prepared&p,target_min_prepared::Key k,
        std::uint32_t lower,std::uint32_t tiny,std::uint32_t output,std::uint32_t cheap)const{
    auto&i=*p_;row2_capsule::need(p.verify&&i.target_min.verify_enabled(),"target cap references only explicit QA");
    const row2_capsule::Query q{k.source_cell,k.target_cell,k.source_port,k.target_port,k.F};
    i.target_min.verify_prepared(q,p,tiny,output);
    const auto raw=target_min_prepared::consume(p,lower,column_transfer::COST_INF,true).value;
    const auto target=i.target_min.literal(q,column_transfer::COST_INF),full=i.capsule.full(q);
    const auto U=target.has_U?target.choice.cost:column_transfer::COST_INF;
    const auto Uf=full.has_U?full.choice.cost:column_transfer::COST_INF;
    row2_capsule::need(raw==U&&output==std::min(tiny,U)&&lower<=output&&Uf<=U&&U<=cheap,
        "uncensored target cache/literal equality, full<=target<=cheap and final min");
    TargetAudit result;
    const auto copy=[&](const row2_capsule::FullResult&r,RowCapResult&out){
        out.output=column_transfer::COST_INF;out.improved=r.has_U;if(!r.has_U)return;
        const auto&c=r.choice;row2_capsule::need(std::uint64_t(k.F)+c.prefix+c.middle+c.line+c.suffix==c.cost,
            "QA uncensored complete physical witness");
        out.output=out.cap=c.cost;out.spine=c.spine;out.first=c.first;out.last=c.last;
        out.prefix=c.prefix;out.middle=c.middle;out.line=c.line;out.suffix=c.suffix;
    };
    copy(target,result.target);copy(full,result.full);++i.target_verified;return result;
}
#endif
void RowCap::report()const{
#if R212_HARD10_TINY12_TARGET_CAP
    p_->target_min.report();
    std::cerr<<"[tiny-targetcap-owner] verified="<<p_->target_verified
        <<" shared_original_prepare_and_cheap="<<!R212_HARD10_TINY12_TARGET_FEATURE
        <<" normal_literal_calls=0 full_H_owner_bytes=0"
#if R212_HARD10_TINY12_TARGET_FEATURE
        <<" schema=4 normal_cheap_calls=0 QA_cheap_calls="<<p_->target_feature_QA_cheap_calls
#endif
        <<'\n';
#endif
#if R212_HARD10_FULL_ROW2_UNARY
    std::cerr<<"[full-row2-unary-complete] literal_verified="<<p_->unary_verified
             <<" numeric_heap_bytes="<<p_->unary.heap_bytes()<<" normal_value_only=1 normal_old_T_reads=0"
             <<" normal_work_counters=0 old_literal_APIs_retained=1\n";
#if R212_HARD10_TRUE_INTERVAL_LIFT
    std::cerr<<"[true-interval-QA] complete_U_and_fixed_q_verified="<<p_->unary_verified<<" normal_literal_calls=0\n";
#endif
#endif
#if R212_HARD10_CHEAP_SPINE_CAP
    std::cerr<<"[hard10-cheapcap-complete] calls="<<p_->cheap_calls<<" finite_upper="<<p_->cheap_finite
             <<" missing_upper="<<p_->cheap_calls-p_->cheap_finite
             <<" candidates_max_per_call=2 T_reads_max_per_call=2 full_Row2_search=0"
#if R212_HARD10_CHEAP_U_TMIN
             <<" counter_scope=uncensored_U_calls_only"
#endif
             <<'\n';
#if R212_HARD10_CHEAP_U_TMIN
    std::cerr<<"[cheap-U-threshold-complete] calls="<<p_->threshold_calls<<" candidate_tests="<<2U*p_->threshold_calls
             <<" lower_bound_pruned="<<p_->threshold_lower_pruned<<" unavailable_before_T="<<p_->threshold_unavailable
             <<" actual_T_reads="<<p_->threshold_T_reads<<" complete_U_finiteness_observed=0"
             <<" returned_values_are_capped_predictions=1\n";
#endif
#endif
    const auto&i=*p_;std::cerr<<"[fast43-rowcap-complete] calls="<<i.calls<<" improved="<<i.improved
        <<" column_tests="<<i.counts.column_tests<<" column_pruned="<<i.counts.column_pruned<<" row_tests="<<i.counts.row_tests
        <<" row_pruned="<<i.counts.row_pruned<<" middle_reads="<<i.counts.middle_reads<<" finite_candidates="<<i.counts.finite_candidates
        <<" counters_enabled="<<R212_DISTRIBUTION_COUNTS<<" censoring_not_model_feature=1 query_Dijkstra=0\n";
}
}}
