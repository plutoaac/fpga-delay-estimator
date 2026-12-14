#pragma once
#include "pango_graph.hpp"
#include "hard10_batch_base_mode.hpp"
#if R212_HARD10_FULL_ROW2_UNARY
#include "physical_row2_unary_api.hpp"
#endif
#if R212_HARD10_TINY12_TARGET_CAP
#include "target_min_prepared.hpp"
#endif
#include <cstdint>
#include <memory>
#if R212_HARD10_TINY12
#include "tiny12_calibration.hpp"
#endif
namespace pango { namespace fast43 {
using I=std::int64_t;
// Only the Observe=true scalar instantiation writes this stack record.
struct Observation {I B=-1,V=-1,C=-1;};
#if R212_HARD10_LAZY_CHEAP_U
// Current-row normalized facts, not a cross-query result cache.
struct DeferredCheapUpperArgs {std::uint32_t source_cell,source_port,target_cell,target_port,mandatory;};
static_assert(sizeof(DeferredCheapUpperArgs)==20,"bounded deferred cheap-U inputs");
#endif
class Runtime {
    struct Impl;std::unique_ptr<Impl> p_;
public:
    Runtime(const Architecture&a,const std::filesystem::path&assets);
    ~Runtime();Runtime(const Runtime&)=delete;Runtime&operator=(const Runtime&)=delete;
    // Exactly the public normalized structural gate; metadata-only, no model work.
    static bool gate(int sx,int sy,int tx,int ty){
        if(unsigned(sx-76)>=14U||unsigned(tx-76)>=14U)return false;
        const int lo=sy<ty?sy:ty,hi=sy<ty?ty:sy;
        return (lo<100&&hi>149)||(lo<200&&hi>249)||(lo<300&&hi>349)||(lo<400&&hi>449);
    }
    std::uint32_t finish(const EndpointFacts&raw_s,const EndpointFacts&raw_t,
                         unsigned source_port,unsigned target_port,int sx,int sy,int tx,int ty,
                         unsigned F,std::uint32_t P,const Observation&observed,
                         unsigned multi_count,std::uint32_t multi_lower)const;
    void complete(std::uint64_t rows)const;
#if R212_HARD10_TINY12_TARGET_CAP
#if R212_HARD10_TINY12_TARGET_FEATURE
    target_min_prepared::Prepared prepare_target_for_features(target_min_prepared::Key,std::uint32_t lower,std::size_t lane)const;
    void verify_tiny_target_features(std::size_t lane,const target_min_prepared::Prepared&,std::uint32_t b0,
        std::uint32_t lower,std::uint32_t target_upper,std::uint32_t output)const;
    tiny12::Geometry tiny_known_geometry(unsigned sp,unsigned tp,int sx,int sy,int tx,int ty,unsigned cuts)const;
#endif
    target_min_prepared::Prepared prepare_target_with_cheap(target_min_prepared::Key,std::uint32_t lower,
        std::uint32_t&upper,std::size_t lane)const;
    void verify_tiny_target_cap(std::size_t lane,const target_min_prepared::Prepared&,std::uint32_t b0,
        std::uint32_t lower,std::uint32_t cheap,std::uint32_t tiny,std::uint32_t output)const;
#endif
#if R212_HARD10_FULL_ROW2_UNARY
    full_row2::Prepared prepare_full_row2(full_row2::Key)const;
    void verify_full_row2(const full_row2::Prepared&,std::uint32_t lower,std::uint32_t H,std::uint32_t output)const;
#if R212_HARD10_TINY12_FULL_CAP
    void verify_tiny_full_cap(std::size_t lane,const full_row2::Prepared&,std::uint32_t b0,
                             std::uint32_t lower,std::uint32_t cheap_upper,
                             std::uint32_t tiny_prediction,std::uint32_t output)const;
#endif
#if R212_HARD10_TRUE_INTERVAL_LIFT
    void verify_true_interval(const full_row2::Prepared&,std::uint32_t lower,std::uint32_t H,const full_row2::IntervalResult&)const;
#endif
#endif
#if R212_HARD10_TINY12
    void tiny_begin_batch(std::uint64_t base,const EndpointFacts* first,std::size_t stride,std::size_t count)const;
    tiny12::Geometry tiny_geometry(unsigned sp,unsigned tp,int sx,int sy,int tx,int ty,unsigned cuts,std::uint32_t upper)const;
    std::uint32_t tiny_finish_lane(std::size_t lane,std::uint32_t b0,std::uint32_t lower,std::uint32_t upper,const tiny12::Geometry&)const;
#endif
#if R212_HARD10_CHEAP_SPINE_CAP
    std::uint32_t cheap_upper(unsigned scell,unsigned sport,unsigned tcell,unsigned tport,unsigned F,
                              std::uint32_t lower)const;
#if R212_HARD10_LAZY_CHEAP_U
    std::uint32_t cheap_upper_if_needed(const DeferredCheapUpperArgs&,std::uint32_t lower,
                                        std::uint32_t floored_prediction)const;
#if R212_HARD10_CHEAP_U_TMIN
    std::uint32_t cap_cheap_upper_if_needed(const DeferredCheapUpperArgs&,std::uint32_t lower,
                                            std::uint32_t floored_prediction)const;
#endif
#endif
#endif
};
}}
