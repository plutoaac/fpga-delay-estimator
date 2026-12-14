#pragma once
#include "p39_basis_identity.hpp"
#include "p32_identity.hpp"
#include "sha256.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <emmintrin.h>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>
namespace pango {
class P39Basis8Data {
    static constexpr std::size_t kBytes=1150320641ULL,kWeightOffset=4096,kWeightStride=32,kWeightCount=4992,kPayloadOffset=163840,kPayloadBytes=1150156800ULL;
    std::vector<std::uint8_t> bytes_;
    static std::uint32_t u32(const std::uint8_t*p){return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);}
    static std::uint64_t u64(const std::uint8_t*p){return u32(p)|(std::uint64_t(u32(p+4))<<32);}
    static std::string digest(const std::uint8_t*p){Sha256Digest d{};std::copy_n(p,32,d.begin());return sha256_hex(d);}
    static std::int32_t i32(const std::uint8_t*p){return static_cast<std::int32_t>(u32(p));}
    static std::int16_t i16(const std::uint8_t*p){return static_cast<std::int16_t>(unsigned(p[0])|(unsigned(p[1])<<8));}
    static std::int64_t dot_scalar(const std::uint8_t*c,const std::uint8_t*w){std::int64_t a=i32(w);for(unsigned i=0;i<8;++i)a+=std::int64_t(c[i])*i16(w+4+2*i);return a;}
    static std::int64_t dot_sse2(const std::uint8_t*c,const std::uint8_t*w){
        const __m128i cv=_mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(c)),_mm_setzero_si128());
        const __m128i ww=_mm_loadu_si128(reinterpret_cast<const __m128i*>(w+4));
        const __m128i p=_mm_madd_epi16(cv,ww);
        const __m128i pair=_mm_add_epi32(p,_mm_srli_si128(p,8));
        const __m128i total=_mm_add_epi32(pair,_mm_srli_si128(pair,4));
        // load() proves sum(abs(coeff*weight))+abs(offset) <= INT32_MAX;
        // each partial sum is therefore safe, without relying on wraparound.
        return std::int64_t(i32(w))+_mm_cvtsi128_si32(total);
    }
    static std::int64_t round_q12(std::int64_t a){
#ifdef P49_Q12_U32
        // The bound checked for every weight by load() proves a is in
        // [-INT32_MAX, INT32_MAX]. Unsigned magnitude plus 2048 cannot overflow.
        const auto value=static_cast<std::int32_t>(a);
        const auto magnitude=value<0?0U-static_cast<std::uint32_t>(value):static_cast<std::uint32_t>(value);
        const auto rounded=static_cast<std::int32_t>((magnitude+2048U)>>12U);
        return value<0?-rounded:rounded;
#else
        return a>=0?(a+2048)/4096:-((-a+2048)/4096);
#endif
    }
public:
    void load(const char*path){if(std::strncmp(p39basisidentity::asset_sha,"PLACEHOLDER",11)==0||std::strncmp(p39basisidentity::basis_sha,"PLACEHOLDER",11)==0)throw std::runtime_error("P39 basis identity PLACEHOLDER");std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f||f.tellg()!=static_cast<std::streamoff>(kBytes))throw std::runtime_error("P39 basis size/path");bytes_.resize(kBytes);f.seekg(0);f.read(reinterpret_cast<char*>(bytes_.data()),bytes_.size());if(!f||sha256_hex(sha256_bytes(bytes_.data(),bytes_.size()))!=p39basisidentity::asset_sha)throw std::runtime_error("P39 basis asset SHA");const auto*h=bytes_.data();if(std::memcmp(h,"P39B8V1",8)||u32(h+8)!=1||u32(h+12)!=4096||u32(h+16)!=208||u32(h+20)!=288||u32(h+24)!=192||u32(h+28)!=10||u32(h+32)!=24||u32(h+36)!=8||u32(h+40)!=10||u32(h+44)!=12||u32(h+48)!=std::uint32_t(-120)||u32(h+52)!=std::uint32_t(-96)||u64(h+56)!=4096||u32(h+64)!=32||u32(h+68)!=4992||u64(h+72)!=163840||u64(h+80)!=1150156800ULL||u64(h+88)!=1150320641ULL)throw std::runtime_error("P39 basis format");for(unsigned i=0;i<5;++i)if(digest(h+96+32*i)!=p32identity::arch_files[i].second)throw std::runtime_error("P39 basis architecture");if(digest(h+256)!=p39basisidentity::mapping_sha||digest(h+288)!=p39basisidentity::basis_sha||digest(h+320)!=p39basisidentity::manifest_sha)throw std::runtime_error("P39 basis identities");for(unsigned i=352;i<4096;++i)if(h[i])throw std::runtime_error("P39 basis header padding");if(bytes_.back())throw std::runtime_error("P39 basis sentinel");std::array<std::uint8_t,8> tests0{},tests1{},tests2{};tests1.fill(255);for(unsigned i=0;i<8;++i)tests2[i]=std::uint8_t(31*i);for(unsigned id=0;id<kWeightCount;++id){const auto*w=h+kWeightOffset+id*kWeightStride;for(unsigned z=20;z<32;++z)if(w[z])throw std::runtime_error("P39 basis weight padding");std::int64_t bound=std::llabs(std::int64_t(i32(w)));for(unsigned i=0;i<8;++i)bound+=255*std::llabs(std::int64_t(i16(w+4+2*i)));if(bound>std::numeric_limits<std::int32_t>::max())throw std::runtime_error("P39 basis accumulator bound");for(const auto&t:{tests0,tests1,tests2})if(dot_scalar(t.data(),w)!=dot_sse2(t.data(),w))throw std::runtime_error("P39 basis SSE2/scalar mismatch");}}
    static void address(unsigned sc,unsigned tc,int dx,int dy,std::uint32_t&record,std::uint16_t&weight){
#ifndef NDEBUG
        if(sc>=208||tc>=288||dx< -120||dx>119||dy< -96||dy>95)throw std::logic_error("P39 basis address");
#endif
        // Called only after P32Kernel's existing domain/class checks. G contracts
        // dx from [-96,95] toward zero; tail low y is +/-[84,95]. These callers
        // prove record+10 <= payload end and weight < 4992 independently.
        const unsigned phase=unsigned(dx+120)%10,k=unsigned(dx+120)/10;
        const std::uint64_t index=((std::uint64_t(sc)*288+tc)*192+unsigned(dy+96))*10+phase;
        record=static_cast<std::uint32_t>(kPayloadOffset+10*index);weight=static_cast<std::uint16_t>(sc*24+k);
    }
    std::uint32_t evaluate_scalar(std::uint32_t record,std::uint16_t weight)const{if(record<kPayloadOffset||std::uint64_t(record)+10>kPayloadOffset+kPayloadBytes||weight>=kWeightCount)throw std::logic_error("P39 basis evaluate address");const auto*r=bytes_.data()+record,*w=bytes_.data()+kWeightOffset+std::size_t(weight)*kWeightStride;const unsigned base=unsigned(r[0])|(unsigned(r[1])<<8);const auto value=std::int64_t(base)+round_q12(dot_scalar(r+2,w));return static_cast<std::uint32_t>(std::max<std::int64_t>(48,value));}
    std::uint32_t evaluate(std::uint32_t record,std::uint16_t weight)const{
#ifndef NDEBUG
        if(record<kPayloadOffset||std::uint64_t(record)+10>kPayloadOffset+kPayloadBytes||weight>=kWeightCount)throw std::logic_error("P39 basis evaluate address");
#endif
        const auto*r=bytes_.data()+record,*w=bytes_.data()+kWeightOffset+std::size_t(weight)*kWeightStride;
        const unsigned base=unsigned(r[0])|(unsigned(r[1])<<8);const auto a=dot_sse2(r+2,w);
        const auto value=std::int64_t(base)+round_q12(a);return static_cast<std::uint32_t>(std::max<std::int64_t>(48,value));
    }
    void prefetch(std::uint32_t record,std::uint16_t weight)const{
#if defined(__GNUC__)||defined(__clang__)
        __builtin_prefetch(bytes_.data()+record,0,1);__builtin_prefetch(bytes_.data()+kWeightOffset+std::size_t(weight)*kWeightStride,0,1);
#else
        (void)record;(void)weight;
#endif
    }
};
}
