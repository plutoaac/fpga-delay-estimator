// Inherited N/F11 control: traditional P and certified L, optionally followed by
// physical Row2 cap. There is no 43/45 tree model or model feature construction.
// CHEAP_SPINE_CAP adds a distinct F11+true-upper candidate, without full Row2.
// Every mode retains the original Row2 constructor/owner and certified L work.
#ifndef R212_DIAG_BYPASS_ROW2
#define R212_DIAG_BYPASS_ROW2 0
#endif
static_assert(R212_DIAG_BYPASS_ROW2==0 || R212_DIAG_BYPASS_ROW2==1,
              "R212_DIAG_BYPASS_ROW2 must be zero or one");
#include "fast43_runtime.hpp"
#include "fast43_rowcap.hpp"
#if R212_HARD10_CHEAP_SPINE_CAP && !R212_DIAG_BYPASS_ROW2
#error "cheap cap prototype must not restore full Row2"
#endif
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <tuple>
#include <vector>
#if R212_HARD10_FULL_ROW2_UNARY
static_assert(!R212_DISTRIBUTION_COUNTS && R212_DIAG_BYPASS_R137 && R212_DIAG_BYPASS_ROW2,
              "full unary keeps original scalar R137/literal Row2 bypass; new value API is independent");
#endif
namespace pango { namespace fast43 {
namespace {
void need(bool value,const char*message){if(!value)throw std::runtime_error(message);}
}
struct Runtime::Impl {
    const Architecture&a;
    std::unique_ptr<RowCap> rowcap;
#if R212_HARD10_TINY12
    std::unique_ptr<tiny12::Calibration> tiny;
#endif
#if R212_HARD10_TINY12_FULL_CAP
    std::ofstream tiny_fullcap_audit;
    std::uint64_t tiny_fullcap_audit_rows=0,qa_batch_base=0;
    std::uintptr_t qa_first_source=0;
    std::size_t qa_stride=0,qa_count=0;
#endif
#if R212_HARD10_TINY12_TARGET_CAP
    std::ofstream tiny_target_audit;
    std::uint64_t tiny_target_audit_rows=0,target_batch_base=0;
    std::uintptr_t target_first_source=0;
    std::size_t target_stride=0,target_count=0;
    bool target_verify=false;
    std::vector<target_min_prepared::Key> target_QA_keys; // allocated only for explicit QA
#endif
    std::array<BlockGap,4> blocks{};
    std::ofstream audit;
    std::uint64_t gates=0,floor_raised=0,cap_improved=0,changed=0;
#if R212_HARD10_LAZY_CHEAP_U
    std::uint64_t lazy_U_skipped=0,lazy_U_evaluated=0;
#if R212_HARD10_CHEAP_U_TMIN
    std::uint64_t threshold_U_calls=0;
#endif
#endif
#if R212_DISTRIBUTION_COUNTS
    struct Gate {std::uint64_t rows=0,P_lt_L=0,P_eq_L=0,at_floor=0,cap_calls=0,cap_improved=0,column_tests=0,column_pruned=0,row_tests=0,row_pruned=0,middle_reads=0,finite_candidates=0,at_floor_row_tests=0,at_floor_middle_reads=0;};
    std::array<Gate,24> gate_counts{};
#endif
    bool completed=false;
    Impl(const Architecture&arch,const std::filesystem::path&assets):a(arch){
        (void)assets;
        need(a.width()==120&&a.height()==550&&a.port_count()==496&&a.search_state_port_count()==208,"N frozen architecture dimensions/roles");
        unsigned count=0;
        for(const auto&b:a.block_gaps())if(b.horizontal_crossable&&!b.vertical_crossable&&b.lower>0&&b.upper<549){
            need(count<blocks.size(),"N four internal Blocks");blocks[count++]=b;
        }
        need(count==blocks.size(),"N four internal Blocks");
        std::sort(blocks.begin(),blocks.end(),[](const auto&x,const auto&y){return std::tie(x.lower,x.upper)<std::tie(y.lower,y.upper);});
        for(unsigned k=0;k<blocks.size();++k)
            need(blocks[k].left==76&&blocks[k].right==89&&blocks[k].lower==int(100*(k+1))&&blocks[k].upper==int(100*(k+1)+49),"N unchanged gate geometry");
        rowcap=std::make_unique<RowCap>(a);
#if R212_HARD10_TINY12
        tiny=std::make_unique<tiny12::Calibration>(a);
#endif
#if R212_HARD10_TINY12_FULL_CAP
        if(const char*p=std::getenv("TINY_FULLCAP_AUDIT");p&&*p){
            need(std::getenv("R212_FULL_ROW2_VERIFY")!=nullptr,
                 "Tiny fullcap audit requires explicit full Row2 verification");
            need(!std::filesystem::exists(p),"Tiny fullcap fresh audit file");
            tiny_fullcap_audit.open(p,std::ios::binary);need(bool(tiny_fullcap_audit),"Tiny fullcap audit create");
            tiny_fullcap_audit<<"rowid,source_cell,source_port,target_cell,target_port,F,B0,L,Ucheap,has_Ucheap,TinyPred,output,full_has_U,Ufull,spine,first,last,prefix,middle,line,suffix\n";
        }
        std::cerr<<"[tiny-fullcap-startup] enabled=1 features="<<tiny12::Model::feature_count
                 <<" trees="<<tiny12::Model::trees<<" depth="<<tiny12::Model::depth
                 <<" original_Ucheap=1 final_cap=value_only threshold=TinyPred interval_lift=0"
                 <<" second_large_owner=0 audit="<<tiny_fullcap_audit.is_open()<<'\n';
#endif
#if R212_HARD10_TINY12_TARGET_CAP
        target_verify=std::getenv("R212_TARGET_MIN_VERIFY")!=nullptr;
        if(const char*p=std::getenv("TINY_TARGETCAP_AUDIT");p&&*p){
            need(target_verify,"Tiny target audit requires R212_TARGET_MIN_VERIFY");
            need(!std::filesystem::exists(p),"Tiny target fresh audit file");
            tiny_target_audit.open(p,std::ios::binary);need(bool(tiny_target_audit),"Tiny target audit create");
#if R212_HARD10_TINY12_TARGET_FEATURE
            tiny_target_audit<<"rowid,source_cell,source_port,target_cell,target_port,F,B0,L,Utarget,hasUtarget,output,qa_Ucheap,qa_hasUcheap,spine,first,last,prefix,middle,line,suffix,full_has_U,Ufull\n";
#else
            tiny_target_audit<<"rowid,source_cell,source_port,target_cell,target_port,F,B0,L,Ucheap,has_Ucheap,TinyPred,output,target_has_U,Utarget,spine,first,last,prefix,middle,line,suffix,full_has_U,Ufull\n";
#endif
        }
        std::cerr<<"[tiny-targetcap-startup] enabled=1 features="<<tiny12::Model::feature_count
                 <<" trees="<<tiny12::Model::trees<<" depth="<<tiny12::Model::depth
                 <<" original_Ucheap="<<!R212_HARD10_TINY12_TARGET_FEATURE
#if R212_HARD10_TINY12_TARGET_FEATURE
                 <<" schema=4 feature_upper=representable_target_Qargmin target_before_model=1 oldcheap_normal=0"
#endif
#if R212_HARD10_TINY12_TARGET_FEATURE
                 <<" final_cap=same_Utarget_in_model threshold=INF interval_lift=0 prepared_bytes="<<sizeof(target_min_prepared::Prepared)
#else
                 <<" final_cap=value_only threshold=TinyPred interval_lift=0 prepared_bytes="<<sizeof(target_min_prepared::Prepared)
#endif
                 <<" full_H_owner_bytes=0 audit="<<tiny_target_audit.is_open()<<'\n';
#endif
        if(const char*p=std::getenv("NOMODEL_AUDIT");p&&*p){
#if R212_HARD10_TINY12_TARGET_CAP
            need(false,"Tiny target cap requires its explicit TINY_TARGETCAP_AUDIT schema");
#endif
#if R212_HARD10_TINY12_FULL_CAP
            need(false,"Tiny fullcap uses TINY_FULLCAP_AUDIT rather than legacy NOMODEL_AUDIT");
#endif
            need(!std::filesystem::exists(p),"N fresh audit file");audit.open(p,std::ios::binary);
            need(bool(audit),"N audit create");
            audit<<"gated_index,From,To,P,L,precap,output,cap_improved,cap_value,cap_spine,cap_first,cap_last,cap_prefix,cap_middle,cap_line,cap_suffix"
#if R212_HARD10_FULL_ROW2_UNARY
                 <<",full_row2_final_output"
#if R212_HARD10_TRUE_INTERVAL_LIFT
                 <<",full_has_U,Ufull,p0,pstar,interval_case,fixed_q"
#endif
#elif R212_HARD10_CHEAP_SPINE_CAP
                 <<",cheap_upper,final_output"
#endif
                 <<'\n';
        }
#if R212_HARD10_LAZY_CHEAP_U
        static_assert(sizeof(Impl)<=8192,"bounded Runtime private data with two lazy-U counters");
        std::cerr<<"[lazy-cheap-U-startup] enabled=1 tiny_active=0 rule=H_eq_L"
                 <<" normal_active="<<!R212_HARD10_FULL_ROW2_UNARY
                 <<" audit_forces_eager_U="<<unsigned(audit.is_open())<<" private_impl_bytes="<<sizeof(Impl)<<'\n';
#endif
#if R212_HARD10_CHEAP_SPINE_CAP
        std::cerr<<"[hard10-cheapcap-runtime] enabled=1 family=F11_batchB0_strongL_cheap_true_upper"
                 <<" normal_active="<<((!R212_HARD10_FULL_ROW2_UNARY||R212_HARD10_TINY12_FULL_CAP)&&!R212_HARD10_TINY12_TARGET_FEATURE)<<" full_Row2_search=0 legacy43_45_models=0 tiny12_enabled="<<R212_HARD10_TINY12
                 <<" compatibility_C=0 upper_below_L_is_error=1\n";
#endif
#if R212_HARD10_FULL_ROW2_UNARY
#if R212_HARD10_TRUE_INTERVAL_LIFT
        std::cerr<<"[true-interval-startup] enabled=1 rule=fixed_relative_minimax_lift tie=r_gt_U"
                 <<" uncensored_full_U=1 no_shortcuts=1 missing_U_passthrough=1 L0_passthrough=1 L_eq_U_separate=1"
                 <<" cases=missing0,L0_1,positive_zero_width2,L0_zero_width3,positive_width4 models=0\n";
#endif
        std::cerr<<"[full-row2-runtime-startup] normal_profile=1 family=F11_FULL_PHYSICAL_ROW2"
                 <<" true_interval_lift="<<R212_HARD10_TRUE_INTERVAL_LIFT
                 <<" full_two_spine_family=1 cheap_subset_not_selected="<<!R212_HARD10_TINY12_FULL_CAP
                 <<" models="<<R212_HARD10_TINY12<<" R137=0 One2=0\n";
#endif
        std::cerr<<"[nomodel-startup] definition="<<
#if R212_HARD10_TINY12_TARGET_FEATURE
            "Tiny12_features_v4_TargetQArgminUpper_8x5_same_target_clip"
#elif R212_HARD10_TINY12_TARGET_CAP
            "Tiny12_original_features_then_target_Qargmin_complete_source_cap"
#elif R212_HARD10_FULL_ROW2_UNARY
#if R212_HARD10_TINY12_FULL_CAP
            "Tiny12_original_features_then_full_physical_Row2_cap"
#elif R212_HARD10_TRUE_INTERVAL_LIFT
            "F11_full_physical_Row2_fixed_true_interval_lift"
#else
            "F11_batchB0_strongL_full_physical_Row2_unary"
#endif
#elif R212_HARD10_CHEAP_SPINE_CAP
#if R212_HARD10_TINY12
            "Tiny12_F11_batchB0_strongL_cheap_true_upper_research"
#else
            "F11_batchB0_strongL_then_cheap_true_upper"
#endif
#else
            (R212_DIAG_BYPASS_ROW2?"max_P_L_DIAGNOSTIC_ROW2_BYPASS":"Row2_apply_max_P_L")
#endif
            <<" tree43_objects=0 tree45_objects=0 model_feature_values="<<(R212_HARD10_TINY12?12:0)
            <<" pair_descriptor=0 one2_context=0 one2_tables=0 traditional_P_unchanged=1\n";
    }
};
Runtime::Runtime(const Architecture&a,const std::filesystem::path&p):p_(std::make_unique<Impl>(a,p)){}
Runtime::~Runtime()=default;
#if R212_HARD10_TINY12_TARGET_CAP
#if R212_HARD10_TINY12_TARGET_FEATURE
target_min_prepared::Prepared Runtime::prepare_target_for_features(target_min_prepared::Key k,std::uint32_t lower,
        std::size_t lane)const{
    auto&i=*p_;need(!i.completed&&lower>=k.F&&lower<kInfiniteDelay,"schema4 original prepare floor");
    const auto p=i.rowcap->prepare_target_for_features(k);
    if(p.verify){need(lane<i.target_QA_keys.size(),"schema4 QA current-batch key index");i.target_QA_keys[lane]=k;}
    return p;
}
tiny12::Geometry Runtime::tiny_known_geometry(unsigned sp,unsigned tp,int sx,int sy,int tx,int ty,unsigned cuts)const{
    return p_->tiny->known_geometry(sp,tp,sx,sy,tx,ty,cuts);
}
void Runtime::verify_tiny_target_features(std::size_t lane,const target_min_prepared::Prepared&p,std::uint32_t b0,
        std::uint32_t lower,std::uint32_t upper,std::uint32_t output)const{
    auto&i=*p_;need(i.target_verify&&p.verify&&lane<i.target_QA_keys.size(),"schema4 references explicit QA only");
    const auto k=i.target_QA_keys[lane];std::uint32_t cheap=kInfiniteDelay;
    const auto proof=i.rowcap->verify_target_features(p,k,lower,upper,output,cheap);
    if(i.tiny_target_audit.is_open()){
        need(lane<i.target_count&&i.target_batch_base<=UINT64_MAX-lane,"schema4 current-batch rowid");
        auto&o=i.tiny_target_audit;const auto&t=proof.target;const auto&f=proof.full;
        o<<i.target_batch_base+lane<<','<<k.source_cell<<','<<k.source_port<<','<<k.target_cell<<','<<k.target_port
         <<','<<k.F<<','<<b0<<','<<lower<<','<<(upper==kInfiniteDelay?0U:upper)<<','<<(upper!=kInfiniteDelay)
         <<','<<output<<','<<(cheap==kInfiniteDelay?0U:cheap)<<','<<(cheap!=kInfiniteDelay)<<',';
        if(t.improved)o<<t.spine<<','<<t.first<<','<<t.last<<','<<t.prefix<<','<<t.middle<<','<<t.line<<','<<t.suffix;
        else o<<",,,,,,";
        o<<','<<f.improved<<',';if(f.improved)o<<f.cap;o<<'\n';need(bool(o),"schema4 target audit write");
        ++i.tiny_target_audit_rows;
    }
}
#endif
target_min_prepared::Prepared Runtime::prepare_target_with_cheap(target_min_prepared::Key k,std::uint32_t lower,
        std::uint32_t&upper,std::size_t lane)const{
    auto&i=*p_;need(!i.completed&&lower>=k.F&&lower<kInfiniteDelay,"target shared original floor");
    const auto p=i.rowcap->prepare_target_with_cheap(k,upper);
    need(upper==kInfiniteDelay||upper>=lower,"target shared original cheap U >= floor");
    if(p.verify){need(lane<i.target_QA_keys.size(),"target QA current-batch key index");i.target_QA_keys[lane]=k;}
    return p;
}
void Runtime::verify_tiny_target_cap(std::size_t lane,const target_min_prepared::Prepared&p,std::uint32_t b0,
        std::uint32_t lower,std::uint32_t cheap,std::uint32_t tiny,std::uint32_t output)const{
    auto&i=*p_;need(i.target_verify&&p.verify&&lane<i.target_QA_keys.size(),"target references explicit QA only");
    const auto k=i.target_QA_keys[lane];const auto proof=i.rowcap->verify_target_cap(p,k,lower,tiny,output,cheap);
    if(i.tiny_target_audit.is_open()){
        need(lane<i.target_count&&i.target_batch_base<=UINT64_MAX-lane,"target current-batch rowid");
        auto&o=i.tiny_target_audit;const auto&t=proof.target;const auto&f=proof.full;
        o<<i.target_batch_base+lane<<','<<k.source_cell<<','<<k.source_port<<','<<k.target_cell<<','<<k.target_port
         <<','<<k.F<<','<<b0<<','<<lower<<','<<(cheap==kInfiniteDelay?0U:cheap)<<','<<(cheap!=kInfiniteDelay)
         <<','<<tiny<<','<<output<<','<<t.improved<<',';
        if(t.improved)o<<t.cap<<','<<t.spine<<','<<t.first<<','<<t.last<<','<<t.prefix<<','<<t.middle<<','<<t.line<<','<<t.suffix;
        else o<<",,,,,,,";
        o<<','<<f.improved<<',';if(f.improved)o<<f.cap;o<<'\n';need(bool(o),"Tiny target audit write");
        ++i.tiny_target_audit_rows;
    }
}
#endif
#if R212_HARD10_FULL_ROW2_UNARY
full_row2::Prepared Runtime::prepare_full_row2(full_row2::Key q)const{
    need(!p_->completed,"full Row2 prepare before completion");return p_->rowcap->prepare_full(q);
}
void Runtime::verify_full_row2(const full_row2::Prepared&p,std::uint32_t lower,std::uint32_t H,std::uint32_t output)const{
    p_->rowcap->verify_full(p,lower,H,output);
}
#if R212_HARD10_TINY12_FULL_CAP
void Runtime::verify_tiny_full_cap(std::size_t lane,const full_row2::Prepared&p,std::uint32_t b0,
                                  std::uint32_t lower,std::uint32_t cheap_upper,
                                  std::uint32_t tiny_prediction,std::uint32_t output)const{
    auto&i=*p_;need(p.verify,"Tiny fullcap reference work is explicit QA only");
    // Verify the censored prediction and the separate uncensored full family.
    i.rowcap->verify_full(p,lower,tiny_prediction,output);
    const auto full=i.rowcap->apply_full(p,kInfiniteDelay);
    const auto U=full.improved?full.cap:kInfiniteDelay;
    i.rowcap->verify_full(p,lower,kInfiniteDelay,U);
    need(output==std::min(tiny_prediction,U)&&tiny_prediction>=lower&&output>=lower,
         "Tiny fullcap exact min and certified lower");
    need(cheap_upper==kInfiniteDelay||(full.improved&&U<=cheap_upper),
         "Uncensored full family must include the original cheap path");
    if(i.tiny_fullcap_audit.is_open()){
        need(lane<i.qa_count&&i.qa_batch_base<=UINT64_MAX-lane,"Tiny fullcap current batch rowid");
        const auto&k=p.key;
        i.tiny_fullcap_audit<<i.qa_batch_base+lane<<','<<k.source_cell<<','<<k.source_port<<','
            <<k.target_cell<<','<<k.target_port<<','<<k.F<<','<<b0<<','<<lower<<','
            <<(cheap_upper==kInfiniteDelay?0U:cheap_upper)<<','<<(cheap_upper!=kInfiniteDelay)<<','
            <<tiny_prediction<<','<<output<<','<<full.improved<<',';
        if(full.improved)i.tiny_fullcap_audit<<full.cap<<','<<full.spine<<','<<full.first<<','<<full.last<<','
            <<full.prefix<<','<<full.middle<<','<<full.line<<','<<full.suffix;
        else i.tiny_fullcap_audit<<",,,,,,,";
        i.tiny_fullcap_audit<<'\n';need(bool(i.tiny_fullcap_audit),"Tiny fullcap audit write");
        ++i.tiny_fullcap_audit_rows;
    }
}
#endif
#if R212_HARD10_TRUE_INTERVAL_LIFT
void Runtime::verify_true_interval(const full_row2::Prepared&p,std::uint32_t lower,std::uint32_t H,const full_row2::IntervalResult&r)const{
    p_->rowcap->verify_interval(p,lower,H,r);
}
#endif
#endif
#if R212_HARD10_TINY12
void Runtime::tiny_begin_batch(std::uint64_t base,const EndpointFacts* first,std::size_t stride,std::size_t count)const{
#if R212_HARD10_TINY12_FULL_CAP
    if(p_->tiny_fullcap_audit.is_open()){
        p_->qa_batch_base=base;p_->qa_first_source=reinterpret_cast<std::uintptr_t>(first);
        p_->qa_stride=stride;p_->qa_count=count;
    }
#endif
#if R212_HARD10_TINY12_TARGET_CAP
    if(p_->target_verify){p_->target_batch_base=base;p_->target_first_source=reinterpret_cast<std::uintptr_t>(first);
        p_->target_stride=stride;p_->target_count=count;p_->target_QA_keys.resize(count);}
#endif
    p_->tiny->begin_batch(base,first,stride,count);
}
tiny12::Geometry Runtime::tiny_geometry(unsigned sp,unsigned tp,int sx,int sy,int tx,int ty,unsigned cuts,std::uint32_t upper)const{
    return p_->tiny->geometry(sp,tp,sx,sy,tx,ty,cuts,upper);
}
std::uint32_t Runtime::tiny_finish_lane(std::size_t lane,std::uint32_t b0,std::uint32_t lower,std::uint32_t upper,const tiny12::Geometry&g)const{
    return p_->tiny->finish_lane(lane,b0,lower,upper,g);
}
#endif
#if R212_HARD10_CHEAP_SPINE_CAP
std::uint32_t Runtime::cheap_upper(unsigned scell,unsigned sp,unsigned tcell,unsigned tp,unsigned F,
                                  std::uint32_t lower)const{
    const auto&i=*p_;need(!i.completed&&lower>=F&&lower<kInfiniteDelay,"cheap cap current certified floor");
    const auto upper=i.rowcap->cheap_upper(scell,sp,tcell,tp,F);
    need(upper==kInfiniteDelay||upper>=lower,"cheap physical upper below certified lower");return upper;
}
#if R212_HARD10_LAZY_CHEAP_U
std::uint32_t Runtime::cheap_upper_if_needed(const DeferredCheapUpperArgs&q,std::uint32_t lower,
                                            std::uint32_t floored_prediction)const{
    auto&i=*p_;
    need(!i.completed&&lower>=q.mandatory&&lower<kInfiniteDelay&&floored_prediction>=lower,
         "lazy cheap-U original current-row floor contract");
    if(floored_prediction==lower&&!i.audit.is_open()){
        ++i.lazy_U_skipped;
        // This means not computed, NOT an observed missing physical path.
        // Caller min(H,INF)==H==L, identical to min(H,trueU) for trueU>=L.
        return kInfiniteDelay;
    }
    ++i.lazy_U_evaluated;
    return cheap_upper(q.source_cell,q.source_port,q.target_cell,q.target_port,q.mandatory,lower);
}
#if R212_HARD10_CHEAP_U_TMIN
std::uint32_t Runtime::cap_cheap_upper_if_needed(const DeferredCheapUpperArgs&q,std::uint32_t lower,
                                                std::uint32_t floored_prediction)const{
    auto&i=*p_;
    // Explicit audit retains the original uncensored U and its finite/missing
    // semantics. No censored value is ever exposed as an upper or Tiny feature.
    if(i.audit.is_open())return std::min(floored_prediction,cheap_upper_if_needed(q,lower,floored_prediction));
    need(!i.completed&&lower>=q.mandatory&&lower<kInfiniteDelay&&floored_prediction>=lower,
         "lazy cheap-U original current-row floor contract");
    if(floored_prediction==lower){++i.lazy_U_skipped;return lower;}
    ++i.threshold_U_calls;
    const auto value=i.rowcap->cheap_cap_at(q.source_cell,q.source_port,q.target_cell,q.target_port,q.mandatory,floored_prediction);
    need(value>=lower&&value<=floored_prediction,"thresholded cheap cap preserves original L and H");
    return value;
}
#endif
#endif
#endif
std::uint32_t Runtime::finish(const EndpointFacts&raw_s,const EndpointFacts&raw_t,unsigned sp,unsigned tp,int sx,int sy,int tx,int ty,unsigned F,std::uint32_t P,const Observation&o,unsigned multi_count,std::uint32_t multi_lower)const{
    auto&i=*p_;
    need(!i.completed&&gate(sx,sy,tx,ty)&&P<kInfiniteDelay,"N finite single gated scalar observation");
    need(unsigned(sx)<120&&unsigned(tx)<120&&unsigned(sy)<550&&unsigned(ty)<550&&sp<496&&tp<496&&i.a.is_search_state_port(std::uint16_t(sp))&&!i.a.is_search_state_port(std::uint16_t(tp)),"N normalized row/port roles");
    const unsigned scell=unsigned(sy)*120U+unsigned(sx),tcell=unsigned(ty)*120U+unsigned(tx);
    need(i.a.cell_exists(scell)&&i.a.cell_exists(tcell),"N real normalized cells");
    unsigned cuts=0;for(const auto&b:i.blocks)cuts+=std::min(sy,ty)<b.lower&&std::max(sy,ty)>b.upper;
    I L=F;
    if(cuts==1){need(o.C>=I(F)&&multi_count==0,"N actual scalar single C observed");L=o.C;}
    else{need(cuts>=2&&cuts<=4&&multi_count==cuts&&multi_lower>=F&&o.C<0,"N all-cut max/min normalized contract");L=multi_lower;}
    need(L>=0&&L<I(kInfiniteDelay),"N finite certified floor");
    const auto precap=std::max(P,std::uint32_t(L));
#if R212_HARD10_TINY12_TARGET_CAP
    std::size_t lane=0;
    if(i.target_verify){const auto at=reinterpret_cast<std::uintptr_t>(&raw_s);
        need(i.target_stride&&at>=i.target_first_source&&(at-i.target_first_source)%i.target_stride==0,
            "Tiny target scalar belongs to current stream batch");lane=(at-i.target_first_source)/i.target_stride;}
#if R212_HARD10_TINY12_TARGET_FEATURE
    const auto prepared=prepare_target_for_features({scell,sp,tcell,tp,F},std::uint32_t(L),lane);
    const auto upper=target_min_prepared::representable_upper(prepared,std::uint32_t(L));
#else
    std::uint32_t upper=kInfiniteDelay;
    const auto prepared=prepare_target_with_cheap({scell,sp,tcell,tp,F},std::uint32_t(L),upper,lane);
#endif
    need(o.B>=0&&o.B<I(kInfiniteDelay)&&std::max(std::uint32_t(o.B),std::uint32_t(L))==precap,
         "Tiny target scalar original raw B0 before strong floor");
#if R212_HARD10_TINY12_TARGET_FEATURE
    const auto facts=i.tiny->known_geometry(sp,tp,sx,sy,tx,ty,cuts);
    const auto output=i.tiny->finish_scalar(raw_s,std::uint32_t(o.B),std::uint32_t(L),upper,facts);
    if(prepared.verify)verify_tiny_target_features(lane,prepared,std::uint32_t(o.B),std::uint32_t(L),upper,output);
#else
    const auto facts=i.tiny->geometry(sp,tp,sx,sy,tx,ty,cuts,upper);
    const auto tiny=i.tiny->finish_scalar(raw_s,std::uint32_t(o.B),std::uint32_t(L),upper,facts);
    const auto output=target_min_prepared::consume(prepared,std::uint32_t(L),tiny).value;
    if(prepared.verify)verify_tiny_target_cap(lane,prepared,std::uint32_t(o.B),std::uint32_t(L),upper,tiny,output);
#endif
    ++i.gates;return output;
#elif R212_HARD10_TINY12_FULL_CAP
    // Scalar, escape and tail rows preserve the original Tiny feature path;
    // they use the same value-only cap as promoted pipeline lanes.
    const auto upper=cheap_upper(scell,sp,tcell,tp,F,std::uint32_t(L));
    need(o.B>=0&&o.B<I(kInfiniteDelay)&&std::max(std::uint32_t(o.B),std::uint32_t(L))==precap,
         "Tiny12 scalar raw B0 is observed before the original strong floor");
    const auto facts=i.tiny->geometry(sp,tp,sx,sy,tx,ty,cuts,upper);
    const auto tiny_prediction=i.tiny->finish_scalar(raw_s,std::uint32_t(o.B),std::uint32_t(L),upper,facts);
    const auto prepared=prepare_full_row2({scell,sp,tcell,tp,F});
    const auto output=full_row2::cap_value(prepared,std::uint32_t(L),tiny_prediction);
    if(prepared.verify){
        std::size_t lane=0;
        if(i.tiny_fullcap_audit.is_open()){
            const auto at=reinterpret_cast<std::uintptr_t>(&raw_s);
            need(i.qa_stride&&at>=i.qa_first_source&&(at-i.qa_first_source)%i.qa_stride==0,
                 "Tiny fullcap scalar source belongs to current stream batch");
            lane=(at-i.qa_first_source)/i.qa_stride;
        }
        verify_tiny_full_cap(lane,prepared,std::uint32_t(o.B),std::uint32_t(L),upper,tiny_prediction,output);
    }
    ++i.gates;return output;
#elif R212_HARD10_FULL_ROW2_UNARY
    const auto prepared=prepare_full_row2({scell,sp,tcell,tp,F});
#if R212_HARD10_TRUE_INTERVAL_LIFT
    const auto fixed=full_row2::interval_value(prepared,std::uint32_t(L),precap);const auto output=fixed.output;
    if(prepared.verify)verify_true_interval(prepared,std::uint32_t(L),precap,fixed);
#else
    const auto output=full_row2::cap_value(prepared,std::uint32_t(L),precap);
    if(prepared.verify)verify_full_row2(prepared,std::uint32_t(L),precap,output);
#endif
    ++i.gates;
    if(i.audit.is_open()){
        const auto cap=i.rowcap->apply_full(prepared,precap);
        need(cap.output==
#if R212_HARD10_TRUE_INTERVAL_LIFT
             fixed.p0,
#else
             output,
#endif
             "full Row2 audit value/witness equality");
        i.audit<<i.gates-1<<','<<i.a.describe_node(raw_s.node)<<','<<i.a.describe_node(raw_t.node)<<','<<P<<','<<L<<','<<precap<<','<<cap.output<<','<<cap.improved;
        if(cap.improved)i.audit<<','<<cap.cap<<','<<cap.spine<<','<<cap.first<<','<<cap.last<<','<<cap.prefix<<','<<cap.middle<<','<<cap.line<<','<<cap.suffix;
        else i.audit<<",,,,,,,,";
        i.audit<<','<<output;
#if R212_HARD10_TRUE_INTERVAL_LIFT
        i.audit<<','<<fixed.full.has_U<<',';
        if(fixed.full.has_U)i.audit<<fixed.full.value;
        i.audit<<','<<fixed.p0<<',';if(fixed.star!=kInfiniteDelay)i.audit<<fixed.star;
        i.audit<<','<<unsigned(fixed.kind)<<','<<fixed.output;
#endif
        i.audit<<'\n';need(bool(i.audit),"full Row2 audit write");
    }
    return output;
#else
    // describe_pair only computed a model feature. Capsule::cap is a const
    // direct query over its already-built physical tables, with no preparation.
#if R212_DIAG_BYPASS_ROW2
    // D1 deliberately returns the certified precap value. This is a numerical
    // diagnostic, not an accuracy candidate or a no-loss optimization.
    RowCapResult cap;cap.output=precap;
#else
    // D0 retains the original call, compiled with the same fresh plain-O3 TU.
    const auto cap=i.rowcap->apply(scell,sp,tcell,tp,F,precap);
#endif
    need(cap.output<=precap&&I(cap.output)>=L,"N Row2 preserves certified L and cannot raise precap");
    need(cap.improved==(cap.output<precap)&&(!cap.improved||cap.cap==cap.output),"N cap threshold-censoring contract");
    if(cap.improved)need(std::uint64_t(F)+cap.prefix+cap.middle+cap.line+cap.suffix==cap.output,"N Row2 selected path decomposition/F once");
#if R212_HARD10_CHEAP_SPINE_CAP
#if R212_HARD10_CHEAP_U_TMIN
    const bool audit_uncensored=i.audit.is_open();
    const auto upper=audit_uncensored?cheap_upper_if_needed({scell,sp,tcell,tp,F},std::uint32_t(L),precap):kInfiniteDelay;
    const auto final_output=audit_uncensored?std::min(cap.output,upper):
        cap_cheap_upper_if_needed({scell,sp,tcell,tp,F},std::uint32_t(L),precap);
#else
#if R212_HARD10_LAZY_CHEAP_U
    const auto upper=cheap_upper_if_needed({scell,sp,tcell,tp,F},std::uint32_t(L),precap);
#else
    const auto upper=cheap_upper(scell,sp,tcell,tp,F,std::uint32_t(L));
#endif
#if R212_HARD10_TINY12
    need(o.B>=0&&o.B<I(kInfiniteDelay)&&std::max(std::uint32_t(o.B),std::uint32_t(L))==precap,
         "Tiny12 scalar raw B0 is observed before the original strong floor");
    const auto facts=i.tiny->geometry(sp,tp,sx,sy,tx,ty,cuts,upper);
    const auto final_output=i.tiny->finish_scalar(raw_s,std::uint32_t(o.B),std::uint32_t(L),upper,facts);
#else
    const auto final_output=std::min(cap.output,upper);
#endif
#endif
#endif
    ++i.gates;
#if R212_DISTRIBUTION_COUNTS
    i.floor_raised+=precap>P;i.cap_improved+=cap.improved;i.changed+=cap.output!=P;
    // Phase0=single lower>=B; 1=single predictor false; 2=V>=B;
    // 3=V<B and floor clamps; 4=V<B survives; 5=multi-cut.
    const unsigned phase=cuts>1?5:o.C>=o.B?0:o.V<0?1:o.V>=o.B?2:o.V<=L?3:4;
    auto&g=i.gate_counts[(cuts-1)*6+phase];++g.rows;g.P_lt_L+=P<L;g.P_eq_L+=P==L;g.at_floor+=precap==L;
    g.cap_calls+=!R212_DIAG_BYPASS_ROW2;g.cap_improved+=cap.improved;
    g.column_tests+=cap.column_tests;g.column_pruned+=cap.column_pruned;
    g.row_tests+=cap.row_tests;g.row_pruned+=cap.row_pruned;g.middle_reads+=cap.middle_reads;g.finite_candidates+=cap.finite_candidates;
    if(precap==L){g.at_floor_row_tests+=cap.row_tests;g.at_floor_middle_reads+=cap.middle_reads;}
#endif
    if(i.audit.is_open()){
        i.audit<<i.gates-1<<','<<i.a.describe_node(raw_s.node)<<','<<i.a.describe_node(raw_t.node)<<','<<P<<','<<L<<','<<precap<<','<<cap.output<<','<<cap.improved;
        if(cap.improved)i.audit<<','<<cap.cap<<','<<cap.spine<<','<<cap.first<<','<<cap.last<<','<<cap.prefix<<','<<cap.middle<<','<<cap.line<<','<<cap.suffix;
        else i.audit<<",,,,,,,,";
#if R212_HARD10_CHEAP_SPINE_CAP
        i.audit<<','<<upper<<','<<final_output;
#endif
        i.audit<<'\n';need(bool(i.audit),"N audit row write");
    }
#if R212_HARD10_CHEAP_SPINE_CAP
    return final_output;
#else
    return cap.output;
#endif
#endif // independent full physical Row2 normal profile
}
void Runtime::complete(std::uint64_t rows)const{
    auto&i=*p_;need(!i.completed&&i.gates<=rows,"N single completion");
    if(i.audit.is_open()){i.audit.close();need(bool(i.audit),"N audit complete");}
    i.rowcap->report();
#if R212_HARD10_LAZY_CHEAP_U
    std::cerr<<"[lazy-cheap-U-complete] requests="<<i.lazy_U_skipped+i.lazy_U_evaluated
#if R212_HARD10_CHEAP_U_TMIN
             +i.threshold_U_calls
#endif
             <<" evaluated="<<i.lazy_U_evaluated<<" skipped_at_L="<<i.lazy_U_skipped
#if R212_HARD10_CHEAP_U_TMIN
             <<" threshold_cap_calls="<<i.threshold_U_calls<<" evaluated_scope=uncensored_U_only"
#endif
             <<" skipped_is_not_missing=1 private_impl_bytes="<<sizeof(Impl)
             <<" numeric_family=F11_TWO_SPINE_ARGMIN_CAP\n";
#endif
#if R212_HARD10_TINY12
    i.tiny->complete(rows);
#endif
#if R212_HARD10_TINY12_FULL_CAP
    if(i.tiny_fullcap_audit.is_open()){
        i.tiny_fullcap_audit.close();need(bool(i.tiny_fullcap_audit)&&i.tiny_fullcap_audit_rows<=rows,
                                       "Tiny fullcap complete audit rows");
    }
    std::cerr<<"[tiny-fullcap-complete] rows="<<rows<<" audited_gate_rows="<<i.tiny_fullcap_audit_rows
             <<" normal_value_only=1 normal_literal_calls=0 normal_complete_U_calls=0"
             <<" original_Tiny_before_cap=1 original_Ucheap_feature=1 interval_lift=0\n";
#endif
#if R212_HARD10_TINY12_TARGET_CAP
    if(i.tiny_target_audit.is_open()){i.tiny_target_audit.close();need(bool(i.tiny_target_audit)&&i.tiny_target_audit_rows<=rows,
        "Tiny target complete audit rows");}
    std::cerr<<"[tiny-targetcap-complete] rows="<<rows<<" audited_gate_rows="<<i.tiny_target_audit_rows
        <<" normal_value_only=1 normal_literal_calls=0 normal_complete_U_calls=0"
#if R212_HARD10_TINY12_TARGET_FEATURE
        <<" schema=4 representable_Utarget_feature=1 oldcheap_normal=0 one_target_consume_per_gate=1 same_Utarget_clip=1 interval_lift=0\n";
#else
        <<" original_Tiny_before_cap=1 original_Ucheap_feature=1 interval_lift=0\n";
#endif
#endif
#if R212_DISTRIBUTION_COUNTS
    std::uint64_t gate_rows=0,cap_calls=0;for(const auto&g:i.gate_counts){gate_rows+=g.rows;cap_calls+=g.cap_calls;}
    need(gate_rows==i.gates&&cap_calls==(R212_DIAG_BYPASS_ROW2?0:i.gates)&&distribution_diag::valid_r137(),"complete distribution diagnostic accounting");
    distribution_diag::report_r137();
    for(unsigned cuts=1;cuts<=4;++cuts)for(unsigned phase=0;phase<6;++phase){
        const auto&g=i.gate_counts[(cuts-1)*6+phase];
        std::cerr<<"[distribution-gate] cuts="<<cuts<<" phase="<<phase<<" rows="<<g.rows
            <<" P_lt_L="<<g.P_lt_L<<" P_eq_L="<<g.P_eq_L<<" precap_eq_L="<<g.at_floor<<" row2_calls="<<g.cap_calls<<" row2_improved="<<g.cap_improved
            <<" column_tests="<<g.column_tests<<" column_pruned="<<g.column_pruned<<" row_tests="<<g.row_tests<<" row_pruned="<<g.row_pruned
            <<" middle_reads="<<g.middle_reads<<" finite_candidates="<<g.finite_candidates
            <<" at_floor_row_tests="<<g.at_floor_row_tests<<" at_floor_middle_reads="<<g.at_floor_middle_reads<<" all_gated_rows=1\n";
    }
#endif
    std::cerr<<"[distribution-complete] rows="<<rows<<" gated="<<i.gates<<" counts_enabled="<<R212_DISTRIBUTION_COUNTS
        <<" row2_bypassed="<<R212_DIAG_BYPASS_ROW2<<" r137_bypassed="<<R212_DIAG_BYPASS_R137<<" r137_stage="<<R212_R137_STAGE
        <<" completed=1 counts_valid="<<R212_DISTRIBUTION_COUNTS<<" sampled=0 extra_query_clocks=0\n";
    std::cerr<<"[nomodel-row2-cost-diagnostic] row2_bypassed="<<R212_DIAG_BYPASS_ROW2
        <<" counters_enabled="<<R212_DISTRIBUTION_COUNTS<<" row2_owner_retained=1 all_P_L_work_retained=1 exact_CPU_share=0 diagnostic_only=1\n";
    std::cerr<<"[nomodel-complete] rows="<<rows<<" gated="<<i.gates<<" floor_raised="<<i.floor_raised<<" rowcap_improved="<<i.cap_improved<<" changed="<<i.changed
#if R212_HARD10_TINY12
        <<" legacy43_45_evaluations=0 tiny_evaluations_reported_separately=1"
#else
        <<" tree_model_evaluations=0"
#endif
        <<" descriptor_calls=0 scalar_replay=0 one2_prepare_calls=0 one2_apply_calls=0\n";
    i.completed=true;
}
}}
