#pragma once
// Fixed original incoming-slot permutation only. Geometry order is shared with
// C100FirstOrder; no copied Arc, numeric prefix, request or answer is retained.
#include <array>
#include <cstddef>
#include <cstdint>

namespace pango {
class C100TargetOrder {
public:
    static constexpr unsigned kTargets=288,kHubs=160,kGroups=16,kMaxMembers=40;
    static constexpr std::size_t kIndexBytes=kTargets*(kMaxMembers+kGroups+1U);
private:
    std::array<std::array<std::uint8_t,kMaxMembers>,kTargets> member_{};
    std::array<std::array<std::uint8_t,kGroups+1>,kTargets> begin_{};
    bool ready_=false;
public:
    template<class IncomingLists,class HubNets,class Groups>
    void initialize(const IncomingLists& incoming,const HubNets& hubs,const Groups& groups) {
        ready_=false;
        if(incoming.size()!=kTargets || hubs.size()!=kHubs || groups.size()!=kGroups)return;
        for(unsigned tc=0;tc<kTargets;++tc) {
            const auto& list=incoming[tc];
            if(list.count>kMaxMembers)return;
            auto& permutation=member_[tc];
            unsigned count=0;std::uint64_t expected=0;
            for(unsigned j=0;j<list.count;++j) {
                if(list.delay[j]==65535U)continue; // neutral padding is not a member
                const unsigned h=list.hub[j];
                if(h>=kHubs)return;
                const auto& net=hubs[h];const unsigned g=net.group;
                if(net.terminal>=kTargets || g>=kGroups ||
                   net.dx!=groups[g].dx || net.dy!=groups[g].dy)return;
                expected|=std::uint64_t(1)<<j;
                const auto before=[&](unsigned u,unsigned v) {
                    const unsigned gu=hubs[list.hub[u]].group,gv=hubs[list.hub[v]].group;
                    if(gu!=gv)return gu<gv;
                    if(list.delay[u]!=list.delay[v])return list.delay[u]<list.delay[v];
                    return u<v;
                };
                unsigned pos=count;
                while(pos && before(j,permutation[pos-1])) {
                    permutation[pos]=permutation[pos-1];--pos;
                }
                permutation[pos]=std::uint8_t(j);++count;
            }
            unsigned cursor=0;std::uint64_t seen=0;
            for(unsigned g=0;g<kGroups;++g) {
                begin_[tc][g]=std::uint8_t(cursor);
                while(cursor<count) {
                    const unsigned j=permutation[cursor];
                    if(j>=list.count || list.delay[j]==65535U)return;
                    const unsigned h=list.hub[j];
                    if(h>=kHubs)return;
                    if(hubs[h].group!=g)break;
                    const auto bit=std::uint64_t(1)<<j;
                    if(seen&bit)return;
                    seen|=bit;++cursor;
                }
                begin_[tc][g+1]=std::uint8_t(cursor);
                if(begin_[tc][g]>begin_[tc][g+1])return;
            }
            if(cursor!=count || seen!=expected)return;
        }
        ready_=true;
    }
    bool ready()const{return ready_;}
    unsigned begin(unsigned tc,unsigned g)const{return begin_[tc][g];}
    unsigned end(unsigned tc,unsigned g)const{return begin_[tc][g+1];}
    unsigned member(unsigned tc,unsigned i)const{return member_[tc][i];}
    std::size_t index_bytes()const{return sizeof(member_)+sizeof(begin_);}
    std::size_t retained_bytes()const{return sizeof(*this);}
};
static_assert(C100TargetOrder::kIndexBytes==16416U,"fixed target slot/group index payload");
} // namespace pango
