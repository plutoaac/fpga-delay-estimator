#pragma once
// Fixed75/90, all8dy, one-endpoint public path family; post-Q scalar cap only.
// No complete new U feature, changed forest, second T, search, or query cache.
#include "query_context.hpp"
#include <ctime>
#include <iostream>
#ifndef ONE2_7590_SOURCE_SHA
#error Freeze One2 source before compiling
#endif
namespace one2_7590 {
using namespace pqv;
using column_transfer::COST_INF;
constexpr U LANES=40,SPINES=2,GROUPS=8,SLOTS=28;
class Cap {
    const Arch&a_;
    const row2_capsule::Capsule&shared_;
    std::vector<U>cost_,minimum_;
    static std::size_t ci(U k,U s,U p,U d,U g,U v=0){
        return (((((std::size_t(k)*SPINES+s)*P+p)*2+d)*GROUPS+g)*LANES+v);
    }
    const U* reduced(U cell,U s,U p,U d,U g)const{
        return cost_.data()+ci(shared_.endpoint_slot(cell,p),s,p,d,g);
    }
    U reduced_min(U cell,U s,U p,U d,U g)const{
        return minimum_[ci(shared_.endpoint_slot(cell,p),s,p,d,g)/LANES];
    }
    void join(U&best,const column_transfer::NormalizedQuery&q,
              const jog2_runtime_grouped::Geometry&geometry,U spine,U group,bool source)const{
        if(!geometry.valid)return;
        const auto&core=geometry.core;const U d=q.direction,m=core.m;
        const U pm=source?reduced_min(geometry.moved_cell,spine,q.n.s.port,d,group)
                         :shared_.endpoint_min(q.n.s.cell,q.n.s.port,spine,d);
        const U sm=source?shared_.endpoint_min(q.n.t.cell,q.n.t.port,spine,d)
                         :reduced_min(geometry.moved_cell,spine,q.n.t.port,d,group);
        const U gm=shared_.group_middle_min(d,m);
        if(pm==COST_INF||sm==COST_INF||gm==COST_INF)return;
        // This MUST be Capsule75/90 Line, never the74/91 U2 Row Line.
        const U line=shared_.line(spine,core.n.s.cell/W,core.n.t.cell/W);
        const D fixed=q.n.fee+D(geometry.net_fee)+D(line);
        if(fixed+D(pm)+D(gm)+D(sm)>=D(best))return;
        const U*prefix=source?reduced(geometry.moved_cell,spine,q.n.s.port,d,group)
                             :shared_.endpoint_vector(q.n.s.cell,q.n.s.port,spine,d);
        const U*suffix=source?shared_.endpoint_vector(q.n.t.cell,q.n.t.port,spine,d)
                             :reduced(geometry.moved_cell,spine,q.n.t.port,d,group);
        for(U v=0;v<LANES;++v){
            const U p=prefix[v],span=shared_.first_span(d,v);if(p==COST_INF||span>m)continue;
            const U remain=m-span,tm=shared_.tmin(d,v,remain);if(tm==COST_INF)continue;
            if(fixed+D(p)+D(tm)+D(sm)>=D(best))continue;
            for(U w=0;w<LANES;++w){
                const U suffix_cost=suffix[w];if(suffix_cost==COST_INF)continue;
                const U middle=shared_.middle(d,v,remain,w);if(middle==COST_INF)continue;
                const D total=fixed+D(p)+D(middle)+D(suffix_cost);
                need(total<COST_INF,"One2 finite physical path total fits u32");
                if(total<best)best=U(total);
            }
        }
    }
public:
    Cap(const Arch&a,const jog2_runtime_fields::RowEndpoint&row,const row2_capsule::Capsule&shared):a_(a),shared_(shared){
        const double started=cpu();
        need(P==496&&shared_.endpoint_slots()==SLOTS&&row.classes().size()==4,"One2 complete original Capsule slots/roles");
        std::array<std::vector<U>,GROUPS>zs;
        constexpr std::array<int,GROUPS>dy{{-12,-4,-2,-1,1,2,4,12}};
        U vertical=0;
        for(U z=0;z<P;++z){const auto n=a.nets[z];if(n.to==BAD||n.dx)continue;
            need(!a.source[z]&&n.to<P&&a.source[n.to]&&n.dy,"One2 original vertical raw roles");
            bool found=false;for(U g=0;g<GROUPS;++g)if(n.dy==dy[g]){zs[g].push_back(z);++vertical;found=true;}
            need(found,"One2 every raw vertical lane belongs to fixed8dy");
        }
        need(vertical==80,"One2 all80 raw vertical lanes");for(const auto&z:zs)need(!z.empty(),"One2 all8dy nonempty");
        std::array<U,SLOTS>representative{};std::array<bool,SLOTS>seen{};
        U sample_source=0;while(sample_source<P&&!a.source[sample_source])++sample_source;
        need(sample_source<P,"One2 public source role present");
        for(const auto&rc:row.classes())for(U x=76;x<=89;++x){const U cell=rc.representative*W+x;if(!a.cells[cell])continue;
            const U k=shared_.endpoint_slot(cell,sample_source);need(k<SLOTS&&!seen[k],"One2 each original Capsule slot represented once");
            representative[k]=cell;seen[k]=true;
        }
        for(bool yes:seen)need(yes,"One2 complete28 borrowed base slots");
        // Verify the slot quotient for every real corridor cell, not only the
        // representative y. This does not construct or retain a second Row.
        for(U y=0;y<H;++y)for(U x=76;x<=89;++x)if(a.cells[y*W+x]){
            const U k=shared_.endpoint_slot(y*W+x,sample_source);
            need(k<SLOTS&&row.row_classes()[y]==row.row_classes()[representative[k]/W]&&representative[k]%W==x,"One2 original full row-signature/x quotient");
        }
        cost_.assign(std::size_t(SLOTS)*SPINES*P*2*GROUPS*LANES,COST_INF);
        minimum_.assign(cost_.size()/LANES,COST_INF);
        // Complete Arc+endpoint min for ALL496 original roles and both d.
        // Base g0 remains in Capsule; only nonzero8dy vectors are allocated.
        for(U k=0;k<SLOTS;++k)for(U s=0;s<SPINES;++s)for(U p=0;p<P;++p)for(U d=0;d<2;++d)for(U g=0;g<GROUPS;++g){
            U*out=cost_.data()+ci(k,s,p,d,g);
            for(U z:zs[g]){
                const U from=a.source[p]?p:a.nets[z].to,to=a.source[p]?z:p;
                const auto&arcs=a.arcs[from];const auto edge=std::lower_bound(arcs.begin(),arcs.end(),to,[](const pqv::Arc&e,U id){return e.to<id;});
                if(edge==arcs.end()||edge->to!=to)continue;
                const U ep=a.source[p]?a.nets[z].to:z;
                const U*base=shared_.endpoint_vector(representative[k],ep,s,d);
                for(U v=0;v<LANES;++v){if(base[v]==COST_INF)continue;const D total=D(edge->w)+D(base[v]);need(total<COST_INF,"One2 contraction finite Arc+endpoint");out[v]=std::min(out[v],U(total));}
            }
            auto&minimum=minimum_[ci(k,s,p,d,g)/LANES];for(U v=0;v<LANES;++v)minimum=std::min(minimum,out[v]);
        }
        need(numeric_bytes()==72884224,"One2 fixed nonzero8dy table logical extent");
        std::cerr<<"[one2-7590-startup] source_sha="<<ONE2_7590_SOURCE_SHA<<" cpu_seconds="<<cpu()-started
            <<" numeric_bytes="<<numeric_bytes()<<" numeric_capacity_bytes="<<numeric_capacity_bytes()
            <<" borrowed_g0=1 borrowed_T_Tmin_Line=1 extra_SSSP=0 second_T_owner=0 dy_groups=8 max_nonzero_groups=32 Both=0\n";
    }
    U apply(const Prepared&prepared,U Q)const{
        const auto&q=prepared.query;
        // q and all16 geometries come from the selected current-row context.
        // The caller binds exact coordinates/ports/F and consumes it.
        need(Q<COST_INF&&q.valid&&q.gate&&!q.n.resolved&&q.n.fee<COST_INF,"One2 finite post-Q prepared gate");
        U best=Q;
        for(U s=0;s<SPINES;++s)for(U g=0;g<GROUPS;++g){
            join(best,q,prepared.source[g],s,g,true);join(best,q,prepared.target[g],s,g,false);
        }
        // Q<=original75/90 no-jog U0 by the prior Row2 stage. Thus omitting
        // no-jog here gives min(Q,Uone2). No has_U/complete-U claim is made.
        return best;
    }
    D numeric_bytes()const{return D(cost_.size()+minimum_.size())*sizeof(U);}
    D numeric_capacity_bytes()const{return D(cost_.capacity()+minimum_.capacity())*sizeof(U);}
};
}
