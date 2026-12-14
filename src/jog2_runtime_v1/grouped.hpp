#pragma once
// Exact min-plus factorization of the fixed V2 one-endpoint path family.
#include "reference.hpp"

namespace jog2_runtime_grouped {
using namespace pqv;
namespace v2 = jog2_runtime_reference;
using v2::Candidate;using v2::Kind;using v2::Row;using v2::NormalizedQuery;
using column_transfer::COST_INF;using column_transfer::finite_add;using column_transfer::checked_cost;
constexpr U L=40,GROUPS=8;
struct Counters {
    U source_valid_groups=0,target_valid_groups=0,endpoint_vectors=0;
    D middle_reads=0,finite_joins=0,fused_vectors=0,fallback_vectors=0,horizontal_landings=0;
    D backend_min_items=0,row_bound_tests=0,row_bound_pruned=0,row_bound_infinite_pruned=0;
    D row_slots_skipped=0,middle_reads_avoided=0,rows_without_upper=0;
    D group_min_items=0,group_bound_tests=0,group_bound_pruned=0,group_bound_infinite_pruned=0;
    D scalar_endpoint_reads=0,reduced_vectors=0,backend_present_items=0;
};
struct Evaluation {
    NormalizedQuery query;
    bool has_U=false,old_has_U=false;
    U upper=0,old_upper=0;
    Candidate best;
    Counters counts;
};
struct Geometry {
    bool valid=false;U moved_cell=0,net_fee=0;
    NormalizedQuery core;
};
struct ReducedEndpoint {
    bool present=false;U cost=0,z_index=BAD,arc_fee=0;
    jog2_runtime_fields::EndpointChoice endpoint;
};
struct EndpointSummary {U minimum=COST_INF,present=0;};
template<class Vector> EndpointSummary endpoint_summary(const Vector& vector){
    EndpointSummary result;
    for(const auto&e:vector)if(e.present){++result.present;result.minimum=std::min(result.minimum,e.cost);}
    return result;
}

class Grouped {
    const Arch& a_;
    const Row& row_;
    v2::SingleJog explicit_;
    std::array<int,GROUPS> dy_{{-12,-4,-2,-1,1,2,4,12}};
    std::array<U,GROUPS+1> offsets_{};
    std::array<U,v2::VERTICAL_LANES> members_{}; // indexes in original global-z order
    // Independent all-lane relaxation, not another T/Tpred or endpoint cache.
    std::array<U,2*H> group_middle_min_{};
    bool arc(U from,U to,U& cost)const {
        const auto& es=a_.arcs[from];auto i=std::lower_bound(es.begin(),es.end(),to,[](const pqv::Arc& e,U z){return e.to<z;});
        if(i==es.end()||i->to!=to)return false;cost=i->w;return true;
    }
    bool free_side(const NormalizedQuery& q,U cell,Kind kind)const {
        U mask=explicit_.cut_mask(q);int y=int(cell/W);bool below=(kind==Kind::Source)==(q.direction==0);
        for(U i=0;i<a_.blocks.size();++i)if(mask&(U(1)<<i)){
            const auto& b=a_.blocks[i];if(below?y>=b.lo:y<=b.hi)return false;}
        return true;
    }
    Geometry geometry(const NormalizedQuery& q,U group,Kind kind)const {
        Geometry g;const U sample_z=explicit_.vertical_ports()[members_[offsets_[group]]];
        const auto sample_net=a_.nets[sample_z];Node cs=q.n.s,ct=q.n.t;
        if(kind==Kind::Source){
            auto land=land_build(a_,q.n.s.cell,0,dy_[group]);if(!land.legal)return g;
            g.moved_cell=land.cell;g.net_fee=land.fee;cs={land.cell,sample_net.to};
            if(land.cell%W!=q.n.s.cell%W||!free_side(q,land.cell,kind))return g;
        }else{
            auto back=land_build(a_,q.n.t.cell,0,-dy_[group]);if(!back.legal)return g;
            auto land=land_build(a_,back.cell,0,dy_[group]);
            if(!land.legal||land.cell!=q.n.t.cell||land.fee!=back.fee)return g;
            g.moved_cell=back.cell;g.net_fee=land.fee;ct={back.cell,sample_z};
            if(back.cell%W!=q.n.t.cell%W||!free_side(q,back.cell,kind))return g;
        }
        g.core=column_transfer::normalize_query(a_,cs,ct);
        need(g.core.valid&&same(g.core.raw_s,g.core.n.s)&&same(g.core.raw_t,g.core.n.t)&&g.core.n.fee==0,"group core is already normalized");
        g.valid=g.core.gate&&g.core.direction==q.direction&&explicit_.cut_mask(g.core)==explicit_.cut_mask(q);
        return g;
    }
    static void reduce(ReducedEndpoint& best,U value,U index,U arc_fee,const jog2_runtime_fields::EndpointChoice& endpoint){
        // Per-v/per-w z tie MUST use global V2 candidate order, not dy group order.
        if(!best.present||std::make_pair(value,index)<std::make_pair(best.cost,best.z_index))best={true,value,index,arc_fee,endpoint};
    }
    void offer(Evaluation& r,const Geometry& g,Kind kind,U spine,U v,U w,U middle,U line,
               const ReducedEndpoint& chosen,const jog2_runtime_fields::EndpointChoice& prefix,
               const jog2_runtime_fields::EndpointChoice& suffix,U value)const {
        U cid=1+(U(kind)-1)*v2::VERTICAL_LANES+chosen.z_index;
        auto key=std::make_tuple(value,cid,row_.spines()[spine],row_.first_port(r.query.direction,v),row_.last_port(r.query.direction,w));
        if(r.has_U){auto& old=r.best;
            auto old_key=std::make_tuple(r.upper,old.id,row_.spines()[old.core.spine_index],row_.first_output(old.core),row_.final_input(old.core));
            if(!(key<old_key))return;
        }
        Candidate c;c.id=cid;c.kind=kind;c.z=explicit_.vertical_ports()[chosen.z_index];c.has_U=true;
        c.arc_fee=chosen.arc_fee;c.net_fee=g.net_fee;c.upper=value;c.status="LEGAL_PATH_PENDING_INDEPENDENT_REPLAY";
        auto& f=c.core;f.query=g.core;
        if(kind==Kind::Source){c.jog_out={r.query.n.s.cell,c.z};c.jog_in={g.moved_cell,a_.nets[c.z].to};f.query.raw_s=f.query.n.s=c.jog_in;}
        else{c.jog_out={g.moved_cell,c.z};c.jog_in={r.query.n.t.cell,a_.nets[c.z].to};f.query.raw_t=f.query.n.t=c.jog_out;}
        f.has_U=true;f.spine_index=spine;f.first_lane=v;f.last_lane=w;f.middle_arc=middle;f.line=line;f.prefix=prefix;f.suffix=suffix;
        f.prefix_class=row_.row_classes()[f.query.n.s.cell/W];f.suffix_class=row_.row_classes()[f.query.n.t.cell/W];
        f.upper=finite_add(finite_add(prefix.cost,suffix.cost),finite_add(middle,line));f.status="EXTENSION_U_WITNESS_READY";
        c.core_cost=f.upper;need(value==checked_cost(add(r.query.n.fee,add(c.core_cost,add(c.arc_fee,c.net_fee)))),"grouped exact factor sum");
        r.has_U=true;r.upper=value;r.best=std::move(c);
    }
public:
    Grouped(const Arch& a,const Row& row):a_(a),row_(row),explicit_(a,row){
        U n=0;
        for(U g=0;g<GROUPS;++g){offsets_[g]=n;
            for(U i=0;i<v2::VERTICAL_LANES;++i)if(a_.nets[explicit_.vertical_ports()[i]].dy==dy_[g])members_[n++]=i;
            need(n>offsets_[g],"all eight public dy groups present");}
        offsets_[GROUPS]=n;need(n==v2::VERTICAL_LANES,"every vertical lane grouped exactly once");
        group_middle_min_.fill(COST_INF);
        for(U d=0;d<2;++d)for(U m=0;m<H;++m)for(U v=0;v<L;++v){
            const U span=row_.first_span(d,v);if(span>m)continue;
            auto&minimum=group_middle_min_[d*H+m];
            minimum=std::min(minimum,row_.middle_row_min(d,v,m-span));
        }
    }
    template<class Reducer,class Observer,class EndpointProvider>
    Evaluation evaluate_with_provider(const NormalizedQuery& query,const jog2_runtime_fields::Features& old_features,Reducer reducer,Observer observe,const EndpointProvider& endpoints,D threshold=pqv::INF)const {
        return evaluate_provider_policy<false>(query,old_features,reducer,observe,endpoints,threshold);
    }
    template<class Reducer,class Observer,class EndpointProvider>
    Evaluation evaluate_pruned_with_provider(const NormalizedQuery& query,const jog2_runtime_fields::Features& old_features,Reducer reducer,Observer observe,const EndpointProvider& endpoints,D threshold=pqv::INF)const {
        return evaluate_provider_policy<true>(query,old_features,reducer,observe,endpoints,threshold);
    }
private:
    template<bool Prune,class Reducer,class Observer,class EndpointProvider>
    Evaluation evaluate_provider_policy(const NormalizedQuery& query,const jog2_runtime_fields::Features& old_features,Reducer reducer,Observer observe,const EndpointProvider& endpoints,D threshold)const {
        Evaluation r;r.query=query;const auto& q=r.query;
        Candidate old;old.core=old_features;old.has_U=old.core.has_U;old.status=old.core.status;
        if(old.has_U&&D(old.core.upper)<threshold){old.upper=old.core.upper;old.core_cost=checked_cost(old.upper-q.n.fee);
            r.old_has_U=r.has_U=true;r.old_upper=r.upper=old.upper;r.best=old;}
        if(!q.gate)return r;
        std::array<Geometry,GROUPS> source_geometry,target_geometry;
        for(U g=0;g<GROUPS;++g){source_geometry[g]=geometry(q,g,Kind::Source);target_geometry[g]=geometry(q,g,Kind::Target);
            r.counts.source_valid_groups+=source_geometry[g].valid;r.counts.target_valid_groups+=target_geometry[g].valid;}
        for(U spine=0;spine<row_.spines().size();++spine){
            if(!row_.certificates()[spine].passed)continue;
            // Scalar cache reads validate the same complete endpoint domain.
            const U original_front=endpoints.prefix_min(q.n.s,spine,q.direction);
            const U original_back=endpoints.suffix_min(q.n.t,spine,q.direction);
            r.counts.scalar_endpoint_reads+=2;
            Row::EndpointVector original_prefix{},original_suffix{};
            bool prefix_ready=false,suffix_ready=false;U suffix_present=0;
            for(U side=1;side<=2;++side)for(U group=0;group<GROUPS;++group){
                tick();Kind kind=Kind(side);const auto& g=kind==Kind::Source?source_geometry[group]:target_geometry[group];if(!g.valid){observe(kind,spine,group,false,std::array<ReducedEndpoint,L>{});continue;}
                U backend_min=COST_INF,backend_present=0;
                if constexpr(Prune){
                    const U reduced_min=reducer.minimum(*this,q,g,kind,spine,group,r.counts);
                    const U front_min=kind==Kind::Source?reduced_min:original_front;
                    backend_min=kind==Kind::Source?original_back:reduced_min;
                    ++r.counts.group_bound_tests;
                    const D lower=group_lower(q,g.core,g.net_fee,spine,front_min,backend_min);
                    const bool infinite=lower==pqv::INF;
                    if(infinite||lower>=threshold||(r.has_U&&lower>D(r.upper))){
                        ++r.counts.group_bound_pruned;r.counts.group_bound_infinite_pruned+=infinite;continue;
                    }
                }
                // Materialize only the untouched side needed by this surviving
                // group, once per spine. The observer sees materialized groups.
                if(kind==Kind::Source&&!suffix_ready){
                    original_suffix=endpoints.suffix_vector(q.n.t,spine,q.direction);suffix_ready=true;++r.counts.endpoint_vectors;
                    for(const auto&e:original_suffix)suffix_present+=e.present;
                    r.counts.backend_present_items+=L;
                }
                if(kind==Kind::Target&&!prefix_ready){
                    original_prefix=endpoints.prefix_vector(q.n.s,spine,q.direction);prefix_ready=true;++r.counts.endpoint_vectors;
                }
                auto best=reducer(*this,q,g,kind,spine,group,r.counts);
                observe(kind,spine,group,true,best);
                if(kind==Kind::Source)backend_present=suffix_present;
                else{for(const auto&e:best)backend_present+=e.present;r.counts.backend_present_items+=L;}
                const U lf=row_.line(spine,g.core.n.s.cell/W,g.core.n.t.cell/W);
                for(U v=0;v<L;++v){
                    U span=row_.first_span(q.direction,v);if(span>g.core.m)continue;
                    if(kind==Kind::Source?!best[v].present:!original_prefix[v].present)continue;
                    if constexpr(Prune){
                        // Independent minima relax w compatibility. Equality MUST
                        // remain in the original offer order to retain all ties.
                        if(r.has_U||threshold<pqv::INF){
                            ++r.counts.row_bound_tests;const U middle_min=row_.middle_row_min(q.direction,v,g.core.m-span);
                            const bool infinite=middle_min==COST_INF||backend_min==COST_INF;
                            const U front=kind==Kind::Source?best[v].cost:original_prefix[v].cost;
                            const D lower=infinite?pqv::INF:q.n.fee+D(g.net_fee)+D(lf)+D(front)+D(middle_min)+D(backend_min);
                            if(infinite||lower>=threshold||(r.has_U&&lower>D(r.upper))){
                                ++r.counts.row_bound_pruned;r.counts.row_bound_infinite_pruned+=infinite;
                                r.counts.row_slots_skipped+=L;r.counts.middle_reads_avoided+=backend_present;continue;
                            }
                        }else ++r.counts.rows_without_upper;
                    }
                    for(U w=0;w<L;++w){
                        if(kind==Kind::Source?!original_suffix[w].present:!best[w].present)continue;
                        ++r.counts.middle_reads;U middle=row_.middle_cost(q.direction,v,g.core.m-span,w);if(middle==COST_INF)continue;
                        ++r.counts.finite_joins;
                        const auto& chosen=kind==Kind::Source?best[v]:best[w];
                        const auto& prefix=kind==Kind::Source?chosen.endpoint:original_prefix[v];
                        const auto& suffix=kind==Kind::Source?original_suffix[w]:chosen.endpoint;
                        U other=kind==Kind::Source?suffix.cost:prefix.cost;
                        U value=checked_cost(add(q.n.fee,add(g.net_fee,add(chosen.cost,add(other,add(middle,lf))))));
                        if(D(value)>=threshold)continue;
                        offer(r,g,kind,spine,v,w,middle,lf,chosen,prefix,suffix,value);
                    }
                }
            }
        }
        return r;
    }
public:
    const v2::SingleJog& explicit_reference()const{return explicit_;}
    Geometry side_geometry(const NormalizedQuery&q,U group,Kind kind)const{return geometry(q,group,kind);}
    const std::array<int,GROUPS>& displacements()const{return dy_;}
    U group_size(U g)const{return offsets_[g+1]-offsets_[g];}
    U middle_group_min(U direction,U m)const{return group_middle_min_[direction*H+m];}
    D group_lower(const NormalizedQuery&q,const NormalizedQuery&core,D outer_net,U spine,U front,U back)const{
        const U middle=middle_group_min(core.direction,core.m);
        if(front==COST_INF||back==COST_INF||middle==COST_INF)return pqv::INF;
        return q.n.fee+outer_net+D(row_.line(spine,core.n.s.cell/W,core.n.t.cell/W))+D(front)+D(middle)+D(back);
    }
    static constexpr D group_middle_min_bytes(){return sizeof(group_middle_min_);}
    static constexpr D grouping_index_bytes(){return sizeof(dy_)+sizeof(offsets_)+sizeof(members_);}
};
} // namespace jog2_runtime_grouped
