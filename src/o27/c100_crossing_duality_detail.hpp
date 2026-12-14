#pragma once
// Frozen dense grid / linked-pool Dial body; only the read-only adjacency view
// replaces Graph/source-class lookup. No queue/ring/range change.
#include <array>
#include <vector>
#include <cstdint>
#include <limits>
#include <algorithm>
#include <stdexcept>
#include <chrono>
namespace pango::crossing_duality_detail {
using U=std::uint32_t;using I=std::int64_t;
constexpr U INF=0xffffffffU,NONE=INF;
constexpr unsigned H=160,L=74;constexpr int LOW=-11;
struct Edge {unsigned hub;int dy;U cost;int offset;};
using Adjacency=std::array<std::vector<Edge>,160>;
struct View {const Adjacency& adjacency;I slack;};
struct SearchStats {
    std::uint64_t settled=0,discovered=0,pushed=0,relaxed=0,stale=0,growths=0;
    U last_cost=0,largest_queue=0,maximum_value=0;int min_y=0,max_y=0;
};
struct Entry {int y;unsigned hub;U cost,next;};
struct Workspace {
    std::vector<U> distance,heads;
    std::vector<Entry> pool;
    int origin=-32;unsigned rows=64;U free_head=NONE,used=0,pending=0,current=0;
    unsigned mask;std::chrono::steady_clock::time_point started=std::chrono::steady_clock::now();
    explicit Workspace(unsigned ring):distance(std::size_t(64)*H,INF),heads(ring,NONE),mask(ring-1){}
    void reset(){std::fill(distance.begin(),distance.end(),INF);std::fill(heads.begin(),heads.end(),NONE);free_head=NONE;used=pending=current=0;}
    void ensure(int y,SearchStats& s) {
        const I low=I(y)-12,high=I(y)+12;
        if(low>=origin&&high<I(origin)+rows)return;
        unsigned next_rows=rows;I next_origin=origin;
        while(low<next_origin||high>=next_origin+next_rows) {
            if(next_rows>unsigned(std::numeric_limits<int>::max())/2)throw std::runtime_error("dense grid coordinate/allocation guard");
            next_origin-=next_rows/2;next_rows*=2;
        }
        if(next_origin<std::numeric_limits<int>::min()||next_origin+next_rows>std::numeric_limits<int>::max())throw std::runtime_error("dense signed-Y origin overflow");
        std::vector<U> grown(std::size_t(next_rows)*H,INF);
        std::copy(distance.begin(),distance.end(),grown.begin()+std::size_t(I(origin)-next_origin)*H);
        distance.swap(grown);origin=int(next_origin);rows=next_rows;++s.growths;
    }
    std::size_t index(int y,unsigned h)const {
        if(h>=H||I(y)<origin||I(y)>=I(origin)+rows)throw std::runtime_error("dense grid coordinate");
        return std::size_t(I(y)-origin)*H+h;
    }
    void push(int y,unsigned h,U cost,SearchStats& s) {
        if(pending>=2000000)throw std::runtime_error("pending entry guard: incomplete result");
        U at;
        if(free_head!=NONE){at=free_head;free_head=pool[at].next;}
        else {
            if(used>=2000000)throw std::runtime_error("entry allocation guard");at=used++;
            if(at==pool.size())pool.emplace_back();
        }
        const unsigned bucket=cost&mask;pool[at]={y,h,cost,heads[bucket]};heads[bucket]=at;
        ++pending;++s.pushed;s.largest_queue=std::max(s.largest_queue,pending);
    }
    Entry pop() {
        if(!pending)throw std::runtime_error("missing signed threshold targets");
        while(heads[current&mask]==NONE) {
            if(current==INF-1)throw std::runtime_error("unclipped Dial distance overflow");++current;
        }
        const U at=heads[current&mask];const auto result=pool[at];heads[current&mask]=result.next;
        pool[at].next=free_head;free_head=at;--pending;
        if(result.cost!=current)throw std::runtime_error("Dial ring future/current collision");return result;
    }
    SearchStats solve(const View& g,unsigned root,std::uint16_t* result) {
        reset();SearchStats s;std::array<std::array<unsigned,H>,2> completed{};
        distance[index(0,root)]=0;s.discovered=1;push(0,root,0,s);std::uint64_t remaining=2*L*H;
        while(remaining) {
            const auto item=pop();if(distance[index(item.y,item.hub)]!=item.cost){++s.stale;continue;}
            const I abs_y=item.y<0?-I(item.y):I(item.y);
            if(125*abs_y>I(item.cost)+g.slack)throw std::runtime_error("finite signed-Y cost-ball certificate");
            ++s.settled;s.last_cost=item.cost;s.min_y=std::min(s.min_y,item.y);s.max_y=std::max(s.max_y,item.y);
            // BOTH directions must be tested, including y=0 and negative a.
            for(unsigned side=0;side<2;++side) {
                auto& cursor=completed[side][item.hub];const I qualifying=side?I(item.y):-I(item.y);
                while(cursor<L&&I(LOW)+cursor<=qualifying) {
                    if(item.cost>=65535)throw std::runtime_error("extended target does not fit exact finite u16");
                    auto& v=result[(std::size_t(side)*L+cursor)*H+item.hub];
                    if(v!=65535)throw std::runtime_error("signed target assigned twice");v=std::uint16_t(item.cost);
                    s.maximum_value=std::max(s.maximum_value,item.cost);++cursor;--remaining;
                }
            }
            if(!remaining)break;
            ensure(item.y,s);const I base=(I(item.y)-origin)*H;
            for(const auto& e:g.adjacency[item.hub]) {
                ++s.relaxed;const std::uint64_t cost=std::uint64_t(item.cost)+e.cost;
                if(cost>=INF)throw std::runtime_error("u32 exploration arithmetic overflow");
                const I location=base+e.offset;
                auto& v=distance[std::size_t(location)];
                if(cost<v) {
                    if(v==INF){if(s.discovered>=500000)throw std::runtime_error("500k discovered guard: incomplete result");++s.discovered;}
                    v=U(cost);push(item.y+e.dy,e.hub,U(cost),s);
                }
            }
            if((s.settled&4095)==0&&std::chrono::steady_clock::now()-started>std::chrono::seconds(600))throw std::runtime_error("600s component timeout");
        }
        for(unsigned side=0;side<2;++side)for(int a=LOW;a<=0;++a)
            if(result[(std::size_t(side)*L+unsigned(a-LOW))*H+root]!=0)throw std::runtime_error("empty path qualifies only reached root");
        for(unsigned side=0;side<2;++side)for(unsigned h=0;h<H;++h) {
            std::uint16_t previous=0;
            for(unsigned a=0;a<L;++a){const auto v=result[(std::size_t(side)*L+a)*H+h];if(v==65535||v<previous)throw std::runtime_error("complete signed-threshold monotonicity");previous=v;}
        }
        return s;
    }
};
} // namespace pango::crossing_duality_detail
