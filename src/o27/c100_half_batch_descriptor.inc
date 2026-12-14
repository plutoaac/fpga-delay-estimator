#include "c100_field_plan_carry.inc"
// R186: exact descriptors for R170's stored radius59 and coefficient tokens.
// R177 owns all geometry eligibility and complete per-lane fallbacks.
    struct alignas(32) BatchDescriptorTile {
        __m256i row[8];
        std::uint32_t block[8];
    };
    static_assert(sizeof(BatchDescriptorTile)==288,"R186 descriptor tile bound");
#if C100_FIELD_PIPELINE
    // Direct-domain fields only: lower0 and defectINF need no physical slots.
    // Fields word6 is a unified BYTE address in selected unified mode.
    // Ordinary PreparedAccess.edge retains FAR u32 J; row always retains its logical token.
    struct alignas(32) BatchDescriptorFields {std::uint32_t word[7][8],block[8];};
    static_assert(sizeof(BatchDescriptorFields)==256,"R194 fixed field tile");
#endif
    static_assert(std::is_standard_layout<PreparedAccess>::value &&
                  std::is_trivially_copyable<PreparedAccess>::value && sizeof(PreparedAccess)==36 &&
                  offsetof(PreparedAccess,row)==0 && offsetof(PreparedAccess,additive_or_value)==4 &&
                  offsetof(PreparedAccess,ray)==8 && offsetof(PreparedAccess,second_row)==12 &&
                  offsetof(PreparedAccess,defect_detour)==16 && offsetof(PreparedAccess,tc)==20 &&
                  offsetof(PreparedAccess,lower)==22 && offsetof(PreparedAccess,periods)==24 &&
                  offsetof(PreparedAccess,sref)==26 && offsetof(PreparedAccess,edge)==28 &&
                  offsetof(PreparedAccess,block)==32,"R186 complete R170 descriptor layout");
    static_assert(kBandX==59 && kQueryX==119 && kBandY==50 && kInner==16 && kInfiniteDelay==0xffffffffU,
                  "R186 fixed stored/query domains");
    static_assert(c100sharedtc::kColumns==119 && c100sharedtc::kQueryColumns==239 &&
                  c100sharedtc::kMainPerSource==(C100_MAIN_PACKED10?4994U:8074U) && c100sharedtc::kMainBytes==(C100_MAIN_PACKED10?373950720U:487023680U) &&
                  c100sharedtc::kMainRowBytes==(C100_MAIN_PACKED10?360U:290U) && c100sharedtc::kInnerRowBytes==576 &&
                  (C100_FAR_CLASSES!=105 || c100sharedtc::kFarBlockBytes==330) && c100sharedtc::kCoefficientRows==420160U &&
                  c100sharedtc::kCoefficientValues==121006080U,"R186 original R170 physical layouts");
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
    static_assert(c100farec556::kRows==c100sharedtc::kSharedRows && c100farec556::kTargets==c100sharedtc::kTargets &&
                  c100farec556::kColumns==c100sharedtc::kColumns && c100farec556::kStride==556U,
                  "fusion504 runtime layout; above330-byte assertion describes the legacy fallback only");
#endif
    // Indexed by FULL physical dx+119. Outer entries have no edge byte, but
    // retain their original105-class growth record offsets.
    std::array<std::uint32_t,c100sharedtc::kQueryColumns> batch_descriptor_offsets_{};
    static_assert(sizeof(batch_descriptor_offsets_)==956,"R186 bounded full-dx metadata");

    void initialize_batch_descriptor() {
        for(unsigned x=0;x<c100sharedtc::kQueryColumns;++x) {
            const int dx=int(x)-kQueryX;
            unsigned edge=dx>=-kBandX&&dx<=kBandX?edge_off_[unsigned(dx+kBandX)]:0U;
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            if(far_edge_coeff_record_mode_)edge=4U*(dx>=-kBandX&&dx<=kBandX?unsigned(dx+kBandX):c100farec556::extension_slot(dx));
#endif
            batch_descriptor_offsets_[x]=std::uint32_t(edge)|
                (std::uint32_t(rec_off_[far_class_[x]])<<16U);
        }
    }

    __attribute__((target("avx2"),always_inline))
    static inline __m256i batch_finite_add(__m256i a,__m256i b) {
        // R170 finite_delay_sum: INF operands and uint32 overflow stay INF.
        // Equality to UINT32_MAX already has the required sentinel bits.
        const auto all=_mm256_set1_epi32(-1);
        const auto sign=_mm256_slli_epi32(_mm256_set1_epi32(1),31);
        const auto sum=_mm256_add_epi32(a,b);
        const auto carry=_mm256_cmpgt_epi32(_mm256_xor_si256(a,sign),_mm256_xor_si256(sum,sign));
        const auto invalid=_mm256_or_si256(carry,_mm256_or_si256(
            _mm256_cmpeq_epi32(a,all),_mm256_cmpeq_epi32(b,all)));
        return _mm256_or_si256(sum,invalid);
    }

#if R212_TILE_ARITHMETIC
    static_assert(C100_FIELD_PLAN_CARRY_SUPPORTED && C100_COMPACT77_C16 && c100farec556::kStride==556U,
                  "the fixed record layout of the planned consumer");
    // The fields the planned consumer reads, and no branch on which row classes the tile holds.
    // An unpublished lane's values are never read; its address is zero.
    __attribute__((target("avx2"),always_inline))
    inline void batch_describe8_planned(__m256i sc,__m256i tc,__m256i dx,__m256i dy,__m256i additive,__m256i eligible,
                                        BatchDescriptorFields& out,__m256i block_base,__m256i ns,__m256i skip_lanes)const {
        const auto zero=_mm256_setzero_si256(),one=_mm256_set1_epi32(1);
        const auto set=[](auto value){return _mm256_set1_epi32(int(value));};
        // Both operands fit 16 signed bits, for which VPMADDWD multiplies in one micro-op.
        const auto times=[](__m256i value,int factor){return _mm256_madd_epi16(value,_mm256_set1_epi32(factor));};
        const auto ay=_mm256_abs_epi32(dy),ax=_mm256_abs_epi32(dx);
        const auto beyond_main=_mm256_cmpgt_epi32(ay,set(38)),far_y=_mm256_cmpgt_epi32(ay,set(kBandY));
        const auto extended=_mm256_and_si256(eligible,_mm256_or_si256(_mm256_cmpgt_epi32(ax,set(kBandX)),
            _mm256_andnot_si256(beyond_main,_mm256_cmpgt_epi32(ax,set(39)))));
        const auto near_y=_mm256_cmpgt_epi32(set(17),ay);
        const auto inner=_mm256_and_si256(eligible,_mm256_and_si256(near_y,_mm256_cmpgt_epi32(set(17),ax)));
        const auto edge=_mm256_and_si256(eligible,beyond_main);
        const auto main_mask=_mm256_andnot_si256(_mm256_or_si256(extended,_mm256_or_si256(inner,edge)),eligible);
        const auto far_mask=_mm256_and_si256(eligible,far_y);
        const auto negative_y=_mm256_cmpgt_epi32(zero,dy),negative_x=_mm256_cmpgt_epi32(zero,dx);

        // Inner: rows per source and dy are 33 by 33, 288 words each, read from the inner floor's table.
        static_assert(c100sharedtc::kInnerSide==33U && c100sharedtc::kInnerRowBytes==576U,"inner layout");
        const auto inner_address=_mm256_add_epi32(_mm256_add_epi32(set(c100unified::kInnerFloorOrigin),_mm256_slli_epi32(tc,2)),
            _mm256_slli_epi32(_mm256_add_epi32(times(_mm256_add_epi32(times(sc,33),_mm256_add_epi32(dy,set(16))),33*576),times(_mm256_add_epi32(dx,set(16)),576)),1));
        // Main: a row of 79 columns except where the inner square has its own rows.
        static_assert(c100sharedtc::kMainColumns==79U && c100sharedtc::kMainRadius==39,"main layout");
        const auto before=_mm256_min_epi32(set(33),_mm256_max_epi32(zero,_mm256_add_epi32(dy,set(16))));
        const auto hole=_mm256_and_si256(near_y,_mm256_cmpgt_epi32(dx,set(16)));
        const auto main_rank=_mm256_sub_epi32(_mm256_add_epi32(times(_mm256_add_epi32(dy,set(38)),79),_mm256_add_epi32(dx,set(39))),
            _mm256_add_epi32(times(before,33),_mm256_and_si256(hole,set(33))));
        const auto main_address=_mm256_add_epi32(_mm256_mullo_epi32(_mm256_add_epi32(times(sc,int(c100sharedtc::kMainPerSource)),main_rank),
            set(c100sharedtc::kMainRowBytes)),_mm256_add_epi32(tc,_mm256_srli_epi32(tc,2)));

        // Far rows repeat every 12 rows from dy 39: n/12 for n up to 510 and the phase within the period.
        const auto periods=_mm256_srli_epi32(times(_mm256_max_epi32(zero,_mm256_sub_epi32(ay,set(39))),2731),15);
        const auto phase=_mm256_sub_epi32(_mm256_sub_epi32(ay,times(periods,12)),set(39));
        const auto group=_mm256_add_epi32(times(_mm256_add_epi32(_mm256_slli_epi32(sc,1),_mm256_and_si256(negative_y,one)),12),phase);
        const auto coefficient_dy=_mm256_blendv_epi8(dy,_mm256_sign_epi32(_mm256_add_epi32(phase,set(39)),dy),edge);
        const auto sref=_mm256_blendv_epi8(set(far3_sref_[0]),set(far3_sref_[1]),negative_y);
        const auto periods_sref=_mm256_and_si256(far_mask,_mm256_or_si256(periods,_mm256_slli_epi32(sref,16)));

        // Beyond the stored columns: a coefficient row by |dx|%10 and side, with |dx|/10 steps along it.
        const auto tens=_mm256_srli_epi32(times(ax,205),11);
        const auto ones=_mm256_sub_epi32(ax,times(tens,10));
        const auto steps=_mm256_and_si256(extended,_mm256_and_si256(_mm256_sub_epi32(tens,set(5)),set(7)));
        const auto left=_mm256_and_si256(negative_x,set(10));
        const auto coefficient_row=_mm256_add_epi32(times(_mm256_add_epi32(times(sc,101),_mm256_add_epi32(coefficient_dy,set(50))),20),
            _mm256_add_epi32(left,ones));
        // r-480*sc-240 is the compact row number of the fused coefficient rows.
        const auto compact_row=_mm256_sub_epi32(_mm256_sub_epi32(coefficient_row,times(sc,480)),set(240));
        const auto band_coefficient=_mm256_add_epi32(set(c100unified::kCoeffOrigin),
            _mm256_slli_epi32(_mm256_add_epi32(_mm256_mullo_epi32(compact_row,set(288)),tc),1));

        // One 139-word record per group and target; beyond the stored columns the slot follows |dx|%10 and side.
        const auto column=_mm256_blendv_epi8(_mm256_add_epi32(dx,set(kBandX)),_mm256_add_epi32(set(119),_mm256_add_epi32(left,ones)),extended);
        const auto far_address=_mm256_add_epi32(set(c100unified::kFarOrigin),_mm256_slli_epi32(_mm256_add_epi32(
            _mm256_slli_epi32(times(group,288*139/2),1),_mm256_add_epi32(times(tc,139),column)),2));

        auto address=_mm256_or_si256(_mm256_and_si256(main_mask,main_address),_mm256_and_si256(inner,inner_address));
        address=_mm256_or_si256(address,_mm256_blendv_epi8(_mm256_and_si256(extended,band_coefficient),far_address,edge));
        address=_mm256_and_si256(address,eligible);

        // Original block_dyb: threshold count * 2 plus (dy>0).
        auto bucket=_mm256_add_epi32(_mm256_cmpgt_epi32(ay,set(12)),far_y);
        bucket=_mm256_add_epi32(bucket,_mm256_add_epi32(_mm256_cmpgt_epi32(ay,set(150)),_mm256_cmpgt_epi32(ay,set(400))));
        const auto block=_mm256_add_epi32(block_base,_mm256_sub_epi32(_mm256_and_si256(_mm256_cmpgt_epi32(dy,zero),one),_mm256_slli_epi32(bucket,1)));

        _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[0]),_mm256_or_si256(set(c100sharedtc::kExtensionTag),
            _mm256_or_si256(_mm256_slli_epi32(coefficient_row,3),steps)));
        _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[1]),additive);
        // The inner floor's lanes: not a skip Net, whose table row is for another width. It needs the endpoints.
        _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[2]),ns);
        _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[3]),_mm256_blend_epi16(dx,_mm256_slli_epi32(dy,16),0xaa));
        _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[4]),tc);
        _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[5]),_mm256_or_si256(field_plan_pack(periods_sref,eligible,main_mask,extended,tc,steps),
            _mm256_and_si256(_mm256_andnot_si256(skip_lanes,inner),set(batch_prepare_.floor_plan_bit))));
        _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[6]),address);
        _mm256_store_si256(reinterpret_cast<__m256i*>(out.block),block);
    }
#endif

#if C100_FIELD_PIPELINE
    template<bool Fields>
#endif
    __attribute__((target("avx2"),always_inline))
    inline void batch_describe8(__m256i sc,__m256i tc,__m256i dx,__m256i dy,__m256i additive,
                         __m256i eligible,
#if C100_FIELD_PIPELINE
                         std::conditional_t<Fields,BatchDescriptorFields,BatchDescriptorTile>& out
#else
                         BatchDescriptorTile& out
#endif
#if C100_BATCH_CORRECTION_PLAN
                         ,__m256i block_base
#endif
#if R212_INNER_FLOOR
                         ,__m256i ns,__m256i skip_lanes
#endif
                         )const {
#if R212_TILE_ARITHMETIC
        if constexpr(Fields) {
            if(far_edge_coeff_record_mode_) {
                batch_describe8_planned(sc,tc,dx,dy,additive,eligible,out,block_base,ns,skip_lanes);
                return;
            }
        }
#endif
        const auto zero=_mm256_setzero_si256(),one=_mm256_set1_epi32(1),all=_mm256_set1_epi32(-1);
        sc=_mm256_and_si256(sc,eligible);tc=_mm256_and_si256(tc,eligible);
        dx=_mm256_and_si256(dx,eligible);dy=_mm256_and_si256(dy,eligible);
        additive=_mm256_and_si256(additive,eligible);
        const auto ay=_mm256_abs_epi32(dy),ax=_mm256_abs_epi32(dx);
        auto outside=_mm256_cmpgt_epi32(ax,_mm256_set1_epi32(kBandX));
#if C100_MAIN_PACKED10
        outside=_mm256_or_si256(outside,_mm256_andnot_si256(_mm256_cmpgt_epi32(ay,_mm256_set1_epi32(38)),
            _mm256_cmpgt_epi32(ax,_mm256_set1_epi32(39))));
#endif
        const auto extended=_mm256_and_si256(eligible,outside);
        const auto stored=_mm256_andnot_si256(extended,eligible);
        const auto inner=_mm256_andnot_si256(_mm256_or_si256(
            _mm256_cmpgt_epi32(ax,_mm256_set1_epi32(16)),
            _mm256_cmpgt_epi32(ay,_mm256_set1_epi32(16))),eligible);
        const auto edge_mask=_mm256_and_si256(eligible,_mm256_cmpgt_epi32(ay,_mm256_set1_epi32(38)));
        const auto main_mask=_mm256_andnot_si256(_mm256_or_si256(inner,edge_mask),stored);
        const auto far_mask=_mm256_and_si256(eligible,_mm256_cmpgt_epi32(ay,_mm256_set1_epi32(50)));
        const auto stored_far=_mm256_and_si256(stored,far_mask);
        const unsigned has_far=unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(far_mask)));
        auto row=zero,ray=zero,second=all,periods_sref=zero,edge_offset=zero;
        auto coefficient_dy=dy;
#if C100_FIELD_PLAN_CARRY_SUPPORTED
        auto field_mode=zero;
#endif

        if(_mm256_movemask_ps(_mm256_castsi256_ps(inner))) {
            const auto iy=_mm256_add_epi32(dy,_mm256_set1_epi32(16));
            const auto ix=_mm256_add_epi32(dx,_mm256_set1_epi32(16));
            const auto rank=_mm256_add_epi32(_mm256_mullo_epi32(
                _mm256_add_epi32(_mm256_mullo_epi32(sc,_mm256_set1_epi32(33)),iy),
                _mm256_set1_epi32(33)),ix);
            const auto token=_mm256_add_epi32(_mm256_set1_epi32(int(c100sharedtc::kMainBytes)),
                _mm256_mullo_epi32(rank,_mm256_set1_epi32(int(c100sharedtc::kInnerRowBytes))));
            row=_mm256_blendv_epi8(row,token,inner);
        }
        if(_mm256_movemask_ps(_mm256_castsi256_ps(main_mask))) {
            const auto before=_mm256_min_epi32(_mm256_set1_epi32(33),
                _mm256_max_epi32(zero,_mm256_add_epi32(dy,_mm256_set1_epi32(16))));
            const auto hole_mask=_mm256_andnot_si256(_mm256_cmpgt_epi32(ay,_mm256_set1_epi32(16)),
                                                    _mm256_cmpgt_epi32(dx,_mm256_set1_epi32(16)));
            auto rank=_mm256_add_epi32(_mm256_mullo_epi32(_mm256_add_epi32(dy,_mm256_set1_epi32(38)),
                _mm256_set1_epi32(int(c100sharedtc::kMainColumns))),_mm256_add_epi32(dx,_mm256_set1_epi32(c100sharedtc::kMainRadius)));
            rank=_mm256_sub_epi32(rank,_mm256_mullo_epi32(before,_mm256_set1_epi32(33)));
            rank=_mm256_sub_epi32(rank,_mm256_and_si256(hole_mask,_mm256_set1_epi32(33)));
            const auto token=_mm256_mullo_epi32(_mm256_add_epi32(
                _mm256_mullo_epi32(sc,_mm256_set1_epi32(int(c100sharedtc::kMainPerSource))),rank),
                _mm256_set1_epi32(int(c100sharedtc::kMainRowBytes)));
            row=_mm256_blendv_epi8(row,token,main_mask);
        }
        if(_mm256_movemask_ps(_mm256_castsi256_ps(edge_mask))) {
            auto periods=zero;
            if(has_far) {
                const auto n=_mm256_max_epi32(zero,_mm256_sub_epi32(ay,_mm256_set1_epi32(39)));
                // Same exact floor(n/12) as R171, for n in0..510.
                periods=_mm256_srli_epi32(_mm256_mullo_epi32(n,_mm256_set1_epi32(2731)),15);
            }
            const auto phase=_mm256_and_si256(edge_mask,_mm256_sub_epi32(_mm256_sub_epi32(ay,
                _mm256_mullo_epi32(periods,_mm256_set1_epi32(12))),_mm256_set1_epi32(39)));
            const auto negative=_mm256_cmpgt_epi32(zero,dy);
            const auto sign=_mm256_and_si256(negative,one);
            const auto group=_mm256_add_epi32(_mm256_mullo_epi32(
                _mm256_add_epi32(_mm256_slli_epi32(sc,1),sign),_mm256_set1_epi32(12)),phase);
            const auto edge_y=_mm256_sign_epi32(_mm256_add_epi32(phase,_mm256_set1_epi32(39)),dy);
            coefficient_dy=_mm256_blendv_epi8(dy,edge_y,edge_mask);
            // Clamp unused outer lanes to the center BEFORE deriving a stored
            // coordinate. Only stored edge lanes receive this row token.
            const auto x=_mm256_add_epi32(_mm256_and_si256(dx,stored),_mm256_set1_epi32(kBandX));
            const auto edge_base=_mm256_add_epi32(_mm256_mullo_epi32(group,
                _mm256_set1_epi32(int(c100sharedtc::kColumns))),x);
            const auto token=_mm256_or_si256(edge_base,_mm256_slli_epi32(one,31));
            row=_mm256_blendv_epi8(row,token,_mm256_and_si256(edge_mask,stored));
            if(has_far
#if C100_FIELD_PIPELINE
               ||Fields
#endif
              ) {
                const auto offset=_mm256_mullo_epi32(_mm256_add_epi32(
                    _mm256_mullo_epi32(group,_mm256_set1_epi32(288)),tc),
                    _mm256_set1_epi32(int(far_block_bytes_)));
                // Full physical dx is mandatory for growth. All masked-off
                // lanes have dx0; every gather index is in the real239 entries.
                const auto query_x=_mm256_add_epi32(dx,_mm256_set1_epi32(kQueryX));
                const auto packed=_mm256_i32gather_epi32(
                    reinterpret_cast<const int*>(batch_descriptor_offsets_.data()),query_x,4);
#if C100_FIELD_PIPELINE
                if constexpr(Fields)
                    edge_offset=_mm256_and_si256(_mm256_and_si256(edge_mask,stored),_mm256_add_epi32(offset,
                        _mm256_and_si256(packed,_mm256_set1_epi32(65535))));
                else
#endif
                edge_offset=_mm256_and_si256(stored_far,_mm256_add_epi32(offset,
                    _mm256_and_si256(packed,_mm256_set1_epi32(65535))));
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                if(far_edge_coeff_record_mode_) {
                    const auto index=_mm256_srli_epi32(_mm256_add_epi32(offset,
                        _mm256_and_si256(packed,_mm256_set1_epi32(65535))),2);
                    // Physical-edge extension receives its119+key slot; inactive/nonedge stays0.
#if C100_FIELD_PIPELINE
                    if constexpr(Fields)edge_offset=_mm256_and_si256(edge_mask,index);
                    else
#endif
                    edge_offset=_mm256_and_si256(far_mask,index);
                }
#endif
                ray=_mm256_and_si256(far_mask,_mm256_add_epi32(offset,_mm256_srli_epi32(packed,16)));
                second=_mm256_blendv_epi8(all,edge_base,stored_far);
                const auto sref=_mm256_blendv_epi8(_mm256_set1_epi32(int(far3_sref_[0])),
                                                  _mm256_set1_epi32(int(far3_sref_[1])),negative);
                periods_sref=_mm256_and_si256(far_mask,_mm256_or_si256(periods,_mm256_slli_epi32(sref,16)));
            }
        }
        if(_mm256_movemask_ps(_mm256_castsi256_ps(extended))) {
            const auto a=_mm256_and_si256(ax,extended);
            // Exact floor(a/10), a in0..119: a=10q+r gives
            // a*205=2048q+(2q+205r), with remainder<=1867<2048.
            const auto q=_mm256_srli_epi32(_mm256_mullo_epi32(a,_mm256_set1_epi32(205)),11);
            const auto phase=_mm256_sub_epi32(a,_mm256_mullo_epi32(q,_mm256_set1_epi32(10)));
            const auto steps=_mm256_and_si256(extended,
#if C100_MAIN_PACKED10
                _mm256_and_si256(_mm256_sub_epi32(q,_mm256_set1_epi32(5)),_mm256_set1_epi32(7))
#else
                _mm256_sub_epi32(q,_mm256_set1_epi32(5))
#endif
            );
#if C100_FIELD_PLAN_CARRY_SUPPORTED
            field_mode=steps; // already computed, zero in every nonextended lane
#endif
            const auto negative=_mm256_and_si256(_mm256_cmpgt_epi32(zero,dx),one);
            const auto ysc=_mm256_add_epi32(_mm256_mullo_epi32(sc,_mm256_set1_epi32(101)),
                _mm256_add_epi32(coefficient_dy,_mm256_set1_epi32(50)));
            const auto coefficient_row=_mm256_add_epi32(_mm256_mullo_epi32(ysc,_mm256_set1_epi32(20)),
                _mm256_add_epi32(_mm256_mullo_epi32(negative,_mm256_set1_epi32(10)),phase));
            const auto token=_mm256_or_si256(_mm256_set1_epi32(int(c100sharedtc::kExtensionTag)),
                _mm256_or_si256(_mm256_slli_epi32(coefficient_row,3),steps));
            row=_mm256_blendv_epi8(row,token,extended);
            // Original extended-FAR describe_core returns with edge=0 and
            // second_row=resolved; stored_far above preserved those sentinels.
        }

        // Original block_dyb: threshold count * 2 plus (dy>0). Reuse ay/far
        // classification instead of an additional per-lane byte-table lookup.
        auto bucket=_mm256_add_epi32(_mm256_cmpgt_epi32(ay,_mm256_set1_epi32(12)),far_mask);
        bucket=_mm256_add_epi32(bucket,_mm256_cmpgt_epi32(ay,_mm256_set1_epi32(150)));
        bucket=_mm256_add_epi32(bucket,_mm256_cmpgt_epi32(ay,_mm256_set1_epi32(400)));
        bucket=_mm256_slli_epi32(_mm256_sub_epi32(zero,bucket),1);
        const auto block=_mm256_add_epi32(
#if C100_BATCH_CORRECTION_PLAN
            block_base,
#else
            _mm256_set1_epi32(int(kNoBlock)),
#endif
            _mm256_add_epi32(bucket,_mm256_and_si256(_mm256_cmpgt_epi32(dy,zero),one)));
        _mm256_store_si256(reinterpret_cast<__m256i*>(out.block),block);

#if C100_FIELD_PIPELINE
        if constexpr(Fields) {
#if C100_UNIFIED_COST_OWNER
            if(far_edge_coeff_record_mode_) {
                // All addresses are byte units; no physical address is a row token.
                const auto main_address=_mm256_add_epi32(row,_mm256_add_epi32(tc,_mm256_srli_epi32(tc,2)));
                const auto inner_address=_mm256_add_epi32(row,_mm256_slli_epi32(tc,1));
                const auto coefficient_row=_mm256_srli_epi32(_mm256_and_si256(row,_mm256_set1_epi32(0x3fffffff)),3);
#if C100_COMPACT77_C16
                // For live nonedge C16: r=(sc*101+dy+50)*20+key.
                // sc is already present, so r-480*sc-240 avoids a new division.
                const auto stored_coefficient_row=_mm256_sub_epi32(_mm256_sub_epi32(coefficient_row,
                    _mm256_mullo_epi32(sc,_mm256_set1_epi32(480))),_mm256_set1_epi32(240));
                const auto physical=edge_mask; // band-edge C16 uses its existing FF556 low16 too
#else
                const auto stored_coefficient_row=coefficient_row;
                const auto physical=_mm256_or_si256(_mm256_and_si256(edge_mask,stored),far_mask);
#endif
                const auto coeff_index=_mm256_add_epi32(_mm256_mullo_epi32(stored_coefficient_row,_mm256_set1_epi32(288)),tc);
                const auto band_coefficient=_mm256_add_epi32(_mm256_set1_epi32(int(c100unified::kCoeffOrigin)),
                    _mm256_slli_epi32(coeff_index,1));
                const auto far_address=_mm256_add_epi32(_mm256_set1_epi32(int(c100unified::kFarOrigin)),
                    _mm256_slli_epi32(edge_offset,2));
                edge_offset=_mm256_or_si256(_mm256_and_si256(main_mask,main_address),_mm256_and_si256(inner,inner_address));
                edge_offset=_mm256_or_si256(edge_offset,_mm256_and_si256(_mm256_andnot_si256(physical,extended),band_coefficient));
                edge_offset=_mm256_or_si256(edge_offset,_mm256_and_si256(physical,far_address));
                edge_offset=_mm256_and_si256(edge_offset,eligible);
#if C100_FIELD_PLAN_CARRY_SUPPORTED
                // Producer eligible is the final published direct mask. No
                // downstream mutation or scalar preparation changes these bits.
                periods_sref=field_plan_pack(periods_sref,eligible,main_mask,extended,tc,field_mode);
#endif
            }
#endif
            _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[0]),row);
            _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[1]),additive);
            _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[2]),ray);
            _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[3]),second);
            _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[4]),tc);
            _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[5]),periods_sref);
            _mm256_store_si256(reinterpret_cast<__m256i*>(out.word[6]),edge_offset);
        } else {
#endif
        // Transpose 8 field vectors into eight 32-byte descriptor prefixes.
        // Field4=INF, field5=tc|(lower=0), field6=periods|(sref<<16).
        // x86 little-endian packing and every offset are asserted above.
        const auto t0=_mm256_unpacklo_epi32(row,additive),t1=_mm256_unpackhi_epi32(row,additive);
        const auto t2=_mm256_unpacklo_epi32(ray,second),t3=_mm256_unpackhi_epi32(ray,second);
        const auto t4=_mm256_unpacklo_epi32(all,tc),t5=_mm256_unpackhi_epi32(all,tc);
        const auto t6=_mm256_unpacklo_epi32(periods_sref,edge_offset),t7=_mm256_unpackhi_epi32(periods_sref,edge_offset);
        const auto u0=_mm256_unpacklo_epi64(t0,t2),u1=_mm256_unpackhi_epi64(t0,t2);
        const auto u2=_mm256_unpacklo_epi64(t1,t3),u3=_mm256_unpackhi_epi64(t1,t3);
        const auto u4=_mm256_unpacklo_epi64(t4,t6),u5=_mm256_unpackhi_epi64(t4,t6);
        const auto u6=_mm256_unpacklo_epi64(t5,t7),u7=_mm256_unpackhi_epi64(t5,t7);
        out.row[0]=_mm256_permute2x128_si256(u0,u4,0x20);
        out.row[1]=_mm256_permute2x128_si256(u1,u5,0x20);
        out.row[2]=_mm256_permute2x128_si256(u2,u6,0x20);
        out.row[3]=_mm256_permute2x128_si256(u3,u7,0x20);
        out.row[4]=_mm256_permute2x128_si256(u0,u4,0x31);
        out.row[5]=_mm256_permute2x128_si256(u1,u5,0x31);
        out.row[6]=_mm256_permute2x128_si256(u2,u6,0x31);
        out.row[7]=_mm256_permute2x128_si256(u3,u7,0x31);
#if C100_FIELD_PIPELINE
        }
#endif
    }
