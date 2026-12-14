// Private Fields.word5 format; included inside the kernel class.
// Other profiles and PreparedAccess retain their complete original formats.
#ifndef C100_FIELD_PLAN_CARRY
#define C100_FIELD_PLAN_CARRY 0
#endif
#if C100_FIELD_PLAN_CARRY != 0 && C100_FIELD_PLAN_CARRY != 1
#error "C100_FIELD_PLAN_CARRY must be 0 or 1"
#endif
#define C100_FIELD_PLAN_CARRY_SUPPORTED (C100_FIELD_PLAN_CARRY && C100_UNIFIED_COST_OWNER && C100_MAIN_PACKED10 && C100_COEFF16_BIASED && C100_FIELD_PIPELINE && C100_FAR_EDGE_COEFF_RECORD_SUPPORTED)
#if C100_FIELD_PLAN_CARRY_SUPPORTED
    // Direct endpoints are within y[0,549]; batch_describe8 computes
    // max(0,abs(dy)-39)/12 <= 42. No asset or observed-sample bound.
    static_assert(kBandY==50 && kQueryX==119 && (549-39)/12==42 && 42<64,
                  "private plan period domain");
    static constexpr std::uint32_t kFieldPlanClean=0xffff003fU;
    static std::uint32_t field_plan_clean(std::uint32_t word) {
        return word&kFieldPlanClean;
    }
    template<unsigned Bit>
    __attribute__((target("avx2"),always_inline))
    static inline __m256i field_plan_bit(__m256i word) {
        static_assert(Bit<32,"plan bit");
        return _mm256_srai_epi32(_mm256_slli_epi32(word,31U-Bit),31);
    }
    __attribute__((target("avx2"),always_inline))
    static inline __m256i field_plan_pack(__m256i packed,__m256i valid,
        __m256i main,__m256i extended,__m256i tc,__m256i mode) {
        // 0..5 periods, 6 main, 7..8 tc%4, 9 extended, 10..12 C16 mode,
        // 13 valid, 14 set by the caller for a lane with an inner floor, 15 zero; high16 sref is never touched.
        auto plan=_mm256_or_si256(_mm256_and_si256(main,_mm256_set1_epi32(1U<<6)),
                                 _mm256_and_si256(extended,_mm256_set1_epi32(1U<<9)));
        plan=_mm256_or_si256(plan,_mm256_slli_epi32(_mm256_and_si256(tc,_mm256_set1_epi32(3)),7));
        plan=_mm256_or_si256(plan,_mm256_slli_epi32(mode,10));
        plan=_mm256_or_si256(plan,_mm256_and_si256(valid,_mm256_set1_epi32(1U<<13)));
        return _mm256_or_si256(packed,plan);
    }
#endif
