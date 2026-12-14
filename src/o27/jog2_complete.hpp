#pragma once
// Included only after the unchanged Row2 capsule/metadata adapter.
#include "query_context.hpp"
#include <memory>
#include <ctime>
#include <iostream>
#ifndef JOG2_RUNTIME_SOURCE_SHA
#error Freeze runtime sources before compiling
#endif
namespace jog2_runtime {
using namespace pqv;using namespace column_transfer;
using Row=jog2_runtime_fields::RowEndpoint;
constexpr U L=40,S=2,G=9,LEFT=76,RIGHT=89,WIDTH=14;
class Cap {
    // Small public Arc/Net/cell/Gap metadata, never a second R212 Architecture.
    // Capsule owns the only T/Tmin; it outlives this object in RowCap::Impl.
    std::unique_ptr<Arch>metadata_;Row row_;
    struct Slot {U rc=0,x=0;};std::vector<Slot>slots_;std::vector<int>slot_map_;
    std::vector<U>cost_,minimum_;
    std::unique_ptr<jog2_runtime_grouped::Grouped>geometry_;
    std::array<std::vector<U>,8>zs_;
    mutable D calls_=0,finite_=0;
    double startup_cpu_=0,metadata_cpu_=0,fields_cpu_=0,extract_cpu_=0,contract_cpu_=0;
    std::size_t ci(U k,U s,U p,U d,U g,U v=0)const{return (((((std::size_t(k)*S+s)*P+p)*2+d)*G+g)*L+v);}
    U slot(U cell)const{need(cell<PC&&metadata_->cells[cell],"jog2 actual legal cell");U x=cell%W;need(LEFT<=x&&x<=RIGHT,"jog2 corridor x");int k=slot_map_[std::size_t(row_.row_classes()[cell/W])*WIDTH+x-LEFT];need(k>=0,"jog2 moved row-class/x slot");return U(k);}
    U value(U k,U s,U p,U d,U g,U v)const{return cost_[ci(k,s,p,d,g,v)];}
    U minimum(U k,U s,U p,U d,U g)const{return minimum_[ci(k,s,p,d,g)/L];}
    void join(U&best,const NormalizedQuery&q,const NormalizedQuery&core,U net,U s,U pk,U pp,U pg,U sk,U sp,U sg)const{
        const U d=q.direction,m=core.m,line=row_.line(s,core.n.s.cell/W,core.n.t.cell/W);
        const U pm=minimum(pk,s,pp,d,pg),sm=minimum(sk,s,sp,d,sg);
        const D lower=geometry_->group_lower(q,core,net,s,pm,sm);if(lower==pqv::INF)return;
        if(best==COST_INF)need(lower<COST_INF,"complete U2 finite group cannot overflow into absent");
        if(lower>=best)return;
        for(U v=0;v<L;++v){const U p=value(pk,s,pp,d,pg,v),span=row_.first_span(d,v);if(p==COST_INF||span>m)continue;
            const U tm=row_.middle_row_min(d,v,m-span);if(tm==COST_INF)continue;
            const D row_lower=q.n.fee+D(net)+line+p+tm+sm;
            if(best==COST_INF)need(row_lower<COST_INF,"complete U2 finite row cannot overflow into absent");
            if(row_lower>=best)continue;
            for(U w=0;w<L;++w){const U t=value(sk,s,sp,d,sg,w);if(t==COST_INF)continue;const U middle=row_.middle_cost(d,v,m-span,w);if(middle==COST_INF)continue;
                const D total=q.n.fee+D(net)+p+t+line+middle;need(total<COST_INF,"jog2 finite u32 physical path total");if(total<best)best=U(total);
            }
        }
    }
public:
    template<class Architecture,class PortNames>
    Cap(const Architecture&a,const PortNames&names,const row2_capsule::Capsule&shared):metadata_(row2_capsule::copy_public_metadata(a,names)),row_(*metadata_,shared){
        // Same scoped startup helper policy as accepted build_from_r212.
        // Native outer runner owns the hard timeout; no query timer is added.
        struct DeadlineScope {D previous=pqv::deadline;DeadlineScope(){pqv::deadline=pqv::INF;}~DeadlineScope(){pqv::deadline=previous;}} deadline_scope;
        const double started=cpu(),at=cpu();row_.prepare_compact();metadata_cpu_=cpu()-at;
        need(P==496&&row_.spines()==std::vector<U>({74,91})&&row_.classes().size()==4,"jog2 fixed public geometry");
        geometry_=std::make_unique<jog2_runtime_grouped::Grouped>(*metadata_,row_);
        U all_z=0;for(U z:geometry_->explicit_reference().vertical_ports()){bool found=false;for(U g=0;g<8;++g)if(metadata_->nets[z].dy==geometry_->displacements()[g]){zs_[g].push_back(z);found=true;++all_z;}need(found,"jog2 complete eight raw dy groups");}need(all_z==80,"all80 public vertical raw ports");
        slot_map_.assign(row_.classes().size()*WIDTH,-1);for(U rc=0;rc<row_.classes().size();++rc)for(U x=LEFT;x<=RIGHT;++x)if(metadata_->cells[row_.classes()[rc].representative*W+x]){slot_map_[std::size_t(rc)*WIDTH+x-LEFT]=int(slots_.size());slots_.push_back({rc,x});}
        need(slots_.size()==28,"jog2 complete28 moved endpoint slots");cost_.assign(slots_.size()*S*P*2*G*L,COST_INF);minimum_.assign(cost_.size()/L,COST_INF);
        for(U s=0;s<S;++s){need(row_.certificates()[s].passed,"jog2 new74/91 Line certificate");double b=cpu();row_.build_compact_column(s);fields_cpu_+=cpu()-b;b=cpu();
            // g0 is the true new-spine endpoint closure. No QA pack is retained.
            for(U k=0;k<slots_.size();++k){auto key=slots_[k];U cell=row_.classes()[key.rc].representative*W+key.x;
                for(U p=0;p<P;++p)for(U d=0;d<2;++d){auto e=metadata_->source[p]?row_.prefix_vector({cell,p},s,d):row_.suffix_vector({cell,p},s,d);
                    for(U v=0;v<L;++v)if(e[v].present){need(!e[v].direct&&e[v].cost!=COST_INF,"jog2 complete outer-spine base cost");cost_[ci(k,s,p,d,0,v)]=e[v].cost;}}
            }extract_cpu_+=cpu()-b;row_.release_compact_column();b=cpu();
            for(U k=0;k<slots_.size();++k)for(U p=0;p<P;++p)for(U d=0;d<2;++d){
                for(U g=0;g<8;++g)for(U z:zs_[g]){const U arc=metadata_->source[p]?row_.arc_cost(p,z):row_.arc_cost(metadata_->nets[z].to,p);if(arc==COST_INF)continue;const U ep=metadata_->source[p]?metadata_->nets[z].to:z;
                    for(U v=0;v<L;++v){const U e=value(k,s,ep,d,0,v);if(e==COST_INF)continue;const D total=D(arc)+e;need(total<COST_INF,"jog2 contraction finite u32");auto&out=cost_[ci(k,s,p,d,g+1,v)];out=std::min(out,U(total));}}
                for(U g=0;g<G;++g)for(U v=0;v<L;++v){auto&minimum=minimum_[ci(k,s,p,d,g)/L];minimum=std::min(minimum,value(k,s,p,d,g,v));}
            }contract_cpu_+=cpu()-b;
        }
        need(row_.horizontal_field_capacity_bytes()==0&&row_.vertical_builds()==0,"jog2 no retained P/Q/pred, no second T build");
        need(numeric_bytes()==81994752,"jog2 exact accepted table extent");startup_cpu_=cpu()-started;
        std::cerr<<"[jog2-startup] source_sha="<<JOG2_RUNTIME_SOURCE_SHA<<" cpu_seconds="<<startup_cpu_<<" metadata_shared_T_validation_cpu="<<metadata_cpu_<<" horizontal_build_cpu="<<fields_cpu_<<" base_extract_cpu="<<extract_cpu_<<" contraction_cpu="<<contract_cpu_
          <<" numeric_bytes="<<numeric_bytes()<<" numeric_capacity_bytes="<<(cost_.capacity()+minimum_.capacity())*sizeof(U)<<" own_T_Tmin_bytes=0 T_Tmin_owners=1 shared_Row2_T=1 raw_lane_map_verified=1 T_m0_Tmin_verified=1 spines=74,91 max_groups=34 startup_sssp="<<row_.sssp_runs()<<" QA_cache_bytes=0 QA_rebuild_sssp=0 retained_horizontal_bytes=0 retained_second_R212_Architecture=0 public_metadata_copy=1 public_row_aux_capacity="<<row_.auxiliary_vector_capacity_bytes()<<"\n";
    }
    U complete(U scell,U sport,U tcell,U tport,U F,one2_7590::Prepared&prepared)const{
        ++calls_;need(sport<P&&tport<P&&metadata_->source[sport]&&!metadata_->source[tport]&&F<COST_INF,"jog2 original normalized roles/F");
        // Endpoints are ALREADY normalized by the unchanged estimator. Verify
        // their complete gate with zero additional fee, then bind the original
        // mandatory total F exactly once. No raw mandatory edge is rerun here.
        auto&q=prepared.query;q=normalize_query(*metadata_,{scell,sport},{tcell,tport});need(q.valid&&q.gate&&!q.n.resolved&&q.n.fee==0&&same(q.n.s,{scell,sport})&&same(q.n.t,{tcell,tport}),"jog2 exact already-normalized full gate");q.n.fee=F;
        // A prediction is deliberately absent from this API. All 34 groups
        // start from physical infinity; exact lower-bound pruning only skips
        // candidates that cannot beat an already finite member of this family.
        U best=COST_INF;const U ss=slot(scell),ts=slot(tcell);
        auto&source=prepared.source;auto&target=prepared.target;for(U g=0;g<8;++g){source[g]=geometry_->side_geometry(q,g,jog2_runtime_reference::Kind::Source);target[g]=geometry_->side_geometry(q,g,jog2_runtime_reference::Kind::Target);}
        for(U s=0;s<S;++s){join(best,q,q,0,s,ss,sport,0,ts,tport,0);for(U g=0;g<8;++g){const auto&sc=source[g];if(sc.valid)join(best,q,sc.core,sc.net_fee,s,slot(sc.moved_cell),sport,g+1,ts,tport,0);const auto&tc=target[g];if(tc.valid)join(best,q,tc.core,tc.net_fee,s,ss,sport,0,slot(tc.moved_cell),tport,g+1);}}
        finite_+=best!=COST_INF;return best;
    }
    const Arch& public_metadata()const{return *metadata_;}
    const Row& public_row()const{return row_;}
    D numeric_bytes()const{return D(cost_.size()+minimum_.size())*sizeof(U);}
    void report()const{std::cerr<<"[jog2-complete] calls="<<calls_<<" finite="<<finite_<<" absent="<<calls_-finite_<<" scalar_min_complete_fixed_family=1 uncensored_U2=1 initial_incumbent_infinite=1 physical_upper_only=1 model_or_prediction_read=0 Both=0 query_Dijkstra=0 QA_cache_bytes=0\n";}
};
}
