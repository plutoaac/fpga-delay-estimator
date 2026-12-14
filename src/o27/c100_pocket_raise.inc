// A row with an end in a band row within 10 columns of the Blocks, and the other end across them in another band.
// The free tables let that end use a long Net which lands in a Block, or a short one back over a Line, so they read low.
// A small table holds the typical raise by the end's class, its column and whether the other end lies above. It comes
// from the exact first and last Nets of unlabeled requests, not from Gold. One read per row; if both ends qualify, the target's.
private:
    static constexpr std::size_t kPocketSourceCells=208U*40U,kPocketCells=kPocketSourceCells+288U*40U;
    alignas(64) static constexpr std::uint8_t kPocketRaise[kPocketCells+4U]={
#include "c100_pocket_raise_table.inc"
    };
    [[nodiscard]] static unsigned pocket_raise(unsigned sc,unsigned tc,int sx,int sy,int tx,int ty) {
        if(sy/50==ty/50||(std::abs(tx-sx)<=16&&std::abs(ty-sy)<=16))return 0U;
        const auto cell=[](int x,int y,int ox,int oy) {
            if((y/50)&1)return -1;
            if(x>=66&&x<=75&&ox>89)return (x-66)*2+int(oy>y);
            if(x>=90&&x<=99&&ox<76)return (x-80)*2+int(oy>y);
            return -1;
        };
        const int target=cell(tx,ty,sx,sy);
        if(target>=0)return kPocketRaise[kPocketSourceCells+tc*40U+unsigned(target)];
        const int source=cell(sx,sy,tx,ty);
        return source>=0?kPocketRaise[sc*40U+unsigned(source)]:0U;
    }
    // The same on a tile. Each endpoint has a 16-bit half of the lane, source low and target high. ends marks the half of
    // an end in a pocket, d is its columns beyond the Blocks less one, delta holds dx low and dy high.
    __attribute__((target("avx2"),always_inline))
    static inline __m256i batch_pocket_raise(__m256i ends,__m256i d,__m256i column_low,__m256i delta,__m256i sc,__m256i tc) {
        const auto zero=_mm256_setzero_si256();
        const auto code=_mm256_blendv_epi8(_mm256_add_epi16(d,_mm256_set1_epi16(10)),_mm256_sub_epi16(_mm256_set1_epi16(9),d),column_low);
        const auto cell=_mm256_add_epi16(code,code);
        const auto dy=_mm256_srai_epi32(delta,16);
        const auto at_target=_mm256_srai_epi32(ends,16);
        const auto any=_mm256_or_si256(at_target,_mm256_srai_epi32(_mm256_slli_epi32(ends,16),16));
        const auto forty=_mm256_set1_epi32(40);
        const auto source_cell=_mm256_sub_epi32(_mm256_add_epi32(_mm256_madd_epi16(sc,forty),_mm256_and_si256(cell,_mm256_set1_epi32(65535))),_mm256_cmpgt_epi32(dy,zero));
        const auto target_cell=_mm256_sub_epi32(_mm256_add_epi32(_mm256_add_epi32(_mm256_madd_epi16(tc,forty),_mm256_srli_epi32(cell,16)),_mm256_set1_epi32(int(kPocketSourceCells))),_mm256_cmpgt_epi32(zero,dy));
        return _mm256_and_si256(_mm256_mask_i32gather_epi32(zero,reinterpret_cast<const int*>(kPocketRaise),
            _mm256_blendv_epi8(source_cell,target_cell,at_target),any,1),_mm256_set1_epi32(255));
    }
