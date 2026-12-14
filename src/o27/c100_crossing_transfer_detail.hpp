#pragma once
// Fixed R12 architecture/corridor preparation. No physical model or request assets.
#include "pango_graph.hpp"
#include "p32_identity.hpp"
#include "sha256.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace pango::crossing_detail {
using U=std::uint32_t;using I=std::int64_t;
constexpr U INF=0xffffffffU;
constexpr unsigned S=208,T=288,H=160,P=496,N=40;
constexpr std::array<int,2> KAPPAS={125,-125};
inline U add(U a,U b){if(a==INF||b==INF)return INF;if(I(a)+b>=INF)throw std::runtime_error("crossing finite sum overflow");return a+b;}
inline U ceil_pos(I n){if(n<=0)return 0;if(n>I(INF-1)*12)throw std::runtime_error("crossing ceil width");return U((n+11)/12);}
struct ArcIn {unsigned h;U w;};
struct HubEdge {unsigned to;int dx,dy;U arc;};
struct RawEdge {unsigned u,v;I base;int dx,dy;};

struct Model {
    const pango::Architecture& a;
    std::array<int,P> sc{},tc{},hub{};
    std::array<unsigned,S> sp{};std::array<unsigned,T> tp{};std::array<unsigned,H> hp{};
    std::array<int,H> dx{},dy{};
    std::array<std::vector<HubEdge>,H> edges,incoming;
    std::array<std::vector<ArcIn>,T> terminal;
    std::array<U,S> first_min{};std::array<U,T> last_min{};U middle_min=INF,all_arc_min=INF;
    std::vector<RawEdge> port_edges;
    std::array<std::array<std::array<I,P>,2>,2> phi{}; // [kappa][lambda -,+][port]
    std::array<std::array<I,P>,2> phi0{};
    std::array<std::array<unsigned,N>,2> horizontal{};
    std::array<std::array<int,H>,2> horizontal_index{};
    std::array<I,2> top_constant{},bottom_constant{};
    std::array<U,2> strict_x_min{INF,INF};
    std::uint64_t arcs=0,nets=0,hub_arcs=0,price_edge_checks=0,strict_x_checks=0;

    explicit Model(const pango::Architecture& loaded):a(loaded) {
        // Architecture(false) keeps port/instance facts but allocates no physical Net cache.
        if(a.width()!=120||a.height()!=550||a.port_count()!=P)throw std::runtime_error("crossing fixed dimensions");
        sc.fill(-1);tc.fill(-1);hub.fill(-1);first_min.fill(INF);last_min.fill(INF);
        for(auto& ix:horizontal_index)ix.fill(-1);
        unsigned ns=0,nt=0,nh=0;
        for(unsigned p=0;p<P;++p) {
            if(a.is_search_state_port(p)){if(ns>=S)throw std::runtime_error("crossing sources");sc[p]=int(ns);sp[ns++]=p;}
            else {if(nt>=T)throw std::runtime_error("crossing terminals");tc[p]=int(nt);tp[nt++]=p;}
            if(a.reverse_net_to(p)){if(nh>=H)throw std::runtime_error("crossing hubs");hub[p]=int(nh);hp[nh++]=p;}
        }
        if(ns!=S||nt!=T||nh!=H)throw std::runtime_error("crossing partition counts");
        for(unsigned s=0;s<S;++s)if(sp[s]!=pango::p32identity::canonical[s])throw std::runtime_error("crossing source order");
        unsigned blocks=0,other_blocks=0;
        for(const auto& b:a.block_gaps()) {
            if(b.vertical_crossable)throw std::runtime_error("crossing vertical redirect unsupported");
            if(b.horizontal_crossable) {
                if(b.left!=76||b.right!=89||b.lower!=int(blocks*100)||b.upper!=int(blocks*100+49)||b.horizontal_cross_delay!=292)
                    throw std::runtime_error("crossing exact six-band geometry");++blocks;
            }else {if(b.left!=0||b.right!=15||b.lower!=0||b.upper!=99)throw std::runtime_error("crossing fixed noncrossable block");++other_blocks;}
        }
        if(blocks!=6||other_blocks!=1)throw std::runtime_error("crossing gap count");
        for(int y=0;y<550;++y)for(int x=76;x<=89;++x)if(a.cell_exists(std::size_t(y)*120+x)!=(y%100>=50))
            throw std::runtime_error("crossing strip free-gap cells");
        for(unsigned h=0;h<H;++h) {
            const auto* n=a.reverse_net_to(hp[h]);dx[h]=n->delta_x;dy[h]=n->delta_y;
            if((dx[h]==0)==(dy[h]==0)||std::abs(dx[h])>10||std::abs(dy[h])>12)
                throw std::runtime_error("crossing axis/max-step assumptions");
        }
        for(unsigned p=0;p<P;++p) {
            for(const auto& e:a.arcs_from(std::uint16_t(p))) {
                if(sc[p]<0||tc[e.target_port]<0||e.delay<48)throw std::runtime_error("crossing Arc partition/min48");
                port_edges.push_back({p,e.target_port,12*I(e.delay),0,0});++arcs;all_arc_min=std::min(all_arc_min,U(e.delay));
                if(hub[p]>=0){terminal[unsigned(tc[e.target_port])].push_back({unsigned(hub[p]),e.delay});last_min[unsigned(tc[e.target_port])]=std::min(last_min[unsigned(tc[e.target_port])],U(e.delay));}
                if(const auto* n=a.net_from(e.target_port)) {
                    first_min[unsigned(sc[p])]=std::min(first_min[unsigned(sc[p])],U(e.delay));
                    const int h=hub[n->target_port];if(h<0)throw std::runtime_error("crossing Net hub target");
                    if(hub[p]>=0) {
                        const unsigned u=unsigned(hub[p]);edges[u].push_back({unsigned(h),n->delta_x,n->delta_y,e.delay});
                        incoming[unsigned(h)].push_back({u,n->delta_x,n->delta_y,e.delay});middle_min=std::min(middle_min,U(e.delay));++hub_arcs;
                    }
                }
            }
            if(const auto* n=a.net_from(std::uint16_t(p))) {
                if(tc[p]<0||hub[n->target_port]<0)throw std::runtime_error("crossing Net partition");
                port_edges.push_back({p,n->target_port,0,n->delta_x,n->delta_y});++nets;
            }
            if(sc[p]>=0&&hub[p]<0&&a.reverse_net_to(std::uint16_t(p)))throw std::runtime_error("crossing source-only incoming Net");
        }
        if(arcs!=8192||nets!=160||hub_arcs!=2752||all_arc_min!=48||middle_min!=48)throw std::runtime_error("crossing original graph counts/minimum");
        for(U w:first_min)if(w==INF)throw std::runtime_error("crossing missing first Net Arc");
        for(U w:last_min)if(w==INF)throw std::runtime_error("crossing missing last hub Arc");
        for(unsigned k=0;k<2;++k) {
            const int sigma=k? -1:1;unsigned count=0;std::array<unsigned,11> lengths{};
            for(unsigned h=0;h<H;++h)if(sigma*dx[h]>0) {
                if(count>=N||dy[h])throw std::runtime_error("crossing horizontal membership");
                horizontal[k][count]=h;horizontal_index[k][h]=int(count++);++lengths[unsigned(std::abs(dx[h]))];
            }
            if(count!=N||lengths[1]!=16||lengths[2]!=8||lengths[4]!=8||lengths[10]!=8)throw std::runtime_error("crossing40 direction counts");
            for(unsigned sign=0;sign<2;++sign) {
                auto& p=phi[k][sign];p.fill(0);const int lambda=sign?125:-125;bool changed=false;
                for(unsigned iteration=0;iteration<P;++iteration) {
                    changed=false;for(const auto& e:port_edges) {
                        const I w=e.base-I(KAPPAS[k])*e.dx-I(lambda)*e.dy;
                        if(p[e.v]>p[e.u]+w){p[e.v]=p[e.u]+w;changed=true;}
                    }if(!changed)break;
                }
                if(changed)throw std::runtime_error("crossing fixed joint price negative cycle");
                for(const auto& e:port_edges){if(e.base-I(KAPPAS[k])*e.dx-I(lambda)*e.dy+p[e.u]-p[e.v]<0)throw std::runtime_error("crossing joint potential edge");++price_edge_checks;}
            }
            for(unsigned p=0;p<P;++p){const I sum=phi[k][0][p]+phi[k][1][p];phi0[k][p]=sum>=0?sum/2:-((-sum+1)/2);}
            for(const auto& e:port_edges)if(e.base-I(KAPPAS[k])*e.dx+phi0[k][e.u]-phi0[k][e.v]<0)throw std::runtime_error("crossing lambda0 feasibility");
            top_constant[k]=bottom_constant[k]=std::numeric_limits<I>::max();
            for(unsigned h=0;h<H;++h) {
                top_constant[k]=std::min(top_constant[k],phi[k][1][hp[h]]-phi[k][0][hp[h]]);
                bottom_constant[k]=std::min(bottom_constant[k],phi[k][0][hp[h]]-phi[k][1][hp[h]]);
                const I psi_from=dx[h]==sigma*10?(k?-3:-15):0;
                for(const auto& e:edges[h]) {
                    const I psi_to=dx[e.to]==sigma*10?(k?-3:-15):0;
                    const I w=12*I(e.arc)-I(KAPPAS[k])*e.dx+psi_from-psi_to;
                    if(w<=0||w>=INF)throw std::runtime_error("crossing strict-positive X certificate");
                    strict_x_min[k]=std::min(strict_x_min[k],U(w));++strict_x_checks;
                    (void)reduced(k,h,e);
                }
            }
        }
    }
    U reduced(unsigned k,unsigned from,const HubEdge& e)const {
        const I w=12*I(e.arc)-I(KAPPAS[k])*e.dx+phi0[k][hp[from]]-phi0[k][hp[e.to]];
        if(w<0||w>=INF)throw std::runtime_error("crossing reduced Hub edge range");return U(w);
    }
};

struct Corridor {
    std::array<std::array<std::array<U,N>,N>,2> values{};
    std::uint64_t solves=0,seeds=0,settled=0,exit_relaxations=0,blocked_return_edges=0;
    U minimum=INF,maximum=0;std::uint64_t finite=0,absent=0;
    explicit Corridor(const Model& m) {
        for(auto& matrix:values)for(auto& row:matrix)row.fill(INF);
        for(unsigned k=0;k<2;++k)for(unsigned entry=0;entry<N;++entry) {
            const unsigned h=m.horizontal[k][entry];const int length=std::abs(m.dx[h]);
            const int low=k?90-length:76,high=k?89:75+length;
            if(low<76||high>89||low>high)throw std::runtime_error("crossing entry interval");
            std::array<U,14*H> d;d.fill(INF);using Item=std::pair<U,unsigned>;
            std::priority_queue<Item,std::vector<Item>,std::greater<Item>> queue;
            for(int x=low;x<=high;++x){const unsigned id=unsigned(x-76)*H+h;d[id]=0;queue.push({0,id});++seeds;}
            while(!queue.empty()) {
                const auto [cost,id]=queue.top();queue.pop();if(d[id]!=cost)continue;++settled;
                const int x=int(id/H)+76;const unsigned u=id%H;
                for(const auto& e:m.edges[u]) {
                    const int next=x+e.dx;const U candidate=add(cost,m.reduced(k,u,e));
                    if(next>=76&&next<=89) {
                        const unsigned to=unsigned(next-76)*H+e.to;
                        if(candidate<d[to]){d[to]=candidate;queue.push({candidate,to});}
                    }else if((k==0&&next>=90)||(k==1&&next<=75)) {
                        const int column=m.horizontal_index[k][e.to];
                        if(column<0||next<66||next>99||e.dy||((k==0)!=(e.dx>0)))throw std::runtime_error("crossing opposite exit membership");
                        values[k][entry][unsigned(column)]=std::min(values[k][entry][unsigned(column)],candidate);++exit_relaxations;
                    }else ++blocked_return_edges; // Only the proved last-departure-to-first-exit family.
                }
            }
            ++solves;
            for(U value:values[k][entry])if(value==INF)++absent;else{++finite;minimum=std::min(minimum,value);maximum=std::max(maximum,value);}
        }
    }
};
} // namespace pango::crossing_detail
