// Member definitions, active only for the fixed original-FAR330 main_packed10 candidate.
    __attribute__((target("avx2")))
    void pack_main_packed10_row_group(unsigned sc,int dy,const std::uint16_t* base,const std::uint8_t* outer) {
        static_assert(c100sharedtc::kColumns==119U && c100sharedtc::kTargets==288U,"unchanged producer domain");
        // Four 10-bit values make five bytes, lowest target first: the layout of c100mainpacked10::put.
        const auto bias=_mm256_set1_epi16(289),pair_weights=_mm256_set1_epi32(0x04000001);
        const auto low32=_mm256_set1_epi64x(0xffffffffLL);
        const auto squeeze=_mm256_setr_epi8(0,1,2,3,4,8,9,10,11,12,-1,-1,-1,-1,-1,-1,0,1,2,3,4,8,9,10,11,12,-1,-1,-1,-1,-1,-1);
        auto smallest=_mm256_set1_epi16(-1),largest=_mm256_setzero_si256();
        for(unsigned x0=0;x0<119U;x0+=16U) {
            std::uint8_t* anchors[16]{};
            std::uint8_t* packed[16]{};
            const unsigned count=std::min(16U,119U-x0);
            for(unsigned lane=0;lane<count;++lane) {
                const unsigned x=x0+lane;const int dx=int(x)-59;
                if(c100sharedtc::inner(dx,dy)){++shared_tc_stats_.shadow_rows;continue;}
                ++shared_tc_stats_.main_rows;shared_tc_stats_.outer_stored_values+=288U;
                if(dx>=-39 && dx<=39) {
                    packed[lane]=reinterpret_cast<std::uint8_t*>(main_packed10_arena_.data()+c100sharedtc::main_offset(sc,dx,dy)/4U);
                    ++main_packed10_rows_;
                } else {
                    anchors[lane]=main_packed10_anchors_.data()+c100mainpacked10::anchor_offset(sc,dy,dx);
                    c100sharedtc::write_u16(anchors[lane],base[x]);++main_packed10_anchor_rows_;
                }
            }
            for(unsigned tc=0;tc<288U;tc+=16U) {
                __m128i block[16];
                for(unsigned lane=0;lane<16;++lane)block[lane]=_mm_loadu_si128(reinterpret_cast<const __m128i*>(outer+std::size_t(tc+lane)*128U+x0));
                transpose16x16_u8(block);
                const auto arc=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(shared_tc_min_arc_.data()+tc));
                for(unsigned lane=0;lane<count;++lane) {
                    if(anchors[lane]) {
                        _mm_storeu_si128(reinterpret_cast<__m128i*>(anchors[lane]+2U+tc),block[lane]);
                        main_packed10_anchor_values_+=16U;
                    } else if(packed[lane]) {
                        // Saturation keeps any overflow visible to the range check below.
                        const auto value=_mm256_adds_epu16(_mm256_adds_epu16(_mm256_set1_epi16(short(base[x0+lane])),arc),
                            _mm256_cvtepu8_epi16(block[lane]));
                        smallest=_mm256_min_epu16(smallest,value);largest=_mm256_max_epu16(largest,value);
                        const auto pairs=_mm256_madd_epi16(_mm256_sub_epi16(value,bias),pair_weights);
                        const auto fours=_mm256_or_si256(_mm256_and_si256(pairs,low32),_mm256_slli_epi64(_mm256_srli_epi64(pairs,32),20));
                        const auto bytes=_mm256_shuffle_epi8(fours,squeeze);
                        const auto first=_mm256_castsi256_si128(bytes),second=_mm256_extracti128_si256(bytes,1);
                        const std::uint16_t first_tail=std::uint16_t(_mm_extract_epi16(first,4)),second_tail=std::uint16_t(_mm_extract_epi16(second,4));
                        auto* out=packed[lane]+tc/16U*20U;
                        _mm_storel_epi64(reinterpret_cast<__m128i*>(out),first);std::memcpy(out+8U,&first_tail,2U);
                        _mm_storel_epi64(reinterpret_cast<__m128i*>(out+10U),second);std::memcpy(out+18U,&second_tail,2U);
                        main_packed10_values_+=16U;main_packed10_checks_+=16U;
                    }
                }
            }
        }
        const std::uint32_t low=std::uint32_t(_mm_extract_epi16(_mm_minpos_epu16(_mm_min_epu16(
            _mm256_castsi256_si128(smallest),_mm256_extracti128_si256(smallest,1))),0));
        const std::uint32_t high=65535U-std::uint32_t(_mm_extract_epi16(_mm_minpos_epu16(_mm_xor_si128(_mm_max_epu16(
            _mm256_castsi256_si128(largest),_mm256_extracti128_si256(largest,1)),_mm_set1_epi8(-1))),0));
        if((low<289U && high) || high>1312U)throw std::runtime_error("main_packed10 complete public range exceeded");
        main_packed10_min_=std::min(main_packed10_min_,low);main_packed10_max_=std::max(main_packed10_max_,high);
    }
    std::uint32_t main_packed10_escape_value(std::uint32_t token,unsigned tc)const {
        const unsigned payload=token&~c100sharedtc::kExtensionTag,cr=payload>>3U,mode=payload&7U;
        const unsigned ysc=cr/20U,sc=ysc/101U,phase=cr%10U;
        const int dy=int(ysc%101U)-50,sign=(cr%20U)>=10U?-1:1;
        const auto key=std::uint32_t(std::size_t(cr)*288U+tc);
        if(main_packed10_ready_ && !c100sharedtc::edge(dy)) {
            const auto& e=c100mainpacked10::find_exception(main_packed10_exceptions_,key);
            return c100mainpacked10::pair_value(e.low,e.high,mode);
        }
        // Per-source VERIFY_PACK may read new anchor tokens before C16 exists.
        // Read complete original C8 pairs directly, never recursively row_token.
        std::uint32_t low,high;
        if(!c100sharedtc::edge(dy)) {
            const auto* lp=main_packed10_anchors_.data()+c100mainpacked10::anchor_offset(sc,dy,sign*int(40U+phase));
            const auto* hp=main_packed10_anchors_.data()+c100mainpacked10::anchor_offset(sc,dy,sign*int(50U+phase));
            low=c100sharedtc::read_u16(lp)+shared_tc_min_arc_[tc]+lp[2U+tc];
            high=c100sharedtc::read_u16(hp)+shared_tc_min_arc_[tc]+hp[2U+tc];
        } else {
            low=shared_tc_edge_value(c100sharedtc::edge_index(sc,sign*int(40U+phase),dy),tc);
            high=shared_tc_edge_value(c100sharedtc::edge_index(sc,sign*int(50U+phase),dy),tc);
        }
        return c100mainpacked10::pair_value(low,high,mode);
    }
    std::uint32_t main_packed10_extension_value(std::uint32_t token,unsigned tc)const {
        if(main_packed10_ready_) {
            const std::uint16_t code=horizontal_coefficient_code(token,tc);
            if(code!=c100sharedtc::kCoefficient16Escape)return c100sharedtc::coefficient16_value(code,token&7U);
        }
        return main_packed10_escape_value(token,tc);
    }
    void append_main_packed10_exception(std::uint32_t key,std::uint32_t low,std::uint32_t high) {
        if((!main_packed10_exceptions_.empty() && main_packed10_exceptions_.back().key>=key) ||
           c100sharedtc::coefficient16_pack(low,high)!=c100sharedtc::kCoefficient16Escape)
            throw std::runtime_error("main_packed10 exception natural order/escape");
        main_packed10_exceptions_.push_back({key,low,high});
        const auto& e=main_packed10_exceptions_.back();
        if(e.key!=key || e.low!=low || e.high!=high)throw std::runtime_error("main_packed10 exception roundtrip");
        ++main_packed10_escape_checks_;
    }
    void finish_main_packed10_coefficients() {
        if(main_packed10_escape_checks_!=main_packed10_exceptions_.size())throw std::runtime_error("main_packed10 exception coverage");
        main_packed10_ready_=true;
        decltype(main_packed10_anchors_)().swap(main_packed10_anchors_);
        report_main_packed10("coefficients_ready");
    }
    void report_main_packed10(const char* phase)const {
        if(main_packed10_rows_!=1038752U || main_packed10_values_!=299160576U ||
           main_packed10_checks_!=299160576U || main_packed10_anchor_rows_!=640640U || main_packed10_anchor_values_!=184504320U ||
           (main_packed10_min_<289U || main_packed10_max_>1312U) || main_packed10_arena_.size()!=(
#if C100_UNIFIED_COST_OWNER
               c100unified::kOwnerWords
#else
               c100mainpacked10::kArenaWords
#endif
           ) || arena_.capacity() ||
           (main_packed10_ready_ && main_packed10_anchors_.capacity()))
            throw std::runtime_error("main_packed10 complete construction/owner invariant");
        std::cerr<<"[c100-main-packed10] phase="<<phase<<" main_rows="<<main_packed10_rows_<<" main_values="<<main_packed10_values_
                 <<" roundtrip_checks="<<main_packed10_checks_<<" decoded_min="<<main_packed10_min_<<" decoded_max="<<main_packed10_max_
                 <<" stored_bits=10 fixed_bias=289 main_row_bytes=360 main_bytes=373950720 inner_bytes=130470912"
                 <<" arena_size_bytes="<<4U*main_packed10_arena_.size()<<" arena_capacity_bytes="<<4U*main_packed10_arena_.capacity()
                 <<" legacy_arena_capacity_bytes="<<arena_.capacity()<<" anchor_rows="<<main_packed10_anchor_rows_
                 <<" anchor_q_values="<<main_packed10_anchor_values_<<" anchor_size_bytes="<<main_packed10_anchors_.size()
                 <<" anchor_capacity_bytes="<<main_packed10_anchors_.capacity()<<" anchor_peak_capacity_bytes="<<main_packed10_anchor_peak_
                 <<" coefficient_ready="<<unsigned(main_packed10_ready_)<<" coefficient_capacity_bytes="<<2U*horizontal_coefficients_.capacity()
                 <<" exceptions="<<main_packed10_exceptions_.size()<<" exception_checks="<<main_packed10_escape_checks_
                 <<" exception_capacity_bytes="<<sizeof(c100mainpacked10::ExactAnchor)*main_packed10_exceptions_.capacity()
                 <<" far_stride="<<far_block_bytes_<<" far_size_bytes="<<farblk_.size()<<" FAR_stored_radius=59"
                 <<" no_clip=1 public_range_checked=1 temporary_anchor_release=1 joint_peak_unverified=1\n";
    }
