#ifndef R212_BLOCK_PREFETCH
#define R212_BLOCK_PREFETCH 0
#endif
#ifndef R212_ARENA_HINT
#define R212_ARENA_HINT 1
#endif
// One fixed source-level comparison: four versus the inherited eight tiles.
// The CLI activation contract stays distance=64; it does not select this window.
#ifndef C100_FIELD_LOOKAHEAD4
#define C100_FIELD_LOOKAHEAD4 1
#endif
#if C100_FIELD_LOOKAHEAD4 != 0 && C100_FIELD_LOOKAHEAD4 != 1
#error "C100_FIELD_LOOKAHEAD4 must be 0 or 1"
#endif
// R194: type/method definitions only; no P32Kernel instance state.
public:
    struct FieldPipelineCounts {
        std::uint64_t batches=0,rows=0,full_tiles=0,steady_tiles=0,drain_tiles=0,tail_rows=0;
        std::uint64_t direct_rows=0,vector_rows=0,scalar_rows=0,escape_rows=0,prefetch_query_calls=0;
#if R212_HARD10_BATCH_BASE
        std::uint64_t cut_base_rows=0;
#endif
    };
    [[nodiscard]] bool field_pipeline_active(std::size_t distance)const {
        return batch_prepare_.active&&far_v3_&&distance==64U;
    }
private:
    static constexpr unsigned kFieldLeadTiles=C100_FIELD_LOOKAHEAD4?4U:8U;
    static constexpr unsigned kFieldSlots=kFieldLeadTiles+1U;
    static_assert(kFieldSlots==5U || kFieldSlots==9U,"fixed field window comparison only");
    struct alignas(32) FieldPipelineSlot {
        BatchDescriptorFields fields;
        std::size_t base;
        unsigned mask;
#if R212_SCALAR_BURST
        unsigned scalar_mask; // lanes prepared in the tile and evaluated in consume
#endif
#if R212_HARD10_BATCH_BASE
#if R212_STRIP_HUB
        StripHubLane strip_lane[8];
#else
#if C100_CUT_DEFERRED_VALUES
        C100MandatoryCut::PreparedMultiCut cut_access[8];
#else
        std::uint32_t cut_floor[8];
#endif
#if R212_HARD10_CHEAP_SPINE_CAP
#if R212_HARD10_TINY12_TARGET_CAP
        target_min_prepared::Prepared cut_target[8];
#if !R212_HARD10_TINY12_TARGET_FEATURE
        std::uint32_t cut_upper[8];
#endif
#elif R212_HARD10_FULL_ROW2_UNARY
        full_row2::Prepared cut_full_row2[8];
#if R212_HARD10_TINY12_FULL_CAP
        std::uint32_t cut_upper[8]; // original uncensored cheap U, never full U
#endif
#elif R212_HARD10_LAZY_CHEAP_U
        fast43::DeferredCheapUpperArgs cut_upper_args[8];
#else
        std::uint32_t cut_upper[8]; // same current-row lifetime; INF means no cap
#endif
#if R212_HARD10_TINY12
        tiny12::Geometry tiny_geometry[8];
#endif
#endif
#endif // R212_STRIP_HUB
        unsigned cut_base_mask=0;
#endif
    };
    struct alignas(32) FieldPipelineScratch {
        FieldPipelineSlot slots[kFieldSlots];
        alignas(32) int minimum[288]; // real int objects, including complete TC287
        alignas(32) std::uint32_t lo[8]{},bias[8]{},inverse[8]{},offset[8]{};
        FieldPipelineCounts counts;
        unsigned head=0,pending=0;
    };
    struct FieldPipelineEmpty {};
#if R212_HARD10_BATCH_BASE
    // CPP resource bounds only; each active mode reports its actual sizeof.
#if R212_HARD10_FULL_ROW2_UNARY
    static constexpr std::size_t full_row2_slot_bytes=8U*sizeof(full_row2::Prepared);
#else
    static constexpr std::size_t full_row2_slot_bytes=0;
#endif
    static constexpr std::size_t cut_slot_increment=
        (C100_CUT_DEFERRED_VALUES?96U:0U)+
        (R212_HARD10_CHEAP_SPINE_CAP?(R212_HARD10_TINY12_TARGET_CAP?(R212_HARD10_TINY12_TARGET_FEATURE?320U:352U):R212_HARD10_FULL_ROW2_UNARY?full_row2_slot_bytes:(R212_HARD10_LAZY_CHEAP_U?160U:32U)):0U)+
        (R212_HARD10_TINY12?128U:0U)+(R212_HARD10_TINY12_FULL_CAP?32U:0U);
    static_assert(sizeof(FieldPipelineSlot)<=320U+cut_slot_increment &&
                  sizeof(FieldPipelineScratch)<=4352U+kFieldSlots*cut_slot_increment,
                  "bounded delayed K0, optional true U and optional Tiny12 geometry");
#else
    static_assert(sizeof(FieldPipelineSlot)==288 && sizeof(FieldPipelineScratch)<=4096,
                  "fixed field-tile ownership and parameter bound");
#endif
    static_assert(sizeof(FieldPipelineCounts)<=128,"R194 stream counters only");

    void initialize_field_pipeline(FieldPipelineScratch& s)const {
        static_assert(kFar3Bias==4096 && kBandY==50 && kQueryX==119,"R194 exact FAR32 domain");
        for(unsigned tc=0;tc<288;++tc)s.minimum[tc]=shared_tc_min_arc_[tc];
        for(unsigned j=0;j<4;++j) {
            const unsigned span=j==3?1U:far3_k_[j]-far3_lo_[j];
            s.lo[j]=far3_lo_[j];s.offset[j]=4096U/span;
            s.bias[j]=s.offset[j]*span+span/2U;s.inverse[j]=((1U<<19U)+span-1U)/span;
        }
    }
    static BatchDescriptorFields& field_producer(FieldPipelineScratch& s) {
        unsigned tail=s.head+s.pending;if(tail>=kFieldSlots)tail-=kFieldSlots;
        return s.slots[tail].fields;
    }
#if R212_HARD10_BATCH_BASE
    static FieldPipelineSlot& field_cut_producer(FieldPipelineScratch& s) {
        unsigned tail=s.head+s.pending;if(tail>=kFieldSlots)tail-=kFieldSlots;
        return s.slots[tail];
    }
    void field_finish_cut_base(FieldPipelineScratch& s,
#if R212_STRIP_HUB
                               FieldPipelineSlot& slot,
#else
                               const FieldPipelineSlot& slot,
#endif
                               std::uint32_t* values)const {
        unsigned mask=slot.cut_base_mask;
        s.counts.cut_base_rows+=unsigned(__builtin_popcount(mask));
        while(mask) {
            const unsigned lane=unsigned(__builtin_ctz(mask));mask&=mask-1;
            auto& value=values[slot.base+lane];
#if R212_STRIP_HUB
            value=strip_hub_value(slot.strip_lane[lane]);
#else
#if C100_CUT_DEFERRED_VALUES
            const std::uint32_t lower=mandatory_cut_.consume_multi_cut(slot.cut_access[lane]);
#else
            const std::uint32_t lower=slot.cut_floor[lane];
#endif
            // The original raw B0 has not been overwritten while reading L.
#if R212_HARD10_TINY12
            // value is the just-evaluated raw B0, before any certified floor.
#if R212_HARD10_TINY12_FULL_CAP || R212_HARD10_TINY12_TARGET_CAP
            const auto raw_b0=value;
#endif
#if R212_HARD10_TINY12_TARGET_FEATURE
            const auto&p=slot.cut_target[lane];
            const auto upper=target_min_prepared::representable_upper(p,lower);
            value=fast43_runtime_->tiny_finish_lane(slot.base+lane,raw_b0,lower,upper,slot.tiny_geometry[lane]);
            if(p.verify)fast43_runtime_->verify_tiny_target_features(slot.base+lane,p,raw_b0,lower,upper,value);
#else
            value=fast43_runtime_->tiny_finish_lane(slot.base+lane,value,lower,
                                                   slot.cut_upper[lane],slot.tiny_geometry[lane]);
#if R212_HARD10_TINY12_TARGET_CAP
            const auto tiny_prediction=value;const auto&p=slot.cut_target[lane];
            value=target_min_prepared::consume(p,lower,tiny_prediction).value;
            if(p.verify)fast43_runtime_->verify_tiny_target_cap(slot.base+lane,p,raw_b0,lower,
                slot.cut_upper[lane],tiny_prediction,value);
#elif R212_HARD10_TINY12_FULL_CAP
            const auto tiny_prediction=value;const auto&p=slot.cut_full_row2[lane];
            value=full_row2::cap_value(p,lower,tiny_prediction);
            if(p.verify)fast43_runtime_->verify_tiny_full_cap(slot.base+lane,p,raw_b0,lower,
                slot.cut_upper[lane],tiny_prediction,value);
#endif
#endif // R212_HARD10_TINY12_TARGET_FEATURE
#else
            value=std::max(value,lower);
#if R212_HARD10_CHEAP_SPINE_CAP
#if R212_HARD10_FULL_ROW2_UNARY
            const auto H=value;const auto&p=slot.cut_full_row2[lane];
#if R212_HARD10_TRUE_INTERVAL_LIFT
            const auto fixed=full_row2::interval_value(p,lower,H);value=fixed.output;
            if(p.verify)fast43_runtime_->verify_true_interval(p,lower,H,fixed);
#else
            value=full_row2::cap_value(p,lower,H);
            if(p.verify)fast43_runtime_->verify_full_row2(p,lower,H,value);
#endif
#elif R212_HARD10_LAZY_CHEAP_U
#if R212_HARD10_CHEAP_U_TMIN
            value=fast43_runtime_->cap_cheap_upper_if_needed(slot.cut_upper_args[lane],lower,value);
#else
            // L and B0 are already consumed once. H==L needs no U: a genuine
            // physical upper is >=L. The wrapper retains eager U for audits.
            const auto upper=fast43_runtime_->cheap_upper_if_needed(slot.cut_upper_args[lane],lower,value);
            value=std::min(value,upper);
#endif
#else
            // U was computed in the producer against F only, before L existed.
            if(slot.cut_upper[lane]!=kInfiniteDelay && slot.cut_upper[lane]<lower)
                throw std::runtime_error("cheap physical upper below deferred certified lower");
            value=std::min(value,slot.cut_upper[lane]);
#endif
#endif
#endif
#endif // R212_STRIP_HUB
        }
    }
#endif

    __attribute__((target("avx2"),always_inline))
    inline __m256i pipeline_growth32_from_record(const FieldPipelineScratch& s,__m256i record,__m256i packed,__m256i valid)const {
        const auto zero=_mm256_setzero_si256(),u16=_mm256_set1_epi32(65535);
        record=_mm256_and_si256(record,valid);packed=_mm256_and_si256(packed,valid);
        const auto periods=_mm256_and_si256(packed,u16);
        auto j=_mm256_add_epi32(_mm256_cmpgt_epi32(periods,_mm256_set1_epi32(int(far3_k_[0]))),
                                _mm256_cmpgt_epi32(periods,_mm256_set1_epi32(int(far3_k_[1]))));
        j=_mm256_sub_epi32(zero,_mm256_add_epi32(j,_mm256_cmpgt_epi32(periods,_mm256_set1_epi32(int(far3_k_[2])))));
        const auto has_lo=_mm256_cmpgt_epi32(j,zero);
        const auto index=_mm256_and_si256(valid,_mm256_add_epi32(_mm256_slli_epi32(record,2),
            _mm256_max_epi32(zero,_mm256_sub_epi32(j,_mm256_set1_epi32(1)))));
        const auto pair=_mm256_mask_i32gather_epi32(zero,reinterpret_cast<const int*>(far3_pal_.data()),index,valid,2);
        const auto first=_mm256_srai_epi32(_mm256_slli_epi32(pair,16),16);
        const auto lo=_mm256_and_si256(first,has_lo);
        const auto hi=_mm256_blendv_epi8(first,_mm256_srai_epi32(pair,16),has_lo);
        const auto delta=_mm256_sub_epi32(periods,_mm256_permutevar8x32_epi32(
            _mm256_load_si256(reinterpret_cast<const __m256i*>(s.lo)),j));
        const auto bias=_mm256_permutevar8x32_epi32(_mm256_load_si256(reinterpret_cast<const __m256i*>(s.bias)),j);
        const auto inv=_mm256_permutevar8x32_epi32(_mm256_load_si256(reinterpret_cast<const __m256i*>(s.inverse)),j);
        const auto offset=_mm256_permutevar8x32_epi32(_mm256_load_si256(reinterpret_cast<const __m256i*>(s.offset)),j);
        // Loaded FAR3 max_step<4032 and p<=42 prove0<=numerator<8192.
        // ceil(2^19/span) gives exact floor for this entire range, with no
        // uint32 multiplication overflow. No observed prediction bound used.
        const auto numerator=_mm256_add_epi32(_mm256_madd_epi16(_mm256_sub_epi32(hi,lo),delta),bias);
        const auto quotient=_mm256_srli_epi32(_mm256_mullo_epi32(numerator,inv),19);
        return _mm256_add_epi32(_mm256_madd_epi16(periods,_mm256_srli_epi32(packed,16)),
            _mm256_add_epi32(lo,_mm256_sub_epi32(quotient,offset)));
    }

    __attribute__((target("avx2"),always_inline))
    inline __m256i pipeline_growth32(const FieldPipelineScratch& s,__m256i ray,__m256i packed,__m256i valid)const {
        const auto record=_mm256_and_si256(_mm256_mask_i32gather_epi32(_mm256_setzero_si256(),
            reinterpret_cast<const int*>(far_record_data()),_mm256_and_si256(ray,valid),valid,1),_mm256_set1_epi32(65535));
        return pipeline_growth32_from_record(s,record,packed,valid);
    }

    __attribute__((target("avx2"),always_inline))
    static inline __m256i pipeline_geometry64(__m256i core,__m256i additive,__m256i correction) {
        const auto zero=_mm256_setzero_si256(),limit=_mm256_set1_epi64x(0xffffffffLL);
        const auto invalid=_mm256_or_si256(_mm256_cmpeq_epi32(core,_mm256_set1_epi32(-1)),
                                            _mm256_cmpeq_epi32(additive,_mm256_set1_epi32(-1)));
        auto lo=_mm256_add_epi64(_mm256_add_epi64(_mm256_cvtepu32_epi64(_mm256_castsi256_si128(core)),
            _mm256_cvtepu32_epi64(_mm256_castsi256_si128(additive))),_mm256_cvtepi32_epi64(_mm256_castsi256_si128(correction)));
        auto hi=_mm256_add_epi64(_mm256_add_epi64(_mm256_cvtepu32_epi64(_mm256_extracti128_si256(core,1)),
            _mm256_cvtepu32_epi64(_mm256_extracti128_si256(additive,1))),_mm256_cvtepi32_epi64(_mm256_extracti128_si256(correction,1)));
        if(_mm256_movemask_pd(_mm256_castsi256_pd(_mm256_or_si256(_mm256_cmpgt_epi64(zero,lo),_mm256_cmpgt_epi64(zero,hi)))))
            throw std::runtime_error("R168 negative corrected delay");
        lo=_mm256_blendv_epi8(lo,limit,_mm256_cmpgt_epi64(lo,limit));hi=_mm256_blendv_epi8(hi,limit,_mm256_cmpgt_epi64(hi,limit));
        const auto pick=_mm256_setr_epi32(0,2,4,6,0,0,0,0);
        lo=_mm256_permutevar8x32_epi32(lo,pick);hi=_mm256_permutevar8x32_epi32(hi,pick);
        return _mm256_or_si256(_mm256_permute2x128_si256(lo,hi,0x20),invalid);
    }


    void prefetch_direct_fields(const BatchDescriptorFields& f,unsigned lane)const {
#if C100_FIELD_PLAN_CARRY_SUPPORTED
        const auto row=f.word[0][lane];const unsigned tc=f.word[4][lane],
            periods=(far_edge_coeff_record_mode_?field_plan_clean(f.word[5][lane]):f.word[5][lane])&65535U;
#else
        const auto row=f.word[0][lane];const unsigned tc=f.word[4][lane],periods=f.word[5][lane]&65535U;
#endif
        __builtin_prefetch(block_.data()+f.block[lane],0,1);
#if C100_UNIFIED_COST_OWNER
        if(far_edge_coeff_record_mode_) {
            __builtin_prefetch(kernel_arena_data()+f.word[6][lane],0,1);return;
        }
#endif
        if(periods) {
            if(c100sharedtc::extended(row))prefetch_shared_tc_row(row,tc);
            else {
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                if(far_edge_coeff_record_mode_) {__builtin_prefetch(far_edge_coeff_record_.data()+f.word[6][lane],0,1);return;}
                else
#endif
                __builtin_prefetch(farblk_.data()+f.word[6][lane],0,1);
            }
            __builtin_prefetch(far_record_data()+f.word[2][lane],0,1);
        } else if(c100sharedtc::shared(row)) {
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            if(far_edge_coeff_record_mode_) {
                __builtin_prefetch(far_edge_coeff_record_.data()+f.word[6][lane],0,1);
                return;
            }
#endif
#if C100_UNIFIED_COST_OWNER
            __builtin_prefetch(edge_base_.data()+2U*c100sharedtc::shared_index(row),0,1);
#else
            __builtin_prefetch(edge_base_.data()+c100sharedtc::shared_index(row),0,1);
#endif
            __builtin_prefetch(farblk_.data()+f.word[6][lane],0,1);
        } else prefetch_shared_tc_row(row,tc);
    }
    std::uint32_t field_escape(const BatchDescriptorFields& f,unsigned lane)const {
        PreparedAccess a;
        a.row=f.word[0][lane];a.additive_or_value=f.word[1][lane];a.ray=f.word[2][lane];a.second_row=f.word[3][lane];
#if C100_FIELD_PLAN_CARRY_SUPPORTED
        const auto packed=far_edge_coeff_record_mode_?field_plan_clean(f.word[5][lane]):f.word[5][lane];
        a.tc=std::uint16_t(f.word[4][lane]);a.periods=std::uint16_t(packed);a.sref=std::uint16_t(packed>>16U);
#else
        a.tc=std::uint16_t(f.word[4][lane]);a.periods=std::uint16_t(f.word[5][lane]);a.sref=std::uint16_t(f.word[5][lane]>>16U);
#endif
        a.edge=a.periods?f.word[6][lane]:0U;a.block=f.block[lane];
        return evaluate(a); // lower0/defectINF are original R188 direct defaults
    }

#if C100_UNIFIED_COST_OWNER
    std::uint32_t field_unified_escape_loaded(const BatchDescriptorFields& f,unsigned lane,std::uint32_t word)const {
#if C100_FIELD_PLAN_CARRY_SUPPORTED
        const auto row=f.word[0][lane],tc=f.word[4][lane],
            packed=far_edge_coeff_record_mode_?field_plan_clean(f.word[5][lane]):f.word[5][lane];
#else
        const auto row=f.word[0][lane],tc=f.word[4][lane],packed=f.word[5][lane];
#endif
        const auto core=main_packed10_escape_value(row,tc); // coefficient was already loaded once
        const auto grown=(packed&65535U)?finite_delay_sum(core,growth(word>>16U,packed&65535U,packed>>16U)):core;
        return finite_geometry_value(grown,f.word[1][lane],int(block_[f.block[lane]]));
    }
#endif

#if C100_FIELD_PLAN_CARRY_SUPPORTED
    template<class Query>
    __attribute__((target("avx2")))
    void consume_field_tile_planned(FieldPipelineScratch& s,const Query* queries,std::uint32_t* values,bool drain)const {
        const auto& slot=s.slots[s.head];const auto& f=slot.fields;
        unsigned accepted=0;
#if C100_UNIFIED_COST_OWNER
        unsigned unified_escape_mask=0;
        alignas(32) std::uint32_t escaped_words[8];
#endif
        if(slot.mask) {
            const auto zero=_mm256_setzero_si256(),u16=_mm256_set1_epi32(65535);
            const auto plan=_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[5]));
            auto valid=field_plan_bit<13>(plan);
            const auto main=field_plan_bit<6>(plan),extended=field_plan_bit<9>(plan);
            const auto packed_periods=_mm256_and_si256(plan,_mm256_set1_epi32(int(kFieldPlanClean)));
            const auto far=_mm256_and_si256(valid,_mm256_cmpgt_epi32(_mm256_and_si256(packed_periods,u16),zero));
            const auto address=_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[6]));
            const auto word=c100unified::gather8(main_packed10_arena_.data(),address,valid);
            const auto low=_mm256_and_si256(word,u16);
            const auto shift=_mm256_and_si256(_mm256_srli_epi32(plan,6),_mm256_set1_epi32(6));
            const auto main_value=_mm256_add_epi32(_mm256_and_si256(_mm256_srlv_epi32(word,shift),
                _mm256_set1_epi32(1023)),_mm256_set1_epi32(289));
            // Every valid nonmain/nonextended lane is the unchanged inner/edge u16.
            auto core=_mm256_blendv_epi8(low,main_value,main);
            const auto escape=_mm256_and_si256(extended,_mm256_cmpeq_epi32(low,u16));
            unified_escape_mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(escape)));
            if(unified_escape_mask)_mm256_store_si256(reinterpret_cast<__m256i*>(escaped_words),word);
            valid=_mm256_andnot_si256(escape,valid);
            core=_mm256_blendv_epi8(core,c100sharedtc::coefficient16_value8(low,
                _mm256_and_si256(_mm256_srli_epi32(plan,10),_mm256_set1_epi32(7))),extended);
            const auto far_live=_mm256_and_si256(far,valid);
#if R212_TILE_ARITHMETIC
            // Table values and fees are far below any sentinel, so plain 32-bit sums are exact.
            if(_mm256_movemask_ps(_mm256_castsi256_ps(far_live)))
                core=_mm256_add_epi32(core,_mm256_and_si256(far_live,pipeline_growth32_from_record(s,_mm256_srli_epi32(word,16),packed_periods,far_live)));
#else
            if(_mm256_movemask_ps(_mm256_castsi256_ps(far_live))) {
                const auto growth_value=pipeline_growth32_from_record(s,_mm256_srli_epi32(word,16),packed_periods,far_live);
                core=_mm256_blendv_epi8(core,batch_finite_add(core,growth_value),far_live);
            }
#endif
            const auto block=_mm256_and_si256(valid,_mm256_load_si256(reinterpret_cast<const __m256i*>(f.block)));
            const auto correction=_mm256_srai_epi32(_mm256_slli_epi32(_mm256_mask_i32gather_epi32(zero,
                reinterpret_cast<const int*>(block_.data()),block,valid,1),24),24);
            const auto additive=_mm256_and_si256(valid,_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[1])));
#if R212_TILE_ARITHMETIC
            auto result=_mm256_add_epi32(_mm256_add_epi32(_mm256_and_si256(core,valid),additive),correction);
            if(_mm256_movemask_ps(_mm256_castsi256_ps(result)))throw std::runtime_error("R168 negative corrected delay");
#else
            const auto result=pipeline_geometry64(_mm256_and_si256(core,valid),additive,correction);
#endif
#if R212_INNER_FLOOR
            const auto floor_lanes=_mm256_srai_epi32(_mm256_slli_epi32(plan,17),31);
            if(_mm256_movemask_ps(_mm256_castsi256_ps(floor_lanes)))result=_mm256_max_epu32(result,inner_floor8(floor_lanes,
                _mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[2])),_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[3])),
                _mm256_srli_epi32(word,16),low,additive));
#endif
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(values+slot.base),result);
            accepted=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(valid)));
        }
        const unsigned n=unsigned(__builtin_popcount(accepted));
        s.counts.vector_rows+=n;s.counts.scalar_rows+=8U-n;
        s.counts.escape_rows+=unsigned(__builtin_popcount(slot.mask&~accepted));
#if R212_SCALAR_BURST
        for(unsigned lanes=(slot.mask&~accepted)|slot.scalar_mask;lanes;lanes&=lanes-1U) {
#else
        for(unsigned lanes=~accepted&255U;lanes;lanes&=lanes-1U) {
#endif
            const unsigned lane=unsigned(__builtin_ctz(lanes));
#if C100_UNIFIED_COST_OWNER
            if(unified_escape_mask&(1U<<lane))values[slot.base+lane]=field_unified_escape_loaded(f,lane,escaped_words[lane]);
            else
#endif
            values[slot.base+lane]=(slot.mask&(1U<<lane))?field_escape(f,lane):evaluate(queries[slot.base+lane].work);
        }
#if R212_HARD10_BATCH_BASE
        field_finish_cut_base(s,s.slots[s.head],values);
#endif
        ++s.counts.full_tiles;if(drain)++s.counts.drain_tiles;else ++s.counts.steady_tiles;
        if(++s.head==kFieldSlots)s.head=0;--s.pending;
    }

#endif

    template<class Query>
    __attribute__((target("avx2")))
    void consume_field_tile(FieldPipelineScratch& s,const Query* queries,std::uint32_t* values,bool drain)const {
#if C100_FIELD_PLAN_CARRY_SUPPORTED
        if(far_edge_coeff_record_mode_) {
            consume_field_tile_planned(s,queries,values,drain);return;
        }
#endif
        const auto& slot=s.slots[s.head];const auto& f=slot.fields;
        unsigned accepted=0;
#if C100_UNIFIED_COST_OWNER
        unsigned unified_escape_mask=0;
        alignas(32) std::uint32_t escaped_words[8];
#endif
        if(slot.mask) {
            const auto zero=_mm256_setzero_si256(),u16=_mm256_set1_epi32(65535);
            auto valid=_mm256_setr_epi32(-(int(slot.mask&1U)!=0),-(int(slot.mask&2U)!=0),-(int(slot.mask&4U)!=0),-(int(slot.mask&8U)!=0),
                -(int(slot.mask&16U)!=0),-(int(slot.mask&32U)!=0),-(int(slot.mask&64U)!=0),-(int(slot.mask&128U)!=0));
            const auto row=_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[0]));
            const auto tc=_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[4]));
            const auto packed_periods=_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[5]));
            const auto far=_mm256_and_si256(valid,_mm256_cmpgt_epi32(_mm256_and_si256(packed_periods,u16),zero));
            const auto extended=_mm256_and_si256(valid,_mm256_cmpeq_epi32(_mm256_and_si256(row,_mm256_set1_epi32(int(0xc0000000U))),
                _mm256_set1_epi32(int(c100sharedtc::kExtensionTag))));
            const auto edge=_mm256_andnot_si256(extended,_mm256_and_si256(valid,
                _mm256_or_si256(far,_mm256_cmpgt_epi32(zero,row))));
            const auto inner=_mm256_andnot_si256(_mm256_or_si256(extended,edge),_mm256_and_si256(valid,
                _mm256_cmpgt_epi32(row,_mm256_set1_epi32(int(c100sharedtc::kMainBytes)-1))));
            const auto main=_mm256_andnot_si256(_mm256_or_si256(extended,_mm256_or_si256(edge,inner)),valid);
            auto core=zero;
#if C100_UNIFIED_COST_OWNER
            if(far_edge_coeff_record_mode_) {
                const auto address=_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[6]));
                const auto word=c100unified::gather8(main_packed10_arena_.data(),address,valid);
                const auto low=_mm256_and_si256(word,u16);
                const auto shift=_mm256_slli_epi32(_mm256_and_si256(tc,_mm256_set1_epi32(3)),1);
                const auto main_value=_mm256_add_epi32(_mm256_and_si256(_mm256_srlv_epi32(word,shift),
                    _mm256_set1_epi32(1023)),_mm256_set1_epi32(289));
                core=_mm256_or_si256(_mm256_and_si256(main,main_value),_mm256_and_si256(_mm256_or_si256(inner,edge),low));
                const auto escape=_mm256_and_si256(extended,_mm256_cmpeq_epi32(low,u16));
                unified_escape_mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(escape)));
                if(unified_escape_mask)_mm256_store_si256(reinterpret_cast<__m256i*>(escaped_words),word);
                valid=_mm256_andnot_si256(escape,valid);
                core=_mm256_or_si256(core,_mm256_and_si256(extended,c100sharedtc::coefficient16_value8(low,
                    _mm256_and_si256(row,_mm256_set1_epi32(7)))));
                const auto far_live=_mm256_and_si256(far,valid);
                if(_mm256_movemask_ps(_mm256_castsi256_ps(far_live))) {
                    const auto growth_value=pipeline_growth32_from_record(s,_mm256_srli_epi32(word,16),packed_periods,far_live);
                    core=_mm256_blendv_epi8(core,batch_finite_add(core,growth_value),far_live);
                }
            } else
#endif
            {

            if(_mm256_movemask_ps(_mm256_castsi256_ps(extended))) {
                const auto index=_mm256_and_si256(extended,_mm256_add_epi32(_mm256_mullo_epi32(_mm256_srli_epi32(
                    _mm256_andnot_si256(_mm256_set1_epi32(int(c100sharedtc::kExtensionTag)),row),3),_mm256_set1_epi32(288)),tc));
#if C100_COEFF16_BIASED
                // Mask the neighbouring high16 before both escape and decode.
                const auto packed=
#if C100_UNIFIED_COST_OWNER
                    c100unified::gather16(horizontal_coefficients_.data(),index,extended);
#else
                    c100sharedtc::coefficient16_gather8(horizontal_coefficients_.data(),index,extended);
#endif
                const auto escape=_mm256_and_si256(extended,_mm256_cmpeq_epi32(packed,u16));
                valid=_mm256_andnot_si256(escape,valid);
                const auto value=c100sharedtc::coefficient16_value8(packed,_mm256_and_si256(row,_mm256_set1_epi32(7)));
#else
                const auto packed=_mm256_mask_i32gather_epi32(zero,reinterpret_cast<const int*>(horizontal_coefficients_.data()),index,extended,4);
                const auto escape=_mm256_and_si256(extended,_mm256_cmpeq_epi32(packed,_mm256_set1_epi32(int(c100sharedtc::kCoefficientEscape))));
                valid=_mm256_andnot_si256(escape,valid);
                const auto value=_mm256_add_epi32(_mm256_and_si256(packed,u16),_mm256_mullo_epi32(_mm256_srli_epi32(packed,16),
                    _mm256_and_si256(row,_mm256_set1_epi32(7))));
#endif
                core=_mm256_and_si256(extended,value);
            }
            const auto outer=
#if C100_MAIN_PACKED10
                edge;
#else
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                far_edge_coeff_record_mode_?main:
#endif
                _mm256_or_si256(main,edge);
#endif
            auto arc=zero;
            if(_mm256_movemask_ps(_mm256_castsi256_ps(outer)))
                arc=_mm256_mask_i32gather_epi32(zero,s.minimum,_mm256_and_si256(tc,outer),outer,4);
            if(_mm256_movemask_ps(_mm256_castsi256_ps(inner))) {
                const auto index=_mm256_and_si256(inner,_mm256_add_epi32(row,_mm256_slli_epi32(tc,1)));
                core=_mm256_or_si256(core,_mm256_and_si256(_mm256_mask_i32gather_epi32(zero,
                    reinterpret_cast<const int*>(kernel_arena_data()),index,inner,1),u16));
            }
            if(_mm256_movemask_ps(_mm256_castsi256_ps(main))) {
#if C100_MAIN_PACKED10
                core=_mm256_or_si256(core,c100mainpacked10::gather8(main_packed10_arena_.data(),row,tc,main));
#else
                const auto qindex=_mm256_and_si256(main,_mm256_add_epi32(row,_mm256_add_epi32(tc,_mm256_set1_epi32(2))));
                const auto base=_mm256_and_si256(_mm256_mask_i32gather_epi32(zero,reinterpret_cast<const int*>(kernel_arena_data()),
                    _mm256_and_si256(row,main),main,1),u16);
                const auto byte=_mm256_and_si256(_mm256_mask_i32gather_epi32(zero,reinterpret_cast<const int*>(kernel_arena_data()),qindex,main,1),
                    _mm256_set1_epi32(255));
                core=_mm256_or_si256(core,_mm256_and_si256(main,_mm256_add_epi32(base,_mm256_add_epi32(arc,byte))));
#endif
            }
            // C16 escape has already removed invalid extended lanes.
            const auto far_live=_mm256_and_si256(far,valid);
            auto fused_record=zero;
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            if(far_edge_coeff_record_mode_) {
                const auto extended_live=_mm256_and_si256(far_live,extended);
                const auto owner_live=_mm256_or_si256(edge,extended_live);
                if(_mm256_movemask_ps(_mm256_castsi256_ps(owner_live))) {
                    const auto index=_mm256_or_si256(
                        _mm256_and_si256(edge,_mm256_slli_epi32(_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[6])),2)),
                        _mm256_and_si256(extended_live,_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[2]))));
                    const auto word=c100farec556::gather_bytes8(far_edge_coeff_record_.data(),index,owner_live);
                    core=_mm256_or_si256(core,_mm256_and_si256(edge,_mm256_and_si256(word,u16)));
                    fused_record=_mm256_and_si256(far_live,_mm256_blendv_epi8(_mm256_srli_epi32(word,16),
                        _mm256_and_si256(word,u16),extended_live));
                }
            } else
#endif
            if(_mm256_movemask_ps(_mm256_castsi256_ps(edge))) {
                // One edge-base/byte path covers stored FAR and band edge rows.
                const auto index=_mm256_and_si256(edge,_mm256_blendv_epi8(
                    _mm256_andnot_si256(_mm256_set1_epi32(int(c100sharedtc::kSharedTag)),row),
                    _mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[3])),far));
                const auto qindex=_mm256_and_si256(edge,_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[6])));
                const auto base=_mm256_and_si256(_mm256_mask_i32gather_epi32(zero,reinterpret_cast<const int*>(edge_base_.data()),index,edge,2),u16);
                const auto byte=_mm256_and_si256(_mm256_mask_i32gather_epi32(zero,reinterpret_cast<const int*>(farblk_.data()),qindex,edge,1),
                    _mm256_set1_epi32(255));
                core=_mm256_or_si256(core,_mm256_and_si256(edge,_mm256_add_epi32(base,_mm256_add_epi32(arc,byte))));
            }
            if(_mm256_movemask_ps(_mm256_castsi256_ps(far_live))) {
                const auto growth_value=
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                    far_edge_coeff_record_mode_?pipeline_growth32_from_record(s,fused_record,packed_periods,far_live):
#endif
                    pipeline_growth32(s,_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[2])),packed_periods,far_live);
                core=_mm256_blendv_epi8(core,batch_finite_add(core,growth_value),far_live);
            }
            }
            const auto block=_mm256_and_si256(valid,_mm256_load_si256(reinterpret_cast<const __m256i*>(f.block)));
            const auto correction=_mm256_srai_epi32(_mm256_slli_epi32(_mm256_mask_i32gather_epi32(zero,
                reinterpret_cast<const int*>(block_.data()),block,valid,1),24),24);
            const auto additive=_mm256_and_si256(valid,_mm256_load_si256(reinterpret_cast<const __m256i*>(f.word[1])));
            const auto result=pipeline_geometry64(_mm256_and_si256(core,valid),additive,correction);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(values+slot.base),result);
            accepted=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(valid)));
        }
        const unsigned n=unsigned(__builtin_popcount(accepted));
        s.counts.vector_rows+=n;s.counts.scalar_rows+=8U-n;
        s.counts.escape_rows+=unsigned(__builtin_popcount(slot.mask&~accepted));
#if R212_SCALAR_BURST
        for(unsigned lanes=(slot.mask&~accepted)|slot.scalar_mask;lanes;lanes&=lanes-1U) {
            const unsigned lane=unsigned(__builtin_ctz(lanes));
#else
        for(unsigned lane=0;lane<8;++lane)if(!(accepted&(1U<<lane))) {
#endif
#if C100_UNIFIED_COST_OWNER
            if(unified_escape_mask&(1U<<lane))values[slot.base+lane]=field_unified_escape_loaded(f,lane,escaped_words[lane]);
            else
#endif
            values[slot.base+lane]=(slot.mask&(1U<<lane))?field_escape(f,lane):evaluate(queries[slot.base+lane].work);
        }
#if R212_HARD10_BATCH_BASE
        field_finish_cut_base(s,s.slots[s.head],values);
#endif
        ++s.counts.full_tiles;if(drain)++s.counts.drain_tiles;else ++s.counts.steady_tiles;
        if(++s.head==kFieldSlots)s.head=0;--s.pending;
    }

    template<class Query>
    __attribute__((target("avx2")))
    void publish_field_tile(FieldPipelineScratch& s,const Query* queries,std::size_t base,unsigned mask,
                            [[maybe_unused]] unsigned scalar_mask,std::uint32_t* values)const {
        unsigned tail=s.head+s.pending;if(tail>=kFieldSlots)tail-=kFieldSlots;
        auto& slot=s.slots[tail];slot.base=base;slot.mask=mask;
#if R212_SCALAR_BURST
        slot.scalar_mask=scalar_mask;
#endif
#if C100_UNIFIED_COST_OWNER
        if(far_edge_coeff_record_mode_) {
            // Unpublished lanes hold a harmless address: no per-lane branch on the row's class.
            const auto* const arena=kernel_arena_data();
            for(unsigned lane=0;lane<8;++lane) {
#if R212_BLOCK_PREFETCH
                __builtin_prefetch(block_.data()+slot.fields.block[lane],0,1);
#endif
                __builtin_prefetch(arena+slot.fields.word[6][lane],0,R212_ARENA_HINT);
            }
#if R212_SCALAR_BURST
            for(unsigned lanes=scalar_mask;lanes;lanes&=lanes-1U)prefetch(queries[base+unsigned(__builtin_ctz(lanes))].work);
#else
            for(unsigned lanes=~mask&255U;lanes;lanes&=lanes-1U)prefetch(queries[base+unsigned(__builtin_ctz(lanes))].work);
#endif
        } else
#endif
        for(unsigned lane=0;lane<8;++lane) {
            if(mask&(1U<<lane))prefetch_direct_fields(slot.fields,lane);
#if R212_SCALAR_BURST
            else if(scalar_mask&(1U<<lane))prefetch(queries[base+lane].work);
#else
            else prefetch(queries[base+lane].work);
#endif
        }
#if R212_STRIP_HUB
        if(s.pending>=R212_STRIP_HUB_LEAD) {
            auto& earlier=s.slots[tail>=R212_STRIP_HUB_LEAD?tail-R212_STRIP_HUB_LEAD:tail+kFieldSlots-R212_STRIP_HUB_LEAD];
            for(unsigned lanes=earlier.cut_base_mask;lanes;lanes&=lanes-1U)
                strip_hub_prefetch_rows(earlier.strip_lane[unsigned(__builtin_ctz(lanes))]);
#if P45_NEAR_DIRECT && !R212_SCALAR_BURST
            // Second stage of near rows: their records are cached by now, so fetch the profiles.
            for(unsigned lanes=~earlier.mask&255U;lanes;lanes&=lanes-1U) {
                const auto& work=queries[earlier.base+unsigned(__builtin_ctz(lanes))].work;
                if(!work.periods&&work.ray&&work.defect_detour==kInfiniteDelay)lower_bound_.prefetch_near_profile(work.ray-1U,int(work.edge));
            }
#endif
        }
#endif
        s.counts.prefetch_query_calls+=8;
        if(++s.pending==kFieldSlots)consume_field_tile(s,queries,values,false);
    }
    template<class Query>
    __attribute__((target("avx2")))
    void finish_field_pipeline(FieldPipelineScratch& s,const Query* queries,std::size_t count,std::size_t tail,
                              std::uint64_t direct_rows,std::uint32_t* values,FieldPipelineCounts& out)const {
        if(!count)return;
        // Partial-tail accesses have been prepared normally; hint them before
        // draining the last full tiles, then evaluate them in original order.
        for(std::size_t i=tail;i<count;++i)prefetch(queries[i].work);
        s.counts.prefetch_query_calls+=count-tail;
        while(s.pending)consume_field_tile(s,queries,values,true);
        for(std::size_t i=tail;i<count;++i)values[i]=evaluate(queries[i].work);
        s.counts.tail_rows=count-tail;s.counts.scalar_rows+=count-tail;
        ++out.batches;out.rows+=count;out.direct_rows+=direct_rows;
        out.full_tiles+=s.counts.full_tiles;out.steady_tiles+=s.counts.steady_tiles;out.drain_tiles+=s.counts.drain_tiles;
        out.tail_rows+=s.counts.tail_rows;out.vector_rows+=s.counts.vector_rows;out.scalar_rows+=s.counts.scalar_rows;
        out.escape_rows+=s.counts.escape_rows;out.prefetch_query_calls+=s.counts.prefetch_query_calls;
#if R212_HARD10_BATCH_BASE
        out.cut_base_rows+=s.counts.cut_base_rows;
#endif
    }
public:
    void report_field_pipeline(const FieldPipelineCounts& c,std::size_t distance)const {
        std::cerr<<"[c100-r194] active="<<field_pipeline_active(distance)<<" slots="<<kFieldSlots<<" lanes=8 lead_rows="<<8U*kFieldLeadTiles
                 <<" configured_prefetch_distance="<<distance
                 <<" requested_prefetch_distance="<<distance
                 <<" effective_pipeline_lead_rows="<<(field_pipeline_active(distance)?8U*kFieldLeadTiles:0U)
                 <<" lookahead4="<<C100_FIELD_LOOKAHEAD4<<" field_slot_bytes="<<sizeof(FieldPipelineSlot)
                 <<" field_tile_bytes="<<sizeof(BatchDescriptorFields)
                 <<" scratch_bytes="<<sizeof(FieldPipelineScratch)<<" stream_counter_bytes="<<sizeof(c)<<" kernel_member_bytes_added=0\n";
        std::cerr<<"[c100-r194-consume] batches="<<c.batches<<" rows="<<c.rows<<" full_tiles="<<c.full_tiles
                 <<" steady_tiles="<<c.steady_tiles<<" drain_tiles="<<c.drain_tiles<<" tail_rows="<<c.tail_rows
                 <<" direct_rows="<<c.direct_rows<<" vector_rows="<<c.vector_rows<<" scalar_rows="<<c.scalar_rows
                 <<" escape_rows="<<c.escape_rows<<" prefetch_query_calls="<<c.prefetch_query_calls<<'\n';
#if R212_STRIP_HUB
        report_strip_hub();
#endif
#if R212_BAND_HUB_COUNT
        report_band_hub();
#endif
        std::cerr<<"[hard10-batch-base] active="<<R212_HARD10_BATCH_BASE
                 <<" numeric_family="<<(R212_HARD10_TINY12?"Tiny12_F11_cheapU_research":"F11_max_B0_strong_L")
#if R212_HARD10_BATCH_BASE
                 <<" promoted_rows="<<c.cut_base_rows
#else
                 <<" promoted_rows=0"
#endif
#if R212_HARD10_TINY12
                 <<" legacy43_45_model=0 tiny12_model=1"
#else
                 <<" model=0"
#endif
                 <<" R137=0 Row2=0 same_original_non_gate=1\n";
#if C100_CUT_DEFERRED_VALUES && R212_HARD10_BATCH_BASE
        std::cerr<<"[strongL-deferred] enabled=1 record_bytes="<<sizeof(C100MandatoryCut::PreparedMultiCut)
                 <<" slot_bytes="<<sizeof(FieldPipelineSlot)<<" scratch_bytes="<<sizeof(FieldPipelineScratch)
                 <<" promoted_records="<<c.cut_base_rows<<" endpoint_address_hints_requested="<<2U*c.cut_base_rows
                 <<" original_scalar_lower=1 core_lead_rows=64 hardware_effect_unmeasured=1\n";
#endif
        std::cerr<<"[tiny-fastbase] endpoint_major="<<C100_CUT_ENDPOINT_MAJOR
                 <<" deferred_values="<<C100_CUT_DEFERRED_VALUES<<" cheap_upper_active="<<(R212_HARD10_CHEAP_SPINE_CAP&&!R212_HARD10_TINY12_TARGET_FEATURE)
                 <<" tiny_active="<<R212_HARD10_TINY12<<" legacy43_45_active=0\n";
    }
private:
