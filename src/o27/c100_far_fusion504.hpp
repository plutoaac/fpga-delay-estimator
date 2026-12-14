#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <immintrin.h>
#include <stdexcept>

// J is a u32 element; ray is a physical-class byte offset.
namespace pango::c100farfusion504 {
inline constexpr std::size_t kSources=208,kTargets=288,kColumns=119,kGroups=208U*2U*12U;
inline constexpr std::size_t kRows=kGroups*kColumns,kValues=kRows*kTargets,kBlocks=kGroups*kTargets;
inline constexpr std::size_t kTemporaryBytes=kValues+64U,kWordsPerBlock=126U,kStride=504U;
inline constexpr std::size_t kPayloadWords=kBlocks*kWordsPerBlock,kStorageWords=kPayloadWords+16U;
inline constexpr std::size_t kOwnerBytes=4U*kStorageWords,kClasses=105U,kOrphans=14U;
inline constexpr std::array<std::uint16_t,kOrphans> kOrphanClasses{{85,86,87,88,89,90,91,95,96,97,98,99,100,101}};
static_assert(kRows==594048U && kValues==171085824U && kBlocks==1437696U,"fusion504 public domain");
static_assert(kOwnerBytes==724598848U && kStride==4U*kWordsPerBlock,"fusion504 fixed owner");
static_assert(kOwnerBytes<0x7fffffffU,"fusion504 signed byte gather address");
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
    std::array<std::uint16_t,kClasses> record_offsets{};
    std::array<std::uint16_t,kOrphans> orphan_classes{};
};
inline ClassLayout make_layout(const std::uint16_t* full,unsigned classes) {
    if(classes!=kClasses)throw std::runtime_error("fusion504 class count");
    ClassLayout m;
    std::array<unsigned,kClasses> full_count{},stored_count{};
    for(unsigned i=0;i<239U;++i) {
        if(full[i]>=kClasses)throw std::runtime_error("fusion504 full class index");
        ++full_count[full[i]];
    }
    for(unsigned x=0;x<kColumns;++x) {
        const auto c=full[x+60U];m.stored_classes[x]=c;
        if(!stored_count[c]++)m.record_offsets[c]=std::uint16_t(4U*x+2U);
    }
    unsigned orphan=0,represented=0,duplicates=0;
    for(unsigned c=0;c<kClasses;++c) {
        if(!full_count[c])throw std::runtime_error("fusion504 empty full class");
        if(stored_count[c]){++represented;duplicates+=stored_count[c]-1U;}
        else {
            if(orphan>=kOrphans || c!=kOrphanClasses[orphan])throw std::runtime_error("fusion504 orphan membership");
            m.orphan_classes[orphan]=std::uint16_t(c);
            m.record_offsets[c]=std::uint16_t(476U+2U*orphan++);
        }
        if(m.record_offsets[c]>502U || (m.record_offsets[c]&1U))throw std::runtime_error("fusion504 record offset");
    }
    if(orphan!=kOrphans || represented!=91U || duplicates!=28U)throw std::runtime_error("fusion504 complete class layout");
    return m;
}
inline void scatter_block(std::uint32_t* dst,const std::uint16_t* records,const ClassLayout& m) {
    for(unsigned x=0;x<kColumns;++x) {
        const auto record=records[m.stored_classes[x]],core=std::uint16_t(dst[x]);
        dst[x]=std::uint32_t(core)|(std::uint32_t(record)<<16U);
        if((dst[x]>>16U)!=record || std::uint16_t(dst[x])!=core)throw std::runtime_error("fusion504 stored record roundtrip");
    }
    auto* bytes=reinterpret_cast<std::uint8_t*>(dst);
    for(unsigned j=0;j<kOrphans;++j) {
        const auto record=records[m.orphan_classes[j]];std::uint16_t check;
        std::memcpy(bytes+476U+2U*j,&record,2);
        std::memcpy(&check,bytes+476U+2U*j,2);
        if(check!=record)throw std::runtime_error("fusion504 orphan record roundtrip");
    }
}
struct ConversionStats {std::uint64_t values=0,minimum=UINT32_MAX,maximum=0;};
// Smaller group count exists only for the fixture; production uses all groups.
inline ConversionStats convert_public(std::size_t groups,unsigned columns,unsigned targets,
    const std::uint16_t* bases,const std::uint16_t* arcs,const std::uint8_t* q,
    bool packed,std::uint32_t* out,std::uint8_t* legacy,const std::uint16_t* edge_offsets,unsigned legacy_stride) {
    if(columns!=kColumns || targets!=kTargets)throw std::runtime_error("fusion504 fixed conversion shape");
    ConversionStats s;
    for(std::size_t group=0;group<groups;++group)for(unsigned tc=0;tc<targets;++tc) {
        const auto block=group*targets+tc;
        for(unsigned x=0;x<columns;++x) {
            const auto code=q[block*columns+x];
            const std::uint32_t decoded=std::uint32_t(bases[group*columns+x])+arcs[tc]+code;
            if(packed) {
                if(decoded>65534U)throw std::runtime_error("fusion504 profile/decoded disagreement");
                auto& value=out[block*kWordsPerBlock+x];value=decoded; // initializes high16=0
                if(value!=decoded)throw std::runtime_error("fusion504 conversion roundtrip");
            } else {
                auto& value=legacy[block*legacy_stride+edge_offsets[x]];value=code;
                if(value!=code)throw std::runtime_error("fusion504 legacy q restoration");
            }
            s.minimum=std::min(s.minimum,std::uint64_t(decoded));
            s.maximum=std::max(s.maximum,std::uint64_t(decoded));++s.values;
        }
        if(packed)for(unsigned w=kColumns;w<kWordsPerBlock;++w)out[block*kWordsPerBlock+w]=0;
    }
    return s;
}
__attribute__((target("avx2"),always_inline))
inline __m256i gather_bytes8(const std::uint32_t* data,__m256i byte_index,__m256i mask) {
    return _mm256_mask_i32gather_epi32(_mm256_setzero_si256(),reinterpret_cast<const int*>(data),
        _mm256_and_si256(byte_index,mask),mask,1);
}
}
