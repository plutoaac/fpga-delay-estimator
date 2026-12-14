#pragma once
// Mature FirstOrder geometry key/finite certificate, restricted to local D.
// No First index, numeric model or query-dependent table.
#include "pango_graph.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>

namespace pango {
class C100LocalGroupOrder {
public:
    static constexpr unsigned kGroups=16;
    static constexpr int kX=10,kY=12;
    static constexpr std::size_t kRows=21U*25U,kOrderBytes=kRows*8U;
    static constexpr std::uint64_t kFiniteWithoutLine=1083110U;
private:
    std::array<std::uint64_t,kRows> order_{};
    std::uint64_t line_total_=0;
    bool ready_=false;
    template<class Groups>
    static std::array<int,3> key(const Groups& groups,int dx,int dy,unsigned g) {
        const int rx=std::abs(dx-int(groups[g].dx)),ry=std::abs(dy-int(groups[g].dy));
        return {{(rx+9)/10+(ry+11)/12,rx+ry,int(g)}};
    }
public:
    template<class Groups>
    void initialize(const Architecture& a,const Groups& groups,bool certified_config) {
        if(ready_)throw std::runtime_error("local group repeated initialization");
        for(const auto& l:a.line_gaps())line_total_+=l.delay;
        if(!certified_config || line_total_+kFiniteWithoutLine>=0xffffffffULL)return;
        if(groups.size()!=kGroups)throw std::runtime_error("local group public dimensions");
        for(int dy=-kY;dy<=kY;++dy)for(int dx=-kX;dx<=kX;++dx) {
            std::array<unsigned,kGroups> ids{};
            for(unsigned g=0;g<kGroups;++g) {
                unsigned j=g;
                while(j && key(groups,dx,dy,g)<key(groups,dx,dy,ids[j-1])){ids[j]=ids[j-1];--j;}
                ids[j]=g;
            }
            std::uint64_t word=0;unsigned seen=0;
            for(unsigned j=0;j<kGroups;++j){word|=std::uint64_t(ids[j])<<(4U*j);seen|=1U<<ids[j];}
            if(seen!=65535U)throw std::runtime_error("local group order is not a permutation");
            order_[std::size_t(dy+kY)*21U+unsigned(dx+kX)]=word;
        }
        ready_=true;
    }
    bool usable(int dx,int dy,std::uint32_t additive)const {
        return ready_ && dx>=-kX && dx<=kX && dy>=-kY && dy<=kY &&
            (std::abs(dx)>2 || std::abs(dy)>2) && additive<=65534U;
    }
    std::uint64_t order(int dx,int dy)const{return order_[std::size_t(dy+kY)*21U+unsigned(dx+kX)];}
    bool ready()const{return ready_;}
    std::uint64_t line_total()const{return line_total_;}
    std::size_t order_bytes()const{return sizeof(order_);}
    std::size_t retained_bytes()const{return sizeof(*this);}
};
static_assert(C100LocalGroupOrder::kOrderBytes==4200U,"local public geometry order payload");
} // namespace pango
