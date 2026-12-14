// Unchanged R12 primary, using R11's original F/G only as load-time temporaries.
#include "c100_crossing_transfer.hpp"
#include "c100_crossing_transfer_detail.hpp"
#include "sha256.hpp"
#include <chrono>
#include <ctime>
#include <fstream>
#include <iostream>
#include <immintrin.h>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace pango::crossing_native {
using U=std::uint32_t;using I=std::int64_t;
double process_cpu() {
#if defined(_WIN32)
    FILETIME c{},e{},k{},u{};
    if(!GetProcessTimes(GetCurrentProcess(),&c,&e,&k,&u))throw std::runtime_error("crossing startup CPU clock");
    return double((std::uint64_t(k.dwHighDateTime)<<32)|k.dwLowDateTime)/1e7+
           double((std::uint64_t(u.dwHighDateTime)<<32)|u.dwLowDateTime)/1e7;
#else
    return double(std::clock())/CLOCKS_PER_SEC; // Not a Linux acceptance claim.
#endif
}
std::uint16_t finite16(U v){if(v>=65535)throw std::runtime_error("crossing finite u16 range");return std::uint16_t(v);}
std::int32_t signed32(I v){if(v<INT32_MIN||v>INT32_MAX)throw std::runtime_error("crossing i32 potential range");return std::int32_t(v);}
C100ThresholdEvent::RowMeta metadata(const std::uint16_t* row) {
    C100ThresholdEvent::RowMeta m{65535,0,0};
    for(unsigned h=0;h<40;++h){if(row[h]==65535)throw std::runtime_error("crossing missing finite row");if(row[h]<m.minimum){m.minimum=row[h];m.argmin=std::uint8_t(h);}}
    for(unsigned h=40;h<48;++h)if(row[h]!=65535)throw std::runtime_error("crossing padded INF");
    return m;
}
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((noinline,optimize("no-tree-vectorize")))
#endif
void compose_scalar(const std::uint16_t* f,const std::array<std::array<std::uint16_t,48>,40>& weights,const std::uint8_t* map,std::uint16_t* out) {
    for(unsigned j=0;j<40;++j) {
        U best=65535;for(unsigned h=0;h<40;++h)best=std::min(best,U(f[map[h]])+weights[h][j]);
        out[j]=finite16(std::max(best,U(f[map[j]])));
    }
    std::fill_n(out+40,8,std::uint16_t(65535));
}
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((target("avx2"),noinline))
void compose_avx2(const std::uint16_t* f,const std::array<std::array<std::uint16_t,48>,40>& weights,const std::uint8_t* map,std::uint16_t* out) {
    __m256i best0=_mm256_set1_epi16(-1),best1=best0,best2=best0;
    for(unsigned h=0;h<40;++h) {
        const auto v=_mm256_set1_epi16(short(f[map[h]]));const auto* w=weights[h].data();
        best0=_mm256_min_epu16(best0,_mm256_adds_epu16(v,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(w))));
        best1=_mm256_min_epu16(best1,_mm256_adds_epu16(v,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(w+16))));
        best2=_mm256_min_epu16(best2,_mm256_adds_epu16(v,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(w+32))));
    }
    alignas(32) std::array<std::uint16_t,48> original;
    for(unsigned h=0;h<40;++h)original[h]=f[map[h]];std::fill(original.begin()+40,original.end(),std::uint16_t(65535));
    _mm256_store_si256(reinterpret_cast<__m256i*>(out),_mm256_max_epu16(best0,_mm256_load_si256(reinterpret_cast<const __m256i*>(original.data()))));
    _mm256_store_si256(reinterpret_cast<__m256i*>(out+16),_mm256_max_epu16(best1,_mm256_load_si256(reinterpret_cast<const __m256i*>(original.data()+16))));
    _mm256_store_si256(reinterpret_cast<__m256i*>(out+32),_mm256_max_epu16(best2,_mm256_load_si256(reinterpret_cast<const __m256i*>(original.data()+32))));
}
__attribute__((target("avx2"),noinline))
U sum_avx2(const std::uint16_t* f,const std::uint16_t* g) {
    __m256i best=_mm256_set1_epi16(-1);
    for(unsigned h=0;h<48;h+=16)best=_mm256_min_epu16(best,_mm256_adds_epu16(
        _mm256_load_si256(reinterpret_cast<const __m256i*>(f+h)),_mm256_load_si256(reinterpret_cast<const __m256i*>(g+h))));
    alignas(32) std::array<std::uint16_t,16> lane;_mm256_store_si256(reinterpret_cast<__m256i*>(lane.data()),best);
    return *std::min_element(lane.begin(),lane.end());
}
#endif
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((noinline,optimize("no-tree-vectorize")))
#endif
U sum_scalar(const std::uint16_t* f,const std::uint16_t* g){U best=65535;for(unsigned h=0;h<40;++h)best=std::min(best,U(f[h])+g[h]);return best;}
template<class V>void dump(const std::filesystem::path& path,const V* p,std::size_t n) {
    std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(p),std::streamsize(n*sizeof(V)));f.close();if(!f)throw std::runtime_error("crossing diagnostic write");
}
std::string digest(const void* p,std::size_t n){return sha256_hex(sha256_bytes(p,n));}
} // namespace pango::crossing_native

namespace pango {
void C100CrossingTransfer::load(const Architecture& a,const c100::CoreGraph& core,const std::filesystem::path& arch,
                               const std::filesystem::path& seed,bool permit_avx2) {
#if C100_CROSSING_DUALITY == 1
    load_duality(a,core,arch,seed,permit_avx2);
#elif C100_CROSSING_DUALITY == 2
    (void)seed; // Existing public API remains compatible; no seed operation.
    load_seedfree(a,core,arch,permit_avx2);
#else
    using namespace crossing_native;
    if(prefix_||suffix_)throw std::runtime_error("crossing duplicate load");
    const auto start=std::chrono::steady_clock::now();const double cpu_start=process_cpu();
    double original_cpu=0;
    {
        C100ThresholdEvent original;
        // Original F builds ORIGINAL G first. Seed integrity, original graph
        // audit, infinite-Y termination and range checks remain unchanged.
        original.load(a,core,arch,seed,permit_avx2);avx2_=original.uses_avx2();
        original_cpu=process_cpu()-cpu_start;
        crossing_detail::Model graph(a);crossing_detail::Corridor corridor(graph);
        if(corridor.solves!=80||corridor.finite!=3200||corridor.absent)throw std::runtime_error("crossing complete finite corridor");
        std::array<U,2> fmax{},gmax{},kmax{},starmax{};
        for(unsigned k=0;k<2;++k) {
            for(unsigned e=0;e<496;++e) {
                const auto p=e<208?graph.sp[e]:graph.tp[e-208];
                small_.phi[k][e]=signed32(graph.phi0[k][p]);
                if(small_.phi[k][e]!=original.potential_[k*496+e])throw std::runtime_error("crossing original Phi identity");
                for(unsigned sign=0;sign<2;++sign)small_.joint[k][sign][e]=signed32(graph.phi[k][sign][p]);
                for(unsigned side=0;side<2;++side)for(unsigned b=1;b<=50;++b) {
                    const auto* row=original.table_.data()+index(k,e,side,b,496)*160;
                    for(unsigned h=0;h<160;++h) {
                        if(row[h]==65535)throw std::runtime_error("crossing original finite values");
                        auto& v=e<208?fmax[k]:gmax[k];v=std::max(v,U(row[h]));
                    }
                }
            }
            for(unsigned h=0;h<40;++h) {
                small_.map[k][h]=std::uint8_t(graph.horizontal[k][h]);small_.k[k][h].fill(65535);
                for(unsigned j=0;j<40;++j){small_.k[k][h][j]=finite16(corridor.values[k][h][j]);kmax[k]=std::max(kmax[k],corridor.values[k][h][j]);}
            }
            if(fmax[k]+kmax[k]>=65535)throw std::runtime_error("crossing F+K finite addition overflow");
            small_.top[k]=signed32(graph.top_constant[k]);small_.bottom[k]=signed32(graph.bottom_constant[k]);
        }
        for(unsigned s=0;s<208;++s)small_.first[s]=finite16(graph.first_min[s]);
        for(unsigned t=0;t<288;++t)small_.last[t]=finite16(graph.last_min[t]);
        small_.middle=finite16(graph.middle_min);
        prefix_.reset(static_cast<std::uint16_t*>(::operator new[](prefix_rows*48*2,std::align_val_t(64))));
        suffix_.reset(static_cast<std::uint16_t*>(::operator new[](suffix_rows*48*2,std::align_val_t(64))));
        prefix_meta_.resize(prefix_rows);suffix_meta_.resize(suffix_rows);
        for(unsigned k=0;k<2;++k)for(unsigned s=0;s<208;++s)for(unsigned side=0;side<2;++side)for(unsigned b=1;b<=50;++b) {
            const auto row=index(k,s,side,b,208);auto* out=prefix_.get()+row*48;
            const auto* f=original.table_.data()+index(k,s,side,b,496)*160;
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
            if(avx2_)compose_avx2(f,small_.k[k],small_.map[k].data(),out);else
#endif
            compose_scalar(f,small_.k[k],small_.map[k].data(),out);
            prefix_meta_[row]=metadata(out);
            for(unsigned h=0;h<40;++h)starmax[k]=std::max(starmax[k],U(out[h]));
        }
        for(unsigned k=0;k<2;++k)for(unsigned t=0;t<288;++t)for(unsigned side=0;side<2;++side)for(unsigned b=1;b<=50;++b) {
            const auto row=index(k,t,side,b,288);auto* out=suffix_.get()+row*48;
            const auto* g=original.table_.data()+index(k,208+t,side,b,496)*160;
            for(unsigned h=0;h<40;++h)out[h]=g[small_.map[k][h]];
            std::fill_n(out+40,8,std::uint16_t(65535));suffix_meta_[row]=metadata(out);
        }
        for(unsigned k=0;k<2;++k)if(starmax[k]+gmax[k]>=65535)throw std::runtime_error("crossing online finite addition overflow");
        for(unsigned i=0;i<6;++i)bands_[i]={original.bands_[i].lower,original.bands_[i].upper};
        band_of_y_=original.band_of_y_;yline_=original.yline_;
    } // Destroy original full F/G/metadata and every graph/search temporary.
    startup_cpu_=process_cpu()-cpu_start;startup_wall_=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    std::cerr<<"[c100-crossing] retained_bytes="<<retained_bytes()<<" original_tables_released=1 original_FG_cpu_seconds="
             <<original_cpu<<" startup_cpu_seconds="<<startup_cpu_<<" startup_seconds="<<startup_wall_<<" path="<<(avx2_?"avx2":"scalar")<<'\n';
#endif
}
std::uint32_t C100CrossingTransfer::min_sum(const std::uint16_t* f,const std::uint16_t* g)const {
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
    if(avx2_)return crossing_native::sum_avx2(f,g);
#endif
    return crossing_native::sum_scalar(f,g);
}
std::size_t C100CrossingTransfer::retained_bytes()const {
    return(prefix_rows+suffix_rows)*48*2+(prefix_meta_.size()+suffix_meta_.size())*sizeof(RowMeta)+sizeof(small_)+sizeof(bands_)+sizeof(band_of_y_)+sizeof(yline_);
}
std::vector<std::uint8_t> C100CrossingTransfer::small_bytes()const {
    std::vector<std::uint8_t> result;
    auto append=[&](const auto& field){const auto* p=reinterpret_cast<const std::uint8_t*>(&field);result.insert(result.end(),p,p+sizeof(field));};
    append(small_.phi);append(small_.joint);append(small_.top);append(small_.bottom);append(small_.first);append(small_.last);
    append(small_.middle);append(small_.k);append(small_.map);return result;
}
std::array<std::string,5> C100CrossingTransfer::identity_sha256()const {
    using crossing_native::digest;const auto small=small_bytes();
    return{digest(prefix_.get(),prefix_rows*48*2),digest(suffix_.get(),suffix_rows*48*2),
           digest(prefix_meta_.data(),prefix_meta_.size()*4),digest(suffix_meta_.data(),suffix_meta_.size()*4),digest(small.data(),small.size())};
}
void C100CrossingTransfer::write_diagnostic(const std::filesystem::path& path)const {
    if(std::filesystem::exists(path))throw std::runtime_error("crossing diagnostic requires fresh directory");
    std::filesystem::create_directories(path);using crossing_native::dump;
    dump(path/"Fstar_padded48.u16",prefix_.get(),prefix_rows*48);
    dump(path/"G_original_H_padded48.u16",suffix_.get(),suffix_rows*48);
    dump(path/"Fstar_row_metadata.bin",prefix_meta_.data(),prefix_meta_.size());
    dump(path/"G_row_metadata.bin",suffix_meta_.data(),suffix_meta_.size());
    const auto bytes=small_bytes();dump(path/"small_architecture.bin",bytes.data(),bytes.size());
}
} // namespace pango
