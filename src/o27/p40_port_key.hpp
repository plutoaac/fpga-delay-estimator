#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace pango::p40 {
// Exact, bounded short-name bytes; the caller has checked size <= 7.
// The representation is little-byte-order independent of native endianness.
inline std::uint64_t packed_short_bytes(std::string_view text) {
    std::uint64_t packed=0;
    if(text.size()>=4U) {
        std::uint32_t first=0,last=0;
        std::memcpy(&first,text.data(),4);
        std::memcpy(&last,text.data()+text.size()-4U,4);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
        first=__builtin_bswap32(first);last=__builtin_bswap32(last);
#endif
        packed=first|(static_cast<std::uint64_t>(last)<<((text.size()-4U)*8U));
    } else {
        for(std::size_t i=0;i<text.size();++i)
            packed|=static_cast<std::uint64_t>(static_cast<unsigned char>(text[i]))<<(i*8U);
    }
    return packed;
}
inline std::uint64_t short_key(std::string_view text) {
    return packed_short_bytes(text)|(static_cast<std::uint64_t>(text.size())<<56U);
}
inline std::uint64_t hash_short_bytes(std::uint64_t packed,std::size_t length) {
    packed^=length*0x9e3779b97f4a7c15ULL;
    packed^=packed>>33U;packed*=0xff51afd7ed558ccdULL;packed^=packed>>33U;
    return packed;
}
} // namespace pango::p40
