// R186 imports R177 ordinary normalization; only the fixed R170 profile enables it.
// Fixed eight-lane ordinary geometry; complete legacy fallback per lane.
private:
    struct BatchPrepareState {
        std::array<int,496> source{},target{};
#if R212_TILE_ARITHMETIC
        struct alignas(16) VerticalLinePrefix {std::uint8_t low[16],high[16],step_at[16],step[16];} vertical_line{};
        alignas(16) std::uint8_t floor_levels[16]{};
        std::uint32_t floor_plan_bit=0;
#else
        std::array<int,2063> ordinary{}; // one bit per cell: inside the device and outside every Block
        std::array<int,550> row_width{}; // R177: width in low8, original Block fee above it
#endif
        bool active=false;
        mutable std::uint64_t batches=0,rows=0,fast_rows=0;
#if C100_BATCH_NORMALIZED
        mutable std::uint64_t normalized_rows=0;
#endif
    } batch_prepare_;
    static_assert(sizeof(int)==4,"R169 AVX2 word width");
    static_assert(sizeof(BatchPrepareState)<=72384,"R169 bounded immutable metadata and counters");

#if C100_BATCH_CORRECTION_PLAN
#include "c100_batch_correction_plan.inc"
#endif
#if C100_BATCH_DESCRIPTOR_SUPPORTED
#include "c100_half_batch_descriptor.inc"
#endif
#if C100_FIELD_PIPELINE
#include "c100_field_pipeline.inc"
#endif

    void initialize_batch_prepare() {
        batch_prepare_.active=row_avx2_&&geo_fast_&&shared_tc_active_;
        // A port word: the Net's deltas in 5 signed bits at the bottom of each half, the class above them and the
        // port itself in what is left. Filled in any case, because the stream's fields carry the port.
        // Maps are already initialized by initialize_fused_ports. Invalid
        // mappings retain a sentinel and take the original false/error path.
        for(unsigned p=0;p<496;++p) {
            int sc=255,tc=511,fdx=0,fdy=0,rdx=0,rdy=0;
            if(batch_prepare_.active) {
                const bool first=target_[p]>=0,last=target_[p]<0;
                sc=source_class_by_port_[p];
                tc=last?peeled_target_class_[p]:target_[p];
                if(sc<0||sc>=208||(first&&!geo_fhas_[p]))sc=255;
                if(tc<0||tc>=288||(last&&!geo_rhas_[p]))tc=511;
                if(first) {fdx=geo_fdx_[p];fdy=geo_fdy_[p];}
                if(last) {rdx=geo_rdx_[p];rdy=geo_rdy_[p];}
                if(std::max({fdx,fdy,rdx,rdy})>15||std::min({fdx,fdy,rdx,rdy})<-16)batch_prepare_.active=false;
            }
            batch_prepare_.source[p]=int((unsigned(fdx)&31U)|(unsigned(sc)<<5U)|((p&7U)<<13U)|((unsigned(fdy)&31U)<<16U)|((p>>3U)<<21U));
            batch_prepare_.target[p]=int((unsigned(rdx)&31U)|(unsigned(tc)<<5U)|((p&3U)<<14U)|((unsigned(rdy)&31U)<<16U)|((p>>2U)<<21U));
        }
        if(batch_prepare_.active) {
            // geo_fast_ binds the exact 120x550 cell map. One bit per cell keeps
            // the eight-lane test inside the first-level cache.
            // One startup certificate: parser-valid raw cells cannot also be
            // inside a Block. This protects the reverse replay without adding
            // another raw-cell gather to every query. A different map falls
            // back completely; do not infer this from the missing-cell count.
            unsigned overlapping_flags=0;
            for(unsigned cell=0;cell<66000U;++cell) {
                const unsigned flags=geo_cell_[cell];
                overlapping_flags|=flags&(flags>>1U)&1U;
#if !R212_TILE_ARITHMETIC
                if((flags&3U)==1U)batch_prepare_.ordinary[cell>>5U]|=int(1U<<(cell&31U));
#endif
            }
            if(overlapping_flags)batch_prepare_.active=false;
#if R212_TILE_ARITHMETIC
            if(!batch_arithmetic_holds())batch_prepare_.active=false;
#else
            for(unsigned y=0;y<550;++y) {
#if C100_BATCH_NORMALIZED
                const unsigned width=geo_hb_width_[y];
                batch_prepare_.row_width[y]=int(width|((width?unsigned(geo_hb_delay_[y]):0U)<<8U));
#else
                batch_prepare_.row_width[y]=geo_hb_width_[y];
#endif
            }
#endif
        }
#if C100_BATCH_DESCRIPTOR_SUPPORTED
        if(batch_prepare_.active)initialize_batch_descriptor();
#if C100_BATCH_CORRECTION_PLAN
        if(batch_prepare_.active)initialize_batch_correction_plan();
        std::cerr<<"[c100-r188] active="<<batch_prepare_.active
                 <<" correction_plan_bytes="<<sizeof(BatchCorrectionPlan)<<" promotion=1 lanes=8\n";
#endif
        std::cerr<<"[c100-r186] active="<<batch_prepare_.active
                 <<" stored_radius=59 stored_columns=119 query_columns=239 far_block_bytes="<<far_block_bytes_
                 <<" coefficient_tokens=1 lanes=8 descriptor_bytes=36 extra_metadata_bytes="<<sizeof(batch_descriptor_offsets_)<<'\n';
#elif C100_BATCH_DESCRIPTOR
        std::cerr<<"[c100-r171] active=0 reason=full_band_required fallback=r169_describe_core\n";
#endif
        std::cerr<<"[c100-r169] active="<<batch_prepare_.active
                 <<" avx2="<<row_avx2_<<" geometry="<<geo_fast_<<" shared_tc="<<shared_tc_active_
                 <<" lanes=8 metadata_payload_bytes=72168 state_bytes="<<sizeof(BatchPrepareState)<<'\n';
#if C100_BATCH_NORMALIZED
        std::cerr<<"[c100-r177] active="<<batch_prepare_.active<<" normalized_continuation=1 tile_bytes=544\n";
#endif
    }

    __attribute__((target("avx2")))
    static __m256i batch_absdiff(__m256i a,__m256i b) {
        return _mm256_sub_epi32(_mm256_max_epu32(a,b),_mm256_min_epu32(a,b));
    }
#if C100_BATCH_NORMALIZED
    __attribute__((target("avx2"),always_inline))
    static inline __m256i batch_normal_net_block_fee(__m256i x,__m256i y,__m256i xx,__m256i yy,__m256i row) {
        // Same predicate as geo_forward/geo_reverse; row delay is0 when no
        // crossable Block exists. Add this before the packed15-bit fee mask.
        const auto spans=_mm256_and_si256(_mm256_cmpeq_epi32(y,yy),_mm256_and_si256(
            _mm256_cmpgt_epi32(_mm256_set1_epi32(90),_mm256_min_epi32(x,xx)),
            _mm256_cmpgt_epi32(_mm256_max_epi32(x,xx),_mm256_set1_epi32(75))));
        return _mm256_and_si256(spans,_mm256_srli_epi32(row,8));
    }
#endif
#if !R212_TILE_ARITHMETIC
    __attribute__((target("avx2")))
    __m256i batch_cell_ordinary(__m256i x,__m256i y)const {
        // Clamp only the speculative load address. The original coordinates
        // still pass a separate bounds mask before any lane can be accepted.
        const auto zero=_mm256_setzero_si256();
        x=_mm256_max_epi32(zero,_mm256_min_epi32(x,_mm256_set1_epi32(119)));
        y=_mm256_max_epi32(zero,_mm256_min_epi32(y,_mm256_set1_epi32(549)));
        const auto cell=_mm256_add_epi32(_mm256_mullo_epi32(y,_mm256_set1_epi32(120)),x);
        const auto words=_mm256_i32gather_epi32(batch_prepare_.ordinary.data(),_mm256_srli_epi32(cell,5),4);
        const auto bit=_mm256_sllv_epi32(_mm256_set1_epi32(1),_mm256_and_si256(cell,_mm256_set1_epi32(31)));
        return _mm256_cmpeq_epi32(_mm256_and_si256(words,bit),bit);
    }
#endif

public:
    [[nodiscard]] bool batch_prepare_active()const {return batch_prepare_.active;}
    // One batch's raw endpoints by field: the parser writes them and eight rows load as one vector.
    struct BatchRows {const int* source,*source_word,*target,*target_word;};
    [[nodiscard]] const int* batch_source_words()const {return batch_prepare_.source.data();}
    [[nodiscard]] const int* batch_target_words()const {return batch_prepare_.target.data();}
    [[nodiscard]] static EndpointFacts batch_facts(const Architecture& a,int cell_word,unsigned port) {
        const unsigned x=unsigned(cell_word)&65535U,y=unsigned(cell_word)>>16U;
        // The row decoder leaves this to the rows that read tables with their raw cell.
        if(x>=a.width()||y>=a.height())throw std::runtime_error("input row outside the device");
        const std::size_t cell=std::size_t(y)*a.width()+x;
        return {cell,static_cast<std::uint32_t>(cell*a.port_count()+port),int(x),int(y),static_cast<std::uint16_t>(port)};
    }
    [[nodiscard]] static EndpointFacts batch_source_facts(const Architecture& a,const BatchRows& rows,std::size_t i) {
        const unsigned word=unsigned(rows.source_word[i]);
        return batch_facts(a,rows.source[i],((word>>13U)&7U)|((word>>21U)<<3U));
    }
    [[nodiscard]] static EndpointFacts batch_target_facts(const Architecture& a,const BatchRows& rows,std::size_t i) {
        const unsigned word=unsigned(rows.target_word[i]);
        return batch_facts(a,rows.target[i],((word>>14U)&3U)|((word>>21U)<<2U));
    }

#if R212_BAND_HUB
#include "c100_band_hub.inc"
#endif
#if R212_SCALAR_BURST
    // The rows the vector path cannot publish, together after the tiles. One such row between vector
    // tiles finds the code, the predictors and its tables cold, at several times the cost of a group.
    template<class Query>
    __attribute__((target("avx2")))
    bool run_scalar_rows(const Architecture& a,Query* queries,const BatchRows& rows,const std::uint32_t* ids,std::size_t count,std::uint32_t* values)const {
        constexpr std::size_t kChunk=32;
#if R212_INNER_FLOOR
        InnerFloorRow floors[kChunk];
#endif
        for(std::size_t first=0;first<count;first+=kChunk) {
            const std::size_t last=std::min(count,first+kChunk);
            for(std::size_t i=first;i<last;++i) {
                const auto id=ids[i];
                auto& work=queries[id].work;
                if(!prepare_geometry_endpoints(a,batch_source_facts(a,rows,id),batch_target_facts(a,rows,id),work))return false;
                prefetch(work);
#if R212_INNER_FLOOR
                floors[i-first]=inner_floor_last_;
                inner_floor_prefetch(floors[i-first]);
#endif
            }
#if P45_NEAR_DIRECT
            for(std::size_t i=first;i<last;++i) {
                const auto& work=queries[ids[i]].work;
                if(!work.periods&&work.ray&&work.defect_detour==kInfiniteDelay)lower_bound_.prefetch_near_profile(work.ray-1U,int(work.edge));
            }
#endif
#if R212_INNER_FLOOR
            for(std::size_t i=first;i<last;++i)values[ids[i]]=inner_floor_apply(floors[i-first],evaluate(queries[ids[i]].work));
#else
            for(std::size_t i=first;i<last;++i)values[ids[i]]=evaluate(queries[ids[i]].work);
#endif
        }
        return true;
    }
#endif
#if C100_FIELD_PIPELINE
    template<bool Pipeline,class Query>
    __attribute__((target("avx2")))
    bool prepare_geometry_batch_impl(const Architecture& a,Query* queries,const BatchRows& rows,std::size_t count,
                                    std::uint32_t* delays,FieldPipelineCounts* pipe_counts,
                                    [[maybe_unused]] std::uint32_t* scalar_ids)const {
        std::conditional_t<Pipeline,FieldPipelineScratch,FieldPipelineEmpty> pipeline;
        if constexpr(Pipeline) {if(count)initialize_field_pipeline(pipeline);}
#else
    template<class Query>
    __attribute__((target("avx2")))
    bool prepare_geometry_batch(const Architecture& a,Query* queries,std::size_t count)const {
#endif
        // The stream calls this only after one batch-level runtime AVX2 check.
        // Parser-owned EndpointFacts guarantee legal raw cells/ports. Original
        // facts remain untouched: scratch is 8 rows, not another whole batch.
        struct alignas(32) Tile {int sx[8],sy[8],tx[8],ty[8],sc[8],tc[8];
#if !C100_BATCH_DESCRIPTOR_SUPPORTED || C100_BATCH_NORMALIZED
            int add[8],line[8];
#endif
        } tile;
#if C100_BATCH_DESCRIPTOR_SUPPORTED
#if C100_FIELD_PIPELINE
        using Descriptor=std::conditional_t<Pipeline,BatchDescriptorFields,BatchDescriptorTile>;
        std::conditional_t<Pipeline,FieldPipelineEmpty,BatchDescriptorTile> legacy_descriptors;
#if R212_HARD10_BATCH_BASE
        static_assert(sizeof(pipeline)+sizeof(Tile)+sizeof(legacy_descriptors)+8*sizeof(TargetLocalLinePlan)+sizeof(C100NearWinnerState::C0Geometry)<=
            (Pipeline?4704U+(C100_CUT_DEFERRED_VALUES?864U:0U)+
                (R212_HARD10_CHEAP_SPINE_CAP?(R212_HARD10_TINY12_TARGET_CAP?9U*(R212_HARD10_TINY12_TARGET_FEATURE?320U:352U):R212_HARD10_FULL_ROW2_UNARY?9U*full_row2_slot_bytes:(R212_HARD10_LAZY_CHEAP_U?1440U:288U)):0U)+(R212_HARD10_TINY12?1152U:0U)+(R212_HARD10_TINY12_FULL_CAP?9U*32U:0U):4384U),
            "delayed K0 plus optional true upper and Tiny12 current-query carry");
#else
        static_assert(sizeof(pipeline)+sizeof(Tile)+sizeof(legacy_descriptors)+8*sizeof(TargetLocalLinePlan)+sizeof(C100NearWinnerState::C0Geometry)<=4384,"TargetLocalNoop explicit producer/ring/plan/trace payload");
#endif
#else
        BatchDescriptorTile descriptors;
#endif
#if C100_BATCH_NORMALIZED
#if C100_FIELD_PIPELINE
        static_assert(sizeof(Tile)+sizeof(Descriptor)==(Pipeline?512U:544U),"R194 original geometry plus selected descriptor tile");
#else
        static_assert(sizeof(Tile)+sizeof(descriptors)==544,"R177 fixed tile payload");
#endif
#else
        static_assert(sizeof(Tile)+sizeof(descriptors)==480,"R171 fixed tile payload");
#endif
#else
        static_assert(sizeof(Tile)==256,"R169 fixed tile payload");
#endif
        const auto zero=_mm256_setzero_si256(),one=_mm256_set1_epi32(1),all=_mm256_set1_epi32(-1);
#if R212_TILE_ARITHMETIC
        const auto line_table=[](const std::uint8_t* bytes){
            return _mm256_broadcastsi128_si256(_mm_load_si128(reinterpret_cast<const __m128i*>(bytes)));
        };
        const auto line_low=line_table(batch_prepare_.vertical_line.low),line_high=line_table(batch_prepare_.vertical_line.high);
        const auto line_step_at=line_table(batch_prepare_.vertical_line.step_at),line_step=line_table(batch_prepare_.vertical_line.step);
#endif
        std::uint64_t fast=0;
#if C100_BATCH_CORRECTION_PLAN
        std::uint64_t upgraded=0;
#endif
#if C100_BATCH_NORMALIZED
        std::uint64_t normalized=0;
#endif
#if R212_SCALAR_BURST
        std::size_t scalar_count=0;
#endif
#if R212_BAND_HUB
        std::size_t band_count=0;
        std::uint32_t* const band_ids=scalar_ids+count+8U;   // The buffer has room for both.
#endif
        std::size_t base=0;
        for(;base+8<=count;base+=8) {
#if C100_FIELD_PIPELINE
            auto& descriptors=[&]() -> Descriptor& {
                if constexpr(Pipeline)return field_producer(pipeline);
                else return legacy_descriptors;
            }();
#endif
            // A cell word has x in the low half of a lane and y in the high half. Below, the same values by
            // coordinate have the source in the low half and the target in the high half.
            const auto s=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(rows.source+base));
            const auto t=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(rows.target+base));
            const auto sm=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(rows.source_word+base));
            const auto tm=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(rows.target_word+base));
            const auto sc=_mm256_and_si256(_mm256_srli_epi32(sm,5),_mm256_set1_epi32(255));
            const auto tc=_mm256_and_si256(_mm256_srli_epi32(tm,5),_mm256_set1_epi32(511));
            const auto last_net=_mm256_srai_epi16(_mm256_slli_epi16(tm,11),11);
            const auto ns=_mm256_add_epi16(s,_mm256_srai_epi16(_mm256_slli_epi16(sm,11),11));
            const auto nt=_mm256_sub_epi16(t,last_net);
            const auto rx=_mm256_blend_epi16(s,_mm256_slli_epi32(t,16),0xaa);
            const auto ry=_mm256_blend_epi16(_mm256_srli_epi32(s,16),t,0xaa);
            const auto nx=_mm256_blend_epi16(ns,_mm256_slli_epi32(nt,16),0xaa);
            const auto ny=_mm256_blend_epi16(_mm256_srli_epi32(ns,16),nt,0xaa);

            auto eligible=_mm256_and_si256(_mm256_cmpgt_epi32(_mm256_set1_epi32(208),sc),
                                           _mm256_cmpgt_epi32(_mm256_set1_epi32(288),tc));
            // Same exterior side for all four coordinates: no Net Block fee,
            // mandatory-cut eligible() is negative; R137's column_mask is 0.
            // load_defect() binds every horizontal-crossable Block to 76..89;
            // R137 loads only horizontal-crossable, vertically blocked Blocks.
            const auto same_side=_mm256_or_si256(
                _mm256_cmpeq_epi32(_mm256_and_si256(_mm256_cmpgt_epi16(_mm256_set1_epi16(76),rx),_mm256_cmpgt_epi16(_mm256_set1_epi16(76),nx)),all),
                _mm256_cmpeq_epi32(_mm256_and_si256(_mm256_cmpgt_epi16(rx,_mm256_set1_epi16(89)),_mm256_cmpgt_epi16(nx,_mm256_set1_epi16(89))),all));
            // A coordinate outside the device fails its own half, so what the rest computes from such a
            // lane is never used.
            const auto per25=_mm256_mulhi_epu16(ny,_mm256_set1_epi16(2622));
            const auto per50=_mm256_srli_epi16(per25,1);
            const auto row_band=_mm256_cmpeq_epi16(_mm256_and_si256(per50,_mm256_set1_epi16(1)),_mm256_setzero_si256());
            const auto column_low=_mm256_cmpgt_epi16(_mm256_set1_epi16(76),nx);
            const auto column_high=_mm256_cmpgt_epi16(nx,_mm256_set1_epi16(89));
            const auto column_mid=_mm256_cmpeq_epi16(_mm256_or_si256(column_low,column_high),_mm256_setzero_si256());
            const auto in_device=_mm256_and_si256(_mm256_cmpeq_epi16(_mm256_min_epu16(nx,_mm256_set1_epi16(119)),nx),
                                                  _mm256_cmpeq_epi16(_mm256_min_epu16(ny,_mm256_set1_epi16(549)),ny));
            const auto in_block=_mm256_or_si256(_mm256_and_si256(column_mid,row_band),
                _mm256_and_si256(_mm256_cmpgt_epi16(_mm256_set1_epi16(16),nx),_mm256_cmpgt_epi16(_mm256_set1_epi16(2),per50)));
            eligible=_mm256_and_si256(eligible,_mm256_cmpeq_epi32(_mm256_andnot_si256(in_block,in_device),all));
            // These are the exact original gates, not a path/Net-count bound:
            // raw_near = abs(raw dx)<=1 && abs(raw dy)<=1 (P45); R139's first
            // should_recompose return rejects normalized |dx| or |dy|>kRadius.
            // The latter also excludes dx==dy==0 (short_arc_certificate).
            const auto d=_mm256_sub_epi16(nt,ns);
            eligible=_mm256_andnot_si256(_mm256_cmpeq_epi32(_mm256_cmpgt_epi16(_mm256_abs_epi16(_mm256_sub_epi16(s,t)),_mm256_set1_epi16(1)),zero),eligible);
            eligible=_mm256_andnot_si256(_mm256_cmpeq_epi32(_mm256_cmpgt_epi16(_mm256_abs_epi16(d),_mm256_set1_epi16(C100NearWinnerState::kRadius)),zero),eligible);
            // Conservatively reject either possible whole-path single Net
            // without speculating about its port equality or return ordering.
            eligible=_mm256_andnot_si256(_mm256_or_si256(_mm256_cmpeq_epi32(ns,t),_mm256_cmpeq_epi32(nt,s)),eligible);
            // geo_reverse's second attempt starts at T-delta-sign(dx)*width.
            // Its first landing is T-sign(dx)*width. Outside 76..89 it cannot
            // jump across a crossable Block to T. A hole/out-of-bounds attempt
            // fails; an ordinary landing differs from T. Ambiguity falls back.
            // Only a horizontal Net has this attempt, and then ty is the normalized row.
            const auto landing=_mm256_sub_epi16(t,_mm256_sign_epi16(_mm256_set1_epi32(14),last_net));
            const auto in_corridor=_mm256_and_si256(_mm256_cmpgt_epi16(landing,_mm256_set1_epi16(75)),_mm256_cmpgt_epi16(_mm256_set1_epi16(90),landing));
            const auto possible_second=_mm256_and_si256(_mm256_srai_epi32(row_band,16),
                _mm256_cmpeq_epi32(_mm256_cmpeq_epi16(last_net,zero),_mm256_set1_epi32(int(0xffff0000U))));
            eligible=_mm256_andnot_si256(_mm256_and_si256(possible_second,_mm256_srai_epi32(_mm256_slli_epi32(in_corridor,16),16)),eligible);
#if C100_BATCH_NORMALIZED
            // The same-side subset is the original direct-descriptor domain.
            // R188 may additionally describe proven ordinary correction rows.
            const auto load_eligible=eligible;
            eligible=_mm256_and_si256(eligible,same_side);
#else
            const auto load_eligible=eligible;
#endif
#if C100_BATCH_CORRECTION_PLAN
            auto block_base=_mm256_set1_epi32(int(kNoBlock));
            const auto extra=_mm256_andnot_si256(same_side,load_eligible);
            // Keep the ORIGINAL mask: promoted long-Net endpoints still owe
            // the real Net Block fee even if no scalar continuation remains.
            const unsigned net_fee_mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(extra)));
            auto promoted=zero;
#if R212_HARD10_BATCH_BASE
            unsigned cut_base_mask=0;
#if R212_TILE_ARITHMETIC
            auto skip_lanes=zero;
            auto pocket=zero;
            if(net_fee_mask)promoted=batch_promote_arithmetic(nx,column_low,column_high,column_mid,per25,per50,row_band,
                                                              extra,block_base,Pipeline,cut_base_mask,skip_lanes,d,sc,tc,pocket);
#elif R212_G_STAY
            auto skip_lanes=zero;
            if(net_fee_mask)promoted=batch_promote_corrections(nsx,nsy,ntx,nty,extra,block_base,Pipeline,cut_base_mask,skip_lanes);
#else
            if(net_fee_mask)promoted=batch_promote_corrections(nsx,nsy,ntx,nty,extra,block_base,Pipeline,cut_base_mask);
#endif
#else
            if(net_fee_mask)promoted=batch_promote_corrections(nsx,nsy,ntx,nty,extra,block_base);
#endif
            const unsigned upgrade_mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(promoted)));
            eligible=_mm256_or_si256(eligible,promoted);
#endif
            unsigned mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(eligible)));
#if C100_BATCH_NORMALIZED
#if R212_TARGET_DONOR_BATCH_REPAIR
            // Only lanes which would otherwise publish an ordinary descriptor
            // need an early TargetLocal/Line decision. Existing normalized/scalar
            // fallbacks decide only after the original last-stage boundary.
            std::array<TargetLocalLinePlan,8> target_plans; // Read only under repair_mask.
            const auto span_x=_mm256_set1_epi32(int(std::min(near_winner_state_.local_span_x(),C100LocalProposalOrder::kX)));
            const auto span_y=_mm256_set1_epi32(int(std::min(near_winner_state_.local_span_y(),C100LocalProposalOrder::kY)));
            const auto beyond=_mm256_or_si256(
                _mm256_cmpgt_epi32(_mm256_abs_epi32(_mm256_sub_epi32(ntx,nsx)),span_x),
                _mm256_cmpgt_epi32(_mm256_abs_epi32(_mm256_sub_epi32(nty,nsy)),span_y));
            const unsigned plan_mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_andnot_si256(beyond,eligible))));
            unsigned repair_mask=0;
            if(plan_mask){
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.sx),nsx);
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.sy),nsy);
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.tx),ntx);
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.ty),nty);
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.sc),sc);
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.tc),tc);
                const unsigned same_side_mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(same_side)));
                for(unsigned j=0;j<8;++j)if(plan_mask&(1U<<j)){
                    const auto p=target_local_line_plan(a,unsigned(tile.sc[j]),unsigned(tile.tc[j]),
                        tile.sx[j],tile.sy[j],tile.tx[j],tile.ty[j],true);
                    if(p.kind==1)++target_local_line_counts_.batch_local_plans;
                    // Only original direct-vector same-side lanes. Promoted,
                    // scalar and kind2 lanes retain the entire parent route.
                    if(p.kind==1 && (same_side_mask&(1U<<j))){
                        C100NearWinnerState::C0Geometry geometry; // Written only for enabled positive trace.
                        if(near_winner_state_.local_noop_certificate(unsigned(tile.tc[j]),
                            tile.sx[j],tile.sy[j],tile.tx[j],tile.ty[j],in_[unsigned(tile.tc[j])],p.proposal,
                            [&](int x,int y,int xx,int yy){return a.line_crossing_delay(x,y,xx,yy);},
                            target_local_line_trace_?&geometry:nullptr)){
                            ++target_local_line_counts_.local_certified;
                            const auto& q=queries[base+j];
                            trace_target_local_noop(a,q.source,q.target,p.proposal,
                                tile.sx[j],tile.sy[j],tile.tx[j],tile.ty[j],geometry);
                            continue; // Keep original eligible/mask; P has not been evaluated.
                        }
                    }
                    if(p.needed()){target_plans[j]=p;repair_mask|=1U<<j;}
                }
            }
            if(repair_mask){
                target_local_line_counts_.batch_redirected+=unsigned(__builtin_popcount(repair_mask));
                mask&=~repair_mask;
                const auto lane_bits=_mm256_setr_epi32(1,2,4,8,16,32,64,128);
                eligible=_mm256_cmpeq_epi32(_mm256_and_si256(lane_bits,_mm256_set1_epi32(int(mask))),lane_bits);
            }
#endif // R212_TARGET_DONOR_BATCH_REPAIR
            // Preserve original load_eligible and net_fee_mask. No P has been
            // computed for redirected lanes, and nonrepair vector P is unchanged.
#if R212_STRIP_HUB
            // Strip hub lanes need no core read: they leave the descriptor path here.
            cut_base_mask&=mask;
            if(cut_base_mask) {
                mask&=~cut_base_mask;
                const auto lane_bits=_mm256_setr_epi32(1,2,4,8,16,32,64,128);
                eligible=_mm256_cmpeq_epi32(_mm256_and_si256(lane_bits,_mm256_set1_epi32(int(mask))),lane_bits);
            }
            const unsigned normalized_mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(load_eligible)))&~mask&~cut_base_mask;
            if(mask|normalized_mask|cut_base_mask) {
#else
            const unsigned normalized_mask=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(load_eligible)))&~mask;
#if R212_HARD10_BATCH_BASE
            cut_base_mask&=mask; // A later existing redirect keeps scalar semantics.
#endif
            if(mask|normalized_mask) {
#endif
#else
            if(mask) {
#endif
#if R212_TILE_ARITHMETIC
                // Each Line prefix is computed on both endpoints at once. The vertical one comes from the group
                // of 8 columns, the horizontal one follows y/50. Nets are axis-aligned, so each end pays on one
                // axis and the other term is zero: no choice between them.
                const auto vline=[&](__m256i columns){
                    const auto group=_mm256_or_si256(_mm256_srli_epi16(columns,3),_mm256_set1_epi16(short(0x8000)));
                    const auto start=_mm256_or_si256(_mm256_shuffle_epi8(line_low,group),_mm256_slli_epi16(_mm256_shuffle_epi8(line_high,group),8));
                    const auto within=_mm256_and_si256(columns,_mm256_set1_epi16(7));
                    return _mm256_add_epi16(start,_mm256_and_si256(_mm256_shuffle_epi8(line_step,group),
                        _mm256_cmpgt_epi16(_mm256_add_epi16(within,_mm256_set1_epi16(1)),_mm256_shuffle_epi8(line_step_at,group))));
                };
                const auto hline=[](__m256i rows){
                    return _mm256_slli_epi16(_mm256_srli_epi16(_mm256_add_epi16(rows,_mm256_set1_epi16(1)),1),3);
                };
                const auto vn=vline(nx),hn=hline(per50);
                auto fees=_mm256_madd_epi16(_mm256_add_epi16(_mm256_abs_epi16(_mm256_sub_epi16(vline(rx),vn)),
                    _mm256_abs_epi16(_mm256_sub_epi16(hline(_mm256_mulhi_epu16(ry,_mm256_set1_epi16(1311))),hn))),_mm256_set1_epi16(1));
                if(net_fee_mask) {
                    // A Net along a Block's row across its columns pays that Block's fee.
                    const auto spans=_mm256_and_si256(_mm256_and_si256(_mm256_cmpeq_epi16(ry,ny),row_band),_mm256_and_si256(
                        _mm256_cmpgt_epi16(_mm256_set1_epi16(90),_mm256_min_epi16(rx,nx)),
                        _mm256_cmpgt_epi16(_mm256_max_epi16(rx,nx),_mm256_set1_epi16(75))));
                    fees=_mm256_add_epi32(fees,_mm256_madd_epi16(_mm256_and_si256(spans,_mm256_set1_epi16(292)),_mm256_set1_epi16(1)));
                }
                // Bounded far below any sentinel by the startup certificate.
                const auto source_less_target=_mm256_set1_epi32(int(0xffff0001U));
                const auto line=_mm256_add_epi32(_mm256_abs_epi32(_mm256_madd_epi16(vn,source_less_target)),
                                                 _mm256_abs_epi32(_mm256_madd_epi16(hn,source_less_target)));
#else
                // Mask rejected coordinates to zero before prefix gathers; all
                // loads are within actual arrays even for mixed valid/invalid
                // lanes. Accepted coordinates are unchanged by this masking.
                const auto csx=_mm256_and_si256(nsx,load_eligible),csy=_mm256_and_si256(nsy,load_eligible);
                const auto ctx=_mm256_and_si256(ntx,load_eligible),cty=_mm256_and_si256(nty,load_eligible);
                const auto* vp=reinterpret_cast<const int*>(geo_vpre());
                const auto* hp=reinterpret_cast<const int*>(geo_hpre());
                const auto vns=_mm256_i32gather_epi32(vp,csx,4),hns=_mm256_i32gather_epi32(hp,csy,4);
                const auto vnt=_mm256_i32gather_epi32(vp,ctx,4),hnt=_mm256_i32gather_epi32(hp,cty,4);
                // geo_fast_ certifies every Net is axis-aligned. The unchanged
                // axis has exactly zero Line fee on each load_eligible lane.
                // Both-zero canonical endpoints select y and still pay zero.
                const auto first_y=_mm256_cmpeq_epi32(fdx,zero),last_y=_mm256_cmpeq_epi32(rdx,zero);
                const auto hbase=_mm256_set1_epi32(int(kGeoHorizontalPrefix));
                const auto first_index=_mm256_blendv_epi8(sx,_mm256_add_epi32(sy,hbase),first_y);
                const auto last_index=_mm256_blendv_epi8(tx,_mm256_add_epi32(ty,hbase),last_y);
                const auto first_raw=_mm256_i32gather_epi32(vp,first_index,4);
                const auto last_raw=_mm256_i32gather_epi32(vp,last_index,4);
                // Preserve the original packed word's (fee<<17)>>17 semantics.
                const auto fee_mask=_mm256_set1_epi32(32767);
                auto first_fee=batch_absdiff(first_raw,_mm256_blendv_epi8(vns,hns,first_y));
                auto last_fee=batch_absdiff(last_raw,_mm256_blendv_epi8(vnt,hnt,last_y));
#if C100_BATCH_NORMALIZED
                if(
#if C100_BATCH_CORRECTION_PLAN
                    net_fee_mask
#else
                    normalized_mask
#endif
                    ) {
                    const auto source_row=_mm256_i32gather_epi32(batch_prepare_.row_width.data(),sy,4);
                    first_fee=_mm256_add_epi32(first_fee,batch_normal_net_block_fee(sx,sy,csx,csy,source_row));
                    last_fee=_mm256_add_epi32(last_fee,batch_normal_net_block_fee(tx,ty,ctx,cty,target_row));
                }
#endif
                const auto first=_mm256_and_si256(first_fee,fee_mask);
                const auto last=_mm256_and_si256(last_fee,fee_mask);
                const auto line=_mm256_add_epi32(batch_absdiff(vns,vnt),batch_absdiff(hns,hnt));
                const auto fees=_mm256_add_epi32(first,last);
#endif
#if C100_BATCH_DESCRIPTOR_SUPPORTED
                if(mask)batch_describe8
#if C100_FIELD_PIPELINE
                    <Pipeline>
#endif
#if R212_G_STAY
                    // A skip Net removes the 14 Block columns and pays its fee.
                    (sc,tc,_mm256_srai_epi32(_mm256_slli_epi32(_mm256_sub_epi16(d,_mm256_and_si256(skip_lanes,_mm256_sign_epi16(_mm256_set1_epi32(14),d))),16),16),
                    _mm256_srai_epi32(d,16),
#if R212_TILE_ARITHMETIC
                    _mm256_add_epi32(_mm256_add_epi32(fees,pocket),_mm256_add_epi32(line,_mm256_and_si256(skip_lanes,_mm256_set1_epi32(292)))),eligible,descriptors
#else
                    batch_finite_add(fees,_mm256_add_epi32(line,_mm256_and_si256(skip_lanes,_mm256_set1_epi32(292)))),eligible,descriptors
#endif
#else
                    (sc,tc,_mm256_sub_epi32(ntx,nsx),_mm256_sub_epi32(nty,nsy),
                    batch_finite_add(fees,line),eligible,descriptors
#endif
#if C100_BATCH_CORRECTION_PLAN
                    ,block_base
#endif
#if R212_INNER_FLOOR
                    ,ns,skip_lanes
#endif
                    );
#endif
#if C100_BATCH_NORMALIZED
                if(normalized_mask
#if R212_HARD10_BATCH_BASE
                   ||cut_base_mask
#endif
                   ) {
#endif
#if !C100_BATCH_DESCRIPTOR_SUPPORTED || C100_BATCH_NORMALIZED
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.sx),_mm256_srai_epi32(_mm256_slli_epi32(ns,16),16));
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.sy),_mm256_srai_epi32(ns,16));
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.tx),_mm256_srai_epi32(_mm256_slli_epi32(nt,16),16));
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.ty),_mm256_srai_epi32(nt,16));
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.sc),sc);
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.tc),tc);
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.add),fees);
                _mm256_store_si256(reinterpret_cast<__m256i*>(tile.line),line);
#endif
#if C100_BATCH_NORMALIZED
                }
#endif
            }
#if R212_HARD10_BATCH_BASE
            if constexpr(Pipeline) {
                auto& carry=field_cut_producer(pipeline);
                carry.cut_base_mask=cut_base_mask;
                for(unsigned lanes=cut_base_mask;lanes;lanes&=lanes-1U) {
                    const unsigned j=unsigned(__builtin_ctz(lanes));
#if R212_STRIP_HUB
                    carry.strip_lane[j]=strip_hub_prepare(unsigned(tile.sc[j]),unsigned(tile.tc[j]),tile.sx[j],tile.sy[j],
                        tile.tx[j],tile.ty[j],unsigned(tile.add[j])+unsigned(tile.line[j]));
#else
                    const auto& q=queries[base+j];
                    const unsigned tp=target_[q.target.port]<0?final_source_port_[q.target.port]:q.target.port;
#if C100_CUT_DEFERRED_VALUES
                    const auto access=mandatory_cut_.prepare_multi_cut(
                        unsigned(tile.sy[j])*120U+unsigned(tile.sx[j]),source_[unsigned(tile.sc[j])],
                        unsigned(tile.ty[j])*120U+unsigned(tile.tx[j]),tp,unsigned(tile.add[j]));
                    const unsigned cuts=unsigned(__builtin_popcount(access.mask));
                    if(cuts<1 || cuts>4)
                        throw std::runtime_error("hard10 promoted lane must have a real certified cut");
                    carry.cut_access[j]=access;
                    mandatory_cut_.prefetch_multi_cut(carry.cut_access[j]);
                    // F is itself a certified floor. Do not read strong L here:
                    // true U is uncensored; full U>=L validation is at consume.
                    [[maybe_unused]] const std::uint32_t producer_floor=unsigned(tile.add[j]);
#else
                    const auto bound=mandatory_cut_.multi_lower(
                        unsigned(tile.sy[j])*120U+unsigned(tile.sx[j]),source_[unsigned(tile.sc[j])],
                        unsigned(tile.ty[j])*120U+unsigned(tile.tx[j]),tp,unsigned(tile.add[j]));
                    if(bound.count<1 || bound.count>4)
                        throw std::runtime_error("hard10 promoted lane must have a real certified cut");
                    // all_cut_lower also holds the original single-cut value;
                    // has_lower intentionally stays false for that API case.
                    carry.cut_floor[j]=bound.all_cut_lower;
                    const unsigned cuts=bound.count;
                    [[maybe_unused]] const std::uint32_t producer_floor=bound.all_cut_lower;
#endif
#if R212_HARD10_CHEAP_SPINE_CAP
                    if(!fast43_runtime_)throw std::runtime_error("cheap cap requires the existing physical Capsule owner");
#if R212_HARD10_TINY12_TARGET_CAP
#if R212_HARD10_TINY12_TARGET_FEATURE
                    carry.cut_target[j]=fast43_runtime_->prepare_target_for_features({
                        unsigned(tile.sy[j])*120U+unsigned(tile.sx[j]),source_[unsigned(tile.sc[j])],
                        unsigned(tile.ty[j])*120U+unsigned(tile.tx[j]),tp,unsigned(tile.add[j])},producer_floor,base+j);
#else
                    carry.cut_target[j]=fast43_runtime_->prepare_target_with_cheap({
                        unsigned(tile.sy[j])*120U+unsigned(tile.sx[j]),source_[unsigned(tile.sc[j])],
                        unsigned(tile.ty[j])*120U+unsigned(tile.tx[j]),tp,unsigned(tile.add[j])},producer_floor,carry.cut_upper[j],base+j);
#endif
#elif R212_HARD10_FULL_ROW2_UNARY
                    carry.cut_full_row2[j]=fast43_runtime_->prepare_full_row2({
                        unsigned(tile.sy[j])*120U+unsigned(tile.sx[j]),source_[unsigned(tile.sc[j])],
                        unsigned(tile.ty[j])*120U+unsigned(tile.tx[j]),tp,unsigned(tile.add[j])});
#if R212_HARD10_TINY12_FULL_CAP
                    // Preserve the frozen Tiny feature's exact original family.
                    // The full Prepared descriptor is only for the later cap.
                    carry.cut_upper[j]=fast43_runtime_->cheap_upper(
                        unsigned(tile.sy[j])*120U+unsigned(tile.sx[j]),source_[unsigned(tile.sc[j])],
                        unsigned(tile.ty[j])*120U+unsigned(tile.tx[j]),tp,unsigned(tile.add[j]),producer_floor);
#endif
#elif R212_HARD10_LAZY_CHEAP_U
                    carry.cut_upper_args[j]={
                        unsigned(tile.sy[j])*120U+unsigned(tile.sx[j]),source_[unsigned(tile.sc[j])],
                        unsigned(tile.ty[j])*120U+unsigned(tile.tx[j]),tp,unsigned(tile.add[j])};
#else
                    carry.cut_upper[j]=fast43_runtime_->cheap_upper(
                        unsigned(tile.sy[j])*120U+unsigned(tile.sx[j]),source_[unsigned(tile.sc[j])],
                        unsigned(tile.ty[j])*120U+unsigned(tile.tx[j]),tp,unsigned(tile.add[j]),producer_floor);
#endif
#if R212_HARD10_TINY12
#if R212_HARD10_TINY12_TARGET_FEATURE
                    carry.tiny_geometry[j]=fast43_runtime_->tiny_known_geometry(source_[unsigned(tile.sc[j])],tp,
                        tile.sx[j],tile.sy[j],tile.tx[j],tile.ty[j],cuts);
#else
                    carry.tiny_geometry[j]=fast43_runtime_->tiny_geometry(source_[unsigned(tile.sc[j])],tp,
                        tile.sx[j],tile.sy[j],tile.tx[j],tile.ty[j],cuts,carry.cut_upper[j]);
#endif
#endif
#endif
#endif // R212_STRIP_HUB
                }
            }
#endif
#if R212_SCALAR_BURST
            if constexpr(Pipeline) {
                // Their row numbers, without a branch per tile.
                const unsigned later=~(mask|normalized_mask|cut_base_mask)&255U;
                const auto lanes=_pext_u64(0x0706050403020100ULL,_pdep_u64(later,0x0101010101010101ULL)*255U);
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(scalar_ids+scalar_count),_mm256_add_epi32(
                    _mm256_cvtepu8_epi32(_mm_cvtsi64_si128(static_cast<long long>(lanes))),_mm256_set1_epi32(int(base))));
                scalar_count+=unsigned(__builtin_popcount(later));
#if R212_BAND_HUB
                const unsigned band=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(skip_lanes)));
                const auto band_lanes=_pext_u64(0x0706050403020100ULL,_pdep_u64(band,0x0101010101010101ULL)*255U);
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(band_ids+band_count),_mm256_add_epi32(
                    _mm256_cvtepu8_epi32(_mm_cvtsi64_si128(static_cast<long long>(band_lanes))),_mm256_set1_epi32(int(base))));
                band_count+=unsigned(__builtin_popcount(band));
#endif
            }
#endif
            // On the pipeline path a published lane needs nothing here.
#if C100_FIELD_PIPELINE
#if R212_SCALAR_BURST
            for(unsigned lanes=Pipeline?normalized_mask:255U;lanes;lanes&=lanes-1U) {
#else
            for(unsigned lanes=Pipeline?(~mask&255U):255U;lanes;lanes&=lanes-1U) {
#endif
                const unsigned j=unsigned(__builtin_ctz(lanes));
#else
            for(unsigned j=0;j<8;++j) {
#endif
                auto& q=queries[base+j];
#if R212_STRIP_HUB
                if(cut_base_mask&(1U<<j)) {q.work=PreparedAccess{};continue;} // Final value comes from the field consumer.
#endif
                if(mask&(1U<<j)) {
#if C100_BATCH_DESCRIPTOR_SUPPORTED
#if C100_FIELD_PIPELINE
                    if constexpr(!Pipeline) {
#endif
                    // All 36 bytes are defined, including lower=0 and the
                    // original band/FAR sentinels. Preserve lane/fallback order.
                    _mm256_storeu_si256(reinterpret_cast<__m256i*>(&q.work),descriptors.row[j]);
                    q.work.block=descriptors.block[j];
#if C100_FIELD_PIPELINE
                    }
#endif
#else
                    const int dx=tile.tx[j]-tile.sx[j],dy=tile.ty[j]-tile.sy[j];
                    q.work=PreparedAccess{};
                    describe_core(unsigned(tile.sc[j]),unsigned(tile.tc[j]),dx,dy,q.work);
                    q.work.additive_or_value=finite_delay_sum(unsigned(tile.add[j]),unsigned(tile.line[j]));
                    // Exact prepare_core descriptor, not only equal output:
                    // same-side exterior class is 0 or 8; block_sx=kNoBlock,
                    // block_tx/sy/ty=0. Retain its dy bucket even for the zero
                    // sentinel. raw_near is false; G's opposite-side predicate
                    // is false; P44/last-Net/path profiles are compile-excluded.
                    q.work.block=kNoBlock+block_dy_lut_[unsigned(dy+549)];
#endif
                }
#if C100_BATCH_NORMALIZED
                else if(normalized_mask&(1U<<j)) {
                    q.work=PreparedAccess{};
                    const auto source_facts=batch_source_facts(a,rows,base+j);
                    const auto target_facts=batch_target_facts(a,rows,base+j);
                    if(!prepare_normalized_endpoints(a,source_facts,target_facts,unsigned(tile.sc[j]),tile.tc[j],
                        tile.sx[j],tile.sy[j],tile.tx[j],tile.ty[j],unsigned(tile.add[j]),false,unsigned(tile.line[j]),q.work,
#if R212_TARGET_DONOR_BATCH_REPAIR
                        (repair_mask&(1U<<j))?&target_plans[j]:nullptr
#else
                        nullptr
#endif
                        ))return false;
                }
#endif
                else if(!prepare_geometry_endpoints(a,batch_source_facts(a,rows,base+j),batch_target_facts(a,rows,base+j),q.work))return false;
            }
#if C100_FIELD_PIPELINE
#if R212_SCALAR_BURST
            if constexpr(Pipeline)publish_field_tile(pipeline,queries,base,mask,normalized_mask,delays);
#else
            if constexpr(Pipeline)publish_field_tile(pipeline,queries,base,mask,0U,delays);
#endif
#endif
            fast+=unsigned(__builtin_popcount(mask));
#if C100_BATCH_CORRECTION_PLAN
            upgraded+=unsigned(__builtin_popcount(upgrade_mask&mask)); // published upgraded descriptors only
#endif
#if C100_BATCH_NORMALIZED
            normalized+=unsigned(__builtin_popcount(normalized_mask));
#endif
        }
#if C100_FIELD_PIPELINE
        [[maybe_unused]] const auto tail_begin=base;
#endif
#if R212_INNER_FLOOR
        InnerFloorRow tail_floors[8];
#endif
        for(;base<count;++base) {
            auto& q=queries[base];
            if(!prepare_geometry_endpoints(a,batch_source_facts(a,rows,base),batch_target_facts(a,rows,base),q.work))return false;
#if R212_INNER_FLOOR
            tail_floors[base&7U]=inner_floor_last_;
#endif
        }
#if C100_FIELD_PIPELINE
        if constexpr(Pipeline) {
            finish_field_pipeline(pipeline,queries,count,tail_begin,fast,delays,*pipe_counts);
#if R212_INNER_FLOOR
            for(std::size_t i=tail_begin;i<count;++i)delays[i]=inner_floor_apply(tail_floors[i&7U],delays[i]);
#endif
#if R212_SCALAR_BURST
            if(!run_scalar_rows(a,queries,rows,scalar_ids,scalar_count,delays))return false;
#endif
#if R212_BAND_HUB
            for(std::size_t i=0;i<scalar_count;++i) {
                if(band_hub_row(band_hub_ends(rows,scalar_ids[i])))band_ids[band_count++]=scalar_ids[i];
            }
            for(std::size_t i=tail_begin;i<count;++i) {
                if(band_hub_row(band_hub_ends(rows,i)))band_ids[band_count++]=std::uint32_t(i);
            }
            run_band_hub_rows(a,rows,band_ids,band_count,delays);
#endif
        }
#endif
        // One aggregation per completed batch, no per-query counter or clock.
        if(count) {
            ++batch_prepare_.batches;batch_prepare_.rows+=count;batch_prepare_.fast_rows+=fast;
#if C100_BATCH_CORRECTION_PLAN
            batch_correction_plan_.upgrade_rows+=upgraded;
#endif
#if C100_BATCH_NORMALIZED
            batch_prepare_.normalized_rows+=normalized;
#endif
        }
        return true;
    }

#if C100_FIELD_PIPELINE
    template<class Query>
    __attribute__((target("avx2")))
    bool prepare_geometry_batch(const Architecture& a,Query* queries,const BatchRows& rows,std::size_t count)const {
        return prepare_geometry_batch_impl<false>(a,queries,rows,count,nullptr,nullptr,nullptr);
    }
    // Caller first checks field_pipeline_active with its actual distance.
    template<class Query>
    __attribute__((target("avx2")))
    bool prepare_field_pipeline_batch(const Architecture& a,Query* queries,const BatchRows& rows,std::size_t count,std::uint32_t* delays,
                                      FieldPipelineCounts& counts,std::uint32_t* scalar_ids)const {
        return prepare_geometry_batch_impl<true>(a,queries,rows,count,delays,&counts,scalar_ids);
    }
#endif

    void report_batch_prepare()const {
#if R212_OMIT_TARGET_LOCAL_LINE
        std::cerr<<"[r212-target-donor] omitted=1 scalar_reference="<<R212_TARGET_DONOR_SCALAR_REFERENCE
                 <<" batch_repair="<<R212_TARGET_DONOR_BATCH_REPAIR
                 <<" original_radius2=1 mandatory=1 mature_mm45=1 startup_metadata_retained=1\n";
#endif
#if C100_BATCH_CORRECTION_PLAN
        std::cerr<<"[c100-r188-queries] active="<<batch_prepare_.active
                 <<" rows="<<batch_prepare_.rows
                 <<" upgrade_rows="<<batch_correction_plan_.upgrade_rows
                 <<" original_fast_rows="<<batch_prepare_.fast_rows-batch_correction_plan_.upgrade_rows
                 <<" descriptor_rows="<<batch_prepare_.fast_rows
                 <<" remaining_normalized_rows="<<batch_prepare_.normalized_rows
                 <<" legacy_rows="<<batch_prepare_.rows-batch_prepare_.fast_rows-batch_prepare_.normalized_rows<<'\n';
#endif
        std::cerr<<"[c100-r169-queries] active="<<batch_prepare_.active<<" batches="<<batch_prepare_.batches
                 <<" rows="<<batch_prepare_.rows<<" fast_rows="<<batch_prepare_.fast_rows
                 <<" fallback_rows="<<batch_prepare_.rows-batch_prepare_.fast_rows
#if C100_BATCH_NORMALIZED
                    -batch_prepare_.normalized_rows
#endif
                 <<'\n';
#if C100_BATCH_DESCRIPTOR_SUPPORTED
        std::cerr<<"[c100-r186-descriptor-queries] active="<<batch_prepare_.active
                 <<" descriptor_rows="<<batch_prepare_.fast_rows<<'\n';
#endif
#if C100_BATCH_NORMALIZED
        std::cerr<<"[c100-r177-queries] active="<<batch_prepare_.active
                 <<" normalized_rows="<<batch_prepare_.normalized_rows
                 <<" legacy_rows="<<batch_prepare_.rows-batch_prepare_.fast_rows-batch_prepare_.normalized_rows<<'\n';
#endif
    }
