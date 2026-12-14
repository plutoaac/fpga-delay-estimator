#pragma once
// Tiny12 normalized-port Net structure, never raw endpoint IDs.
// Profile-selected schema2 uses original cheap U; schema4 uses representable
// target-Qargmin U and requires its separately frozen external8x5 model.
// Fixed 8x5 symmetric trees. No model/Gold training occurs in this file.
#include "pango_graph.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <immintrin.h>
#include <limits>
#include <stdexcept>

#ifndef R212_HARD10_TINY12_MISSING_LEGACY
#define R212_HARD10_TINY12_MISSING_LEGACY 0
#endif
#if R212_HARD10_TINY12_MISSING_LEGACY && !R212_HARD10_TINY12_TARGET_FEATURE
#error "missing legacy fusion requires schema4 true target features"
#endif
static_assert(R212_HARD10_TINY12_MISSING_LEGACY==0 || R212_HARD10_TINY12_MISSING_LEGACY==1,
              "fixed representable-target model selection mode");

namespace pango { namespace tiny12 {
#if R212_HARD10_TINY12_TARGET_FEATURE
inline constexpr unsigned feature_schema=4;
#else
inline constexpr unsigned feature_schema=2;
#endif
inline void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
struct Geometry {
    std::uint32_t source_sig,target_sig;
    std::int16_t dx,dy;
    std::uint8_t cuts,sy100,ty100,has_u;
};
static_assert(sizeof(Geometry)==16,"Tiny12 bounded geometry carry");
using Features=std::array<std::int64_t,12>;

inline Features features(std::uint32_t b0,std::uint32_t lower,std::uint32_t upper,
                         const Geometry& g) {
    require(b0<kInfiniteDelay&&lower<kInfiniteDelay&&g.has_u<=1&&
            g.has_u==(upper<kInfiniteDelay)&&(!g.has_u||upper>=lower),
            "Tiny12 finite baseline/physical interval contract");
    require(g.cuts>=1&&g.cuts<=4&&g.sy100<100&&g.ty100<100&&
            g.dx>=-119&&g.dx<=119&&g.dy>=-549&&g.dy<=549&&g.dy!=0&&
            g.source_sig<=65536&&g.target_sig<=65536,
            "Tiny12 normalized geometry contract");
    return {std::int64_t(b0),std::int64_t(lower)-b0,
            g.has_u?std::int64_t(upper)-b0:0,std::int64_t(g.has_u),
            g.dx,g.dy<0?-std::int64_t(g.dy):std::int64_t(g.dy),
            g.dy>0?1:-1,g.cuts,g.sy100,g.ty100,g.source_sig,g.target_sig};
}
inline std::int64_t floor_div16(std::int64_t value) {
    // C++17 signed division truncates toward zero. No signed-right-shift rule.
    return value/16-(value%16<0?1:0);
}
struct Model {
    static constexpr unsigned trees=8,depth=5,feature_count=12;
    static constexpr unsigned splits=trees*depth,leaves_per_tree=1U<<depth;
    static constexpr unsigned leaves=trees*leaves_per_tree;
    static constexpr std::size_t threshold_offset=splits;
    static constexpr std::size_t leaf_offset=threshold_offset+8U*splits;
    static constexpr std::size_t wire_bytes=leaf_offset+4U*leaves;
    static_assert(splits==40&&leaves==256&&threshold_offset==40&&
                  leaf_offset==360&&wire_bytes==1384,"Tiny12 fixed 8x5 wire");
    std::array<std::uint8_t,splits> feature{};
    std::array<std::int64_t,splits> threshold{};
    std::array<std::int32_t,leaves> leaf_q4{};
    bool loaded=false;
    // Model-derived predicates only: split j contributes bit j of one 40-bit
    // word. Offsets (not pointers) keep ordinary Model copies self-contained.
    struct FeaturePlan {
        std::uint8_t feature,count,cut_offset,mask_offset;
    };
    std::array<FeaturePlan,feature_count> feature_plan_{};
    static constexpr unsigned padded_splits=splits+3U*feature_count;
    std::array<std::int64_t,padded_splits> unique_cut_{};
    std::array<std::uint64_t,splits+feature_count> interval_mask_{};
    unsigned compiled_features_=0;
    void compile_predicates() {
        compiled_features_=0;
        unsigned cut_offset=0,mask_offset=0;
        for(unsigned f=0;f<feature_count;++f) {
            std::array<std::int64_t,splits> sorted{};
            unsigned count=0;
            for(unsigned j=0;j<splits;++j)
                if(feature[j]==f)sorted[count++]=threshold[j];
            if(!count)continue;
            std::sort(sorted.begin(),sorted.begin()+count);
            count=unsigned(std::unique(sorted.begin(),sorted.begin()+count)-sorted.begin());
            feature_plan_[compiled_features_++]={std::uint8_t(f),std::uint8_t(count),
                std::uint8_t(cut_offset),std::uint8_t(mask_offset)};
            std::uint64_t mask=0;
            interval_mask_[mask_offset]=0;
            for(unsigned k=0;k<count;++k) {
                const auto cut=sorted[k];
                unique_cut_[cut_offset+k]=cut;
                // Every duplicate split is retained, including duplicates
                // within one tree and splits shared across different trees.
                for(unsigned j=0;j<splits;++j)
                    if(feature[j]==f&&threshold[j]==cut)mask|=std::uint64_t(1)<<j;
                interval_mask_[mask_offset+k+1]=mask;
            }
            // x > INT64_MAX is false for every signed64 x, including equality.
            // Each feature owns complete four-word loads inside this one array.
            const unsigned padded_count=(count+3U)&~3U;
            for(unsigned k=count;k<padded_count;++k)unique_cut_[cut_offset+k]=INT64_MAX;
            cut_offset+=padded_count;
            mask_offset+=count+1;
        }
    }
    std::uint64_t split_bits(const Features& x)const {
        std::uint64_t bits=0;
        for(unsigned f=0;f<compiled_features_;++f) {
            const auto& plan=feature_plan_[f];
            const auto value=x[plan.feature];
            const auto* cuts=unique_cut_.data()+plan.cut_offset;
            const unsigned count=plan.count;
            unsigned rank=0;
            if(count<=3) {
                rank=unsigned(value>cuts[0]);
                if(count>1)rank+=unsigned(value>cuts[1]);
                if(count>2)rank+=unsigned(value>cuts[2]);
            } else {
                // Count cut < value in contiguous groups. Padding is always
                // false; loop bounds depend only on the loaded model's shape.
                const auto broadcast=_mm256_set1_epi64x(value);
                const unsigned padded_count=(count+3U)&~3U;
                for(unsigned k=0;k<padded_count;k+=4) {
                    const auto limits=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(cuts+k));
                    const auto greater=_mm256_cmpgt_epi64(broadcast,limits);
                    unsigned mask=unsigned(_mm256_movemask_pd(_mm256_castsi256_pd(greater)));
                    // Fixed four-bit arithmetic popcount; no new ISA requirement.
                    mask-=((mask>>1U)&5U);
                    rank+=(mask&3U)+((mask>>2U)&3U);
                }
            }
            bits|=interval_mask_[unsigned(plan.mask_offset)+rank];
        }
        return bits;
    }
    static std::uint64_t unsigned_le(const unsigned char* p,unsigned n) {
        std::uint64_t value=0;
        for(unsigned j=0;j<n;++j)value|=std::uint64_t(p[j])<<(8U*j);
        return value;
    }
    static std::int64_t signed64(std::uint64_t v) {
        return v<=std::uint64_t(INT64_MAX)?std::int64_t(v):-1-std::int64_t(~v);
    }
    void load(const char* path) {
        require(path&&*path&&!loaded,"Tiny12 one nonempty model path");
        std::ifstream file(path,std::ios::binary);
        require(bool(file),"Tiny12 model open failed");
        std::array<unsigned char,wire_bytes> bytes{};
        file.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(bytes.size()));
        require(file.gcount()==std::streamsize(bytes.size()),"Tiny12 8x5 model must contain 1384 bytes; legacy 472-byte model rejected");
        require(file.peek()==std::char_traits<char>::eof()&&!file.bad(),"Tiny12 trailing model bytes/read error");
        for(unsigned j=0;j<splits;++j) {
            feature[j]=bytes[j];require(feature[j]<feature_count,"Tiny12 feature index outside 12");
            threshold[j]=signed64(unsigned_le(bytes.data()+threshold_offset+8*j,8));
        }
        std::uint64_t sum_abs_bound=0;
        for(unsigned t=0;t<trees;++t) {
            std::uint64_t largest=0;
            for(unsigned l=0;l<leaves_per_tree;++l) {
                const auto u=unsigned_le(bytes.data()+leaf_offset+4*(t*leaves_per_tree+l),4);
                const std::int64_t v=u<=std::uint64_t(INT32_MAX)?std::int64_t(u):-1-std::int64_t((~u)&UINT32_MAX);
                leaf_q4[t*leaves_per_tree+l]=std::int32_t(v);
                largest=std::max(largest,std::uint64_t(v<0?-v:v));
            }
            sum_abs_bound+=largest;
        }
        // Covers all finite B0/L and all 32 leaves in each of the eight trees.
        require(sum_abs_bound<=std::uint64_t(INT64_MAX)-16ULL*(kInfiniteDelay-1ULL)-8ULL,
                "Tiny12 model integer accumulator overflow");
        compile_predicates();
        loaded=true;
    }
    std::int64_t delta_q4(const Features& x)const {
        const std::uint64_t bits=split_bits(x);
        std::int64_t sum=0;
        for(unsigned t=0;t<trees;++t) {
            const unsigned index=unsigned((bits>>(depth*t))&(leaves_per_tree-1U));
            sum+=leaf_q4[t*leaves_per_tree+index];
        }
        return sum;
    }
    std::uint32_t predict(std::uint32_t b0,std::uint32_t lower,std::uint32_t upper,
                          const Features& x)const {
        const std::int64_t q=16*std::int64_t(std::max(b0,lower))+delta_q4(x);
        std::int64_t value=std::max(std::int64_t(lower),floor_div16(q+8));
        if(upper<kInfiniteDelay)value=std::min(value,std::int64_t(upper));
        require(value>=0&&value<std::int64_t(kInfiniteDelay),"Tiny12 finite output overflow");
        return std::uint32_t(value);
    }
};

#if R212_HARD10_TINY12_MISSING_LEGACY
// Selecting a whole predictor preserves its own compiled predicates as well
// as its weights. The single call is shared with the counting QA fixture.
template<class Predictor>
inline std::uint32_t predict_one_by_availability(const Predictor& finite_model,const Predictor& missing_model,
        std::uint32_t b0,std::uint32_t lower,std::uint32_t upper,const Features& x){
    const Predictor& selected=upper<kInfiniteDelay?finite_model:missing_model;
    return selected.predict(b0,lower,upper,x);
}
#endif

class Calibration {
    Model model_;
#if R212_HARD10_TINY12_MISSING_LEGACY
    Model missing_model_;
    std::uint64_t missing_finished_=0;
#endif
    std::array<std::uint32_t,496> source_sig_{},target_sig_{};
    std::ofstream dump_;
    std::uint64_t batch_base_=0,finished_=0,dumped_=0;
    std::uintptr_t first_source_=0;
    std::size_t stride_=0,count_=0;
    bool complete_=false;
    static std::uint32_t signature(const NetRule* n) {
        if(!n)return 0;
        const int dx=n->delta_x,dy=n->delta_y;
        require(dx>=-128&&dx<=127&&dy>=-128&&dy<=127,"Tiny12 public nominal Net span outside checked byte domain");
        // Presence is separate from every real displacement, including (0,0).
        return 1U+unsigned(dx+128)+256U*unsigned(dy+128);
    }
public:
    explicit Calibration(const Architecture& a) {
        require(a.port_count()==496,"Tiny12 frozen public port count");
        for(unsigned p=0;p<496;++p) {
            if(a.is_search_state_port(std::uint16_t(p)))
                source_sig_[p]=signature(a.reverse_net_to(std::uint16_t(p)));
            else target_sig_[p]=signature(a.net_from(std::uint16_t(p)));
        }
        const char* model_path=std::getenv("TINY12_MODEL");
        require(model_path&&*model_path,"Tiny12 8x5 requires explicit TINY12_MODEL; zero default is not a model");
#if R212_HARD10_TINY12_MISSING_LEGACY
        const char* missing_path=std::getenv("TINY12_MISSING_MODEL");
        require(missing_path&&*missing_path,"Tiny12 fusion requires explicit TINY12_MISSING_MODEL");
#endif
        model_.load(model_path);
#if R212_HARD10_TINY12_MISSING_LEGACY
        missing_model_.load(missing_path);
#endif
        if(const char* p=std::getenv("TINY12_EXPORT");p&&*p) {
            require(!std::filesystem::exists(p),"Tiny12 export must be fresh");
            dump_.open(p,std::ios::binary);require(bool(dump_),"Tiny12 export open failed");
#if R212_HARD10_TINY12_TARGET_FEATURE
            dump_<<"rowid,B0,L,Utarget,hasUtarget,x0,x1,x2,x3,x4,x5,x6,x7,x8,x9,x10,x11\n";
#else
            dump_<<"rowid,B0,L,U,hasU,x0,x1,x2,x3,x4,x5,x6,x7,x8,x9,x10,x11\n";
#endif
        }
        std::cerr<<"[tiny12-startup] schema="<<feature_schema<<" trees="<<Model::trees<<" depth="<<Model::depth
                 <<" features="<<Model::feature_count<<" wire_bytes="<<Model::wire_bytes
                 <<" loaded="<<model_.loaded<<" zero_model="<<!model_.loaded
                 <<" export="<<dump_.is_open()<<" signature_table_bytes=3968"
                 <<" normalized_reverse_source_forward_target=1 nominal_signature_not_path_fee=1"
#if R212_HARD10_TINY12_TARGET_FEATURE
                 <<" feature_schema=Tiny12_features_v4_TargetQArgminUpper_8x5 feature_upper=representable_target_Qargmin"
#endif
#if R212_HARD10_TINY12_MISSING_LEGACY
                 <<" model_selection=finite_schema4_missing_legacy_schema2 finite_model_schema=4 missing_model_schema=2"
                 <<" missing_model_loaded="<<missing_model_.loaded<<" missing_model_wire_bytes="<<Model::wire_bytes
                 <<" inference_calls_per_gate=1 selector=Utarget_lt_INF"
#endif
                 <<'\n';
    }
    void begin_batch(std::uint64_t base,const EndpointFacts* first,std::size_t stride,std::size_t count) {
        require(!complete_&&stride>=sizeof(EndpointFacts)&&base<=UINT64_MAX-count,
                "Tiny12 batch identity contract");
        batch_base_=base;first_source_=reinterpret_cast<std::uintptr_t>(first);stride_=stride;count_=count;
    }
    Geometry known_geometry(unsigned sp,unsigned tp,int sx,int sy,int tx,int ty,unsigned cuts)const {
        require(sp<496&&tp<496&&unsigned(sx)<120&&unsigned(tx)<120&&
                unsigned(sy)<550&&unsigned(ty)<550&&cuts>=1&&cuts<=4,
                "Tiny12 normalized facts contract");
        Geometry g;g.source_sig=source_sig_[sp];g.target_sig=target_sig_[tp];
        g.dx=std::int16_t(tx-sx);g.dy=std::int16_t(ty-sy);g.cuts=std::uint8_t(cuts);
        g.sy100=std::uint8_t(sy%100);g.ty100=std::uint8_t(ty%100);
        g.has_u=0; // Pending, not an observed absence; bind the actual U at finish.
        return g;
    }
    Geometry geometry(unsigned sp,unsigned tp,int sx,int sy,int tx,int ty,
                      unsigned cuts,std::uint32_t upper)const {
        auto g=known_geometry(sp,tp,sx,sy,tx,ty,cuts);g.has_u=upper<kInfiniteDelay;return g;
    }
    std::uint32_t finish_lane(std::size_t lane,std::uint32_t b0,std::uint32_t lower,
                              std::uint32_t upper,const Geometry& known) {
        require(!complete_&&lane<count_,"Tiny12 current batch row index");
        auto g=known;
#if R212_HARD10_TINY12_TARGET_FEATURE
        g.has_u=upper<kInfiniteDelay; // Actual uncensored representable target U.
#endif
        const auto x=features(b0,lower,upper,g);
#if R212_HARD10_TINY12_MISSING_LEGACY
        // Representable Ut missing implies original cheap missing: f2=f3=0
        // on both schemas. Finite zero is present and selects the new model.
        const auto value=predict_one_by_availability(model_,missing_model_,b0,lower,upper,x);
#else
        const auto value=model_.predict(b0,lower,upper,x);
#endif
        if(dump_.is_open()) {
            dump_<<batch_base_+lane<<','<<b0<<','<<lower<<','<<(g.has_u?upper:0U)<<','<<unsigned(g.has_u);
            for(const auto v:x)dump_<<','<<v;
            dump_<<'\n';require(bool(dump_),"Tiny12 export write failed");++dumped_;
        }
#if R212_HARD10_TINY12_MISSING_LEGACY
        missing_finished_+=!g.has_u;
#endif
        ++finished_;return value;
    }
    std::uint32_t finish_scalar(const EndpointFacts& raw_source,std::uint32_t b0,
                                std::uint32_t lower,std::uint32_t upper,const Geometry& g) {
        const auto at=reinterpret_cast<std::uintptr_t>(&raw_source);
        require(stride_&&at>=first_source_&&(at-first_source_)%stride_==0,
                "Tiny12 scalar source must be the current compact stream row");
        return finish_lane((at-first_source_)/stride_,b0,lower,upper,g);
    }
    void complete(std::uint64_t rows) {
        require(!complete_&&finished_<=rows,"Tiny12 complete once");
        if(dump_.is_open()){dump_.close();require(bool(dump_),"Tiny12 export close failed");}
        std::cerr<<"[tiny12-complete] rows="<<rows<<" tiny_evaluations="<<finished_<<" exported="<<dumped_
                 <<" gate_rows_only=1 rowid_zero_based=1 sidecar_order=completion_not_input\n";
#if R212_HARD10_TINY12_MISSING_LEGACY
        std::cerr<<"[tiny12-model-selection] schema=4 finite_model_schema=4 missing_model_schema=2"
                 <<" finite_model_evaluations="<<finished_-missing_finished_
                 <<" missing_model_evaluations="<<missing_finished_<<" total_model_evaluations="<<finished_
                 <<" inference_calls_per_gate=1 selector=Utarget_lt_INF normal_cheap_calls=0\n";
#endif
        complete_=true;
    }
};
}}
