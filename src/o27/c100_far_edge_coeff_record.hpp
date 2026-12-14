#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <immintrin.h>
#include "c100_gather.hpp"
#include <stdexcept>

// J is a u32 element; ray is a physical-class byte offset.
namespace pango::c100farec556 {
inline constexpr std::size_t kSources=208,kTargets=288,kColumns=119,kGroups=208U*2U*12U;
inline constexpr std::size_t kRows=kGroups*kColumns,kValues=kRows*kTargets,kBlocks=kGroups*kTargets;
inline constexpr std::size_t kTemporaryBytes=kValues+64U,kWordsPerBlock=139U,kStride=556U;
inline constexpr std::size_t kPayloadWords=kBlocks*kWordsPerBlock,kStorageWords=kPayloadWords+16U;
inline constexpr std::size_t kOwnerBytes=4U*kStorageWords,kMaxClasses=139U,kExtensionKeys=20U;
inline constexpr std::size_t kCompactRows=kSources*77U*kExtensionKeys;
inline constexpr std::size_t kCompactValues=kCompactRows*kTargets,kCompactStorageValues=kCompactValues+8U;
inline constexpr std::size_t kEdgeCoefficientValues=kBlocks*kExtensionKeys;
static_assert(kRows==594048U && kValues==171085824U && kBlocks==1437696U,"fixed public domain");
static_assert(kOwnerBytes==799359040U && kStride==4U*kWordsPerBlock,"fixed556 owner");
static_assert(kCompactValues==92252160U && 2U*kCompactStorageValues==184504336U &&
              kEdgeCoefficientValues==28753920U,"complete split C16 physical owners");
static_assert(kOwnerBytes<0x7fffffffU,"signed byte gather address");
// Logical C16 tokens retain the original101-dy row convention. Only storage changes.
inline constexpr unsigned logical_row(std::uint32_t token) {return (token&0x3fffffffU)>>3U;}
inline constexpr bool coefficient_edge_row(unsigned r) {const auto y=(r/20U)%101U;return y<12U || y>=89U;}
inline constexpr unsigned compact_row(unsigned r) {return r-480U*(r/2020U)-240U;}
inline constexpr std::uint32_t compact_index(std::uint32_t token,unsigned tc) {
    return compact_row(logical_row(token))*288U+tc;
}
inline constexpr std::uint32_t coefficient_word_from_row(unsigned r,unsigned tc) {
    const auto ysc=r/20U,sc=ysc/101U,y=ysc%101U;
    const auto group=sc*24U+(y<12U?12U+11U-y:y-89U);
    return (group*288U+tc)*139U+119U+r%20U;
}
inline constexpr std::uint32_t coefficient_word(std::uint32_t token,unsigned tc) {
    return coefficient_word_from_row(logical_row(token),tc);
}
inline constexpr unsigned extension_slot(int dx) {const auto a=unsigned(dx<0?-dx:dx);return 119U+10U*unsigned(dx<0)+a%10U;}
// Exact row/2020 for the entire original r range0..420159. Sc is at most207.
__attribute__((target("avx2"),always_inline))
inline __m256i compact_row8(__m256i row) {
    const auto factor=_mm256_set1_epi32(2126222);
    const auto even=_mm256_srli_epi64(_mm256_mul_epu32(row,factor),32);
    const auto odd=_mm256_slli_epi64(_mm256_srli_epi64(_mm256_mul_epu32(_mm256_srli_epi64(row,32),factor),32),32);
    auto q=_mm256_or_si256(even,odd);
    // ceil(2^32/2020) can overestimate by at most1; make the division exact.
    q=_mm256_add_epi32(q,_mm256_cmpgt_epi32(_mm256_mullo_epi32(q,_mm256_set1_epi32(2020)),row));
    return _mm256_sub_epi32(_mm256_sub_epi32(row,_mm256_mullo_epi32(q,_mm256_set1_epi32(480))),_mm256_set1_epi32(240));
}
inline constexpr bool profile(std::uint64_t base_max,std::uint64_t arc_max) {
    return base_max<=65534U && arc_max<=65534U-base_max && base_max+arc_max<=65534U-255U;
}
inline constexpr std::size_t q_index(std::size_t group,unsigned tc,unsigned x) {
    return (group*kTargets+tc)*kColumns+x;
}
inline constexpr std::uint32_t absolute_index(std::uint32_t row,unsigned tc) {
    return static_cast<std::uint32_t>((std::size_t(row)/kColumns*kTargets+tc)*kWordsPerBlock+row%kColumns);
}
struct ClassLayout {
    std::array<std::uint16_t,kColumns> stored_classes{};
    std::array<std::uint16_t,kMaxClasses> record_offsets{};
    std::array<std::uint16_t,kExtensionKeys> extension_classes{};
    std::array<std::uint16_t,kWordsPerBlock> word_classes{};
};
inline ClassLayout make_layout(const std::uint16_t* full,unsigned classes) {
    if(classes<kExtensionKeys || classes>kMaxClasses)throw std::runtime_error("edge coefficient class count");
    ClassLayout m;
    std::array<unsigned,kMaxClasses> full_count{},slot_count{};
    for(unsigned i=0;i<239U;++i) {
        if(full[i]>=classes)throw std::runtime_error("full physical class index");
        ++full_count[full[i]];
    }
    for(unsigned x=0;x<kColumns;++x) {
        const auto c=full[x+60U];m.stored_classes[x]=c;
        if(!slot_count[c]++)m.record_offsets[c]=std::uint16_t(4U*x+2U);
    }
    for(unsigned key=0;key<kExtensionKeys;++key) {
        const auto phase=key%10U,c=classes-(key<10U?10U:20U)+phase;
        for(unsigned step=1;step<=6U;++step) {
            const int dx=(key<10U?1:-1)*int(50U+phase+10U*step);
            if(full[unsigned(dx+119)]!=c)throw std::runtime_error("full120 dx coefficient/class mapping");
        }
        m.extension_classes[key]=std::uint16_t(c);++slot_count[c];
        m.record_offsets[c]=std::uint16_t(4U*(119U+key)+2U);
    }
    unsigned duplicates=0;
    for(unsigned c=0;c<classes;++c) {
        if(!full_count[c] || !slot_count[c])throw std::runtime_error("missing physical record class");
        duplicates+=slot_count[c]-1U;
        if(m.record_offsets[c]>554U || (m.record_offsets[c]&3U)!=2U)throw std::runtime_error("record byte offset");
    }
    if(duplicates!=kWordsPerBlock-classes)throw std::runtime_error("complete139 class layout");
    for(unsigned x=0;x<kWordsPerBlock;++x)m.word_classes[x]=x<kColumns?m.stored_classes[x]:m.extension_classes[x-kColumns];
    return m;
}
// Records fill the high half of each word; the low half stays as converted.
inline void scatter_block(std::uint32_t* dst,const std::uint16_t* records,const ClassLayout& m) {
    auto* halves=reinterpret_cast<unsigned char*>(dst);
    for(unsigned x=0;x<kWordsPerBlock;++x)std::memcpy(halves+4U*x+2U,records+m.word_classes[x],2U);
}
struct ConversionStats {std::uint64_t values=0,minimum=UINT32_MAX,maximum=0;};
// Smaller group count exists only for the fixture; production uses all groups.
template<class BaseRead>
inline ConversionStats convert_public(std::size_t groups,unsigned columns,unsigned targets,
    const BaseRead& bases,const std::uint16_t* arcs,const std::uint8_t* q,
    bool packed,std::uint32_t* out,std::uint8_t* legacy,const std::uint16_t* edge_offsets,unsigned legacy_stride) {
    if(columns!=kColumns || targets!=kTargets)throw std::runtime_error("edge_coeff_record fixed conversion shape");
    ConversionStats s;
    for(std::size_t group=0;group<groups;++group)for(unsigned tc=0;tc<targets;++tc) {
        const auto block=group*targets+tc;
        for(unsigned x=0;x<columns;++x) {
            const auto code=q[block*columns+x];
            const std::uint32_t decoded=std::uint32_t(bases[group*columns+x])+arcs[tc]+code;
            if(packed) {
                if(decoded>65534U)throw std::runtime_error("edge_coeff_record profile/decoded disagreement");
                auto& value=out[block*kWordsPerBlock+x];value=decoded; // initializes high16=0
                if(value!=decoded)throw std::runtime_error("edge_coeff_record conversion roundtrip");
            } else {
                auto& value=legacy[block*legacy_stride+edge_offsets[x]];value=code;
                if(value!=code)throw std::runtime_error("edge_coeff_record legacy q restoration");
            }
            s.minimum=std::min(s.minimum,std::uint64_t(decoded));
            s.maximum=std::max(s.maximum,std::uint64_t(decoded));++s.values;
        }
        if(packed)for(unsigned w=kColumns;w<kWordsPerBlock;++w)out[block*kWordsPerBlock+w]=0;
    }
    return s;
}
// The packed path of convert_public for all groups, base values read as u16 bytes.
__attribute__((target("avx2")))
inline ConversionStats convert_public_packed(const unsigned char* bases,const std::uint16_t* arcs,const std::uint8_t* q,std::uint32_t* out) {
    ConversionStats s;
    auto smallest=_mm256_set1_epi32(-1),largest=_mm256_setzero_si256();
    for(std::size_t group=0;group<kGroups;++group)for(unsigned tc=0;tc<kTargets;++tc) {
        const auto block=group*kTargets+tc;
        const auto* b=bases+2U*group*kColumns;
        const auto* code=q+block*kColumns;
        auto* word=out+block*kWordsPerBlock;
        const auto arc=_mm256_set1_epi32(arcs[tc]);
        unsigned x=0;
        for(;x+8U<=kColumns;x+=8U) {
            const auto value=_mm256_add_epi32(_mm256_add_epi32(
                _mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(b+2U*x))),arc),
                _mm256_cvtepu8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(code+x))));
            smallest=_mm256_min_epu32(smallest,value);largest=_mm256_max_epu32(largest,value);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(word+x),value);
        }
        for(;x<kColumns;++x) {
            std::uint16_t base;std::memcpy(&base,b+2U*x,2U);
            const std::uint32_t value=std::uint32_t(base)+arcs[tc]+code[x];
            word[x]=value;s.minimum=std::min(s.minimum,std::uint64_t(value));s.maximum=std::max(s.maximum,std::uint64_t(value));
        }
        std::fill(word+kColumns,word+kWordsPerBlock,std::uint32_t(0));
    }
    alignas(32) std::uint32_t lanes[8];
    _mm256_store_si256(reinterpret_cast<__m256i*>(lanes),smallest);
    for(const auto v:lanes)s.minimum=std::min(s.minimum,std::uint64_t(v));
    _mm256_store_si256(reinterpret_cast<__m256i*>(lanes),largest);
    for(const auto v:lanes)s.maximum=std::max(s.maximum,std::uint64_t(v));
    if(s.maximum>65534U)throw std::runtime_error("edge_coeff_record profile/decoded disagreement");
    s.values=kValues;
    return s;
}
__attribute__((target("avx2"),always_inline))
inline __m256i gather_bytes8(const std::uint32_t* data,__m256i byte_index,__m256i mask) {
    return _mm256_mask_i32gather_epi32(_mm256_setzero_si256(),reinterpret_cast<const int*>(data),
        _mm256_and_si256(byte_index,mask),mask,1);
}
__attribute__((target("avx2"),always_inline))
inline __m256i gather_words8(const std::uint32_t* data,__m256i index,__m256i mask) {
    return _mm256_mask_i32gather_epi32(_mm256_setzero_si256(),reinterpret_cast<const int*>(data),
        _mm256_and_si256(index,mask),mask,4);
}

}
