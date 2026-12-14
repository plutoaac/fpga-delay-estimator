#pragma once
// One endpoint vertical Arc+Net, then unchanged precomputed Row core.
// No learner, prediction, query search, new geometry rule, or answer cache.
#include "row_fields.hpp"

namespace jog2_runtime_reference {
using namespace pqv;
using column_transfer::NormalizedQuery;
using column_transfer::Witness;
using column_transfer::finite_add;
using column_transfer::checked_cost;
using column_transfer::normalize_query;
using Row = jog2_runtime_fields::RowEndpoint;
constexpr U VERTICAL_LANES=80, CANDIDATES=161;
enum class Kind : U { Old=0, Source=1, Target=2 };
inline const char* name(Kind k){return k==Kind::Old?"old":k==Kind::Source?"source":"target";}

struct Candidate {
    U id=0,z=BAD; Kind kind=Kind::Old; bool has_U=false;
    U upper=0,core_cost=0,arc_fee=0,net_fee=0;
    Node jog_out{},jog_in{};
    jog2_runtime_fields::Features core;
    std::string status="UNSET";
};
struct Result {
    NormalizedQuery query;
    bool has_U=false,old_has_U=false;
    U upper=0,old_upper=0,selected_id=BAD,examined=0,finite=0,core_calls=0;
    Candidate best;
};
struct Proof {
    Witness path;
    U core_begin=0,core_end=0,jog_arc_edge=BAD,jog_net_edge=BAD;
};

class SingleJog {
    const Arch& a_;
    const Row& row_;
    std::array<U,VERTICAL_LANES> vertical_{};
public:
    // Caller builds one shared Row first; this object adds exactly 320B of lane IDs.
    SingleJog(const Arch& a,const Row& row):a_(a),row_(row) {
        need(!row.classes().empty(),"shared Row must already be built");U n=0;
        for(U z=0;z<P;++z){auto net=a_.nets[z];if(net.to==BAD||net.dx)continue;
            need(n<VERTICAL_LANES&&net.dy&&a_.source[net.to]&&!a_.source[z],"vertical raw lane extent/roles");vertical_[n++]=z;}
        need(n==VERTICAL_LANES,"all80 vertical raw lanes, both signs");
    }
    U cut_mask(const NormalizedQuery& q)const {
        need(a_.blocks.size()<=32,"cut bitmask");U mask=0;
        int sx=int(q.n.s.cell%W),tx=int(q.n.t.cell%W),sy=int(q.n.s.cell/W),ty=int(q.n.t.cell/W);
        for(U i=0;i<a_.blocks.size();++i){auto b=a_.blocks[i];
            if(!b.vertical&&b.horizontal&&b.lo>0&&b.hi<int(H)-1&&sx>=b.l&&sx<=b.r&&tx>=b.l&&tx<=b.r&&
               std::min(sy,ty)<b.lo&&std::max(sy,ty)>b.hi)mask|=U(1)<<i;}
        return mask;
    }
    const std::array<U,VERTICAL_LANES>& vertical_ports()const{return vertical_;}
    static constexpr D added_lane_bytes(){return sizeof(std::array<U,VERTICAL_LANES>);}
};
static_assert(sizeof(U)==4&&sizeof(Node)==8&&sizeof(std::array<U,VERTICAL_LANES>)==320,"wire and index size");
} // namespace jog2_runtime_reference
