#pragma once
// Public normalized geometry only. No74/91 endpoint fields, U2 or second T.
#include "query_context.hpp"
#include <memory>
#include <iostream>
namespace fast_mm45_capsule {
using namespace pqv;
class Context {
    // The Capsule in RowCap::Impl precedes and outlives all borrowed objects.
    std::unique_ptr<Arch> metadata_;
    jog2_runtime_fields::RowEndpoint row_;
    std::unique_ptr<jog2_runtime_grouped::Grouped> geometry_;
    mutable D prepared_=0;
public:
    template<class Architecture,class PortNames>
    Context(const Architecture&a,const PortNames&names,const row2_capsule::Capsule&shared)
        :metadata_(row2_capsule::copy_public_metadata(a,names)),row_(*metadata_,shared) {
        struct DeadlineScope {D previous=pqv::deadline;DeadlineScope(){pqv::deadline=pqv::INF;}~DeadlineScope(){pqv::deadline=previous;}} scope;
        const double at=cpu();
        // prepare_compact does derive/classify/certify and borrowed-T checks.
        // It does NOT call build_compact_column/build_fields or run Dijkstra.
        row_.prepare_compact();
        need(P==496&&row_.classes().size()==4,"One2 original public row metadata");
        geometry_=std::make_unique<jog2_runtime_grouped::Grouped>(*metadata_,row_);
        need(row_.sssp_runs()==0&&row_.vertical_builds()==0&&row_.compact_columns_built()==0&&
             row_.horizontal_field_capacity_bytes()==0,"metadata-only context builds no path-cost fields");
        std::cerr<<"[fast-mm45-context-startup] cpu_seconds="<<cpu()-at
            <<" metadata_capacity_bytes="<<row_.auxiliary_vector_capacity_bytes()
            <<" U2_numeric_bytes=0 context_SSSP=0 T_owners=1 same_Grouped_geometry=1\n";
    }
    void prepare(U scell,U sport,U tcell,U tport,U F,one2_7590::Prepared&prepared)const {
        need(sport<P&&tport<P&&metadata_->source[sport]&&!metadata_->source[tport]&&F<column_transfer::COST_INF,
             "One2 original normalized roles/F");
        // These statements are the parent's pre-enumeration complete() prefix.
        // Bind original mandatory F once after checking zero new normalization fee.
        auto&q=prepared.query;
        q=column_transfer::normalize_query(*metadata_,{scell,sport},{tcell,tport});
        need(q.valid&&q.gate&&!q.n.resolved&&q.n.fee==0&&same(q.n.s,{scell,sport})&&same(q.n.t,{tcell,tport}),
             "One2 exact already-normalized full gate");
        q.n.fee=F;
        for(U g=0;g<8;++g) {
            prepared.source[g]=geometry_->side_geometry(q,g,jog2_runtime_reference::Kind::Source);
            prepared.target[g]=geometry_->side_geometry(q,g,jog2_runtime_reference::Kind::Target);
        }
        ++prepared_;
    }
    const Arch& public_metadata()const{return *metadata_;}
    const jog2_runtime_fields::RowEndpoint& public_row()const{return row_;}
    void report()const {
        std::cerr<<"[fast-mm45-context-complete] prepared="<<prepared_
            <<" complete_U2_calls=0 U2_numeric_bytes=0 query_Dijkstra=0 current_row_only=1\n";
    }
};
}
