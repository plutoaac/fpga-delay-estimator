#pragma once
// R137 research estimate: actual horizontal escape/entry states around one
// vertically forbidden Block, with the existing approximate core in between.
// This is not a feasible-path bound or an exact physical shortest-path solver.
// Diagnostic-only R137 marginal ablation. Startup/load remains unchanged.
#ifndef R212_DIAG_BYPASS_R137
#define R212_DIAG_BYPASS_R137 0
#endif
static_assert(R212_DIAG_BYPASS_R137==0 || R212_DIAG_BYPASS_R137==1,
              "R212_DIAG_BYPASS_R137 must be zero or one");
#include "distribution_diagnostics.hpp"
#include "pango_graph.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace pango {
class C100VerticalPortState {
  public:
    static constexpr unsigned sources=208,targets=288;
    static constexpr unsigned max_first=32,max_last=40,max_blocks=8;
    static constexpr std::size_t retained_limit=256U*1024U,query_limit=4096U;
    static constexpr unsigned max_core_lookups=max_first*max_last;

  private:
    // First.endpoint is the input class after its Net. Last.endpoint is the
    // output class before its Net; its Arc cost is the Arc AFTER that Net.
    struct Transition {std::uint16_t endpoint=0,arc=0;std::int16_t dx=0;};
    template<unsigned N> struct List {
        std::array<Transition,N> entries{};
        std::uint8_t count=0;
    };
    struct Block {std::int16_t left=0,right=-1,lower=0,upper=-1;};
    struct Resolved {unsigned endpoint=0,fee=0,side=0;int x=0;};
    std::array<List<max_first>,sources> first_{};
    std::array<List<max_last>,targets> last_{};
    std::array<Block,max_blocks> blocks_{};
    std::array<std::uint8_t,120> column_mask_{};
    unsigned block_count_=0,first_count_=0,last_count_=0;
#if C100_VERTICAL_KEEP_BASE
    unsigned min_required_abs_dy_=std::numeric_limits<unsigned>::max();
#endif

    template<unsigned N>
    static void append(List<N>& list,unsigned endpoint,unsigned arc,int dx) {
        if(endpoint>=288 || arc>=65535U || !dx || dx < -119 || dx > 119)
            throw std::runtime_error("R137 horizontal transition domain");
        for(unsigned i=0;i<list.count;++i) {
            auto& old=list.entries[i];
            if(old.endpoint==endpoint && old.dx==dx) {
                old.arc=static_cast<std::uint16_t>(std::min(unsigned(old.arc),arc));
                return;
            }
        }
        if(list.count>=N)throw std::runtime_error("R137 fixed horizontal transition capacity");
        list.entries[list.count++]={static_cast<std::uint16_t>(endpoint),static_cast<std::uint16_t>(arc),
                                   static_cast<std::int16_t>(dx)};
    }

    const Block* eligible(int sx,int sy,int tx,int ty,unsigned context)const {
#if R212_DISTRIBUTION_COUNTS
        auto& diag=distribution_diag::r137[context];
#else
        (void)context;
#endif
        if(unsigned(sx)>=120U || unsigned(tx)>=120U || unsigned(sy)>=550U || unsigned(ty)>=550U){
#if R212_DISTRIBUTION_COUNTS
            ++diag.out_of_domain;
#endif
            return nullptr;}
        const unsigned mask=column_mask_[unsigned(sx)]&column_mask_[unsigned(tx)];
        if(!mask){
#if R212_DISTRIBUTION_COUNTS
            ++diag.no_mask;
#endif
            return nullptr;}
        const int lo=std::min(sy,ty),hi=std::max(sy,ty);
        const Block* selected=nullptr;
        for(unsigned i=0;i<block_count_;++i)if(mask&(1U<<i)) {
            const auto& b=blocks_[i];
            if(lo<b.lower && hi>b.upper) {
                if(selected){
#if R212_DISTRIBUTION_COUNTS
                    ++diag.multiple_blocks;
#endif
                    return nullptr;} // Multiple spanned Blocks keep R130.
                selected=&b;
            }
        }
#if R212_DISTRIBUTION_COUNTS
        if(selected)++diag.eligible;else ++diag.no_span;
#endif
        return selected;
    }

  public:
    void load(const Architecture& a) {
        if(a.width()!=120 || a.height()!=550 || a.port_count()!=496)
            throw std::runtime_error("R137 architecture dimensions");
        first_={};last_={};column_mask_.fill(0);
        block_count_=first_count_=last_count_=0;
#if C100_VERTICAL_KEEP_BASE
        min_required_abs_dy_=std::numeric_limits<unsigned>::max();
#endif
        std::array<int,496> sc{},tc{};
        sc.fill(-1);tc.fill(-1);
        unsigned ns=0,nt=0;
        for(unsigned p=0;p<496;++p) {
            if(a.is_search_state_port(p))sc[p]=int(ns++);
            else tc[p]=int(nt++);
        }
        if(ns!=sources || nt!=targets)throw std::runtime_error("R137 endpoint partition");
        for(unsigned p=0;p<496;++p) {
            if(sc[p]>=0) {
                auto& list=first_[unsigned(sc[p])];
                for(const auto& edge:a.arcs_from(static_cast<std::uint16_t>(p))) {
                    const auto* net=a.net_from(edge.target_port);
                    if(!net || net->delta_y || !net->delta_x)continue;
                    const int landing=sc[net->target_port];
                    if(landing<0 || unsigned(landing)>=sources)
                        throw std::runtime_error("R137 first-Net input class");
                    append(list,unsigned(landing),edge.delay,net->delta_x);
                }
                first_count_+=list.count;
            } else {
                auto& list=last_[unsigned(tc[p])];
                for(const auto& edge:a.reverse_arcs_from(static_cast<std::uint16_t>(p))) {
                    // Reverse Arc target_port is the input port before this Arc.
                    const auto* net=a.reverse_net_to(edge.target_port);
                    if(!net || net->delta_y || !net->delta_x)continue;
                    const int origin=tc[net->source_port];
                    if(origin<0 || unsigned(origin)>=targets)
                        throw std::runtime_error("R137 last-Net output class");
                    append(list,unsigned(origin),edge.delay,net->delta_x);
                }
                last_count_+=list.count;
            }
        }
        for(const auto& b:a.block_gaps()) {
            if(b.vertical_crossable || !b.horizontal_crossable)continue;
            if(block_count_>=max_blocks || b.left<0 || b.right>=120 || b.left>b.right ||
               b.lower<0 || b.upper>=550 || b.lower>b.upper)
                throw std::runtime_error("R137 Block domain/capacity");
            blocks_[block_count_]={static_cast<std::int16_t>(b.left),static_cast<std::int16_t>(b.right),
                                   static_cast<std::int16_t>(b.lower),static_cast<std::int16_t>(b.upper)};
#if C100_VERTICAL_KEEP_BASE
            // Integer endpoints strictly outside opposite ends require at
            // least (upper+1)-(lower-1) rows. Derived from this exact Block set.
            min_required_abs_dy_=std::min(min_required_abs_dy_,unsigned(b.upper-b.lower+2));
#endif
            for(int x=b.left;x<=b.right;++x)
                column_mask_[unsigned(x)]|=static_cast<std::uint8_t>(1U<<block_count_);
            ++block_count_;
        }
    }

    // Entire enumeration is fixed-capacity. There is no candidate truncation,
    // allocation, answer caching, or observed-data-dependent policy per query.
    template<class Core,class Forward,class Reverse,class Line>
    bool predict(unsigned sc,unsigned tc,int sx,int sy,int tx,int ty,
                 Core core,Forward forward,Reverse reverse,Line line,std::uint32_t& value,unsigned context=1)const {
#if R212_DISTRIBUTION_COUNTS
        auto& diag=distribution_diag::r137[context];++diag.calls;
#endif
#if R212_DIAG_BYPASS_R137
#if R212_DISTRIBUTION_COUNTS
        ++diag.bypassed;
#endif
        // E1 removes this predictor only, including its eligibility work. The
        // existing caller computes its ordinary baseline and certified floor.
        // This changes numerical estimates and is not an accuracy candidate.
        return false;
#else
        const auto* block=eligible(sx,sy,tx,ty,context);
        if(!block)return false;
        const auto& source=first_[sc];const auto& target=last_[tc];
#if R212_DISTRIBUTION_COUNTS
        diag.source_entries+=source.count;diag.target_entries+=target.count;
        diag.source_empty+=!source.count;diag.target_empty+=!target.count;
#endif
        if(!source.count || !target.count){
#if R212_DISTRIBUTION_COUNTS
            ++diag.endpoint_empty;
#endif
            return false;}
#if R212_R137_STAGE == 2
#if R212_DISTRIBUTION_COUNTS
        ++diag.parse_bypassed;
#endif
        // Eligibility and original source/target list emptiness checks ran.
        // Resolved nf/nl and candidate combinations were NOT evaluated.
        return false;
#endif
        std::array<Resolved,max_first> first;
        std::array<Resolved,max_last> last;
        static_assert(sizeof(first)+sizeof(last)<=query_limit,"R137 query payload limit");
        unsigned nf=0,nl=0;
#if R212_DISTRIBUTION_COUNTS
        unsigned nf_right=0,nl_right=0;
#endif
        for(unsigned i=0;i<source.count;++i) {
            const auto& e=source.entries[i];
            const auto word=forward(sx,sy,e.dx,0);
            if(word==kInvalidNode)continue;
            const int x=int(word&127U),y=int((word>>7U)&1023U);
            if(y!=sy)throw std::runtime_error("R137 horizontal first Net changed row");
            if(block->left<=x && x<=block->right)continue;
            first[nf++]={e.endpoint,unsigned(e.arc)+(word>>17U),unsigned(x>block->right),x};
#if R212_DISTRIBUTION_COUNTS
            nf_right+=unsigned(x>block->right);
#endif
        }
        for(unsigned i=0;i<target.count;++i) {
            const auto& e=target.entries[i];
            const auto word=reverse(tx,ty,e.dx,0);
            if(word==kInvalidNode)continue;
            const int x=int(word&127U),y=int((word>>7U)&1023U);
            if(y!=ty)throw std::runtime_error("R137 horizontal last Net changed row");
            if(block->left<=x && x<=block->right)continue;
            last[nl++]={e.endpoint,unsigned(e.arc)+(word>>17U),unsigned(x>block->right),x};
#if R212_DISTRIBUTION_COUNTS
            nl_right+=unsigned(x>block->right);
#endif
        }
#if R212_DISTRIBUTION_COUNTS
        const unsigned nf_left=nf-nf_right,nl_left=nl-nl_right;
        const unsigned pairs=nf_left*nl_left+nf_right*nl_right;
        ++diag.enumerated;diag.nf_zero+=!nf;diag.nl_zero+=!nl;diag.nf+=nf;diag.nl+=nl;
        diag.nf_left+=nf_left;diag.nf_right+=nf_right;diag.nl_left+=nl_left;diag.nl_right+=nl_right;
        diag.pair_slots+=nf*nl;diag.same_side_pairs+=pairs;diag.no_same_side+=!pairs;
        ++diag.nf_hist[nf];++diag.nl_hist[nl];++diag.pair_hist[distribution_diag::pair_bin(pairs)];
#endif
#if R212_R137_STAGE == 1
#if R212_DISTRIBUTION_COUNTS
        ++diag.combination_bypassed;
#endif
        // Pure C++ stage ablation: actual geometry/side decisions remain
        // observable in counts. Unconsumed state stores/fee calculations may
        // be optimized away; that codegen effect belongs to S0-minus-S1.
        return false;
#endif
#if R212_DISTRIBUTION_COUNTS
        diag.actual_pair_slots+=nf*nl;diag.actual_core_calls+=pairs;
#endif
        std::uint64_t best=std::numeric_limits<std::uint32_t>::max();
        for(unsigned i=0;i<nf;++i)for(unsigned j=0;j<nl;++j) {
            const auto& f=first[i];const auto& l=last[j];
            if(f.side!=l.side)continue;
            // Prefix Arc/Net + approximate middle core/Line + final Net/Arc.
            // The inherited geometry residual is deliberately NOT added again.
            const std::uint64_t candidate=std::uint64_t(f.fee)+l.fee+
                core(f.endpoint,l.endpoint,l.x-f.x,ty-sy)+line(f.x,sy,l.x,ty);
            best=std::min(best,candidate);
        }
        if(best>=std::numeric_limits<std::uint32_t>::max()){
#if R212_DISTRIBUTION_COUNTS
            ++diag.nonfinite;
#endif
            return false;}
#if R212_DISTRIBUTION_COUNTS
        ++diag.success;
#endif
        value=static_cast<std::uint32_t>(best);
        return true;
#endif
    }

    [[nodiscard]] unsigned source_entries()const{return first_count_;}
    [[nodiscard]] unsigned target_entries()const{return last_count_;}
    [[nodiscard]] unsigned blocks()const{return block_count_;}
#if C100_VERTICAL_KEEP_BASE
    [[nodiscard]] unsigned min_required_abs_dy()const{return min_required_abs_dy_;}
#endif
};
static_assert(sizeof(C100VerticalPortState)<=C100VerticalPortState::retained_limit,
              "R137 retained payload limit");
} // namespace pango
