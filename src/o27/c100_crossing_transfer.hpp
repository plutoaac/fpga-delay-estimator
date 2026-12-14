#pragma once
// Fixed R12 primary only; research profile, no query answer cache.
#include "c100_threshold_event.hpp"
#include <memory>
#include <new>
#ifndef C100_CROSSING_DUALITY
#define C100_CROSSING_DUALITY 0
#endif
#if C100_CROSSING_DUALITY < 0 || C100_CROSSING_DUALITY > 2
#error "Crossing producer must be0 original,1 seeded duality or2 seed-free duality"
#endif
#if C100_CROSSING_DUALITY && (!defined(C100_CROSSING_TRANSFER) || !C100_CROSSING_TRANSFER)
#error "Crossing duality is a producer option only for the fixed crossing profile"
#endif

namespace pango {
class C100CrossingTransfer {
  public:
    static constexpr unsigned sources=208,targets=288,ports=496,hubs=40,lanes=48;
    static constexpr std::size_t prefix_rows=2U*208U*2U*50U,suffix_rows=2U*288U*2U*50U;
    using RowMeta=C100ThresholdEvent::RowMeta;
    void load(const Architecture&,const c100::CoreGraph&,const std::filesystem::path& arch,
              const std::filesystem::path& seed,bool permit_avx2);
    [[nodiscard]] std::size_t retained_bytes()const;
    [[nodiscard]] bool uses_avx2()const{return avx2_;}
    [[nodiscard]] double startup_cpu_seconds()const{return startup_cpu_;}
    [[nodiscard]] double startup_wall_seconds()const{return startup_wall_;}
    [[nodiscard]] std::array<std::string,5> identity_sha256()const;
    void write_diagnostic(const std::filesystem::path& fresh_directory)const;

    // Contracted cross=TI(nominal dx)+292 was already evaluated for v15.
    // additive contains peeled endpoint Nets and monotone Line, exactly once.
    [[nodiscard]] std::uint32_t correct(unsigned sc,unsigned tc,int dx,int sy,int ty,
        std::uint32_t additive,std::uint32_t cross,std::uint32_t old_value)const {
        // A <= cross, so the whole family minimum cannot lift this value.
        // Preserve the existing cheap stay cap before loading any A/C state.
        if(std::uint64_t(additive)+cross<=old_value)return old_value;
        const unsigned k=dx>0?0U:1U;
        std::uint64_t cap=family_cap(sc,tc,k,dx,sy,ty,cross);
        if(std::uint64_t(additive)+cap<=old_value)return old_value;
        const auto& band=band_for(sy,ty);
        const std::int64_t restore=-std::int64_t(small_.phi[k][sc])+small_.phi[k][208+tc]+std::int64_t(k?-125:125)*dx;
        for(unsigned side=0;side<2;++side) {
            const int pivot=side?band.upper+1:band.lower-1;if(pivot<0||pivot>=550)continue;
            const unsigned a=unsigned(side?pivot-sy:sy-pivot),b=unsigned(side?pivot-ty:ty-pivot);
            const auto fr=index(k,sc,side,a,208),gr=index(k,tc,side,b,288);
            const auto* f=prefix_.get()+fr*48;const auto* g=suffix_.get()+gr*48;
            const auto& fm=prefix_meta_[fr];const auto& gm=suffix_meta_[gr];
            const auto extra=line(sy,pivot)+line(pivot,ty)-line(sy,ty);
            const auto upper=std::min(std::uint32_t(f[fm.argmin])+g[fm.argmin],std::uint32_t(f[gm.argmin])+g[gm.argmin]);
            if(std::uint64_t(additive)+outside(upper,restore,extra)<=old_value)return old_value;
            if(outside(std::uint32_t(fm.minimum)+gm.minimum,restore,extra)>=cap)continue;
            cap=std::min(cap,outside(min_sum(f,g),restore,extra));
            if(std::uint64_t(additive)+cap<=old_value)return old_value;
        }
        return checked_max(old_value,std::uint64_t(additive)+cap);
    }
    // No metadata, skip or SIMD in this independent query reference.
    [[nodiscard]] std::uint32_t correct_scalar(unsigned sc,unsigned tc,int dx,int sy,int ty,
        std::uint32_t additive,std::uint32_t cross,std::uint32_t old_value)const {
        const unsigned k=dx>0?0U:1U;const auto& band=band_for(sy,ty);
        std::uint64_t cap=family_cap(sc,tc,k,dx,sy,ty,cross);
        const std::int64_t restore=-std::int64_t(small_.phi[k][sc])+small_.phi[k][208+tc]+std::int64_t(k?-125:125)*dx;
        for(unsigned side=0;side<2;++side) {
            const int pivot=side?band.upper+1:band.lower-1;if(pivot<0||pivot>=550)continue;
            const auto* f=prefix_.get()+index(k,sc,side,unsigned(side?pivot-sy:sy-pivot),208)*48;
            const auto* g=suffix_.get()+index(k,tc,side,unsigned(side?pivot-ty:ty-pivot),288)*48;
            std::uint32_t best=65535;for(unsigned h=0;h<40;++h)best=std::min(best,std::uint32_t(f[h])+g[h]);
            cap=std::min(cap,outside(best,restore,line(sy,pivot)+line(pivot,ty)-line(sy,ty)));
        }
        return checked_max(old_value,std::uint64_t(additive)+cap);
    }
  private:
#if C100_CROSSING_DUALITY == 1
    void load_duality(const Architecture&,const c100::CoreGraph&,const std::filesystem::path& arch,
                      const std::filesystem::path& seed,bool permit_avx2);
#endif
#if C100_CROSSING_DUALITY == 2
    void load_seedfree(const Architecture&,const c100::CoreGraph&,const std::filesystem::path& arch,bool permit_avx2);
#endif
    struct AlignedDelete {void operator()(std::uint16_t* p)const noexcept{::operator delete[](p,std::align_val_t(64));}};
    using Table=std::unique_ptr<std::uint16_t[],AlignedDelete>;
    struct Band{int lower,upper;};
    struct Small {
        std::array<std::array<std::int32_t,496>,2> phi{};
        std::array<std::array<std::array<std::int32_t,496>,2>,2> joint{};
        std::array<std::int32_t,2> top{},bottom{};
        std::array<std::uint16_t,208> first{};std::array<std::uint16_t,288> last{};
        std::uint16_t middle=0;
        std::array<std::array<std::array<std::uint16_t,48>,40>,2> k{};
        std::array<std::array<std::uint8_t,40>,2> map{};
    };
    Table prefix_,suffix_;std::vector<RowMeta> prefix_meta_,suffix_meta_;Small small_;
    std::array<Band,6> bands_{};std::array<std::uint8_t,550> band_of_y_{};
    std::array<std::uint16_t,550> yline_{};
    bool avx2_=false;double startup_cpu_=0,startup_wall_=0;
    static std::size_t index(unsigned k,unsigned e,unsigned side,unsigned a,unsigned endpoints) {
        if(a<1||a>50)throw std::runtime_error("crossing threshold outside1..50");
        return(((std::size_t(k)*endpoints+e)*2+side)*50+a-1);
    }
    static std::uint64_t ceil_pos(std::int64_t n){return n>0?std::uint64_t((n+11)/12):0;}
    static std::uint64_t outside(std::uint32_t n,std::int64_t restore,std::uint32_t extra){return ceil_pos(std::int64_t(n)+restore)+extra;}
    static std::uint32_t checked_max(std::uint32_t old,std::uint64_t value) {
        if(value>=std::numeric_limits<std::uint32_t>::max())throw std::runtime_error("crossing correction overflow");
        return std::max(old,std::uint32_t(value));
    }
    const Band& band_for(int sy,int ty)const {
        if(unsigned(sy)>=550||unsigned(ty)>=550||!band_of_y_[unsigned(sy)]||band_of_y_[unsigned(sy)]!=band_of_y_[unsigned(ty)])
            throw std::runtime_error("crossing outside normalized G domain");
        return bands_[band_of_y_[unsigned(sy)]-1];
    }
    std::uint32_t line(int a,int b)const{const auto x=yline_[unsigned(a)],y=yline_[unsigned(b)];return x<y?y-x:x-y;}
    std::uint64_t family_cap(unsigned sc,unsigned tc,unsigned k,int dx,int sy,int ty,std::uint32_t cross)const {
        if(cross<292)throw std::runtime_error("crossing contracted TI below fee");
        const std::int64_t price=k?-125:125,ndx=dx-(k?-14:14),dy=ty-sy;
        std::uint64_t a=cross-292;
        if(sy+71<=549)a=std::min(a,ceil_pos(price*ndx+17750-125*dy-small_.joint[k][1][sc]+small_.joint[k][0][208+tc]+small_.top[k]));
        if(sy-71>=0)a=std::min(a,ceil_pos(price*ndx+17750+125*dy-small_.joint[k][0][sc]+small_.joint[k][1][208+tc]+small_.bottom[k]));
        a+=292;
        const std::uint64_t arcs=small_.first[sc]+3U*small_.middle+small_.last[tc];
        const auto c=std::max(584+arcs,ceil_pos(price*dx+small_.phi[k][208+tc]-small_.phi[k][sc]+3508));
        return std::min(a,c);
    }
    std::uint32_t min_sum(const std::uint16_t*,const std::uint16_t*)const;
    std::vector<std::uint8_t> small_bytes()const;
};
} // namespace pango
