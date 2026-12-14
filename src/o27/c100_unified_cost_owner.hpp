#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <immintrin.h>
#include "c100_gather.hpp"

#ifndef C100_COMPACT77_C16
#define C100_COMPACT77_C16 0
#endif
static_assert(C100_COMPACT77_C16==0 || C100_COMPACT77_C16==1,"compact77 C16 mode");

namespace pango::c100unified {
inline constexpr std::size_t kMainBytes=373950720U,kInnerBytes=130470912U;
inline constexpr std::size_t kFarOrigin=504421696U,kFarPayload=799358976U;
inline constexpr std::size_t kCoeffOrigin=1303780736U,kFullCoeffPayload=242012160U;
inline constexpr std::size_t kCoeffPayload=C100_COMPACT77_C16?184504320U:kFullCoeffPayload;
inline constexpr std::size_t kCostBytes=kCoeffOrigin+kCoeffPayload+16U;
// Each inner value in one word with its floor facts. Its pages are first written after the startup peak.
inline constexpr std::size_t kInnerFloorOrigin=(kCostBytes+63U)&~std::size_t(63U),kInnerFloorBytes=2U*kInnerBytes+64U;
inline constexpr std::size_t kOwnerBytes=kInnerFloorOrigin+kInnerFloorBytes,kOwnerWords=kOwnerBytes/4U;
inline constexpr std::size_t kQOrigin=kCoeffOrigin,kQBytes=171085888U;
inline constexpr std::size_t kBaseOrigin=1474866624U,kBaseBytes=1188112U;
inline constexpr std::size_t kLegacyCoeffOrigin=978861440U;
static_assert(kFarOrigin+kFarPayload+64U==kCoeffOrigin && kCoeffOrigin+kCoeffPayload+16U==kCostBytes,"fixed owner regions");
static_assert(kQOrigin+kQBytes==kBaseOrigin && kBaseOrigin+kBaseBytes<kCoeffOrigin+kCoeffPayload,"phase aliases fit");
static_assert(kLegacyCoeffOrigin+kFullCoeffPayload+16U<kQOrigin && kOwnerBytes<0x7fffffffU,"legacy full101/base disjoint and signed gather index");
static_assert(!C100_COMPACT77_C16 || kCostBytes==1488285072U,"single smaller owner; selected FF556 unchanged");

// Explicit nonowning views, never forged vector objects or typed u16 arrays.
// T is used only for real u32 objects or their unsigned-char representation.
template<class T> class View {
    T* p_=nullptr;std::size_t n_=0;
public:
    void bind(T* p,std::size_t n) {p_=p;n_=n;}
    void reset() {p_=nullptr;n_=0;}
    T* data() {return p_;} const T* data()const {return p_;}
    std::size_t size()const {return n_;} bool empty()const {return !n_;}
    T& operator[](std::size_t i) {return p_[i];} const T& operator[](std::size_t i)const {return p_[i];}
    T* begin(){return p_;} T* end(){return p_+n_;}
    const T* begin()const{return p_;} const T* end()const{return p_+n_;}
    // This is a view extent, not allocated storage; report owner bytes separately.
    std::size_t capacity()const {return n_;}
};
class HalfView {
    unsigned char* p_=nullptr;std::size_t n_=0;
public:
    struct Reference {
        unsigned char* p;
        operator std::uint16_t()const {std::uint16_t v;std::memcpy(&v,p,2U);return v;}
        Reference& operator=(std::uint16_t v){std::memcpy(p,&v,2U);return *this;}
    };
    void bind(unsigned char* p,std::size_t n){p_=p;n_=n;}
    void reset(){p_=nullptr;n_=0;}
    unsigned char* data(){return p_;} const unsigned char* data()const{return p_;}
    std::size_t size()const{return n_;} std::size_t capacity()const{return n_;}
    bool empty()const{return !n_;}
    Reference operator[](std::size_t i){return {p_+2U*i};}
    std::uint16_t operator[](std::size_t i)const{std::uint16_t v;std::memcpy(&v,p_+2U*i,2U);return v;}
    void fill(std::uint16_t v){for(std::size_t i=0;i<n_;++i)std::memcpy(p_+2U*i,&v,2U);}
};
__attribute__((target("avx2"),always_inline))
inline __m256i gather8(const std::uint32_t* owner,__m256i byte_index,__m256i mask) {
    return _mm256_mask_i32gather_epi32(_mm256_setzero_si256(),reinterpret_cast<const int*>(owner),
        _mm256_and_si256(byte_index,mask),mask,1);
}
__attribute__((target("avx2"),always_inline))
inline __m256i gather16(const unsigned char* data,__m256i index,__m256i mask) {
    return _mm256_and_si256(_mm256_mask_i32gather_epi32(_mm256_setzero_si256(),reinterpret_cast<const int*>(data),
        _mm256_and_si256(index,mask),mask,2),_mm256_set1_epi32(65535));
}
}
