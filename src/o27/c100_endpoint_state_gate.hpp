#pragma once
// Development-only geometry status; no numerical answers or source-keyed fit.
// Gate is intentionally non-equivalent to the complete endpoint Bellman bound.
#include "pango_graph.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pango {
class C100EndpointStateGate {
    using U = std::uint32_t;
    std::vector<U> status_; // low 16 bits: outgoing; high 16 bits: incoming
    std::array<std::uint16_t,208> first_{};
    std::array<std::uint16_t,288> last_{};
  public:
    void load(const Architecture& a) {
        if (a.width()!=120 || a.height()!=550) throw std::runtime_error("C100 state-gate device");
        std::vector<const NetRule*> representatives;
        const auto bit = [&](const NetRule* rule) -> U {
            auto it = std::find_if(representatives.begin(),representatives.end(),[&](const NetRule* n) {
                return n->delta_x==rule->delta_x && n->delta_y==rule->delta_y;
            });
            if (it==representatives.end()) {
                if (representatives.size()==16) throw std::runtime_error("C100 state-gate displacement cap");
                representatives.push_back(rule);
                return U(1)<<unsigned(representatives.size()-1);
            }
            return U(1)<<unsigned(it-representatives.begin());
        };
        unsigned ns=0,nt=0;
        first_.fill(0);last_.fill(0);
        for (unsigned p=0;p<a.port_count();++p) {
            if (a.is_search_state_port(p)) {
                if (ns==first_.size()) throw std::runtime_error("C100 state-gate source cap");
                for (const auto& arc:a.arcs_from(std::uint16_t(p)))
                    if (const auto* net=a.net_from(arc.target_port)) first_[ns]|=std::uint16_t(bit(net));
                ++ns;
            } else {
                if (nt==last_.size()) throw std::runtime_error("C100 state-gate target cap");
                for (const auto& arc:a.reverse_arcs_from(std::uint16_t(p)))
                    if (const auto* net=a.reverse_net_to(arc.target_port)) last_[nt]|=std::uint16_t(bit(net));
                ++nt;
            }
        }
        if (ns!=208 || nt!=288 || representatives.size()!=16) throw std::runtime_error("C100 state-gate partition");
        std::array<U,121> vx{};std::array<U,551> hy{};
        for (const auto& line:a.line_gaps()) {
            if (line.vertical) vx[unsigned(line.site)+1]+=line.delay;
            else hy[unsigned(line.site)+1]+=line.delay;
        }
        for (unsigned i=1;i<vx.size();++i)vx[i]+=vx[i-1];
        for (unsigned i=1;i<hy.size();++i)hy[i]+=hy[i-1];
        const auto ordinary_line = [&](int x,int y,int xx,int yy) {
            return vx[unsigned(std::max(x,xx))]-vx[unsigned(std::min(x,xx))] +
                   hy[unsigned(std::max(y,yy))]-hy[unsigned(std::min(y,yy))];
        };
        status_.assign(120U*550U,0);
        for (unsigned c=0;c<status_.size();++c) {
            if (!a.cell_exists(c))continue;
            int x=int(c%120),y=int(c/120);
            U mask=0;
            for (unsigned i=0;i<representatives.size();++i) {
                const auto* n=representatives[i];
                const auto f=a.net_facts(c,n->slot);
                if (!f.reachable || f.x!=x+n->delta_x || f.y!=y+n->delta_y ||
                    f.delay>ordinary_line(x,y,f.x,f.y))mask|=U(1)<<i;
                const auto r=a.reverse_net_facts(c,n->slot);
                if (!r.reachable || r.x!=x-n->delta_x || r.y!=y-n->delta_y ||
                    r.delay>ordinary_line(x,y,r.x,r.y))mask|=U(1)<<(i+16);
            }
            status_[c]=mask;
        }
    }
    bool first(unsigned sc,int x,int y) const {
        return (status_[unsigned(y)*120U+unsigned(x)] & first_[sc])!=0;
    }
    bool last(unsigned tc,int x,int y) const {
        return ((status_[unsigned(y)*120U+unsigned(x)]>>16U) & last_[tc])!=0;
    }
    std::size_t raw_bytes() const {return status_.size()*sizeof(U)+sizeof(first_)+sizeof(last_);}
};
} // namespace pango
