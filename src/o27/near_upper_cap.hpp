#pragma once

#include "pango_graph.hpp"
#include "traditional_minplus.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pango {

#ifndef P15_CAP_MAX_DISTANCE
#define P15_CAP_MAX_DISTANCE 40
#endif
#ifndef P15_CAP_REQUIRE_MISSING
#define P15_CAP_REQUIRE_MISSING 1
#endif

enum class NearUpperMode { Off, Slow, Bounded, Two };

// A real monotone route on an intact inclusive rectangle is a shortest-path
// upper bound. min(E,U) cannot increase absolute error for any true y<=U.
// PC2 extrapolation and Profile values are NEVER used as U here.
class NearUpperCap {
  public:
    NearUpperCap(const Architecture& architecture, const TraditionalMinPlus& mp,
                 NearUpperMode mode)
        : arch_(architecture), mp_(mp), mode_(mode) {
        if (mode_ == NearUpperMode::Off) return;
        width_ = arch_.width(); height_ = arch_.height(); ports_ = arch_.port_count();
        if (width_ == 0 || height_ == 0 || ports_ >= 65535U ||
            mp_.source_class_count() >= 65535U || mp_.target_class_count() >= 65535U) {
            throw std::runtime_error("near upper-cap dimensions are invalid");
        }
        prefix_.assign((width_ + 1U) * (height_ + 1U), 0U);
        std::vector<std::uint8_t> hole(width_ * height_, 0U);
        for (std::size_t y=0; y<height_; ++y)
            for (std::size_t x=0; x<width_; ++x)
                hole[y*width_+x] = !arch_.cell_exists(y*width_+x);
        for (const auto& block : arch_.block_gaps()) {
            for (int y=std::max(0, static_cast<int>(block.lower));
                 y<=block.upper && y<static_cast<int>(height_); ++y)
                for (int x=std::max(0, static_cast<int>(block.left));
                     x<=block.right && x<static_cast<int>(width_); ++x)
                    hole[static_cast<std::size_t>(y)*width_+x] = 1U;
        }
        for (std::size_t y=0; y<height_; ++y) {
            std::uint32_t row=0;
            for (std::size_t x=0; x<width_; ++x) {
                row += hole[y*width_+x];
                prefix_[(y+1U)*(width_+1U)+x+1U] = prefix_[y*(width_+1U)+x+1U]+row;
            }
        }
        adapters_.resize(ports_);
        for (std::size_t p=0; p<ports_; ++p) {
            const auto port=static_cast<std::uint16_t>(p);
            const auto* n=arch_.reverse_net_to(port);
            if (!n || !arch_.reverse_arcs_from(port).empty()) continue;
            const auto tc=mp_.target_class_for_port(n->source_port);
            if (tc>=0) adapters_[p]={tc,n->source_port,n->slot};
        }
    }

    std::uint32_t cap(const PreparedQuery& query, std::uint32_t estimate,
                      bool primary_missing) {
        if (mode_==NearUpperMode::Off || (P15_CAP_REQUIRE_MISSING && !primary_missing) || estimate==0 ||
            query.source==query.target || !query.source_net_reachable ||
            query.minplus_source_class<0 || query.target_port>=adapters_.size() ||
            std::max(std::abs(static_cast<int>(query.dx)),std::abs(static_cast<int>(query.dy)))>=P15_CAP_MAX_DISTANCE) return estimate;
        const auto& a=adapters_[query.target_port];
        if (a.target_class<0) return estimate;
        const auto cell=arch_.cell_from_node(query.target);
        const auto predecessor=arch_.reverse_net_source(cell,a.net_slot);
        if (predecessor==kInvalidNode || arch_.port_from_node(predecessor)!=a.port) return estimate;
        const auto [x,y]=arch_.coordinates(predecessor);
        if (!rectangle_clear(query.source_x,query.source_y,x,y)) { ++blocked_; return estimate; }
        ++eligible_;
        const auto final_delay=arch_.reverse_net_delay(cell,a.net_slot);
        // Original endpoints, not canonical coordinates, define a zero core.
        // A zero core depends on original node identity, not displacement alone.
        if (predecessor==query.source) return reduce(estimate,final_delay);
        const auto line=arch_.line_crossing_delay(query.source_x,query.source_y,x,y);
        const std::uint64_t additive=static_cast<std::uint64_t>(query.initial_delay)+line+final_delay;
        if (additive>=estimate) { ++pruned_; return estimate; }
        const int dx=x-query.source_x,dy=y-query.source_y;
        if (dx<std::numeric_limits<std::int16_t>::min() || dx>std::numeric_limits<std::int16_t>::max() ||
            dy<std::numeric_limits<std::int16_t>::min() || dy>std::numeric_limits<std::int16_t>::max()) return estimate;
        std::uint32_t core=kInfiniteDelay;
        const auto ceiling=estimate-static_cast<std::uint32_t>(additive);
        PreparedQuery shifted=query;
        shifted.target=predecessor; shifted.target_port=a.port;
        shifted.target_x=static_cast<std::int16_t>(x); shifted.target_y=static_cast<std::int16_t>(y);
        shifted.dx=static_cast<std::int16_t>(dx); shifted.dy=static_cast<std::int16_t>(dy);
        shifted.minplus_target_class=a.target_class;
        shifted.initial_delay=0; shifted.line_delay=0;
        core=mode_==NearUpperMode::Two
            ? mp_.predict_two_turn_below_prepared(shifted,ceiling)
            : mode_==NearUpperMode::Bounded
                ? mp_.predict_below_prepared(shifted,ceiling)
                : mp_.predict_prepared(shifted);
        ++evaluated_;
        if (core==kInfiniteDelay) return estimate;
        const std::uint64_t upper=additive+core;
        if (upper>=kInfiniteDelay) return estimate;
        return reduce(estimate,static_cast<std::uint32_t>(upper));
    }

    void report(std::ostream& out) const {
        out << "near_upper_cap=" << (mode_==NearUpperMode::Off?"off":mode_==NearUpperMode::Slow?"slow":mode_==NearUpperMode::Two?"two":"bounded")
            << ", eligible=" << eligible_ << ", evaluated=" << evaluated_
            << ", pruned=" << pruned_ << ", blocked=" << blocked_ << ", changed=" << changed_
            << ", memory_bytes=" << (prefix_.size()*sizeof(std::uint32_t)+adapters_.size()*sizeof(Adapter)) << '\n';
    }

  private:
    struct Adapter { std::int16_t target_class=-1; std::uint16_t port=0, net_slot=0; };
    bool rectangle_clear(int x1,int y1,int x2,int y2) const {
        if (x1<0 || x2<0 || y1<0 || y2<0 || x1>=static_cast<int>(width_) || x2>=static_cast<int>(width_) || y1>=static_cast<int>(height_) || y2>=static_cast<int>(height_)) return false;
        const auto l=static_cast<std::size_t>(std::min(x1,x2)),r=static_cast<std::size_t>(std::max(x1,x2))+1U;
        const auto b=static_cast<std::size_t>(std::min(y1,y2)),t=static_cast<std::size_t>(std::max(y1,y2))+1U;
        const auto at=[&](std::size_t x,std::size_t y){return prefix_[y*(width_+1U)+x];};
        return static_cast<std::int64_t>(at(r,t))+at(l,b)-at(l,t)-at(r,b)==0;
    }
    std::uint32_t reduce(std::uint32_t e,std::uint32_t u) {
        if (u<e) { ++changed_; return u; } return e;
    }
    const Architecture& arch_;const TraditionalMinPlus& mp_;NearUpperMode mode_;
    std::size_t width_=0,height_=0,ports_=0;
    std::vector<std::uint32_t> prefix_;
    std::vector<Adapter> adapters_;
    std::uint64_t eligible_=0,evaluated_=0,pruned_=0,blocked_=0,changed_=0;
};
} // namespace pango
