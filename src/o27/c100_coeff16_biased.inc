// R212: one fixed H10/D6 representation; every miss retains old physical anchors.
    struct Coeff16BuildStats {
        std::uint64_t rows=0,values=0,reasons[c100sharedtc::C16_REASON_COUNT]{};
        std::uint64_t roundtrip_checks=0,roundtrip_bad_records=0;
    };
    static constexpr std::size_t kCoeff16BuildLocalReserve=2048U;
    static_assert(sizeof(Coeff16BuildStats)+kCoeff16BuildLocalReserve<=c100sharedtc::kSmallPayloadLimit,
                  "R212 post-band local counters/packing stay within existing small payload limit");

    __attribute__((target("avx2")))
    void build_horizontal_main_coefficients16(std::uint16_t* out,const std::uint8_t* low,
                                               const std::uint8_t* high,Coeff16BuildStats& stats
#if C100_MAIN_PACKED10
                                               ,std::uint32_t exception_key
#endif
                                               ) {
        const auto low_base=_mm256_set1_epi32(int(c100sharedtc::read_u16(low)));
        const auto high_base=_mm256_set1_epi32(int(c100sharedtc::read_u16(high)));
        const auto zero=_mm256_setzero_si256(),all=_mm256_set1_epi32(-1),escape=_mm256_set1_epi32(65535);
        __m256i counts[c100sharedtc::C16_REASON_COUNT];for(auto& v:counts)v=zero;
        auto checks=zero,bad_roundtrip=zero;
        std::uint64_t visited=0;
        for(unsigned tc=0;tc<c100sharedtc::kTargets;tc+=8) {
            const auto arc=_mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(shared_tc_min_arc_.data()+tc)));
            const auto lo=_mm256_add_epi32(_mm256_add_epi32(low_base,arc),_mm256_cvtepu8_epi32(
                _mm_loadl_epi64(reinterpret_cast<const __m128i*>(low+2U+tc))));
            const auto hi=_mm256_add_epi32(_mm256_add_epi32(high_base,arc),_mm256_cvtepu8_epi32(
                _mm_loadl_epi64(reinterpret_cast<const __m128i*>(high+2U+tc))));
            // Original producer bounds both values by65534+254+255. The signed
            // delta subtraction is exact; original invalid conditions stay first.
            const auto delta=_mm256_max_epi32(_mm256_sub_epi32(hi,lo),zero);
            const auto old_bad=_mm256_or_si256(_mm256_cmpeq_epi32(lo,all),
                _mm256_cmpgt_epi32(_mm256_srli_epi32(hi,16),zero));
            auto live=_mm256_andnot_si256(old_bad,all);
            const auto h_below=_mm256_and_si256(live,_mm256_cmpgt_epi32(_mm256_set1_epi32(656),hi));
            live=_mm256_andnot_si256(h_below,live);
            const auto h_above=_mm256_and_si256(live,_mm256_cmpgt_epi32(hi,_mm256_set1_epi32(1679)));
            live=_mm256_andnot_si256(h_above,live);
            const auto d_below=_mm256_and_si256(live,_mm256_cmpgt_epi32(_mm256_set1_epi32(72),delta));
            live=_mm256_andnot_si256(d_below,live);
            const auto d_above=_mm256_and_si256(live,_mm256_cmpgt_epi32(delta,_mm256_set1_epi32(135)));
            live=_mm256_andnot_si256(d_above,live);
            const auto code=_mm256_or_si256(_mm256_slli_epi32(_mm256_sub_epi32(delta,_mm256_set1_epi32(72)),10),
                                            _mm256_sub_epi32(hi,_mm256_set1_epi32(656)));
            const auto reserved=_mm256_and_si256(live,_mm256_cmpeq_epi32(code,escape));
            const auto encoded=_mm256_andnot_si256(reserved,live);
            counts[c100sharedtc::C16_ENCODED]=_mm256_sub_epi32(counts[c100sharedtc::C16_ENCODED],encoded);
            counts[c100sharedtc::C16_OLD_INVALID]=_mm256_sub_epi32(counts[c100sharedtc::C16_OLD_INVALID],old_bad);
            counts[c100sharedtc::C16_H_BELOW]=_mm256_sub_epi32(counts[c100sharedtc::C16_H_BELOW],h_below);
            counts[c100sharedtc::C16_H_ABOVE]=_mm256_sub_epi32(counts[c100sharedtc::C16_H_ABOVE],h_above);
            counts[c100sharedtc::C16_D_BELOW]=_mm256_sub_epi32(counts[c100sharedtc::C16_D_BELOW],d_below);
            counts[c100sharedtc::C16_D_ABOVE]=_mm256_sub_epi32(counts[c100sharedtc::C16_D_ABOVE],d_above);
            counts[c100sharedtc::C16_RESERVED]=_mm256_sub_epi32(counts[c100sharedtc::C16_RESERVED],reserved);
            // The escape must be positive65535 before signed32->unsigned16 pack.
            c100sharedtc::coefficient16_store8(out+tc,_mm256_blendv_epi8(escape,code,encoded));
            const auto stored=c100sharedtc::coefficient16_load8(out+tc); // exactly8 initialized u16, no widened neighbour
            const auto high_back=_mm256_add_epi32(_mm256_and_si256(stored,_mm256_set1_epi32(1023)),_mm256_set1_epi32(656));
            const auto delta_back=_mm256_add_epi32(_mm256_srli_epi32(stored,10),_mm256_set1_epi32(72));
            const auto equal=_mm256_and_si256(_mm256_cmpeq_epi32(high_back,hi),_mm256_cmpeq_epi32(delta_back,delta));
            checks=_mm256_add_epi32(checks,_mm256_and_si256(encoded,_mm256_set1_epi32(2)));
            bad_roundtrip=_mm256_sub_epi32(bad_roundtrip,_mm256_andnot_si256(equal,encoded));
#if C100_MAIN_PACKED10
            const unsigned missed=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_andnot_si256(encoded,all))));
            if(missed) {
                alignas(32) std::uint32_t lows[8],highs[8];
                _mm256_store_si256(reinterpret_cast<__m256i*>(lows),lo);
                _mm256_store_si256(reinterpret_cast<__m256i*>(highs),hi);
                for(unsigned lane=0;lane<8;++lane)if(missed&(1U<<lane))
                    append_main_packed10_exception(exception_key+tc+lane,lows[lane],highs[lane]);
            }
#endif
            visited+=8U;
        }
        alignas(32) std::uint32_t lanes[8];
        for(unsigned k=0;k<c100sharedtc::C16_REASON_COUNT;++k) {
            _mm256_store_si256(reinterpret_cast<__m256i*>(lanes),counts[k]);
            for(const auto n:lanes)stats.reasons[k]+=n;
        }
        _mm256_store_si256(reinterpret_cast<__m256i*>(lanes),checks);
        for(const auto n:lanes)stats.roundtrip_checks+=n;
        _mm256_store_si256(reinterpret_cast<__m256i*>(lanes),bad_roundtrip);
        for(const auto n:lanes)stats.roundtrip_bad_records+=n;
        stats.values+=visited;
    }
    void build_horizontal_coefficients() {
        const auto started=std::chrono::steady_clock::now();
        Coeff16BuildStats stats;
#if C100_UNIFIED_COST_OWNER
        const bool compact77=C100_COMPACT77_C16 && far_edge_coeff_record_mode_;
        const std::size_t physical_values=compact77?c100farec556::kCompactValues:c100sharedtc::kCoefficientValues;
#if C100_COMPACT77_C16
        static_assert(c100unified::kCoeffPayload==2U*c100farec556::kCompactValues &&
                      c100unified::kCoeffOrigin+2U*(c100farec556::kCompactValues-1U)+4U<=c100unified::kOwnerBytes,
                      "compact77 complete physical count and widened last-TC read tail");
#endif
#else
        const bool compact77=false;
        const std::size_t physical_values=c100sharedtc::kCoefficientValues;
#endif
        const std::size_t storage_values=physical_values+8U;
        std::uint64_t compact_values_written=0;
        // Include still-live inherited shared-TC metadata and any scratch capacity,
        // even though finish_shared_tc_build normally released both buffers.
        const auto builder_payload=shared_tc_outer_scratch_.capacity()+2U*shared_tc_inner_scratch_.capacity()+
            sizeof(shared_tc_min_arc_)+sizeof(shared_tc_stats_)+sizeof(shared_tc_active_)+
            sizeof(shared_tc_outer_scratch_)+sizeof(shared_tc_inner_scratch_)+sizeof(stats)+kCoeff16BuildLocalReserve;
        if(builder_payload>c100sharedtc::kSmallPayloadLimit)throw std::runtime_error("R212 coefficient builder payload");
#if C100_UNIFIED_COST_OWNER
        if(far_edge_coeff_record_staging_ || !far_edge_q_.empty() || (far_edge_coeff_record_mode_ && !edge_base_.empty()))
            throw std::runtime_error("unified C16 attempted overwrite of live staging");
        const auto origin=far_edge_coeff_record_mode_?c100unified::kCoeffOrigin:c100unified::kLegacyCoeffOrigin;
        horizontal_coefficients_.bind(kernel_arena_data()+origin,storage_values);
        std::memset(horizontal_coefficients_.data()+2U*physical_values,0,16U);
        std::uint64_t mirror_values=0;
        alignas(32) std::uint16_t row_codes[288]; // real u16 objects; copied once into owner bytes
#else
        horizontal_coefficients_.resize(c100sharedtc::kCoefficientStorageValues);
        c100_hint_huge_pages(horizontal_coefficients_.data(),c100sharedtc::kCoefficientBytes);
        std::fill(horizontal_coefficients_.begin()+c100sharedtc::kCoefficientValues,horizontal_coefficients_.end(),std::uint16_t(0));
#endif
        for(unsigned sc=0;sc<c100sharedtc::kSources;++sc)
            for(int dy=-c100sharedtc::kBandY;dy<=c100sharedtc::kBandY;++dy)
                for(unsigned negative=0;negative<2U;++negative)
                    for(unsigned phase=0;phase<10U;++phase) {
                        const int sign=negative?-1:1;
                        const auto low=c100sharedtc::row_token(sc,sign*int(40U+phase),dy);
                        const auto high=c100sharedtc::row_token(sc,sign*int(50U+phase),dy);
#if C100_UNIFIED_COST_OWNER
                        auto* out=row_codes;
#else
                        auto* out=horizontal_coefficients_.data()+
                            std::size_t(c100sharedtc::coefficient_row(sc,dy,negative,phase))*c100sharedtc::kTargets;
#endif
                        ++stats.rows;
                        if(!c100sharedtc::edge(dy)) {
#if C100_MAIN_PACKED10
                            const auto* lp=main_packed10_anchors_.data()+c100mainpacked10::anchor_offset(sc,dy,sign*int(40U+phase));
                            const auto* hp=main_packed10_anchors_.data()+c100mainpacked10::anchor_offset(sc,dy,sign*int(50U+phase));
                            build_horizontal_main_coefficients16(out,lp,hp,stats,
                                std::uint32_t(c100sharedtc::coefficient_row(sc,dy,negative,phase)*288U));
#else
                            build_horizontal_main_coefficients16(out,arena_.data()+low,arena_.data()+high,stats);
#endif
                        } else {
                            const auto li=c100sharedtc::shared_index(low),hi=c100sharedtc::shared_index(high);
                            for(unsigned tc=0;tc<c100sharedtc::kTargets;++tc) {
                                const auto lo=shared_tc_edge_value(li,tc);
                                const auto hv=shared_tc_edge_value(hi,tc);
                                const auto reason=c100sharedtc::coefficient16_reason(lo,hv);
                                out[tc]=c100sharedtc::coefficient16_pack(lo,hv);
#if C100_UNIFIED_COST_OWNER
                                if(far_edge_coeff_record_mode_) {
                                    far_edge_coeff_record_[c100farec556::coefficient_word_from_row(
                                        c100sharedtc::coefficient_row(sc,dy,negative,phase),tc)]=out[tc];
                                    ++mirror_values;
                                }
#endif
                                ++stats.values;++stats.reasons[reason];
                                if(reason==c100sharedtc::C16_ENCODED) {
                                    const auto code=out[tc];stats.roundtrip_checks+=2U;
                                    stats.roundtrip_bad_records+=unsigned(c100sharedtc::coefficient16_high(code)!=hv ||
                                        c100sharedtc::coefficient16_delta(code)!=(hv>lo?hv-lo:0U));
                                }
                            }
                        }
#if C100_UNIFIED_COST_OWNER
                        const auto logical_row=c100sharedtc::coefficient_row(sc,dy,negative,phase);
                        if(!compact77 || !c100sharedtc::edge(dy)) {
                            const auto physical_row=compact77?c100farec556::compact_row(logical_row):logical_row;
                            const std::size_t physical=std::size_t(physical_row)*288U;
                            if(physical+288U>physical_values || physical!=compact_values_written)
                                throw std::runtime_error("compact77 full-row dense partition/boundary");
                            std::memcpy(horizontal_coefficients_.data()+2U*physical,row_codes,sizeof(row_codes));
                            compact_values_written+=288U;
                        }
#endif
                    }
#if C100_UNIFIED_COST_OWNER
        if(mirror_values!=(far_edge_coeff_record_mode_?28753920U:0U))throw std::runtime_error("unified C16 mirror coverage");
        if(compact_values_written!=physical_values ||
           (compact77 && (compact_values_written+mirror_values!=c100sharedtc::kCoefficientValues ||
                          2U*horizontal_coefficients_.capacity()!=184504336U)))
            throw std::runtime_error("compact77 complete logical C16 partition");
        std::cerr<<"[c100-unified-C16] logical_values=121006080 full101=1 edge_mirror_values="<<mirror_values
                 <<" extra_mirror_bytes="<<(compact77?0U:2U*mirror_values)
                 <<" compact77="<<compact77<<" physical_values="<<physical_values
                 <<" physical_bytes="<<2U*physical_values<<" no_full_table_copy=1\n";
#endif
        const auto encoded=stats.reasons[c100sharedtc::C16_ENCODED];
        std::uint64_t escaped=0;for(unsigned k=1;k<c100sharedtc::C16_REASON_COUNT;++k)escaped+=stats.reasons[k];
        bool tail_zero=true;
        for(std::size_t i=physical_values;i<horizontal_coefficients_.size();++i)
            tail_zero=tail_zero && horizontal_coefficients_[i]==0U;
        const bool complete=stats.rows==c100sharedtc::kCoefficientRows && stats.values==c100sharedtc::kCoefficientValues &&
            encoded+escaped==stats.values && stats.roundtrip_checks==2U*encoded && !stats.roundtrip_bad_records && tail_zero &&
            horizontal_coefficients_.size()==storage_values;
        const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
        std::cerr<<"[c100-r212-coeff16] {\"schema\":1,\"expected_rows\":"<<c100sharedtc::kCoefficientRows<<",\"rows\":"<<stats.rows
                 <<",\"expected_values\":"<<c100sharedtc::kCoefficientValues<<",\"values\":"<<stats.values
                 <<",\"encoded\":"<<encoded<<",\"escaped\":"<<escaped
                 <<",\"escape_old_invalid\":"<<stats.reasons[c100sharedtc::C16_OLD_INVALID]
                 <<",\"escape_h_below\":"<<stats.reasons[c100sharedtc::C16_H_BELOW]<<",\"escape_h_above\":"<<stats.reasons[c100sharedtc::C16_H_ABOVE]
                 <<",\"escape_d_below\":"<<stats.reasons[c100sharedtc::C16_D_BELOW]<<",\"escape_d_above\":"<<stats.reasons[c100sharedtc::C16_D_ABOVE]
                 <<",\"escape_reserved\":"<<stats.reasons[c100sharedtc::C16_RESERVED]
                 <<",\"roundtrip_checks\":"<<stats.roundtrip_checks<<",\"roundtrip_bad_records\":"<<stats.roundtrip_bad_records
                 <<",\"tail_values\":"<<c100sharedtc::kCoefficientTailValues<<",\"tail_zero\":"<<unsigned(tail_zero)
                 <<",\"logical_data_bytes\":"<<c100sharedtc::kCoefficientDataBytes<<",\"storage_bytes\":"<<2U*storage_values
                 <<",\"capacity_bytes\":"<<sizeof(std::uint16_t)*horizontal_coefficients_.capacity()
                 <<",\"coefficient_seconds\":"<<seconds<<",\"builder_payload_bytes\":"<<builder_payload
                 <<",\"small_payload_limit\":"<<c100sharedtc::kSmallPayloadLimit<<",\"complete\":"<<unsigned(complete)<<"}"<<std::endl;
        if(!complete)throw std::runtime_error("R212 coefficient coverage/roundtrip/tail failure");
#if C100_MAIN_PACKED10
        finish_main_packed10_coefficients();
#endif
    }
