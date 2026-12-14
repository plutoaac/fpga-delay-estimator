#pragma once
// R139: an architecture-derived nominal-last-Net failure gate, followed by
// complete last-Net numerical recomposition. This is not a physical bound.
// R140 optionally adds a selected-winner pure-Line excursion trigger.
// No new graph solve, query allocation, answer cache or request-derived table.
#include "pango_graph.hpp"
#include "c100_target_order.hpp"
#include "c100_local_group_order.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pango {
class C100NearWinnerState {
  public:
    static constexpr unsigned kSources=208,kTargets=288,kHubs=160,kGroups=16;
    static constexpr int kRadius=2,kBandX=119,kBandY=50,kInner=16;
    static constexpr unsigned kInnerStride=48;
    static constexpr std::size_t kWitnessBytes=std::size_t(kSources)*25U*kTargets;
    static constexpr std::size_t kCells=120U*550U,kDirectValues=std::size_t(kSources)*kTargets;
    static constexpr std::size_t kMetadataLimit=3U*1024U*1024U,kLocalPayloadReserve=4096U;
    static constexpr std::uint8_t kDirect=254U,kUninitialized=255U;
    static constexpr std::uint32_t kInvalid=0xffffffffU;
    // Observation only: no change to the recomposition alternatives or math.
    enum RecomposeStatus : unsigned { Unobserved=0, NonRaising=1, UnsupportedPrefix=2, NoLegalAlternative=3, Raised=4 };
    struct RecomposeObserver {
        unsigned status=Unobserved,legal_examined=0,prefix_calls=0;
        unsigned proposal_hit=0,proposal_legal=0,proposal_early_return=0;
    };
    struct CaptureStats {std::uint64_t slots=0,real=0,direct=0,tied=0;};
#if C100_NEAR_WINNER_LINE_EXCESS
    using GeometryMask=std::uint32_t;
    struct LineMaskStats {std::uint64_t cells=0,groups=0,normal=0,line=0;};
#else
    using GeometryMask=std::uint16_t;
#endif
    static constexpr std::size_t kMaskElementBytes=sizeof(GeometryMask);

  private:
    struct HubNet {
        std::uint16_t terminal=0; // Net's source Z class, BEFORE this last Net
        std::int16_t dx=0,dy=0;
        std::uint8_t group=0;
    };
    struct Delta {std::int16_t dx=0,dy=0;};
    std::vector<std::uint8_t> witness_;
    std::vector<GeometryMask> bad_nominal_reverse_;
    std::vector<std::uint16_t> direct_;
    std::array<HubNet,kHubs> hub_net_{};
    std::array<Delta,kGroups> groups_{};
    C100TargetOrder local_target_order_;
    C100LocalGroupOrder local_group_order_;
    CaptureStats stats_{};
#if C100_NEAR_WINNER_LINE_EXCESS
    LineMaskStats line_mask_stats_{};
#endif
    unsigned group_count_=0;
    unsigned local_span_x_=0,local_span_y_=0;
    bool initialized_=false,active_=false;

    static std::size_t index(unsigned sc,int dx,int dy,unsigned tc) {
        return((std::size_t(sc)*25U+unsigned(dy+kRadius)*5U+unsigned(dx+kRadius))*kTargets+tc);
    }
    unsigned direct(unsigned sc,unsigned tc)const{return direct_[std::size_t(sc)*kTargets+tc];}
    void check_budget()const {
        if(construction_payload_bound()>kMetadataLimit)
            throw std::runtime_error("R139 metadata/constructor payload exceeds 3MiB");
    }

  public:
    // Caller requires active shared-TC layout and certified computed geometry.
    // No copied architecture graph or raw160-hub model survives construction.
    template<class SourcePorts,class TargetClasses,class HubSources,class IncomingLists,class Reverse>
    void initialize(const Architecture& a,const SourcePorts& source,const TargetClasses& target,
                    const HubSources& hub_sources,const IncomingLists& incoming,Reverse reverse) {
        if(initialized_ || active_ || !witness_.empty() || !direct_.empty() || !bad_nominal_reverse_.empty())
            throw std::runtime_error("R139 repeated initialization");
        if(a.width()!=120 || a.height()!=550 || a.port_count()!=496 ||
           source.size()!=kSources || target.size()!=496 || hub_sources.size()!=kHubs)
            throw std::runtime_error("R139 architecture dimensions");
        // Public nominal maxima only; retain the existing25-position witness table.
        for(unsigned port=0;port<a.port_count();++port)if(const auto*net=a.net_from(static_cast<std::uint16_t>(port))){
            local_span_x_=std::max(local_span_x_,unsigned(std::abs(int(net->delta_x))));
            local_span_y_=std::max(local_span_y_,unsigned(std::abs(int(net->delta_y))));
        }
        std::vector<std::uint8_t>(kWitnessBytes,kUninitialized).swap(witness_);
        std::vector<GeometryMask>(kCells,0).swap(bad_nominal_reverse_);
        std::vector<std::uint16_t>(kDirectValues,65535U).swap(direct_);
        check_budget();
        for(unsigned sc=0;sc<kSources;++sc) {
            if(source[sc]>=496 || !a.is_search_state_port(source[sc]))
                throw std::runtime_error("R139 canonical source partition");
            for(const auto& edge:a.arcs_from(source[sc])) {
                if(edge.target_port>=496 || target[edge.target_port]<0 ||
                   unsigned(target[edge.target_port])>=kTargets || edge.delay==65535U)
                    throw std::runtime_error("R139 direct Arc domain");
                auto& value=direct_[std::size_t(sc)*kTargets+unsigned(target[edge.target_port])];
                value=std::min(value,edge.delay);
            }
        }
        for(unsigned h=0;h<kHubs;++h) {
            if(hub_sources[h]>=kSources)throw std::runtime_error("R139 hub source class");
            const auto port=source[hub_sources[h]];
            const auto* net=a.reverse_net_to(port);
            if(!net || net->target_port!=port || net->source_port>=496 || target[net->source_port]<0 ||
               unsigned(target[net->source_port])>=kTargets ||
               (!net->delta_x && !net->delta_y) || (net->delta_x && net->delta_y) ||
               net->delta_x < -119 || net->delta_x > 119 || net->delta_y < -549 || net->delta_y > 549)
                throw std::runtime_error("R139 reverse Net/class domain");
            unsigned group=0;
            while(group<group_count_ && (groups_[group].dx!=net->delta_x || groups_[group].dy!=net->delta_y))++group;
            if(group==group_count_) {
                if(group_count_==kGroups)throw std::runtime_error("R139 Net group capacity");
                groups_[group_count_++]={static_cast<std::int16_t>(net->delta_x),static_cast<std::int16_t>(net->delta_y)};
            }
            hub_net_[h]={static_cast<std::uint16_t>(target[net->source_port]),
                         static_cast<std::int16_t>(net->delta_x),static_cast<std::int16_t>(net->delta_y),
                         static_cast<std::uint8_t>(group)};
        }
        if(group_count_!=kGroups)throw std::runtime_error("R139 frozen Net group count");
        for(std::size_t cell=0;cell<kCells;++cell) {
            if(!a.cell_exists(cell))continue;
#if C100_NEAR_WINNER_LINE_EXCESS
            ++line_mask_stats_.cells;
#endif
            const int x=int(cell%120U),y=int(cell/120U);
            unsigned mask=0;
            for(unsigned group=0;group<group_count_;++group) {
                const auto& net=groups_[group];
                const auto word=reverse(x,y,net.dx,net.dy);
#if C100_NEAR_WINNER_LINE_EXCESS
                ++line_mask_stats_.groups;
#endif
                // Fees alone are not a trigger. A redirected physical origin
                // is legal, but it does not realize the nominal TI last Net.
                if(word==kInvalid || int(word&127U)!=x-net.dx || int((word>>7U)&1023U)!=y-net.dy)
                    mask|=1U<<group;
#if C100_NEAR_WINNER_LINE_EXCESS
                else {
                    ++line_mask_stats_.normal;
                    // Normal geometry certifies P=T-delta as a real origin.
                    // Use pure Line cost, never the packed Net Line+Block fee.
                    if(a.line_crossing_delay(x-net.dx,y-net.dy,x,y)>0) {
                        mask|=1U<<(16U+group);
                        ++line_mask_stats_.line;
                    }
                }
#endif
            }
            bad_nominal_reverse_[cell]=static_cast<GeometryMask>(mask);
        }
#if C100_SHARED_TC && C100_HORIZONTAL_HALF_BAND && C100_HORIZONTAL_COEFF && C100_COEFF16_BIASED
        constexpr bool local_group_numeric_contract=true;
#else
        constexpr bool local_group_numeric_contract=false;
#endif
        local_group_order_.initialize(a,groups_,local_group_numeric_contract);
        if(local_group_order_.ready())local_target_order_.initialize(incoming,hub_net_,groups_);
        check_budget();
        initialized_=true;
    }

    // The SAME live rows/tile used by R130 construct_inner. rows(h) begins at
    // dx=-16; tc_tile has288 target rows of48 words. Real lanes must reproduce
    // the actual stored minimum; a fabricated absent lane cannot become W.
    template<class Incoming,class Rows>
    void capture(unsigned sc,int dy,const std::uint16_t* tc_tile,const Incoming* incoming,Rows rows) {
        if(!initialized_)return; // unsupported geometry keeps complete baseline
        if(active_ || sc>=kSources || dy<-kRadius || dy>kRadius)
            throw std::runtime_error("R139 witness capture phase/domain");
        for(int dx=-kRadius;dx<=kRadius;++dx)for(unsigned tc=0;tc<kTargets;++tc) {
            std::uint32_t best=65535U;unsigned winner=kUninitialized,ties=0;
            const auto& list=incoming[tc];
            if(!list.count || list.count>40U)throw std::runtime_error("R139 incoming capacity");
            for(unsigned j=0;j<list.count;++j) {
                if(list.delay[j]==65535U)continue;
                const unsigned h=list.hub[j];
                if(h>=kHubs)throw std::runtime_error("R139 incoming hub");
                const auto value=std::min(65535U,std::uint32_t(rows(h)[dx+kInner])+list.delay[j]);
                if(value<best){best=value;winner=h;ties=1;}
                else if(value==best && value<65535U){winner=std::min(winner,h);++ties;}
            }
            if(winner>=kHubs || best>=65535U || best!=tc_tile[std::size_t(tc)*kInnerStride+unsigned(dx+kInner)])
                throw std::runtime_error("R139 actual TC minimum lacks matching finite real witness");
            const auto at=index(sc,dx,dy,tc);
            if(witness_[at]!=kUninitialized)throw std::runtime_error("R139 duplicate witness slot");
            const unsigned zero_net=(!dx && !dy)?direct(sc,tc):65535U;
            if(zero_net!=65535U && zero_net<=best){witness_[at]=kDirect;++stats_.direct;}
            else{witness_[at]=static_cast<std::uint8_t>(winner);++stats_.real;}
            ++stats_.slots;if(ties>1)++stats_.tied;
        }
    }
    void finish() {
        if(!initialized_)return;
        if(active_ || stats_.slots!=kWitnessBytes || stats_.real+stats_.direct!=stats_.slots ||
           stats_.tied>stats_.slots || group_count_!=kGroups || witness_.size()!=kWitnessBytes ||
           bad_nominal_reverse_.size()!=kCells || direct_.size()!=kDirectValues)
            throw std::runtime_error("R139 witness construction coverage");
#if C100_NEAR_WINNER_LINE_EXCESS
        if(line_mask_stats_.cells>kCells || line_mask_stats_.groups!=line_mask_stats_.cells*kGroups ||
           line_mask_stats_.normal>line_mask_stats_.groups || line_mask_stats_.line>line_mask_stats_.normal)
            throw std::runtime_error("R140 Line mask construction coverage");
#endif
        // Every indexed write required255 beforehand. N unique writes into
        // the fixed N-slot domain prove complete coverage without a new scan.
        check_budget();active_=true;
    }

    // The prefix rows recompose reads, requested first so that their misses overlap. Keeps each Net's
    // reverse word for recompose.
    template<class Incoming,class Reverse,class Prefetch>
    void prefetch_recompose(unsigned sc,int sx,int sy,int tx,int ty,const Incoming& incoming,Reverse reverse,
                            Prefetch prefetch_prefix,std::uint32_t* words)const {
        for(unsigned j=0;j<incoming.count&&j<40U;++j) {
            const unsigned h=incoming.hub[j];
            if(incoming.delay[j]==65535U||h>=kHubs)continue;
            const auto& net=hub_net_[h];
            const auto word=reverse(tx,ty,net.dx,net.dy);
            words[j]=word;
            if(word==kInvalid)continue;
            const int dx=int(word&127U)-sx,dy=int((word>>7U)&1023U)-sy;
            if(dx>=-kBandX&&dx<=kBandX&&dy>=-kBandY&&dy<=kBandY)prefetch_prefix(sc,net.terminal,dx,dy);
        }
    }
    // Negative gates preserve the original prepared descriptor and prefetch.
    // Do not even fetch W for a target whose full geometry mask is zero.
#if C100_NEAR_WINNER_LINE_EXCESS
    template<class Line>
    [[nodiscard]] bool should_recompose(unsigned sc,unsigned tc,int dx,int dy,int tx,int ty,Line line)const {
#else
    [[nodiscard]] bool should_recompose(unsigned sc,unsigned tc,int dx,int dy,int tx,int ty)const {
#endif
        if(!active_ || dx<-kRadius || dx>kRadius || dy<-kRadius || dy>kRadius)return false;
        if(sc>=kSources || tc>=kTargets || unsigned(tx)>=120U || unsigned(ty)>=550U)
            throw std::runtime_error("R139 active query domain");
        const auto mask=bad_nominal_reverse_[unsigned(ty)*120U+unsigned(tx)];
        if(!mask)return false;
        const unsigned winner=witness_[index(sc,dx,dy,tc)];
        if(winner==kDirect)return false;
        if(winner>=kHubs || hub_net_[winner].group>=kGroups)
            throw std::runtime_error("R139 invalid/uninitialized winner");
#if C100_NEAR_WINNER_LINE_EXCESS
        const auto& net=hub_net_[winner];
        const unsigned bit=1U<<net.group;
        if(mask&bit)return true; // Exact inherited invalid/redirected gate.
        if(!(mask&(bit<<16U)))return false;
        const int sx=tx-dx,sy=ty-dy,px=tx-net.dx,py=ty-net.dy;
        // Nets are axial. Weighted-Line triangle excess is 2*Line(P,Q),
        // where Q projects P onto the S/T interval of the moving axis.
        // The high bit certifies normal geometry; no query reverse is needed.
        if(net.dx) {
            const int qx=std::clamp(px,std::min(sx,tx),std::max(sx,tx));
            if(px==qx)return false;
            return line(px,py,qx,py)>0;
        }
        const int qy=std::clamp(py,std::min(sy,ty),std::max(sy,ty));
        if(py==qy)return false;
        return line(px,py,px,qy)>0;
#else
        return (mask&(1U<<hub_net_[winner].group))!=0;
#endif
    }

    // No lower-bound assumption: prefix is an existing free band estimate.
    // Include all legal real last-Net choices and same-cell direct Arcs.
    // false leaves output untouched and means the complete baseline is kept.
    template<class Incoming,class Prefix,class Line>
    bool recompose(unsigned sc,unsigned tc,int sx,int sy,int tx,int ty,
                   std::uint32_t additive,std::uint32_t baseline,const Incoming& incoming,
                   const std::uint32_t* words,Prefix prefix,Line line,std::uint32_t& output)const {
        if(!active_)return false;
        if(sc>=kSources || tc>=kTargets || incoming.count>40U)
            throw std::runtime_error("R139 recomposition domain");
        std::uint64_t best=kInvalid;
        if(sx==tx && sy==ty) {
            const unsigned d=direct(sc,tc);
            if(d!=65535U) {
                best=d;
                if(std::uint64_t(additive)+best<=baseline)return false;
            }
        }
        for(unsigned j=0;j<incoming.count;++j) {
            const unsigned arc=incoming.delay[j];if(arc==65535U)continue;
            const unsigned h=incoming.hub[j];
            if(h>=kHubs)throw std::runtime_error("R139 recomposition hub");
            const auto& net=hub_net_[h];
            const auto word=words[j];
            if(word==kInvalid)continue;
            const int px=int(word&127U),py=int((word>>7U)&1023U),dx=px-sx,dy=py-sy;
            // One unsupported LEGAL alternative aborts the entire correction.
            if(dx<-kBandX || dx>kBandX || dy<-kBandY || dy>kBandY)return false;
            std::uint32_t p=prefix(sc,net.terminal,dx,dy);
            if(!dx && !dy) {
                const unsigned d=direct(sc,net.terminal);
                if(d!=65535U)p=std::min(p,std::uint32_t(d));
            }
            const std::uint64_t candidate=std::uint64_t(p)+line(sx,sy,px,py)+(word>>17U)+arc;
            if(candidate>=kInvalid || std::uint64_t(additive)+candidate>=kInvalid)
                throw std::runtime_error("R139 recomposition overflow");
            // Exact early return of max(B,min(all candidates)), not top-K.
            if(std::uint64_t(additive)+candidate<=baseline)return false;
            best=std::min(best,candidate);
        }
        if(best==kInvalid)return false;
        const std::uint64_t value=std::uint64_t(additive)+best;
        if(value>=kInvalid)throw std::runtime_error("R139 full recomposition overflow");
        if(value<=baseline)return false;
        output=static_cast<std::uint32_t>(value);
        return true;
    }

    // Disjoint from old radius2. No witness_ lookup or label-dependent condition.
    [[nodiscard]] unsigned local_recompose_mask(int dx,int dy,int tx,int ty)const {
        if(!active_ || (std::abs(dx)<=kRadius && std::abs(dy)<=kRadius) ||
           unsigned(std::abs(dx))>local_span_x_ || unsigned(std::abs(dy))>local_span_y_)return 0;
        if(unsigned(tx)>=120U || unsigned(ty)>=550U)throw std::runtime_error("local recompose target extent");
        return unsigned(bad_nominal_reverse_[unsigned(ty)*120U+unsigned(tx)])&0xffffU;
    }
    // Expand only the existing local rectangle, never the original radius2.
    // The proposal is a nominal incoming member, not the current estimator winner.
    // A high bit certifies its real origin equals T-delta and pure Line(P,T)>0.
    struct LocalLineExcursion {unsigned mask=0,projection_fee=0,proposal=kUninitialized;};
    template<class Incoming,class Proposal,class Line>
    [[nodiscard]] LocalLineExcursion local_line_excursion(unsigned sc,unsigned tc,int dx,int dy,int tx,int ty,
                                                          const Incoming& incoming,Proposal proposal,Line line)const {
#if C100_NEAR_WINNER_LINE_EXCESS
        if(!active_ || sc>=kSources || tc>=kTargets || unsigned(tx)>=120U || unsigned(ty)>=550U ||
           (std::abs(dx)<=kRadius && std::abs(dy)<=kRadius) ||
           unsigned(std::abs(dx))>local_span_x_ || unsigned(std::abs(dy))>local_span_y_)return {};
        const auto mask=bad_nominal_reverse_[unsigned(ty)*120U+unsigned(tx)];
        if((mask&0xffffU)!=0 || (mask>>16U)==0)return {}; // TargetLocal priority exclusion, or no pure-Line candidate
        const unsigned slot=proposal(); // existing21x25 table, fetched only after high-mask prefilter
        if(slot>=incoming.count || incoming.delay[slot]==65535U)return {};
        const unsigned h=incoming.hub[slot];
        if(h>=kHubs || hub_net_[h].group>=kGroups)throw std::runtime_error("local Line incoming hub");
        const auto& net=hub_net_[h];const unsigned bit=1U<<net.group;
        if(!(mask&(bit<<16U)))return {};
        const int sx=tx-dx,sy=ty-dy,px=tx-net.dx,py=ty-net.dy;
        unsigned projected=0;
        if(net.dx){
            const int qx=std::clamp(px,std::min(sx,tx),std::max(sx,tx));
            if(px==qx)return {};
            projected=line(px,py,qx,py);
        }else{
            const int qy=std::clamp(py,std::min(sy,ty),std::max(sy,ty));
            if(py==qy)return {};
            projected=line(px,py,px,qy);
        }
        if(projected)return {bit,projected,slot}; // trigger only; never add2*Line to the prediction
#else
        (void)sc;(void)tc;(void)dx;(void)dy;(void)tx;(void)ty;(void)incoming;(void)proposal;(void)line;
#endif
        return {};
    }
    struct HubNetView {unsigned terminal;int dx,dy;};
    [[nodiscard]] HubNetView hub_net(unsigned h)const {return {hub_net_[h].terminal,hub_net_[h].dx,hub_net_[h].dy};}
    [[nodiscard]] unsigned direct_arc(unsigned sc,unsigned tc)const {return direct(sc,tc);}
    [[nodiscard]] unsigned local_span_x()const{return local_span_x_;}
    [[nodiscard]] unsigned local_span_y()const{return local_span_y_;}

#include "c100_local_noop_certificate.inc"

    // No lower-bound assumption: prefix is an existing free band estimate.
    // Include all legal real last-Net choices and same-cell direct Arcs.
    // false leaves output untouched and means the complete baseline is kept.
    template<class Incoming,class Reverse,class Prefix,class Line>
    bool recompose_line(unsigned sc,unsigned tc,int sx,int sy,int tx,int ty,
                   std::uint32_t additive,std::uint32_t baseline,const Incoming& incoming,
                   Reverse reverse,Prefix prefix,Line line,std::uint32_t& output,RecomposeObserver* observer=nullptr,
                   unsigned proposal=kUninitialized)const {
        if(observer)*observer=RecomposeObserver{};
        if(!active_)return false;
        if(sc>=kSources || tc>=kTargets || incoming.count>40U)
            throw std::runtime_error("R139 recomposition domain");
        std::uint64_t best=kInvalid;
        if(sx==tx && sy==ty) {
            const unsigned d=direct(sc,tc);
            if(d!=65535U) {
                best=d;
                if(std::uint64_t(additive)+best<=baseline){if(observer)observer->status=NonRaising;return false;}
            }
        }
        const bool proposed=proposal<incoming.count && incoming.delay[proposal]!=65535U;
        if(observer)observer->proposal_hit=proposed;
        for(unsigned step=0;step<incoming.count;++step) {
            const unsigned j=proposed?(step==0?proposal:step<=proposal?step-1:step):step;
            const unsigned arc=incoming.delay[j];if(arc==65535U)continue;
            const unsigned h=incoming.hub[j];
            if(h>=kHubs)throw std::runtime_error("R139 recomposition hub");
            const auto& net=hub_net_[h];
            const auto word=reverse(tx,ty,net.dx,net.dy);
            if(word==kInvalid)continue;
            if(observer && proposed && j==proposal)observer->proposal_legal=1;
            if(observer)++observer->legal_examined;
            const int px=int(word&127U),py=int((word>>7U)&1023U),dx=px-sx,dy=py-sy;
            // One unsupported LEGAL alternative aborts the entire correction.
            if(dx<-kBandX || dx>kBandX || dy<-kBandY || dy>kBandY){if(observer)observer->status=UnsupportedPrefix;return false;}
            if(observer)++observer->prefix_calls;
            std::uint32_t p=prefix(sc,net.terminal,dx,dy);
            if(p==kInvalid){if(observer)observer->status=UnsupportedPrefix;return false;}
            if(!dx && !dy) {
                const unsigned d=direct(sc,net.terminal);
                if(d!=65535U)p=std::min(p,std::uint32_t(d));
            }
            const std::uint64_t candidate=std::uint64_t(p)+line(sx,sy,px,py)+(word>>17U)+arc;
            if(candidate>=kInvalid || std::uint64_t(additive)+candidate>=kInvalid)
                throw std::runtime_error("R139 recomposition overflow");
            // Exact early return of max(B,min(all candidates)), not top-K.
            if(std::uint64_t(additive)+candidate<=baseline){
                if(observer){observer->status=NonRaising;observer->proposal_early_return=proposed && j==proposal;}
                return false;
            }
            best=std::min(best,candidate);
        }
        if(best==kInvalid){if(observer)observer->status=NoLegalAlternative;return false;}
        const std::uint64_t value=std::uint64_t(additive)+best;
        if(value>=kInvalid)throw std::runtime_error("R139 full recomposition overflow");
        if(value<=baseline){if(observer)observer->status=NonRaising;return false;}
        if(observer)observer->status=Raised;
        output=static_cast<std::uint32_t>(value);
        return true;
    }

#include "c100_local_group_recompose.inc"

    [[nodiscard]] const C100TargetOrder& local_target_order()const{return local_target_order_;}
    [[nodiscard]] const C100LocalGroupOrder& local_group_order()const{return local_group_order_;}
    [[nodiscard]] bool active()const{return active_;}
    [[nodiscard]] bool initialized()const{return initialized_;}
    [[nodiscard]] unsigned groups()const{return group_count_;}
    [[nodiscard]] const CaptureStats& stats()const{return stats_;}
#if C100_NEAR_WINNER_LINE_EXCESS
    [[nodiscard]] const LineMaskStats& line_mask_stats()const{return line_mask_stats_;}
#endif
    [[nodiscard]] std::size_t retained_bytes()const {
        return sizeof(*this)+witness_.capacity()+kMaskElementBytes*bad_nominal_reverse_.capacity()+2U*direct_.capacity();
    }
    [[nodiscard]] std::size_t construction_payload_bound()const{return retained_bytes()+kLocalPayloadReserve;}
};
static_assert(C100NearWinnerState::kWitnessBytes==1497600U,"R139 fixed witness domain");
static_assert(C100NearWinnerState::kWitnessBytes+C100NearWinnerState::kMaskElementBytes*C100NearWinnerState::kCells+
              2U*C100NearWinnerState::kDirectValues+sizeof(C100NearWinnerState)+
              C100NearWinnerState::kLocalPayloadReserve<C100NearWinnerState::kMetadataLimit,
              "R139 nominal metadata/constructor budget");
} // namespace pango
