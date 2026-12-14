#pragma once
#include "distribution_diagnostics.hpp"
#include "hard10_batch_base_mode.hpp"
// Exact old two-spine path family; no Row20, approximate band, or query cache.
#include "../r212_pair45_available_group_v1/vendor/row2/cost_builder.hpp"

namespace row2_capsule {
using namespace pqv;
using column_transfer::COST_INF;
constexpr U LANES=40,SPINES=2,LEFT=76,RIGHT=89,WIDTH=14;
struct Query {U source_cell=0,target_cell=0,source_port=0,target_port=0,F=0;};
struct Choice {
    U cost=0,spine=0,first=0,last=0,prefix=0,middle=0,line=0,suffix=0;
};
struct Counts {D column_tests=0,column_pruned=0,row_tests=0,row_pruned=0,middle_reads=0,finite_candidates=0;};
struct FullResult {bool has_U=false;Choice choice;Counts counts;};
// A missing improving_choice is threshold censoring, not physical unreachability.
struct CapResult {U output=0;bool improved=false;Choice improving_choice;Counts counts;};
struct BuildStats {double cost_build_cpu=0,pack_cpu=0;D transient_owned_capacity=0,graph_peak=0,queue_peak=0,sssp_runs=0;};
class Capsule {
    struct Slot {U row_class=0,x=0;};
    std::vector<Slot>slots_;
    std::vector<int>slot_map_;
    std::array<U,H>row_class_{};
    std::array<unsigned char,P>source_{};
    std::array<U,SPINES>spine_x_{{75,90}};
    std::array<std::array<U,LANES>,2>first_{},last_{},span_{};
    std::array<std::array<U,H>,SPINES>line_prefix_{};
    std::vector<U>endpoints_,vector_min_,middle_,middle_min_,group_min_;
#if R212_HARD10_CHEAP_SPINE_CAP
    std::vector<std::uint8_t>endpoint_argmin_; //255 iff the entire vector is INF
#endif
    BuildStats build_;
    std::size_t ei(U slot,U spine,U port,U direction,U lane=0)const{
        return ((((std::size_t(slot)*SPINES+spine)*P+port)*2+direction)*LANES+lane);
    }
    static std::size_t ti(U d,U v,U m,U w=0){return ((std::size_t(d)*LANES+v)*H+m)*LANES+w;}
    static std::size_t mi(U d,U v,U m){return (std::size_t(d)*LANES+v)*H+m;}
    U slot(U cell,U port,bool source)const{
        need(cell<PC&&port<P&&bool(source_[port])==source,"capsule normalized endpoint role/extent");
        const U x=cell%W;need(x>=LEFT&&x<=RIGHT,"capsule certified strip");
        const int s=slot_map_[std::size_t(row_class_[cell/W])*WIDTH+x-LEFT];
        need(s>=0,"capsule actual legal endpoint slot");return U(s);
    }
    template<class CostSource>void initialize(const Arch&a,const CostSource&row){
        need(row.spines()==std::vector<U>({75,90})&&row.classes().size()==4,"old two-spine/four-class contract");
        row_class_=row.row_classes();source_=a.source;
        slot_map_.assign(row.classes().size()*WIDTH,-1);
        for(U c=0;c<row.classes().size();++c)for(U x=LEFT;x<=RIGHT;++x){
            if(!a.cells[row.classes()[c].representative*W+x])continue;
            slot_map_[std::size_t(c)*WIDTH+x-LEFT]=int(slots_.size());slots_.push_back({c,x});
        }
        need(slots_.size()==28,"complete28 class/x slots");
        for(U s=0;s<SPINES;++s){need(row.certificates()[s].passed,"certified real vertical spine");
            for(U y=0;y<H;++y)line_prefix_[s][y]=row.line(s,0,y);}
        for(U d=0;d<2;++d)for(U v=0;v<LANES;++v){
            first_[d][v]=row.first_port(d,v);last_[d][v]=row.last_port(d,v);span_[d][v]=row.first_span(d,v);}
        endpoints_.assign(slots_.size()*SPINES*P*2*LANES,COST_INF);
        vector_min_.assign(endpoints_.size()/LANES,COST_INF);
#if R212_HARD10_CHEAP_SPINE_CAP
        endpoint_argmin_.assign(vector_min_.size(),255);
        need(endpoint_argmin_.size()==55552,"complete cheap-cap endpoint vectors");
#endif
        for(U k=0;k<slots_.size();++k){const auto entry=slots_[k];const U cell=row.classes()[entry.row_class].representative*W+entry.x;
            for(U s=0;s<SPINES;++s)for(U p=0;p<P;++p)for(U d=0;d<2;++d){tick();
                const auto values=a.source[p]?row.prefix_vector(Node{cell,p},s,d):row.suffix_vector(Node{cell,p},s,d);
                const auto base=ei(k,s,p,d);
                for(U v=0;v<LANES;++v){const U cost=values[v].present?values[v].cost:COST_INF;
                    need(!values[v].present||(!values[v].direct&&cost!=COST_INF),"corridor endpoint outside the two spines");
                    endpoints_[base+v]=cost;
#if R212_HARD10_CHEAP_SPINE_CAP
                    if(cost<vector_min_[base/LANES]){
                        vector_min_[base/LANES]=cost;endpoint_argmin_[base/LANES]=std::uint8_t(v);
                    } // strict comparison keeps the first lane on ties
#else
                    vector_min_[base/LANES]=std::min(vector_min_[base/LANES],cost);
#endif
                }
            }
        }
        middle_.assign(std::size_t(2)*LANES*H*LANES,COST_INF);middle_min_.assign(std::size_t(2)*LANES*H,COST_INF);group_min_.assign(2*H,COST_INF);
        for(U d=0;d<2;++d)for(U v=0;v<LANES;++v)for(U m=0;m<H;++m){
            for(U w=0;w<LANES;++w){const U cost=row.middle_cost(d,v,m,w);middle_[ti(d,v,m,w)]=cost;auto&minimum=middle_min_[mi(d,v,m)];minimum=std::min(minimum,cost);}
            need(middle_min_[mi(d,v,m)]==row.middle_row_min(d,v,m),"same complete old Tmin");
        }
        for(U d=0;d<2;++d)for(U m=0;m<H;++m)for(U v=0;v<LANES;++v)if(span_[d][v]<=m)
            group_min_[d*H+m]=std::min(group_min_[d*H+m],middle_min_[mi(d,v,m-span_[d][v])]);
    }
    FullResult search(const Query&q,D threshold)const{
        const U ss=slot(q.source_cell,q.source_port,true),ts=slot(q.target_cell,q.target_port,false);
        const U sy=q.source_cell/W,ty=q.target_cell/W;const U d=sy<ty?0:1,m=sy<ty?ty-sy:sy-ty;
        need(m>0&&m<H&&q.F!=COST_INF,"capsule normalized directed distance/F");
        bool gated=false;for(U b=100;b<=400;b+=100)gated=gated||(std::min(sy,ty)<b&&std::max(sy,ty)>b+49);
        need(gated,"capsule original strict structural gate");
        FullResult r;
        for(U s=0;s<SPINES;++s){
            const auto pb=ei(ss,s,q.source_port,d),sb=ei(ts,s,q.target_port,d);
            const U pmin=vector_min_[pb/LANES],smin=vector_min_[sb/LANES],gmin=group_min_[d*H+m],lf=line(s,sy,ty);
            if constexpr(R212_DISTRIBUTION_COUNTS){++r.counts.column_tests;}
            if(pmin==COST_INF||smin==COST_INF||gmin==COST_INF){if constexpr(R212_DISTRIBUTION_COUNTS){++r.counts.column_pruned;}continue;}
            const D group_lower=D(q.F)+pmin+smin+gmin+lf;
            if(group_lower>=threshold||(r.has_U&&group_lower>r.choice.cost)){if constexpr(R212_DISTRIBUTION_COUNTS){++r.counts.column_pruned;}continue;}
            const U*prefix=endpoints_.data()+pb;const U*suffix=endpoints_.data()+sb;
            for(U v=0;v<LANES;++v){if(prefix[v]==COST_INF||span_[d][v]>m)continue;
                const U remain=m-span_[d][v],tmin=middle_min_[mi(d,v,remain)];if constexpr(R212_DISTRIBUTION_COUNTS){++r.counts.row_tests;}
                if(tmin==COST_INF){if constexpr(R212_DISTRIBUTION_COUNTS){++r.counts.row_pruned;}continue;}
                const D lower=D(q.F)+prefix[v]+lf+tmin+smin;
                if(lower>=threshold||(r.has_U&&lower>r.choice.cost)){if constexpr(R212_DISTRIBUTION_COUNTS){++r.counts.row_pruned;}continue;}
                const U*t=middle_.data()+ti(d,v,remain);
                for(U w=0;w<LANES;++w){if(suffix[w]==COST_INF)continue;if constexpr(R212_DISTRIBUTION_COUNTS){++r.counts.middle_reads;}
                    if(t[w]==COST_INF)continue;if constexpr(R212_DISTRIBUTION_COUNTS){++r.counts.finite_candidates;}
                    const D cost=D(q.F)+prefix[v]+lf+t[w]+suffix[w];need(cost<COST_INF,"capsule finite u32 path total");
                    if(cost>=threshold)continue;
                    const auto key=std::make_tuple(cost,spine_x_[s],first_[d][v],last_[d][w]);
                    const auto old=std::make_tuple(D(r.choice.cost),r.choice.spine,r.choice.first,r.choice.last);
                    if(!r.has_U||key<old){r.has_U=true;r.choice={U(cost),spine_x_[s],first_[d][v],last_[d][w],prefix[v],t[w],lf,suffix[w]};}
                }
            }
        }
        return r;
    }
public:
    // Only public numerical P/Q/T costs are generated here; no predecessors.
    // Temporary builder is destroyed before return; no Arch/Row is retained.
    explicit Capsule(const Arch&a){row2_cost_builder::RowEndpoint row(a);double at=cpu();row.build();build_.cost_build_cpu=cpu()-at;
        build_.transient_owned_capacity=row.owned_capacity_bytes();build_.graph_peak=row.graph_peak_bytes();build_.queue_peak=row.queue_peak_bytes();build_.sssp_runs=row.sssp_runs();
        at=cpu();initialize(a,row);build_.pack_cpu=cpu()-at;}
    Capsule(const Capsule&)=delete;Capsule&operator=(const Capsule&)=delete;
    Capsule(Capsule&&)=default;Capsule&operator=(Capsule&&)=default;
    FullResult full(const Query&q)const{return search(q,pqv::INF);}
    CapResult cap(const Query&q,U prediction)const{
        need(prediction<COST_INF,"finite Fast43 post-L-floor prediction");const auto found=search(q,prediction);
        CapResult r;r.output=prediction;r.counts=found.counts;
        if(found.has_U){r.improved=true;r.improving_choice=found.choice;r.output=found.choice.cost;}return r;
    }
#if R212_HARD10_CHEAP_SPINE_CAP
    U cheap_upper(const Query&q)const{
        const U ss=slot(q.source_cell,q.source_port,true),ts=slot(q.target_cell,q.target_port,false);
        const U sy=q.source_cell/W,ty=q.target_cell/W,d=sy<ty?0:1,m=sy<ty?ty-sy:sy-ty;
        need(m>0&&m<H&&q.F!=COST_INF,"cheap cap normalized directed distance/F");
        bool gated=false;for(U b=100;b<=400;b+=100)gated=gated||(std::min(sy,ty)<b&&std::max(sy,ty)>b+49);
        need(gated,"cheap cap original strict structural gate");
        U best=COST_INF;
        for(U s=0;s<SPINES;++s){
            const auto pi=ei(ss,s,q.source_port,d)/LANES,si=ei(ts,s,q.target_port,d)/LANES;
            const U v=endpoint_argmin_[pi],w=endpoint_argmin_[si];
            if(v==255||w==255||span_[d][v]>m)continue;
            const U mid=middle_[ti(d,v,m-span_[d][v],w)];
            if(mid==COST_INF)continue;
            // One actual member of the unchanged full Capsule path family.
            // First vertical span is outside T; its Line fee is included once.
            const D cost=D(q.F)+vector_min_[pi]+line(s,sy,ty)+mid+vector_min_[si];
            if(cost<COST_INF)best=std::min(best,U(cost));
            // A >=INF path cannot improve any finite uint32 prediction.
        }
        return best;
    }
    U endpoint_argmin(U cell,U p,U s,U d)const{
        need(p<P&&s<2&&d<2,"capsule argmin indexes");
        return endpoint_argmin_[ei(slot(cell,p,source_[p]),s,p,d)/LANES];
    }
    D cheap_argmin_bytes()const{return endpoint_argmin_.size();}
    D cheap_argmin_capacity_bytes()const{return endpoint_argmin_.capacity();}
#if R212_HARD10_TINY12_FULL_CAP || R212_HARD10_TINY12_TARGET_CAP
    // Read-only facts from the same original endpoint arrays. The caller has
    // already resolved each normalized endpoint's public slot exactly once.
    struct MinimumArgmin {std::size_t index;U minimum,argmin;};
#if R212_HARD10_TINY12_TARGET_FEATURE
    struct MinimumAtSlot {std::size_t index;U minimum;};
    MinimumAtSlot minimum_at_slot(U endpoint_slot,U port,U spine,U direction)const{
        need(endpoint_slot<slots_.size()&&port<P&&spine<SPINES&&direction<2,
             "target-feature source minimum indexes");
        const auto index=ei(endpoint_slot,spine,port,direction)/LANES;
        return {index,vector_min_[index]}; // No source Pargmin read.
    }
#endif
    MinimumArgmin minimum_argmin_at_slot(U endpoint_slot,U port,U spine,U direction)const{
        need(endpoint_slot<slots_.size()&&port<P&&spine<SPINES&&direction<2,
             "shared endpoint minimum/argmin indexes");
        const auto index=ei(endpoint_slot,spine,port,direction)/LANES;
        return {index,vector_min_[index],U(endpoint_argmin_[index])};
    }
#endif
#if R212_HARD10_CHEAP_U_TMIN
    // This is min(threshold, U), NOT an uncensored upper or has-U result.
    struct CheapThresholdResult {U output=0,lower_pruned=0,unavailable=0,T_reads=0;};
    static_assert(sizeof(CheapThresholdResult)==16,"bounded thresholded cheap-cap result");
    CheapThresholdResult cheap_cap_at(const Query&q,U threshold)const{
        const U ss=slot(q.source_cell,q.source_port,true),ts=slot(q.target_cell,q.target_port,false);
        const U sy=q.source_cell/W,ty=q.target_cell/W,d=sy<ty?0:1,m=sy<ty?ty-sy:sy-ty;
        need(m>0&&m<H&&q.F!=COST_INF,"cheap cap normalized directed distance/F");
        bool gated=false;for(U b=100;b<=400;b+=100)gated=gated||(std::min(sy,ty)<b&&std::max(sy,ty)>b+49);
        need(gated,"cheap cap original strict structural gate");
        CheapThresholdResult result;result.output=threshold;
        for(U s=0;s<SPINES;++s){
            const auto pi=ei(ss,s,q.source_port,d)/LANES,si=ei(ts,s,q.target_port,d)/LANES;
            const U v=endpoint_argmin_[pi],w=endpoint_argmin_[si];
            if(v==255||w==255||span_[d][v]>m){++result.unavailable;continue;}
            const U remain=m-span_[d][v],rowmin=middle_min_[mi(d,v,remain)];
            // Constructor formed this minimum from every original T lane.
            // INF here proves the selected T is INF as well.
            if(rowmin==COST_INF){++result.unavailable;continue;}
            const D base=D(q.F)+vector_min_[pi]+line(s,sy,ty)+vector_min_[si];
            const D candidate_lower=base+rowmin;
            if(candidate_lower>=D(result.output)){++result.lower_pruned;continue;}
            ++result.T_reads;
            const U mid=middle_[ti(d,v,remain,w)];
            if(mid==COST_INF)continue;
            const D cost=base+mid;
            if(cost<COST_INF)result.output=std::min(result.output,U(cost));
        }
        return result;
    }
#endif
#endif
    U endpoint_cost(U cell,U p,U s,U d,U v)const{need(p<P&&s<2&&d<2&&v<40,"capsule endpoint indexes");return endpoints_[ei(slot(cell,p,source_[p]),s,p,d,v)];}
    U endpoint_min(U cell,U p,U s,U d)const{need(p<P&&s<2&&d<2,"capsule minimum indexes");return vector_min_[ei(slot(cell,p,source_[p]),s,p,d)/LANES];}
    // Read-only views into the SAME original Capsule allocation.
    const U* endpoint_vector(U cell,U p,U s,U d)const{need(p<P&&s<2&&d<2,"capsule vector indexes");return endpoints_.data()+ei(slot(cell,p,source_[p]),s,p,d);}
    U endpoint_slot(U cell,U p)const{need(p<P,"capsule slot port");return slot(cell,p,source_[p]);}
    std::size_t endpoint_slots()const{return slots_.size();}
    U group_middle_min(U d,U m)const{return group_min_[d*H+m];}
    U first_port(U d,U v)const{return first_[d][v];}
    U last_port(U d,U w)const{return last_[d][w];}
    U first_span(U d,U v)const{return span_[d][v];}
    U middle(U d,U v,U m,U w)const{return middle_[ti(d,v,m,w)];}
    U tmin(U d,U v,U m)const{return middle_min_[mi(d,v,m)];}
    U line(U s,U y,U ty)const{return y<ty?line_prefix_[s][ty]-line_prefix_[s][y]:line_prefix_[s][y]-line_prefix_[s][ty];}
    D numeric_bytes()const{return D(endpoints_.size()+vector_min_.size()+middle_.size()+middle_min_.size()+group_min_.size())*sizeof(U)+sizeof(line_prefix_)
#if R212_HARD10_CHEAP_SPINE_CAP
        +cheap_argmin_bytes()
#endif
        ;}
    D numeric_capacity_bytes()const{return D(endpoints_.capacity()+vector_min_.capacity()+middle_.capacity()+middle_min_.capacity()+group_min_.capacity())*sizeof(U)+sizeof(line_prefix_)
#if R212_HARD10_CHEAP_SPINE_CAP
        +cheap_argmin_capacity_bytes()
#endif
        ;}
    D auxiliary_bytes()const{return sizeof(*this)-sizeof(line_prefix_)+(slots_.capacity()*sizeof(Slot))+(slot_map_.capacity()*sizeof(int));}
    const BuildStats& build_stats()const{return build_;}
};
inline Query query(const column_transfer::NormalizedQuery&q){
    need(q.valid&&!q.n.resolved&&q.gate&&q.n.fee<COST_INF,"same original public normalization");
    return {q.n.s.cell,q.n.t.cell,q.n.s.port,q.n.t.port,U(q.n.fee)};
}
}
