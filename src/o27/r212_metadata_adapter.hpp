#pragma once
#include "capsule_local.hpp"
#include <memory>

namespace row2_capsule {
// Minimal transient metadata copy from the SAME already-loaded R212 Architecture.
// Names must be its frozen p32identity::ports ordinal list. No files, trained
// model, endpoint data, R212 kernel, or second Architecture is constructed.
// The copied pqv::Arch contains only small public Arc/Net/cell/Gap metadata.
template<class R212Architecture,class PortNames>
std::unique_ptr<pqv::Arch> copy_public_metadata(const R212Architecture&a,const PortNames&names){
    need(a.width()==W&&a.height()==H&&a.port_count()==P&&a.search_state_port_count()==208,"same frozen R212 public dimensions");
    auto out=std::make_unique<pqv::Arch>(pqv::Arch::MetadataCopyTag{});
    for(U p=0;p<P;++p){
        out->names[p]=names[p];need(out->port.emplace(out->names[p],p).second,"same raw port ordinal catalogue");
        out->source[p]=a.is_search_state_port(std::uint16_t(p));
        for(const auto&e:a.arcs_from(std::uint16_t(p))){out->arcs[p].push_back({e.target_port,e.delay});++out->arc_count;}
        std::sort(out->arcs[p].begin(),out->arcs[p].end(),[](const pqv::Arc&x,const pqv::Arc&y){return x.to<y.to;});
        if(const auto*n=a.net_from(std::uint16_t(p))){out->nets[p]={n->target_port,n->delta_x,n->delta_y};out->reverse[n->target_port]={p,n->delta_x,n->delta_y};}
    }
    for(U c=0;c<PC;++c)if(a.cell_exists(c)){out->cells[c]=1;out->qcells[pqv::qc(c%W,c/W)]=1;++out->cell_count;}
    for(const auto&l:a.line_gaps())out->lines.push_back({l.vertical,l.site,l.delay});
    U id=0;for(const auto&b:a.block_gaps())out->blocks.push_back({b.left,b.right,b.lower,b.upper,b.horizontal_crossable,b.vertical_crossable,b.horizontal_cross_delay,b.vertical_cross_delay,id++});
    // Block IDs are not consumed by the Row2 constructor/cost queries; physical
    // order/geometry/fees are. Runtime normalization remains the original kernel's.
    need(out->cell_count==60200&&out->arc_count==8192,"same full public cells/arcs");return out;
}
template<class R212Architecture,class PortNames>
Capsule build_from_r212(const R212Architecture&a,const PortNames&names,D startup_deadline_utc_ms=pqv::INF){
    // Ordinary R212 relies on the existing external owned-runner timeout.
    // A module caller can supply its bound startup deadline. Restore the
    // inherited helper's state on success or exception; no query timer is added.
    struct DeadlineScope {D previous=pqv::deadline;~DeadlineScope(){pqv::deadline=previous;}} restore;
    pqv::deadline=startup_deadline_utc_ms;
    auto public_metadata=copy_public_metadata(a,names);return Capsule(*public_metadata);
}
}
