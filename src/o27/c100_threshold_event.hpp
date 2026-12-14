#pragma once
// Fixed R07 exact lower bound; R11 +125 seed / -125 startup representation.
// No query cache. Default kernel/profile remains disabled.
#include "pango_graph.hpp"
#include "c100_band.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace pango {
class C100ThresholdEvent {
  public:
    struct RowMeta {std::uint16_t minimum;std::uint8_t argmin,reserved;};
    static_assert(sizeof(RowMeta)==4,"threshold canonical row metadata");
    static constexpr unsigned sources=208,targets=288,hubs=160,thresholds=50;
    static constexpr std::size_t values=2U*496U*2U*50U*160U;
    void load(const Architecture&,const c100::CoreGraph&,const std::filesystem::path& arch,
              const std::filesystem::path& seed,bool permit_avx2);
    [[nodiscard]] std::size_t retained_bytes()const{return table_.size()*2+metadata_.size()*4+sizeof(potential_);}
    [[nodiscard]] std::string canonical_sha256()const;
    [[nodiscard]] std::string potential_sha256()const;
    [[nodiscard]] std::string metadata_sha256()const;
    void write_diagnostic(const std::filesystem::path& fresh_directory)const;
    [[nodiscard]] bool uses_avx2()const{return avx2_;}

    // Called only for the original normalized G domain. additive already
    // contains mandatory first/last Nets and direct monotone Line fees.
    [[nodiscard]] std::uint32_t correct(unsigned sc,unsigned tc,int dx,int sy,int ty,
                                       std::uint32_t additive,std::uint32_t stay,std::uint32_t old_value)const {
        if(std::uint64_t(additive)+stay<=old_value)return old_value;
        const unsigned k=dx>0?0U:1U;
        const auto& band=band_for(sy,ty);
        const std::int64_t restore=-std::int64_t(potential_[k*496+sc])+potential_[k*496+208+tc]+std::int64_t(k? -125:125)*dx;
        std::uint64_t cap=stay;
        for(unsigned side=0;side<2;++side) {
            const int bypass=side?band.upper+1:band.lower-1;
            if(bypass<0||bypass>=550)continue;
            const unsigned a=unsigned(side?bypass-sy:sy-bypass),b=unsigned(side?bypass-ty:ty-bypass);
            const auto fr=index(k,sc,side,a),gr=index(k,208+tc,side,b);
            const auto* f=table_.data()+fr*160;const auto* g=table_.data()+gr*160;
            const auto& fm=metadata_[fr];const auto& gm=metadata_[gr];
            const auto extra=extra_line(sy,ty,bypass);
            // Either stored argmin gives an actual matching TABLE lane pair,
            // hence a numerical upper bound
            // on min_h(F[h]+G[h]); either outside side caps the whole minimum.
            const auto upper=std::min(std::uint32_t(f[fm.argmin])+g[fm.argmin],std::uint32_t(f[gm.argmin])+g[gm.argmin]);
            if(std::uint64_t(additive)+outside(upper,restore,extra)<=old_value)return old_value;
            // Independent row minima give a lower bound. If that reaches
            // stay, this outside branch's exact capped value is stay.
            if(outside(std::uint32_t(fm.minimum)+gm.minimum,restore,extra)>=stay)continue;
            cap=std::min(cap,outside(min_sum(f,g),restore,extra));
            if(std::uint64_t(additive)+cap<=old_value)return old_value;
        }
        const auto result=std::uint64_t(additive)+cap;
        if(result>=std::numeric_limits<std::uint32_t>::max())throw std::runtime_error("threshold correction overflow");
        return std::max(old_value,std::uint32_t(result));
    }

    // Independent QA reference: no metadata, exact skips or SIMD; evaluate
    // each physical outside branch with all160 scalar pairs, then min at stay.
    [[nodiscard]] std::uint32_t correct_scalar(unsigned sc,unsigned tc,int dx,int sy,int ty,
                                              std::uint32_t additive,std::uint32_t stay,std::uint32_t old_value)const {
        const auto& band=band_for(sy,ty);const unsigned k=dx>0?0U:1U;
        const std::int64_t restore=-std::int64_t(potential_[k*496+sc])+potential_[k*496+208+tc]+std::int64_t(k? -125:125)*dx;
        std::uint64_t cap=stay;
        for(unsigned side=0;side<2;++side) {
            const int bypass=side?band.upper+1:band.lower-1;if(bypass<0||bypass>=550)continue;
            const unsigned a=unsigned(side?bypass-sy:sy-bypass),b=unsigned(side?bypass-ty:ty-bypass);
            const auto* f=table_.data()+index(k,sc,side,a)*160;const auto* g=table_.data()+index(k,208+tc,side,b)*160;
            std::uint32_t best=std::numeric_limits<std::uint32_t>::max();
            for(unsigned h=0;h<160;++h)best=std::min(best,std::uint32_t(f[h])+g[h]);
            const std::int64_t numerator=std::int64_t(best)+restore;
            const std::uint64_t arc_block=numerator>0?std::uint64_t((numerator+11)/12):0;
            const auto routed=line(sy,bypass)+line(bypass,ty),direct=line(sy,ty);
            cap=std::min(cap,arc_block+routed-direct);
        }
        const auto result=std::uint64_t(additive)+cap;
        if(result>=std::numeric_limits<std::uint32_t>::max())throw std::runtime_error("scalar threshold correction overflow");
        return std::max(old_value,std::uint32_t(result));
    }

  private:
    friend class C100CrossingTransfer; // Read-only temporary original F/G during R12 load.
    struct Band {int lower,upper;};
    std::vector<std::uint16_t> table_;
    std::vector<RowMeta> metadata_;
    std::array<std::int32_t,992> potential_{};
    std::array<Band,6> bands_{};
    std::array<std::uint8_t,550> band_of_y_{};
    std::array<std::uint16_t,550> yline_{};
    bool avx2_=false;
    static std::size_t index(unsigned k,unsigned endpoint,unsigned side,unsigned a) {
        if(a<1||a>50)throw std::runtime_error("threshold row outside1..50");
        return(((std::size_t(k)*496+endpoint)*2+side)*50+a-1);
    }
    const Band& band_for(int sy,int ty)const {
        if(unsigned(sy)>=550||unsigned(ty)>=550||!band_of_y_[unsigned(sy)]||band_of_y_[unsigned(sy)]!=band_of_y_[unsigned(ty)])
            throw std::runtime_error("threshold outside normalized G domain");
        return bands_[band_of_y_[unsigned(sy)]-1];
    }
    std::uint32_t line(int a,int b)const {const auto x=yline_[unsigned(a)],y=yline_[unsigned(b)];return x<y?y-x:x-y;}
    std::uint32_t extra_line(int sy,int ty,int bypass)const{return line(sy,bypass)+line(bypass,ty)-line(sy,ty);}
    static std::uint64_t outside(std::uint32_t sum,std::int64_t restore,std::uint32_t extra) {
        const std::int64_t numerator=std::int64_t(sum)+restore;
        return(numerator>0?std::uint64_t((numerator+11)/12):0)+extra;
    }
    std::uint32_t min_sum(const std::uint16_t*,const std::uint16_t*)const;
};
} // namespace pango
