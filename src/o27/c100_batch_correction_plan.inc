#if R212_TILE_ARITHMETIC
    static_assert(R212_STRIP_HUB && R212_G_STAY && R212_HARD10_BATCH_BASE && C100_BATCH_NORMALIZED,
                  "tile arithmetic replaces the tables of the fixed strip-hub family");
    struct BatchCorrectionPlan {mutable std::uint64_t upgrade_rows=0;} batch_correction_plan_;
    void initialize_batch_correction_plan() {}

    // Scalar statement of what the tile computes, compared with the loaded tables once at startup.
    static unsigned arithmetic_y_per25(unsigned y) {return (y*2622U)>>16U;}
    static unsigned arithmetic_block_x(unsigned sx,unsigned tx) {
        const auto side=[](unsigned x){return x<76U?0U:x>89U?2U:1U;};
        const auto far=[](unsigned x){
            const int d=std::max(75-int(x),int(x)-90);
            return unsigned(d>1)+unsigned(d>4)+unsigned(d>11)+unsigned(d>29);
        };
        const unsigned ss=side(sx),ts=side(tx);
        if(ss==1U)return 10400U+unsigned(sx>82U)*1200U+ts*200U+far(tx)*40U;
        if(ts==1U)return 8000U+ss*200U+far(sx)*40U+unsigned(tx>82U)*1200U;
        if(ss==ts)return kNoBlock;
        return (ss==0U?4000U:0U)+far(sx)*200U+far(tx)*10U;
    }
    static unsigned arithmetic_block_y(unsigned ss,unsigned ts,unsigned ym_s,unsigned ym_t) {
        if(ss==1U)return unsigned(ym_s==3U)*600U+ym_t*10U;
        if(ts==1U)return ym_s*10U+unsigned(ym_t==3U)*600U;
        if(ss==ts)return 0U;
        return ym_s*1000U+ym_t*50U;
    }
    [[nodiscard]] bool batch_arithmetic_holds() {
        if(geo_vpre()[120]+geo_hpre()[550]+292U>=32768U||far3_sref_[0]>=32768U||far3_sref_[1]>=32768U)return false;
        // A group of 8 columns: the prefix where it starts, and at most one step inside it.
        auto& line=batch_prepare_.vertical_line;
        std::fill_n(line.step_at,16,std::uint8_t(8));
        for(unsigned x=0;x<120U;++x) {
            const unsigned group=x>>3U,within=x&7U,value=geo_vpre()[x];
            if(!within) {
                line.low[group]=std::uint8_t(value);line.high[group]=std::uint8_t(value>>8U);
                continue;
            }
            const unsigned step=value-geo_vpre()[x-1U];
            if(!step)continue;
            if(line.step[group]||step>255U)return false;
            line.step_at[group]=std::uint8_t(within);line.step[group]=std::uint8_t(step);
        }
        for(unsigned x=0;x<120U;++x) {
            const unsigned group=x>>3U;
            const unsigned value=unsigned(line.low[group])+(unsigned(line.high[group])<<8U)+((x&7U)>=line.step_at[group]?unsigned(line.step[group]):0U);
            if(value!=geo_vpre()[x])return false;
        }
        if(far_edge_coeff_record_mode_&&far_block_bytes_!=c100farec556::kStride)return false;
        for(unsigned y=0;y<550U;++y) {
            const unsigned per25=arithmetic_y_per25(y),per50=per25>>1U,row=per25&3U;
            const bool band=!(per50&1U);
            if(per25!=y/25U||((y*1311U)>>16U)!=per50)return false;
            if(geo_hpre()[y]!=8U*((per50+1U)>>1U))return false;
            if(geo_hb_width_[y]!=(band?14U:0U)||(band&&geo_hb_delay_[y]!=292U))return false;
            if(unsigned(block_ycode_[y])!=row*2U+unsigned(row==3U))return false;
            for(unsigned other=0;other<550U;++other) {
                const unsigned first=defect_row_cost_[y]>>16U,second=defect_row_cost_[other]>>16U;
                if((first&&first==second)!=(band&&per50==(arithmetic_y_per25(other)>>1U)))return false;
            }
            for(unsigned x=0;x<120U;++x) {
                const bool block=(x>75U&&x<90U&&band)||(x<16U&&per50<2U);
                if(((geo_cell_[y*120U+x]&3U)==1U)==block)return false;
            }
        }
        for(unsigned sx=0;sx<120U;++sx)for(unsigned tx=0;tx<120U;++tx) {
            const unsigned c=unsigned(block_side_[sx])*3U+unsigned(block_side_[tx]);
            if(unsigned(block_sx_[c][sx])+unsigned(block_tx_[c][tx])!=arithmetic_block_x(sx,tx))return false;
        }
        for(unsigned ss=0;ss<3U;++ss)for(unsigned ts=0;ts<3U;++ts)
            for(unsigned ym_s=0;ym_s<4U;++ym_s)for(unsigned ym_t=0;ym_t<4U;++ym_t) {
                const unsigned c=ss*3U+ts;
                const unsigned code_s=ym_s*2U+unsigned(ym_s==3U),code_t=ym_t*2U+unsigned(ym_t==3U);
                if(unsigned(block_sy_[c][code_s])+unsigned(block_ty_[c][code_t])!=arithmetic_block_y(ss,ts,ym_s,ym_t))return false;
            }
        return true;
    }

    // Each endpoint has a 16-bit half of the lane, source low and target high: nx is both normalized columns,
    // per25 both y/25, per50 both y/50. Everything is decided on these, so no table is read.
    __attribute__((target("avx2"),always_inline))
    inline __m256i batch_promote_arithmetic(__m256i nx,__m256i column_low,__m256i column_high,__m256i column_mid,
                                            __m256i per25,__m256i per50,__m256i row_band,
                                            __m256i candidates,__m256i& block_base,bool allow_cut,unsigned& cut_base_mask,
                                            __m256i& skip_lanes,__m256i delta,__m256i sc,__m256i tc,__m256i& pocket)const {
        const auto zero=_mm256_setzero_si256(),one=_mm256_set1_epi16(1);
        const auto source_row=_mm256_and_si256(per50,_mm256_set1_epi32(65535)),target_row=_mm256_srli_epi32(per50,16);
        const auto first=_mm256_min_epi32(source_row,target_row),last=_mm256_max_epi32(source_row,target_row);
        // An internal Block is an even y/50 strictly between the endpoints'.
        const auto crossed=_mm256_cmpgt_epi32(last,_mm256_andnot_si256(_mm256_set1_epi32(1),_mm256_add_epi32(first,_mm256_set1_epi32(2))));
        const auto cut=_mm256_and_si256(crossed,_mm256_cmpeq_epi32(column_mid,_mm256_set1_epi32(-1)));
        const auto opposite=_mm256_andnot_si256(_mm256_or_si256(_mm256_cmpeq_epi32(column_low,zero),_mm256_cmpeq_epi32(column_high,zero)),
                                                _mm256_set1_epi32(-1));
        const auto source_band=_mm256_srai_epi32(_mm256_slli_epi32(row_band,16),16);
        // Same-band rows on opposite sides are ordinary rows over the width without the Block.
        skip_lanes=_mm256_and_si256(candidates,_mm256_and_si256(opposite,
            _mm256_and_si256(source_band,_mm256_cmpeq_epi32(source_row,target_row))));
        const auto promoted=_mm256_andnot_si256(allow_cut?zero:cut,candidates);
        cut_base_mask=allow_cut?unsigned(_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_and_si256(cut,promoted)))):0U;
        if(!_mm256_movemask_ps(_mm256_castsi256_ps(promoted)))return promoted;

        const auto ym=_mm256_and_si256(per25,_mm256_set1_epi16(3));
        const auto yin=_mm256_cmpeq_epi16(ym,_mm256_set1_epi16(3));
        const auto d=_mm256_max_epi16(_mm256_sub_epi16(_mm256_set1_epi16(75),nx),_mm256_sub_epi16(nx,_mm256_set1_epi16(90)));
        const auto beyond_inner=_mm256_cmpeq_epi32(_mm256_cmpeq_epi32(_mm256_cmpgt_epi16(_mm256_abs_epi16(delta),_mm256_set1_epi16(16)),zero),zero);
        pocket=batch_pocket_raise(_mm256_and_si256(_mm256_and_si256(row_band,_mm256_cmpgt_epi16(_mm256_set1_epi16(10),d)),
            _mm256_andnot_si256(_mm256_cmpeq_epi32(source_row,target_row),_mm256_and_si256(opposite,beyond_inner))),d,column_low,delta,sc,tc);
        const auto db=_mm256_sub_epi16(zero,_mm256_add_epi16(
            _mm256_add_epi16(_mm256_cmpgt_epi16(d,one),_mm256_cmpgt_epi16(d,_mm256_set1_epi16(4))),
            _mm256_add_epi16(_mm256_cmpgt_epi16(d,_mm256_set1_epi16(11)),_mm256_cmpgt_epi16(d,_mm256_set1_epi16(29)))));
        const auto cross=_mm256_add_epi32(_mm256_and_si256(column_low,_mm256_set1_epi32(4000)),_mm256_add_epi32(
            _mm256_madd_epi16(db,_mm256_set1_epi32(200|(10<<16))),_mm256_madd_epi16(ym,_mm256_set1_epi32(1000|(50<<16)))));
        // A strip row: the end in the columns gives column and row band, the other end its class.
        const auto within=_mm256_add_epi16(
            _mm256_and_si256(_mm256_and_si256(column_mid,_mm256_cmpgt_epi16(nx,_mm256_set1_epi16(82))),_mm256_set1_epi16(1200)),
            _mm256_and_si256(yin,_mm256_set1_epi16(600)));
        const auto side=_mm256_add_epi16(one,_mm256_sub_epi16(column_low,column_high));
        const auto outer=_mm256_mullo_epi16(_mm256_add_epi16(_mm256_add_epi16(_mm256_mullo_epi16(side,_mm256_set1_epi16(20)),
            _mm256_slli_epi16(db,2)),ym),_mm256_set1_epi16(10));
        const auto source_mid=_mm256_srai_epi32(_mm256_slli_epi32(column_mid,16),16);
        const auto strip=_mm256_add_epi32(_mm256_blendv_epi8(_mm256_set1_epi32(8000),_mm256_set1_epi32(10400),source_mid),
            _mm256_madd_epi16(_mm256_blendv_epi8(_mm256_blend_epi16(outer,within,0xaa),_mm256_blend_epi16(within,outer,0xaa),source_mid),one));
        auto base=_mm256_blendv_epi8(strip,_mm256_set1_epi32(int(kNoBlock)),_mm256_cmpeq_epi32(column_mid,zero));
        base=_mm256_blendv_epi8(base,cross,opposite);
        block_base=_mm256_blendv_epi8(block_base,base,_mm256_andnot_si256(skip_lanes,promoted));
        return promoted;
    }
#else
// R188: immutable combinations of the loaded architecture's correction state.
// These are geometry parameters, not query answers or additional model values.
    struct BatchCorrectionPlan {
        std::array<int,550> row_kind{};
        std::array<int,120*120> block_x{};
        std::array<int,9*8*8> block_y{};
        mutable std::uint64_t upgrade_rows=0;
    } batch_correction_plan_;
    static_assert(sizeof(BatchCorrectionPlan)==62112,"R188 fixed correction metadata");

    void initialize_batch_correction_plan() {
        // All three original loaders completed before initialize_fused_ports.
        // R146 binds four internal 76..89 Blocks. The two boundary Blocks
        // cannot be strictly straddled by normalized y in [0,549].
        for(unsigned y=0;y<550;++y) {
#if R212_STRIP_HUB
            // The four internal Blocks: rows 100..149, 200..249, 300..349 and 400..449.
            const unsigned cut_signature=[&](){
                unsigned below=0,above=0;
                for(unsigned i=0;i<4U;++i) {
                    below|=unsigned(y<(i+1U)*100U)<<i;
                    above|=unsigned(y>(i+1U)*100U+49U)<<i;
                }
                return below|(above<<4U);
            }();
#else
            const unsigned cut_signature=mandatory_cut_.row_cut_signature(y);
#endif
            batch_correction_plan_.row_kind[y]=int(cut_signature|
                ((defect_row_cost_[y]>>16U)<<8U)|(unsigned(block_ycode_[y])<<11U));
        }
        for(unsigned sx=0;sx<120;++sx)for(unsigned tx=0;tx<120;++tx) {
            const unsigned c=unsigned(block_side_[sx])*3U+unsigned(block_side_[tx]);
            const unsigned x=unsigned(block_sx_[c][sx])+unsigned(block_tx_[c][tx]);
            if(x>65535U)throw std::runtime_error("R188 combined Block x range");
            batch_correction_plan_.block_x[sx*120U+tx]=int(x|(c<<16U));
        }
        for(unsigned c=0;c<9;++c)for(unsigned sy=0;sy<8;++sy)for(unsigned ty=0;ty<8;++ty)
            batch_correction_plan_.block_y[c*64U+sy*8U+ty]=
                int(block_sy_[c][sy])+int(block_ty_[c][ty]);
    }

    __attribute__((target("avx2"),always_inline))
    inline __m256i batch_promote_corrections(__m256i sx,__m256i sy,__m256i tx,__m256i ty,
                                            __m256i candidates,__m256i& block_base
#if R212_HARD10_BATCH_BASE
                                            ,bool allow_cut,unsigned& cut_base_mask
#endif
#if R212_G_STAY
                                            ,__m256i& skip_lanes
#endif
                                            )const {
        const auto zero=_mm256_setzero_si256(),one=_mm256_set1_epi32(1);
        // Candidate coordinates are the real normalized endpoints, not center
        // deltas or raw port locations. Inactive indices are zero before load.
        sx=_mm256_and_si256(sx,candidates);sy=_mm256_and_si256(sy,candidates);
        tx=_mm256_and_si256(tx,candidates);ty=_mm256_and_si256(ty,candidates);
        const auto sr=_mm256_i32gather_epi32(batch_correction_plan_.row_kind.data(),sy,4);
        const auto tr=_mm256_i32gather_epi32(batch_correction_plan_.row_kind.data(),ty,4);
        const auto nibble=_mm256_set1_epi32(15);
        const auto sb=_mm256_and_si256(sr,nibble),tb=_mm256_and_si256(tr,nibble);
        const auto sa=_mm256_and_si256(_mm256_srli_epi32(sr,4),nibble);
        const auto ta=_mm256_and_si256(_mm256_srli_epi32(tr,4),nibble);
        const auto crossed=_mm256_or_si256(_mm256_and_si256(sb,ta),_mm256_and_si256(sa,tb));
        const auto unique=_mm256_and_si256(_mm256_cmpgt_epi32(crossed,zero),
            _mm256_cmpeq_epi32(_mm256_and_si256(crossed,_mm256_sub_epi32(crossed,one)),zero));
        const auto minx=_mm256_min_epi32(sx,tx),maxx=_mm256_max_epi32(sx,tx);
        const auto inside=_mm256_and_si256(_mm256_cmpgt_epi32(minx,_mm256_set1_epi32(75)),
                                           _mm256_cmpgt_epi32(_mm256_set1_epi32(90),maxx));
        // Fast43: every structural cut count requires the one original scalar
        // continuation for actual B/V/C. Non-gate direct rows remain unchanged.
        const auto cut=_mm256_and_si256(inside,_mm256_cmpgt_epi32(crossed,zero));
        const auto sbnd=_mm256_and_si256(_mm256_srli_epi32(sr,8),_mm256_set1_epi32(7));
        const auto tbnd=_mm256_and_si256(_mm256_srli_epi32(tr,8),_mm256_set1_epi32(7));
        const auto opposite=_mm256_and_si256(_mm256_cmpgt_epi32(_mm256_set1_epi32(76),minx),
                                             _mm256_cmpgt_epi32(maxx,_mm256_set1_epi32(89)));
        // Conservative for both G widths: every finite row_defect_detour has
        // the same nonzero loaded band ID. Possible G rows retain scalar logic.
        const auto g=_mm256_and_si256(opposite,_mm256_and_si256(_mm256_cmpgt_epi32(sbnd,zero),
                                                               _mm256_cmpeq_epi32(sbnd,tbnd)));
#if R212_HARD10_BATCH_BASE
        // F11/S3 has no R137 contribution, no model, and no Row2 cap. Its
        // remaining gate value is precisely max(complete ordinary B0,L).
        // Only Pipeline=true callers can carry L to the final value consumer.
        static_assert(R212_R137_STAGE==3 && R212_DIAG_BYPASS_ROW2==1 &&
                      R212_DIAG_BYPASS_R137==1 && R212_DISTRIBUTION_COUNTS==0,
                      "batch-base requires the fixed counter-free F11 family");
        static_assert(C100_P44_CERTS==0 && C100_LASTNET_PROFILE==0,
                      "batch-base inherits the complete ordinary descriptor domain");
#if R212_G_STAY
        // Same-band rows on opposite sides are ordinary rows over the width without the Block.
        skip_lanes=_mm256_and_si256(g,candidates);
        const auto blocked=allow_cut?zero:cut;
#else
        const auto blocked=allow_cut?g:_mm256_or_si256(cut,g);
#endif
        const auto promoted=_mm256_andnot_si256(blocked,candidates);
        cut_base_mask=allow_cut?unsigned(_mm256_movemask_ps(
            _mm256_castsi256_ps(_mm256_and_si256(cut,promoted)))):0U;
#else
        const auto promoted=_mm256_andnot_si256(_mm256_or_si256(cut,g),candidates);
#endif
        if(!_mm256_movemask_ps(_mm256_castsi256_ps(promoted)))return promoted;

        const auto xindex=_mm256_and_si256(promoted,
            _mm256_add_epi32(_mm256_mullo_epi32(sx,_mm256_set1_epi32(120)),tx));
        const auto xword=_mm256_i32gather_epi32(batch_correction_plan_.block_x.data(),xindex,4);
        const auto ymask=_mm256_set1_epi32(7);
        const auto ys=_mm256_and_si256(_mm256_srli_epi32(sr,11),ymask);
        const auto yt=_mm256_and_si256(_mm256_srli_epi32(tr,11),ymask);
        const auto yindex=_mm256_and_si256(promoted,_mm256_add_epi32(
            _mm256_slli_epi32(_mm256_srli_epi32(xword,16),6),
            _mm256_add_epi32(_mm256_slli_epi32(ys,3),yt)));
        const auto ypart=_mm256_i32gather_epi32(batch_correction_plan_.block_y.data(),yindex,4);
        const auto base=_mm256_add_epi32(_mm256_and_si256(xword,_mm256_set1_epi32(65535)),ypart);
#if R212_G_STAY
        block_base=_mm256_blendv_epi8(block_base,base,_mm256_andnot_si256(skip_lanes,promoted));
#else
        block_base=_mm256_blendv_epi8(block_base,base,promoted);
#endif
        return promoted;
    }
#endif // R212_TILE_ARITHMETIC
